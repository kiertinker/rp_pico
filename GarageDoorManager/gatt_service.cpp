#include "gatt_service.h"

#include "ble/att_db.h"
#include "ble/att_server.h"
#include "bluetooth_gatt.h"
#include "btstack.h"
#include "btstack_defines.h"
#include "btstack_tlv.h"
#include "btstack_util.h"
#include "btstack_debug.h"
#include "pico/btstack_cyw43.h"
#include "pico/cyw43_arch.h"
#include "pico/stdlib.h"

#include "gdm_ble.h"

#include <stdio.h>


#include <array>
#include <cstring>
#include <functional>
#include <string_view>
#include <vector>

namespace {

int active_connections = 0;

att_service_handler_t service_handler ;

// Flag for general discoverability
constexpr uint8_t APP_AD_FLAGS = 0x06;

// GAP data packet (must not exceed 32 bytes)
constexpr std::array<uint8_t, 27> adv_data = {
    // Flags general discoverable
    0x02, BLUETOOTH_DATA_TYPE_FLAGS, APP_AD_FLAGS,
    // Name
    0x13, BLUETOOTH_DATA_TYPE_COMPLETE_LOCAL_NAME, 'G', 'a', 'r', 'a', 'g', 'e', ' ', 'D', 'o', 'o', 'r', ' ', 'O', 'p', 'e', 'n', 'e', 'r',
    // Custom Service UUID
    0x03, BLUETOOTH_DATA_TYPE_COMPLETE_LIST_OF_16_BIT_SERVICE_CLASS_UUIDS, 0x10, 0xFF,
};

constexpr size_t NUM_CHARACTERISTICS = 1;
constexpr size_t CHARACTERISTIC_VALUE_SIZE = gatt_service::DOOR_PIN_SIZE;
// Characteristic user descriptions (appear in LightBlue app)
constexpr std::string_view CHARACTERISTIC_DESCRIPTION = "Open/Close Garage Door";


constexpr uint16_t VALUE_HANDLE = ATT_CHARACTERISTIC_85D40032_1A49_4BD0_8E21_61190C4E4316_01_VALUE_HANDLE;
//  ATT_CHARACTERISTIC_85D40032_1A49_4BD0_8E21_61190C4E4316_01_CLIENT_CONFIGURATION_HANDLE,
constexpr uint16_t USER_DESCRIPTION_HANDLE = ATT_CHARACTERISTIC_85D40032_1A49_4BD0_8E21_61190C4E4316_01_USER_DESCRIPTION_HANDLE;

btstack_packet_callback_registration_t hci_event_callback_registration;

// HCI packet handler
void hci_packet_handler(uint8_t packet_type, uint16_t channel, uint8_t *packet, uint16_t size) {
  UNUSED(channel);
  UNUSED(size);
  if (packet_type != HCI_EVENT_PACKET) return;
  uint8_t event_code = hci_event_packet_get_type(packet);
  switch (event_code) {
  // Stack initialised / controller powered up.  Start BLE advertisements once the stack is working.
  case BTSTACK_EVENT_STATE:
    if (btstack_event_state_get_state(packet) == HCI_STATE_WORKING) {
      bd_addr_t local_addr;
      gap_local_bd_addr(local_addr);
      printf("[BLE] Stack working – addr: %s\n", bd_addr_to_str(local_addr));
      gap_advertisements_enable(1);
    }
    break;

  // BLE connection established (LE Meta – Connection Complete).
  case HCI_EVENT_LE_META:
    {
      if (hci_event_le_meta_get_subevent_code(packet) != HCI_SUBEVENT_LE_CONNECTION_COMPLETE) {
        printf("[BLE] LE Meta event received, but not connection complete – subevent code: %d\n", hci_event_le_meta_get_subevent_code(packet));
        break;
      }

      uint8_t status = hci_subevent_le_connection_complete_get_status(packet);
      if (status != ERROR_CODE_SUCCESS) {
        printf("[BLE] Connection failed, status 0x%02x\n", status);
        break;
      }
      // We may want to track handles of connections to ensure disconnect events correlate with handle connections
      // for connection count tracking, but for now let's see if this isn't necessary.
      // Otherwise, we don't really care about handles, since we aren't sending notifications.
      hci_con_handle_t connection_handle = hci_subevent_le_connection_complete_get_connection_handle(packet);
      bd_addr_t remote_addr;
      hci_subevent_le_connection_complete_get_peer_address(packet, remote_addr);
      printf("[BLE] Connected: handle=0x%04x  addr=%s\n", connection_handle, bd_addr_to_str(remote_addr));
      // Stop advertising if we have reached 4 active connections.
      gap_advertisements_enable(++active_connections < 4 ? 1 : 0);
      printf("Connected!  Active connections now %d.\n", active_connections);
    }
    break;

  // BLE connection torn down.
  case HCI_EVENT_DISCONNECTION_COMPLETE: {
    hci_con_handle_t handle = hci_event_disconnection_complete_get_connection_handle(packet);
    uint8_t reason = hci_event_disconnection_complete_get_reason(packet);
    printf("[BLE] Disconnected: handle=0x%04x  reason=0x%02x\n", handle, reason);
    // Resume advertising (if now under 4 active connections) so a new central can connect.
    gap_advertisements_enable(--active_connections < 4 ? 1 : 0);
    printf("Discconnected!  Active connections now %d.\n", active_connections);
    break;
  }

  case HCI_EVENT_CONNECTION_COMPLETE:
    printf("HCI Event Connection complete.\n");
    break;

  case HCI_EVENT_META_GAP:
    switch (hci_event_gap_meta_get_subevent_code(packet)) {
    case GAP_SUBEVENT_LE_CONNECTION_COMPLETE:
      // print connection parameters (without using float operations)
      {
        hci_con_handle_t con_handle = gap_subevent_le_connection_complete_get_connection_handle(packet);
        uint16_t conn_interval = gap_subevent_le_connection_complete_get_conn_interval(packet);
        printf("[BLE] Connection update: handle=0x%04x  interval=%u.%02u ms  latency=%u\n", con_handle, conn_interval * 125 / 100, 25 * (conn_interval & 3), gap_subevent_le_connection_complete_get_conn_latency(packet));
      }
      break;
    default:
      break;
    }
    break;
  // BLE SM pairing complete (informational).  With just-works / no-bonding this fires but requires no action.
  case SM_EVENT_JUST_WORKS_REQUEST:
    printf("[BLE] SM just-works request – accepting\n");
    sm_just_works_confirm(sm_event_just_works_request_get_handle(packet));
    break;
  case SM_EVENT_PAIRING_COMPLETE:
    printf("[BLE] Pairing complete, status=0x%02x\n", sm_event_pairing_complete_get_status(packet));
    break;
  default:
    break;
  }
}

// The following functions are stubs that serve flash persistence part of the btstack API.
// We are purposely overriding these with no ops to avoid flash interaction and all overhead headaches that entails.
// No-op delete tag function for dummy TLV implementation
void deleteTag(void *context, uint32_t tag) {}
// No-op set tag function for dummy TLV implementation
int setTag(void *context, uint32_t tag, const uint8_t *value, uint32_t value_len) { return 0; }// Indicate success
// No-op get tag function for dummy TLV implementation
int getTag(void * context, uint32_t tag, uint8_t * buffer, uint32_t buffer_size) { return 0; }// Indicate success but no data
  // No-op set tag function for dummy TLV implementation
int btstack_tlv_none_set_tag(const btstack_tlv_t *tlv, void *context, uint32_t tag, const uint8_t *value, uint32_t value_len) {
  return 0; // Indicate success
}

} // anonymous namespace

