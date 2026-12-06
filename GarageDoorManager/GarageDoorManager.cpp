#include <stdio.h>

#include <array>
#include <cstdint>
#include <cstring>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include "pico/cyw43_arch.h"
#include "pico/stdlib.h"

#include "utils/message_queue.h"
#include "persistor.h"
#include "configurator.h"
#include "gatt_service.h"

using namespace persistor;
using namespace configurator;
using namespace gatt_service;
using namespace utils;

constexpr std::string_view NAME_DESCRIPTION = "Name";
constexpr std::string_view SSID_DESCRIPTION = "Wifi SSID";
constexpr std::string_view PASSWORD_DESCRIPTION = "Wifi Password";
constexpr std::string_view GARAGE_DOOR_PIN_DESCRIPTION = "4 Digit Garage Door Pin";
constexpr std::array<std::string_view, 4> CONFIG_DESCRIPTIONS = {
    NAME_DESCRIPTION, SSID_DESCRIPTION, PASSWORD_DESCRIPTION, GARAGE_DOOR_PIN_DESCRIPTION};
constexpr size_t NUM_CONFIGS = CONFIG_DESCRIPTIONS.size();
constexpr size_t MAX_CONFIG_VALUE_LENGTH = 255; // Maximum length for each configuration value

constexpr uint RESET_PIN = 15; // Example GPIO pin number
constexpr uint CONFIG_BUTTON_HOLD_TIME_MS = 3000; // Time to hold button for configuration
constexpr uint SETTING_LED_PIN = 14; // LED pin to indicate configuration mode
constexpr uint ERROR_LED_PIN = 13; // LED pin to indicate error state

constexpr uint16_t DOOR_TRIGGER_EVENT = 1;

void setupGPIO() {
  gpio_init(RESET_PIN);
  gpio_set_dir(RESET_PIN, GPIO_IN);
  gpio_pull_up(RESET_PIN);  // Enable pull-up resistor for the button pin.

  gpio_init(SETTING_LED_PIN);
  gpio_set_dir(SETTING_LED_PIN, GPIO_OUT);
  gpio_put(SETTING_LED_PIN, false); // Ensure LED is off initially

  gpio_init(ERROR_LED_PIN);
  gpio_set_dir(ERROR_LED_PIN, GPIO_OUT);
  gpio_put(ERROR_LED_PIN, false); // Ensure LED is off initially
}

void setSettingPin(bool on) {
  gpio_put(SETTING_LED_PIN, on); // Turn on or off the setting LED
}

void setErrorPin(bool on) {
  gpio_put(ERROR_LED_PIN, on); // Turn on or off the error LED
}

bool configurationsRequested() {
  if (gpio_get(RESET_PIN) == 0) {
    sleep_ms(CONFIG_BUTTON_HOLD_TIME_MS); // Check if the button is held for the specified time
    if (gpio_get(RESET_PIN) == 0) {
      printf("Configurations requested via GPIO pin %d\n", RESET_PIN);
      return true;
    }
  }
  return false;
}


class GarageDoorManager : public ConfigurationValues, public BleSignalListener {
 private:
  MessageQueue message_queue_;
 public:
  std::string name_;
  std::string ssid_;
  std::string password_;
  std::string garage_door_pin_;

  GarageDoorManager() : message_queue_(256) {}

  //  Overrides BleSignalListener
  virtual void operator()() override {
    Message msg = {DOOR_TRIGGER_EVENT, 0, nullptr};
    message_queue_.postMessage(msg);
  }

  //  Overrides ConfigurationValues
  bool operator()(std::span<const char*>& values) override {
    if (values.size() != NUM_CONFIGS) {
      printf("Error: Incorrect number of configuration values provided.\n");
      return false; // Indicate failure due to incorrect number of values
    }

    bool success = true;
    for (size_t i = 0; i < values.size(); ++i) {
      if (values[i] == nullptr) {
        success = false;
        continue; // Skip null values but continue processing others
      }

      std::string_view value_view(values[i]);
      // Allow empty password (index 2), but check for length limit
      if ((value_view.empty() && i != 2) || value_view.size() > MAX_CONFIG_VALUE_LENGTH) {
        values[i] = nullptr;  // nullify the value to indicate it's invalid
        printf("Error: Configuration value at index %zu is null or empty.\n", i);
        success = false;  // Indicate failure due to invalid value
        continue; // Skip further processing for this value
      }

      printf("Configuration value at index %zu: %s\n", i, values[i]);
      switch (i) {
        case 0:
          name_ = values[i];
          break;
        case 1:
          ssid_ = values[i];
          break;
        case 2:
          password_ = values[i];
          break;
        case 3:
          garage_door_pin_ = values[i];
          break;
        default:
          break;
      }
    }
    return success; // Indicate success
  };

