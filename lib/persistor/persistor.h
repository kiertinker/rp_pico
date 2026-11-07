#pragma once

#include <span>
#include <cstdint>

namespace persistor {

enum class PersistorError {
  OK,
  PAGE_INDEX_OUT_OF_BOUNDS,
  PAYLOAD_TOO_LARGE,
  INVALID_ADDRESS,
  INVALID_DATA,
  INVALID_STATE,
  FLASH_SAFE_EXECUTE_CORE_INIT_FAILED,
  FLASH_SAFE_EXECUTE_CORE_DEINIT_FAILED,
};



PersistorError writeBytes(std::span<const uint8_t> bytes, uint16_t page_index, bool multicore_lockout = false);

PersistorError readBytes(uint16_t page_index, std::span<const uint8_t>& bytes);

}  // namespace persistor