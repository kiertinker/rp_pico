#include "persistor.h"

#include "hardware/flash.h"
#include "hardware/sync.h"
#include "pico/flash.h"
#include "pico/multicore.h"
#include "pico/stdlib.h"
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

extern "C" char __flash_binary_end;

namespace {

constexpr uint64_t FNV_PRIME = 1099511628211ULL;  // FNV prime
bool multicore_blockable_lockout_active = false;

}

namespace persistor {


PersistorError FlashSafeExecuteCoreinit() {
  if (flash_safe_execute_core_init()) {
    multicore_blockable_lockout_active = true;
    return PersistorError::OK;
  } else {
    return PersistorError::FLASH_SAFE_EXECUTE_CORE_INIT_FAILED;
  }
}

PersistorError FlashSafeExecuteCoreDeinit() {
  if (multicore_blockable_lockout_active) {
    if (!flash_safe_execute_core_deinit()) {
      return PersistorError::FLASH_SAFE_EXECUTE_CORE_DEINIT_FAILED;
    } else {
      multicore_blockable_lockout_active = false;
    }
  }
  return PersistorError::OK;
}

PersistorError writeBytes(std::span<const uint8_t> bytes, uint16_t page_index, bool multicore_lockout) {
  // Compute the size of the header and payload, and check if it fits in a flash sector
  constexpr size_t header_size = sizeof(uint16_t) + sizeof(uint64_t);
  const size_t payload_size = header_size + bytes.size();
  if (payload_size > FLASH_SECTOR_SIZE - header_size) return PersistorError::PAYLOAD_TOO_LARGE;

  // Compute page aligned size and target address in flash memory
  const uintptr_t binary_end = reinterpret_cast<uintptr_t>(&__flash_binary_end);
  const uintptr_t first_sector = (binary_end + FLASH_SECTOR_SIZE - 1) & ~(uintptr_t(FLASH_SECTOR_SIZE) - 1) - XIP_BASE;
  const uintptr_t target_sector = first_sector + static_cast<uintptr_t>(page_index) * FLASH_SECTOR_SIZE;
  if (target_sector >=  PICO_FLASH_SIZE_BYTES) return PersistorError::PAGE_INDEX_OUT_OF_BOUNDS;

  // Simple FNV-1a hash function for data integrity check.
  uint64_t hash = 14695981039346656037ULL;
  for (uint8_t byte : bytes) hash = (hash ^ static_cast<uint64_t>(byte)) * FNV_PRIME;

  // Create a page buffer initialized to 0xFF (erased state), and copy the header and payload into it
  const size_t program_size = (payload_size + FLASH_PAGE_SIZE - 1) & ~(FLASH_PAGE_SIZE - 1);
  std::vector<uint8_t> page(program_size, 0xFF);
  const uint16_t data_size = static_cast<uint16_t>(bytes.size());
  std::memcpy(page.data(), &hash, sizeof(hash));  // Copy hash first to ensure 32bit alignment on read (32/64 bit values are aligned to 4 bytes on the RP2040)
  std::memcpy(page.data() + sizeof(hash), &data_size, sizeof(data_size));
  if (!bytes.empty()) std::memcpy(page.data() + header_size, bytes.data(), bytes.size());

  // Calculate the flash offset and perform the erase and program operations safely
  const uint32_t flash_offset = static_cast<uint32_t>(target_sector);

  if (multicore_lockout) {
    if (!multicore_blockable_lockout_active) return PersistorError::INVALID_STATE; // Ensure that the lockout is active before proceeding
    multicore_lockout_start_blocking();
  }

  uint32_t key = save_and_disable_interrupts();
  flash_range_erase(flash_offset, FLASH_SECTOR_SIZE);
  flash_range_program(flash_offset, page.data(), program_size);
  restore_interrupts(key);

  if (multicore_lockout) {
    if (!multicore_blockable_lockout_active) return PersistorError::INVALID_STATE; // Ensure that the lockout is active before proceeding
    multicore_lockout_end_blocking();
  }

  return PersistorError::OK;
}

PersistorError readBytes(uint16_t page_index, std::span<const uint8_t>& bytes) {
  // Compute the target address in flash memory
  const uintptr_t binary_end = reinterpret_cast<uintptr_t>(&__flash_binary_end);
  const uintptr_t first_sector = (binary_end + FLASH_SECTOR_SIZE - 1) & ~(uintptr_t(FLASH_SECTOR_SIZE) - 1);
  const uintptr_t target = first_sector + static_cast<uintptr_t>(page_index) * FLASH_SECTOR_SIZE;
  if (target + FLASH_SECTOR_SIZE > XIP_BASE + PICO_FLASH_SIZE_BYTES) return PersistorError::INVALID_ADDRESS;

  // Map the payload to the span and check the integrity of the data using the stored hash
  const uint8_t *flash_ptr = reinterpret_cast<const uint8_t*>(target);
  const uint64_t stored_hash = *reinterpret_cast<const uint64_t*>(flash_ptr);
  const uint16_t data_size = *reinterpret_cast<const uint16_t*>(flash_ptr + sizeof(stored_hash));
  if (data_size > FLASH_SECTOR_SIZE - sizeof(data_size) - sizeof(stored_hash)) return PersistorError::INVALID_DATA;

  // Compute the hash of the read data for integrity check
  uint64_t computed_hash = 14695981039346656037ULL; // FNV-1a initial value
  for (size_t i = 0; i < data_size; ++i)
    computed_hash = (computed_hash ^ static_cast<uint64_t>(flash_ptr[sizeof(data_size) + sizeof(stored_hash) + i])) * FNV_PRIME;

  // Verify the integrity of the data
  if (computed_hash != stored_hash) return PersistorError::INVALID_DATA;

  // Return the data.
  bytes = std::span<const uint8_t>(flash_ptr + sizeof(data_size) + sizeof(stored_hash), data_size);
  return PersistorError::OK;
}

}  // namespace persistor