namespace gatt_service {

class CustomService : public GattService {
 public:
  CustomService(BleSignalListener* signal_listener, std::array<uint8_t, CHARACTERISTIC_VALUE_SIZE>& magic_value);
  GattServiceErrorCode init() override;
  static int writeCallback(hci_con_handle_t con_handle, uint16_t attribute_handle, uint16_t transaction_mode, uint16_t offset, uint8_t *buffer, uint16_t buffer_size);
  static uint16_t readCallback(hci_con_handle_t con_handle, uint16_t attribute_handle, uint16_t offset, uint8_t * buffer, uint16_t buffer_size);

  virtual ~CustomService();
  
 private:
  inline static CustomService* instance_ = nullptr;
  BleSignalListener* signal_listener_;
  std::array<uint8_t, CHARACTERISTIC_VALUE_SIZE> magic_value_;
  int customServiceWriteCallback(hci_con_handle_t con_handle, uint16_t attribute_handle, uint16_t transaction_mode, uint16_t offset, uint8_t *buffer, uint16_t buffer_size);
  uint16_t customServiceReadCallback(hci_con_handle_t con_handle, uint16_t attribute_handle, uint16_t offset, uint8_t * buffer, uint16_t buffer_size);
};

// Static write callback entry.  Forwards to instance method.
int CustomService::writeCallback(
    hci_con_handle_t con_handle, uint16_t attribute_handle, uint16_t transaction_mode, uint16_t offset, uint8_t *buffer, uint16_t buffer_size) {
  printf("writeCallback: Write Callback invoked!!!\n");
  return instance_ == nullptr ? ATT_ERROR_UNLIKELY_ERROR :
      instance_->customServiceWriteCallback(con_handle, attribute_handle, transaction_mode, offset, buffer, buffer_size);
}
int CustomService::customServiceWriteCallback(
    hci_con_handle_t con_handle, uint16_t attribute_handle, uint16_t transaction_mode, uint16_t offset, uint8_t *buffer, uint16_t buffer_size) {
  static std::array<uint8_t, CHARACTERISTIC_VALUE_SIZE> staging_buffer; // Temporary staging buffer for writes

  // Write characteristic value:
  // Of the three types of handles (Client Characteristic Configuration Descriptor(CCCD), Characterisitic Description, and Characteristic Value),
  // the CCCD pertains to reporting notifications to clients and the Characteristic Description is a read only property providing a human readable
  // description of the characteristic.  So, the only handle we care about here (since we aren't providing notifications) is Characteristic Value.
  if (attribute_handle != VALUE_HANDLE) {
    printf("Write callback called with handle: 0x%04x, attribute handle: 0x%04x, but no characteristic matched the handle.\n", con_handle, attribute_handle);
    return ATT_ERROR_INVALID_HANDLE;  // Couldn't find the handle, so returning error.
  }

  switch (transaction_mode) {
    case ATT_TRANSACTION_MODE_NONE:  // All the data came at once
      if (offset + buffer_size != CHARACTERISTIC_VALUE_SIZE) {
        printf("Write out of bounds: offset %d + buffer size %d exceeds characteristic value size %d\n", offset, buffer_size, CHARACTERISTIC_VALUE_SIZE);
        // Out of bounds write, ignore or handle error as needed
        return ATT_ERROR_INVALID_ATTRIBUTE_VALUE_LENGTH; // Indicate error
      }
      printf("customServiceWriteCallback called with ATT_TRANSACTION_MODE_NONE.\n");
      if (0 == std::memcmp(buffer, magic_value_.data(), CHARACTERISTIC_VALUE_SIZE))
        (*signal_listener_)();
      return ATT_ERROR_SUCCESS;

    case ATT_TRANSACTION_MODE_ACTIVE:
//        printf("Transaction mode: Active\n");
      // Store data in staging buffer
      if (offset + buffer_size > staging_buffer.size()) {
//          printf("Staging buffer overflow: offset %d + buffer size %d exceeds staging buffer size %d\n", offset, buffer_size, staging_buffer.size());
        // Out of bounds write, ignore or handle error as needed
        return ATT_ERROR_INVALID_ATTRIBUTE_VALUE_LENGTH; // Indicate error
      }
      return 0U;

    case ATT_TRANSACTION_MODE_VALIDATE:
//        printf("Transaction mode: Validate\n");
      if (offset + buffer_size != CHARACTERISTIC_VALUE_SIZE) {
//          printf("Validation failed: offset %d + buffer size %d does not match characteristic value size %d\n", offset, buffer_size, CHARACTERISTIC_VALUE_SIZE);
        // Out of bounds write, ignore or handle error as needed
        return ATT_ERROR_INVALID_ATTRIBUTE_VALUE_LENGTH; // Indicate error
      }
      std::memcpy(staging_buffer.data() + offset, buffer, buffer_size);
      return ATT_ERROR_SUCCESS;

    case ATT_TRANSACTION_MODE_EXECUTE:
//        printf("Transaction mode: Execute\n");
      if (0 == memcmp(magic_value_.data(), staging_buffer.data(), CHARACTERISTIC_VALUE_SIZE))
        (*signal_listener_)();
      return ATT_ERROR_SUCCESS;

    case ATT_TRANSACTION_MODE_CANCEL:
//        printf("Transaction mode: Cancel\n");
      return ATT_ERROR_SUCCESS;
  
    default:
//        printf("Unknown transaction mode: %d\n", transaction_mode);
      return ATT_ERROR_UNLIKELY_ERROR; // Invalid transaction mode, indicate error.
  }
  return ATT_ERROR_UNLIKELY_ERROR;  // Every case should return directly.
}

// Static read callback entry.  Forwards to instance method.
uint16_t CustomService::readCallback(hci_con_handle_t con_handle, uint16_t attribute_handle, uint16_t offset, uint8_t * buffer, uint16_t buffer_size) {
  printf("readCallback called with ATT_TRANSACTION_MODE_NONE.\n");

  if (instance_ == nullptr) printf("readCallback:  instance_ is null!!!\n");

  return (instance_ == nullptr) ? 0 :
      instance_->customServiceReadCallback(con_handle, attribute_handle, offset, buffer, buffer_size);
}
uint16_t CustomService::customServiceReadCallback(hci_con_handle_t con_handle, uint16_t attribute_handle, uint16_t offset, uint8_t * buffer, uint16_t buffer_size){
  printf("Read callback called with handle: 0x%04x, offset: %d, buffer size: %d\n", attribute_handle, offset, buffer_size);
  if (attribute_handle != USER_DESCRIPTION_HANDLE) {
    printf("Couldn't find user description handle.\n");
    return 0;
  }
  return att_read_callback_handle_blob(reinterpret_cast<const uint8_t*>(CHARACTERISTIC_DESCRIPTION.data()), CHARACTERISTIC_DESCRIPTION.size(), offset, buffer, buffer_size);
}

CustomService::CustomService(BleSignalListener* signal_listener, std::array<uint8_t, CHARACTERISTIC_VALUE_SIZE>& magic_value)
  : signal_listener_(signal_listener), magic_value_(magic_value) {
  instance_ = this;
}

CustomService::~CustomService() {
  instance_ = nullptr;
}

GattServiceErrorCode CustomService::init() {
  static btstack_packet_callback_registration_t att_event_callback_registration;

  printf("Initializing custom GATT service...\n");
  printf("Disabling non-volatile memory storage for BTstack...\n");
  // Register a NULL/no-op TLV backend so LE device DB also stays in RAM
  // Do NOT call btstack_tlv_flash_bank_init() or pico_flash_bank_instance()
  static btstack_tlv_t tlv_impl = {.get_tag = &getTag, .store_tag = &setTag, .delete_tag = &deleteTag};
  btstack_tlv_set_instance(&tlv_impl, NULL);
  printf("Initializing Bluetooth hardware...\n");
  // Initialise the BT/Wi-Fi chip
  // First check to make sure cyw43_arch hasn't aleady been initialized 
  async_context_t *ctx = cyw43_arch_async_context();
  if (ctx == nullptr) {  // No context pointer so cyw43_arch_init() needed.
    if (int fail_code = cyw43_arch_init(); fail_code != 0) {
      printf("Bluetooth init failed with code %d\n", fail_code);
      return GattServiceErrorCode::CYW43_ARCH_INIT_FAILED;
    }
    printf("Bluetooth hardware initialized successfully.\n");
  } else {
    printf("Bluetooth hardware was already initialized.\n");
  }
  printf("Custom GATT service characteristics initialized successfully.\n");

  l2cap_init();
  printf("L2CAP initialized successfully.\n");

  sm_init();
  sm_set_io_capabilities(IO_CAPABILITY_NO_INPUT_NO_OUTPUT);
  sm_set_authentication_requirements(0);   /* No bonding, no MITM */
  // /* Disable classic BT so only BLE is active. */
  // hci_disable_classic();

  att_server_init(profile_data, &readCallback, &writeCallback);
  printf("ATT server initialized successfully.\n");

  hci_event_callback_registration.callback = &hci_packet_handler;
  hci_add_event_handler(&hci_event_callback_registration);

  /* Load advertisement data and set parameters. */
  gap_advertisements_set_data(adv_data.size(), (uint8_t*) adv_data.data());
  bd_addr_t null_addr;
  memset(null_addr, 0, 6);
  gap_advertisements_set_params(
    0x00A0,     // min interval: 100 ms  (units: 0.625 ms)
    0x00A0,     // max interval: 100 ms
    0,          // ADV_IND - connectable undirected
    0,          // own address type: public
    null_addr,  // no whitelist
    0x07,       // all channels (37, 38, 39)
    0           // no filter policy
  );
  
  // register for ATT event
  att_server_register_packet_handler(&hci_packet_handler);
  
  // turn on bluetooth!
  hci_power_control(HCI_POWER_ON);
  printf("Custom GATT service initialized successfully.\n");
  sleep_ms(1000);
  return GattServiceErrorCode::ERROR_OK;
}

GattService* StartGattService(BleSignalListener* signal_listener, std::array<uint8_t, CHARACTERISTIC_VALUE_SIZE>& magic_value) {
  return static_cast<GattService*>(new CustomService(signal_listener, magic_value));
}

}  // namespace gatt_service