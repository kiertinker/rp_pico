#include <stdio.h>
#include <string>
#include "pico/stdlib.h"
#include "pico/cyw43_arch.h"

#include <string_view>
#include "configurator.h"
#include "persistor.h"

using namespace config_provisioning;
class ConfiguratorTesterValues : public ConfigurationValues {
  std::string firstValue_;
  std::string secondValue_;
 public:
  ConfiguratorTesterValues() : ConfigurationValues() {}
  bool operator()(std::vector<const char*>& values) override {
    if (values.size() != 2) {
      printf("Error: Expected 2 values, got %zu\n", values.size());
      return false; // Error code for incorrect number of values
    }

    bool success = true; // Set this to true if you want to treat empty values as errors
    // Process the first value
    std::string_view firstValue = values[0];
    printf("First value: %.*s\n", static_cast<int>(firstValue.size()), firstValue.data());
    if (firstValue.empty() || firstValue.size() > 128) {
      printf("Error: First value is empty or too long\n");
      values[0] = nullptr; // Set to nullptr to indicate an error
      success = false;
    }

    // Process the second value
    std::string_view secondValue = values[1];
    printf("Second value: %.*s\n", static_cast<int>(secondValue.size()), secondValue.data());
    if (secondValue.empty() || secondValue.size() > 128) {
      printf("Error: Second value is empty or too long\n");
      values[1] = nullptr; // Set to nullptr to indicate an error
      success = false;
    }
    firstValue_ = std::string(firstValue);
    secondValue_ = std::string(secondValue);

    return success;
  }

  std::vector<uint8_t> returnValuesInVector() {
    std::vector<uint8_t> values;
    values.push_back(static_cast<uint8_t>(firstValue_.size()));
    for (char c : firstValue_) values.push_back(static_cast<uint8_t>(c));
    values.push_back(static_cast<uint8_t>(secondValue_.size()));
    for (char c : secondValue_) values.push_back(static_cast<uint8_t>(c));
    printf("Returning values vector of size: %zu\n", values.size());
    return values;
  }

};

int main() {
  stdio_init_all();

  ConfigOpts opts = {WPA_AUTH::OPEN, "test_ssid", ""};
  ConfiguratorTesterValues configValues;
  for (int i = 5; i > 0; --i) {
    printf("Starting configuration in %d seconds...\n", i);
    sleep_ms(1000);
  }
  getConfigurationValues(opts, "WIFI Credentials",
       std::vector<std::string_view>{"value1", "value2"}, static_cast<ConfigurationValues*>(&configValues));
  auto valuesVector = configValues.returnValuesInVector();
  printf("Values vector size: %zu\n", valuesVector.size());
  sleep_ms(1000); // REMOVEME
  if (persistor::PersistorError error = persistor::writeBytes(std::span<const uint8_t>(valuesVector.data(), valuesVector.size()), false); error != persistor::PersistorError::OK) {
    printf("Error writing to flash: %d\n", static_cast<int>(error));
  } else {
    printf("Wrote %zu bytes to flash.\n", valuesVector.size());
    std::span<const uint8_t> bytes;
    if (persistor::PersistorError error = persistor::readBytes(0, bytes); error != persistor::PersistorError::OK) {
      printf("Error reading from flash: %d\n", static_cast<int>(error));
    } else {
      printf("Read %zu bytes from flash:\n", bytes.size());
      for (size_t i = 0; i < bytes.size(); ++i) printf("%02X ", bytes[i]);
      printf("\n");
      std::string firstValue(reinterpret_cast<const char*>(bytes.data() + 1), bytes[0]);
      std::string secondValue(reinterpret_cast<const char*>(bytes.data() + 1 + bytes[0] + 1), bytes[1 + bytes[0]]);
      printf("First value: %s\n", firstValue.c_str());
      printf("Second value: %s\n", secondValue.c_str());
    }
  }
  cyw43_arch_init();  // Initialize the CYW43 architecture for led blinking
  bool led = false;
  printf("Starting LED blink loop.\n");
  while (true) {
    cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, led = !led);
    sleep_ms(500);
  }
  return 0;
}
