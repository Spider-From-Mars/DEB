#pragma once

#include <esp_bt_defs.h>
#include <esp_gap_ble_api.h>
#include <esp_gatts_api.h>

static uint8_t current_midi_value[20]{};

namespace AttributeTableDeclaration {
constexpr int CHAR_DECLARATION_SIZE{sizeof(uint8_t)};
constexpr uint16_t PRIMARY_SERVICE_UUID{ESP_GATT_UUID_PRI_SERVICE};
constexpr uint16_t CHARACTER_DECLARATION_UUID{ESP_GATT_UUID_CHAR_DECLARE};
constexpr uint16_t CHARACTER_CLIENT_CONFIG_UUID{ESP_GATT_UUID_CHAR_CLIENT_CONFIG};
constexpr uint8_t CHAR_PROP_READ_WRITE{ESP_GATT_CHAR_PROP_BIT_READ | ESP_GATT_CHAR_PROP_BIT_WRITE};
constexpr uint8_t CHAR_PROP_READ_WRITE_NOTIFY{
    ESP_GATT_CHAR_PROP_BIT_WRITE | ESP_GATT_CHAR_PROP_BIT_READ | ESP_GATT_CHAR_PROP_BIT_NOTIFY
};
} // namespace AttributeTableDeclaration

namespace MidiApp {

namespace Gap {
constexpr uint8_t ADV_HANDLE = 0;
}

namespace Gatts {
constexpr uint16_t APP_ID = 0x55;
constexpr size_t PROFILE_NUM = 1;

enum class MidiProfile : uint8_t { Main = 0 };

struct ProfileInst {
    esp_gatts_cb_t gatts_cb;
    uint16_t gatts_if;
    uint16_t app_id;
    uint16_t conn_id;
    uint16_t service_handle;
    esp_gatt_srvc_id_t service_id;
    uint16_t char_handle;
    esp_bt_uuid_t char_uuid;
    esp_gatt_perm_t perm;
    esp_gatt_char_prop_t property;
    uint16_t descr_handle;
    esp_bt_uuid_t descr_uuid;
};

namespace Service {
constexpr uint8_t INSTANCE_ID = 0;

constexpr uint8_t service_uuid[16]{0x00, 0xC7, 0xC4, 0x4E, 0xE3, 0x6C, 0x51, 0xA7,
                                   0x33, 0x4B, 0xE8, 0xED, 0x5A, 0x0E, 0xB8, 0x03};

constexpr uint8_t char_uuid[16]{0xF3, 0x6B, 0x10, 0x9D, 0x66, 0xF2, 0xA9, 0xA1,
                                0x12, 0x41, 0x68, 0x38, 0xDB, 0xE5, 0x72, 0x77};

enum {
    IDX_SVC,
    IDX_MIDI_CHAR, // MIDI Data I/O Characteristic Declaration
    IDX_MIDI_VAL,  // MIDI Data I/O Characteristic Value
    IDX_MIDI_CCC,  // MIDI Data I/O CCCD

    MIDI_IDX_NB,
};

constexpr uint16_t cccd_value{0x0000};
const esp_gatts_attr_db_t db[MIDI_IDX_NB] = {
    // Service Declaration
    {{ESP_GATT_AUTO_RSP},
     {ESP_UUID_LEN_16, (uint8_t *)&AttributeTableDeclaration::PRIMARY_SERVICE_UUID,
      ESP_GATT_PERM_READ, sizeof(service_uuid), sizeof(service_uuid), (uint8_t *)service_uuid}},

    // MIDI Data I/O Characteristic Declaration
    {{ESP_GATT_AUTO_RSP},
     {ESP_UUID_LEN_16, (uint8_t *)&AttributeTableDeclaration::CHARACTER_DECLARATION_UUID,
      ESP_GATT_PERM_READ, AttributeTableDeclaration::CHAR_DECLARATION_SIZE,
      AttributeTableDeclaration::CHAR_DECLARATION_SIZE,
      (uint8_t *)&AttributeTableDeclaration::CHAR_PROP_READ_WRITE_NOTIFY}},

    // MIDI Data I/O Characteristic Value
    {{ESP_GATT_AUTO_RSP},
     {ESP_UUID_LEN_128, (uint8_t *)char_uuid, ESP_GATT_PERM_READ,
      sizeof(current_midi_value),
      sizeof(current_midi_value),
      (uint8_t *)current_midi_value}},

    // MIDI Data I/O CCCD
    {{ESP_GATT_AUTO_RSP},
     {ESP_UUID_LEN_16, (uint8_t *)&AttributeTableDeclaration::CHARACTER_CLIENT_CONFIG_UUID,
      ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE, sizeof(uint16_t), sizeof(uint16_t),
      (uint8_t *)&cccd_value}}
};
}; // namespace Service
} // namespace Gatts

} // namespace MidiApp

struct BleSecurityConfig {
    esp_ble_auth_req_t auth_req{ESP_LE_AUTH_REQ_SC_BOND};
    esp_ble_io_cap_t io_cap{ESP_IO_CAP_NONE};
    uint8_t key_size{16};
    uint8_t init_key{ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK};
    uint8_t rsp_key{ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK};

    void apply();
};

namespace Advertising {

constexpr uint8_t EXT_ADV_HANDLE{0};
constexpr uint8_t NUM_EXT_ADV_SET{1};
constexpr int EXT_ADV_DURATION{0};
constexpr int EXT_ADV_MAX_EVENTS{0};

esp_ble_gap_ext_adv_params_t params_1M = {
    .type = ESP_BLE_GAP_SET_EXT_ADV_PROP_LEGACY_IND,
    .interval_min = 0x0020, // 20ms
    .interval_max = 0x0040, // 40ms
    .channel_map = ADV_CHNL_ALL,
    .own_addr_type = BLE_ADDR_TYPE_PUBLIC,
    .peer_addr_type = BLE_ADDR_TYPE_PUBLIC,
    .peer_addr = {0},
    .filter_policy = ADV_FILTER_ALLOW_SCAN_ANY_CON_ANY,
    .tx_power = EXT_ADV_TX_PWR_NO_PREFERENCE,
    .primary_phy = ESP_BLE_GAP_PHY_1M, // Legacy must use 1M PHY
    .max_skip = 0,
    .secondary_phy = ESP_BLE_GAP_PHY_1M, // Ignored for legacy, set anyway
    .sid = 0,
    .scan_req_notif = false,
};
} // namespace Advertising
