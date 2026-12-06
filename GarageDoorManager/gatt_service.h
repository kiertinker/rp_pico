#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace gatt_service {

constexpr size_t DOOR_PIN_SIZE = 4;
class BleSignalListener {
 public:
  virtual void operator()() = 0;
};

enum class GattServiceErrorCode : int {
  ERROR_OK = 0,
  CYW43_ARCH_INIT_FAILED = 1,
  INVALID_MODE = 2,
  INVALID_OFFSET = 3,
  INVALID_ATTRIBUTE_VALUE_LENGTH = 4
};

class GattService {
 public:
  virtual GattServiceErrorCode init() = 0;
};

GattService* StartGattService(BleSignalListener* signal_listener, std::array<uint8_t, DOOR_PIN_SIZE>& magic_value);

}  // namespace gatt_service