  std::vector<uint8_t> returnValuesInVector() {
    std::vector<uint8_t> values;
    values.push_back(static_cast<uint8_t>(name_.size()));
    for (char c : name_) values.push_back(static_cast<uint8_t>(c));
    values.push_back(static_cast<uint8_t>(ssid_.size()));
    for (char c : ssid_) values.push_back(static_cast<uint8_t>(c));
    values.push_back(static_cast<uint8_t>(password_.size()));
    for (char c : password_) values.push_back(static_cast<uint8_t>(c));
    values.push_back(static_cast<uint8_t>(garage_door_pin_.size()));
    for (char c : garage_door_pin_) values.push_back(static_cast<uint8_t>(c));
    printf("Returning values vector of size: %zu\n", values.size());
    return values;
  }

  bool setValues(const std::span<const uint8_t>& values) {
    for (size_t index = 0, i = 0; i < NUM_CONFIGS; ++i) {
      if (index >= values.size()) {
        printf("Error: Not enough data for configuration value size at index %zu\n", i);
        return false; // Not enough data for this value
      }
      size_t value_size = values[index++];
      if (index + value_size > values.size()) {
        printf("Error: Not enough data for configuration value at index %zu\n", i);
        return false; // Not enough data for this value
      }
      std::string_view value(reinterpret_cast<const char*>(&values[index]), value_size);
      index += value_size;

      switch (i) {
        case 0:
          name_ = std::string(value);
          break;
        case 1:
          ssid_ = std::string(value);
          break;
        case 2:
          password_ = std::string(value);
          break;
        case 3:
          garage_door_pin_ = std::string(value);
          break;
        default:
          break;
      }
    }
    return true;
  }

  void startMessageLoop() {
    while (true) {
      Message msg = message_queue_.getMessage();
      switch (msg.message) {
      case DOOR_TRIGGER_EVENT:
        cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, true);
        sleep_ms(1000);
        cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, false);
        break;
      default:
        printf("Unknown message sent: %d", msg.message);
        break;
      }
    }
  }
};

void getConfigurations(GarageDoorManager& gdm) {
  std::span<const uint8_t> config_bits;
  // Try to read the configuration values from persistor. If they are not set or invalid,
  // we will have to request them via the HTTP server.
  bool configs_ok = persistor::readBytes(0, config_bits) == persistor::PersistorError::OK;
  if (!configs_ok) printf("Failed to obtain configuration bits from flash!\n");
  // If we successfully read the configuration values from persistor,
  // but GarageDoorManager doesn't accept them we will have to request them via the HTTP server.
  if (configs_ok){ configs_ok = gdm.setValues(config_bits);
  if (!configs_ok) printf("Failed to parse and record configuration bits!\n");}
  // If we successfully read the configuration values from persistor and GarageDoorManager accepted them,
  // but the user is explicitly requesting a reconfiguration via the GPIO pin, we will have to request them via the HTTP server.
  if (configs_ok){ configs_ok = !configurationsRequested();
  if (!configs_ok) printf("Failed to parse and record configuration bits!\n");}
  bool configs_unset = true;
  setSettingPin(!configs_ok); // Turn on the setting LED to indicate configuration mode if configurations are not okay.
  while (!configs_ok) {
    printf("Requesting configuration values...\n");
    // Start the HTTP server to get configuration values from the user.
    // The HTTP server will block until the user submits valid configuration values.
    getConfigurationValues(
        {WPA_AUTH::OPEN, "gdo_setup", ""}, "Settings",
        CONFIG_DESCRIPTIONS,
        static_cast<ConfigurationValues*>(&gdm));
    auto values = gdm.returnValuesInVector();
    PersistorError write_result = persistor::writeBytes(values, 0);
    if (write_result != persistor::PersistorError::OK) {
      printf("Error writing configuration values to persistor: %d\n", static_cast<int>(write_result));
      setErrorPin(true); // Turn on the error LED

    } else {
      printf("Configuration values successfully written to persistor.\n");
      configs_ok = true;
    }
  }
  setErrorPin(false); // Turn off the error LED
  setSettingPin(false); // Turn off the setting LED after configuration is done
}


int main() {
  stdio_init_all();
  setupGPIO();
  for (int i = 5; i > 0; --i) {
    printf("Starting configuration in %d seconds...\n", i);
    sleep_ms(1000);
  }
  GarageDoorManager gdm;
  getConfigurations(gdm);
  cyw43_arch_init();  // Initialize the CYW43 architecture for led blinking

  std::array<uint8_t, DOOR_PIN_SIZE> magic_value;
  std::memcpy(magic_value.data(), reinterpret_cast<const uint8_t*>(gdm.garage_door_pin_.c_str()), magic_value.size());

  std::unique_ptr<GattService> gatt_service(StartGattService(static_cast<BleSignalListener*>(&gdm), magic_value));
  printf("Calling GattServiceInit!!!!\n");
  gatt_service->init();
  printf("Called GattServiceInit!!!!\n");

  bool led = false;
  printf("Starting LED blink loop.\n");
  for (int i = 0; i < 6; ++i) {
    cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, led = !led);
    sleep_ms(200);
  }

  gdm.startMessageLoop();
  return 0;
}
