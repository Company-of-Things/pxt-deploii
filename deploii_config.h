#ifndef DEPLOII_CONFIG_H
#define DEPLOII_CONFIG_H

/*
 * Constants shared with the Deploii Arduino library
 * (github.com/Company-of-Things/deploii-library, src/deploii_config.h).
 * Keep these in sync with that library so Deploii sees the same protocol.
 */

// Characteristic UUIDs (16-bit, on the Bluetooth SIG base UUID, same as ArduinoBLE "a7f3"/"4c1d")
#define DEPLOII_BLE_RECEIVE_CHARACTERISTIC_UUID 0xA7F3 // Deploii -> micro:bit (write | notify)
#define DEPLOII_BLE_SEND_CHARACTERISTIC_UUID    0x4C1D // micro:bit -> Deploii (read | notify)

// Maximum characteristic value size, same as the Arduino library
#define DEPLOII_BLE_BUFFER_MAX_SIZE 128

// Size of one transmitted packet, header byte included.
// CODAL v2 runs with the default ATT MTU of 23 bytes (NRF_SDH_BLE_GATT_MAX_MTU_SIZE),
// so one notification can carry at most 23 - 3 = 20 bytes. The Arduino library sends
// up to 128 bytes per packet; the header byte (packets remaining) lets Deploii
// reassemble either size. Raise this only if you also raise the MTU (see README).
#ifndef DEPLOII_BLE_PACKET_SIZE
#define DEPLOII_BLE_PACKET_SIZE 20
#endif

// Connection configuration tag used by MicroBitBLEManager (microbit_ble_CONN_CFG_TAG)
#define DEPLOII_BLE_CONN_CFG_TAG 1

// Message bus event raised when Deploii has written to the receive characteristic.
// BLE events arrive in interrupt context; this event moves the work to a fiber
// (the CODAL equivalent of ArduinoBLE handling the write inside BLE.poll()).
#define DEPLOII_ID 9620
#define DEPLOII_EVT_DATA_RECEIVED 1

// Memory handed to the SoftDevice for BLE "long writes" (ATT Prepare Write / Execute Write,
// which Nordic calls "queued writes"). Needed because a write from Deploii (up to 128 bytes)
// is longer than one ATT packet (20 bytes at the default MTU). ArduinoBLE does this inside
// its ATT layer; on the nRF52 SoftDevice the application has to supply the memory.
// Each 18-byte chunk takes 6 bytes of overhead.
#define DEPLOII_QUEUED_WRITE_MEM_SIZE 512

// How deep nested lists/maps in received data are decoded (deeper levels become undefined)
#define DEPLOII_DECODE_MAX_DEPTH 4

// How deep lists can be nested in a sent value (deeper fails with DEPLOII_ERR_ENCODE).
// Also stops a list that contains itself.
#define DEPLOII_ENCODE_MAX_DEPTH 8

// Largest encoded message send() accepts: 256 packets, each with one header byte
#define DEPLOII_SEND_MAX_SIZE (0x100 * (DEPLOII_BLE_PACKET_SIZE - 1))

// Fields of a received message, by position, same order as the Arduino library's msgStruct
// (key names are not checked, like MSGPACK_DEFINE_MAP(key1, moduleId, key2, data, ...))
#define DEPLOII_MSG_MODULE_ID 0
#define DEPLOII_MSG_DATA      1
#define DEPLOII_MSG_CARD_ID   2
#define DEPLOII_MSG_TYPE      3
#define DEPLOII_MSG_PROTOCOL  4
#define DEPLOII_MSG_FIELD_COUNT 5

// Set to 1 to print debug messages on the USB serial port (115200 baud)
#ifndef DEPLOII_DEBUG
#define DEPLOII_DEBUG 0
#endif

#if DEPLOII_DEBUG
#define DEPLOII_LOG(...) uBit.serial.printf(__VA_ARGS__)
#else
#define DEPLOII_LOG(...) ((void)0)
#endif

// Return codes for deploii::connect (0 = success)
#define DEPLOII_OK                      0
#define DEPLOII_ERR_BLE_UNAVAILABLE    -1 // built without Bluetooth, or BLE stack not running
#define DEPLOII_ERR_ALREADY_CONNECTED  -2 // connect() was already called successfully
#define DEPLOII_ERR_INVALID_BOARD_ID   -3 // empty board ID
#define DEPLOII_ERR_SERVICE_ADD        -4 // sd_ble_gatts_service_add failed
#define DEPLOII_ERR_CHARACTERISTIC_ADD -5 // a characteristic could not be added
#define DEPLOII_ERR_ADV_ENCODE         -6 // advertising/scan response data too large
#define DEPLOII_ERR_ADV_CONFIGURE      -7 // sd_ble_gap_adv_set_configure failed
#define DEPLOII_ERR_ADV_START          -8 // sd_ble_gap_adv_start failed (e.g. already connected)
#define DEPLOII_ERR_NOT_CONNECTED      -9 // send() with no central connected / not subscribed
#define DEPLOII_ERR_TOO_LARGE         -10 // send() payload needs more than 256 packets
#define DEPLOII_ERR_SEND_FAILED       -11 // notification could not be queued
#define DEPLOII_ERR_ENCODE            -12 // send() value has lists nested deeper than DEPLOII_ENCODE_MAX_DEPTH

#endif // DEPLOII_CONFIG_H
