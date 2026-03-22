#include <FreeRTOS.h>
#include <esp_log.h>
#include <nvs_flash.h>

#include <esp_bt.h>
#include <esp_bt_main.h>
#include <esp_gatts_api.h>

#include "ble_midi.hpp"
#include "midi_processor.hpp"

static const char *TAG = "BLE_MIDI";

namespace MidiApp {
    namespace Service {
        constexpr uint8_t service_uuid[16]{0x00, 0xC7, 0xC4, 0x4E, 0xE3, 0x6C, 0x51, 0xA7,
                                           0x33, 0x4B, 0xE8, 0xED, 0x5A, 0x0E, 0xB8, 0x03};

        constexpr uint8_t char_uuid[16]{0xF3, 0x6B, 0x10, 0x9D, 0x66, 0xF2, 0xA9, 0xA1,
                                        0x12, 0x41, 0x68, 0x38, 0xDB, 0xE5, 0x72, 0x77};

        const esp_gatts_attr_db_t attr_db[MIDI_IDX_NB] = {
            // Service Declaration
            {{ESP_GATT_AUTO_RSP},
             {ESP_UUID_LEN_16, (uint8_t *)&AttributeTableDeclaration::PRIMARY_SERVICE_UUID,
              ESP_GATT_PERM_READ, sizeof(service_uuid), sizeof(service_uuid),
              (uint8_t *)service_uuid}},

            // MIDI Data I/O Characteristic Declaration
            {{ESP_GATT_AUTO_RSP},
             {ESP_UUID_LEN_16, (uint8_t *)&AttributeTableDeclaration::CHARACTER_DECLARATION_UUID,
              ESP_GATT_PERM_READ, AttributeTableDeclaration::CHAR_DECLARATION_SIZE,
              AttributeTableDeclaration::CHAR_DECLARATION_SIZE,
              (uint8_t *)&AttributeTableDeclaration::CHAR_PROP_READ_WRITE_NOTIFY}},

            // MIDI Data I/O Characteristic Value
            {{ESP_GATT_AUTO_RSP},
             {ESP_UUID_LEN_128, (uint8_t *)char_uuid, ESP_GATT_PERM_READ, 100, 0, NULL}},

            // MIDI Data I/O CCCD
            {{ESP_GATT_AUTO_RSP},
             {ESP_UUID_LEN_16, (uint8_t *)&AttributeTableDeclaration::CHARACTER_CLIENT_CONFIG_UUID,
              AttributeTableDeclaration::GATT_PERM_READ_WRITE, sizeof(uint16_t), sizeof(uint16_t),
              (uint8_t *)&_cccd_value}}
        };
    } // namespace Service

} // namespace MidiApp

namespace Advertising {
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

    esp_ble_gap_ext_adv_t instances[NUM_SET] = {{HANDLE, DURATION, MAX_EVENTS}};

    const uint8_t raw_data[] = {
        // Flags (длина 2, тип 0x01, значение 0x06)
        0x02, 0x01, 0x06,

        // MIDI Service UUID (128-bit)
        // Длина 17 (1 тип + 16 байт UUID), тип 0x07 (Complete 128-bit UUID)
        0x11, 0x07, 0x00, 0xC7, 0xC4, 0x4E, 0xE3, 0x6C, 0x51, 0xA7, 0x33, 0x4B, 0xE8, 0xED, 0x5A,
        0x0E, 0xB8, 0x03,

        // Local Name (Длина зависит от имени + 1 байт типа, тип 0x09)
        0x04, 0x09, 'D', 'E', 'B'
    };
} // namespace Advertising

esp_err_t init_flash() {
    ESP_LOGI(TAG, "Init flash");

    auto ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }

    return ret;
}

BleMidi &BleMidi::get_instance() {
    static BleMidi instance{};

    return instance;
}

esp_err_t BleMidi::send_midi(const MidiMessage &incoming) {
    if (!notifications_enabled) {
        ESP_LOGW(TAG, "Client not connected or notifications not enabled.");
        return ESP_FAIL;
    }

    uint32_t current_time_ms = esp_log_timestamp();
    uint32_t timestamp_ms =
        (current_time_ms - connection_start_time_ms) & 0x1FFF; // 13-bit timestamp

    // MIDI Message: Header + Timestamp Low + MIDI data
    midi_msg[0] = 0x80 | ((timestamp_ms >> 7) & 0x3F);
    midi_msg[1] = 0x80 | (timestamp_ms & 0x7F);
    midi_msg[2] = static_cast<uint8_t>(incoming.type) | incoming.channel;

    static constexpr uint8_t MIDI_7BIT_MASK = 0x7F;
    switch (incoming.type) {
    case MidiType::ControlChange: {
        midi_msg[3] = incoming.param_num & MIDI_7BIT_MASK;
        midi_msg[4] = incoming.value & MIDI_7BIT_MASK;
        break;
    };
    case MidiType::PitchBend: {
        midi_msg[3] = incoming.value & MIDI_7BIT_MASK;
        midi_msg[4] = (incoming.value >> 7) & MIDI_7BIT_MASK;
        break;
    }
    }

    auto ret = esp_ble_gatts_send_indicate(
        gatts_if, conn_id, profile_handle_table[MidiApp::Service::IDX_MIDI_VAL], MIDI_MSG_SIZE,
        midi_msg, false
    );
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Error sending MIDI notification: %s", esp_err_to_name(ret));
    } else {
        ESP_LOGI(TAG, "Sent MIDI packet, TS: %lu ms", timestamp_ms);
    }

    return ret;
}

bool BleMidi::init() {
    if (is_initialized) {
        ESP_LOGW(TAG, "BleMidi already initialized");

        return is_initialized;
    }

    ESP_ERROR_CHECK(init_flash());

    auto ret = init_controller();
    ret = init_bluedroid();

    if (ret) {
        ESP_LOGE(TAG, "BleMidi cannot be used!");

        return false;
    }

    ret = esp_ble_gatts_register_callback(gatts_event_handler);
    if (ret) {
        ESP_LOGE(TAG, "GATTS register error, error code = %x", ret);

        return false;
    }

    ret = esp_ble_gap_register_callback(gap_event_handler);
    if (ret) {
        ESP_LOGE(TAG, "GAP register error, error code = %x", ret);

        return false;
    }

    ret = esp_ble_gatts_app_register(MidiApp::APP_ID);
    if (ret) {
        ESP_LOGE(TAG, "GATTS app register error, error code = %x", ret);

        return false;
    }

    set_security_parameters();

    ESP_LOGI(TAG, "BleMidi successfully initialized");
    is_initialized = true;

    return true;
}

esp_err_t BleMidi::init_controller() {
    ESP_LOGI(TAG, "Init bluetooth controller");

    auto ret = esp_bt_controller_mem_release(ESP_BT_MODE_CLASSIC_BT);

    if (ret) {
        ESP_LOGE(TAG, "Controller memory release failed: %s", esp_err_to_name(ret));

        return ret;
    }

    esp_bt_controller_config_t bt_cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
    ret = esp_bt_controller_init(&bt_cfg);
    if (ret) {
        ESP_LOGE(TAG, "Init controller failed: %s", esp_err_to_name(ret));

        return ret;
    }

    ret = esp_bt_controller_enable(ESP_BT_MODE_BLE);
    if (ret) {
        ESP_LOGE(TAG, "Enable controller failed: %s", esp_err_to_name(ret));

        return ret;
    }

    return ret;
}

esp_err_t BleMidi::init_bluedroid() {
    ESP_LOGI(TAG, "Init BLE");

    auto ret = esp_bluedroid_init();
    if (ret) {
        ESP_LOGE(TAG, "Init BLE host failed: %s", esp_err_to_name(ret));

        return ret;
    }

    ret = esp_bluedroid_enable();
    if (ret) {
        ESP_LOGE(TAG, "Enable BLE host failed: %s", esp_err_to_name(ret));

        return ret;
    }

    return ret;
}

void BleMidi::set_security_parameters() const {
    ESP_LOGI(TAG, "Set BLE security parameters");

    esp_ble_auth_req_t auth_req{ESP_LE_AUTH_REQ_SC_BOND};
    esp_ble_io_cap_t io_cap{ESP_IO_CAP_NONE};
    uint8_t key_size{16};
    uint8_t init_key{ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK};
    uint8_t rsp_key{ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK};

    esp_ble_gap_set_security_param(ESP_BLE_SM_AUTHEN_REQ_MODE, &auth_req, sizeof(auth_req));
    esp_ble_gap_set_security_param(ESP_BLE_SM_IOCAP_MODE, &io_cap, sizeof(io_cap));
    esp_ble_gap_set_security_param(ESP_BLE_SM_MAX_KEY_SIZE, &key_size, sizeof(key_size));
    esp_ble_gap_set_security_param(ESP_BLE_SM_SET_INIT_KEY, &init_key, sizeof(init_key));
    esp_ble_gap_set_security_param(ESP_BLE_SM_SET_RSP_KEY, &rsp_key, sizeof(rsp_key));
}

void BleMidi::gatts_profile_event_handler(
    esp_gatts_cb_event_t event, esp_gatt_if_t gatts_if, esp_ble_gatts_cb_param_t *param
) {
    switch (event) {
    case ESP_GATTS_REG_EVT: {
        ESP_LOGI(TAG, "ESP_GATTS_REG_EVT");

        auto ret = esp_ble_gap_config_local_privacy(true);
        if (ret) {
            ESP_LOGE(TAG, "Failed to enable local privacy, error code = %x", ret);
        }

        ret = esp_ble_gatts_create_attr_tab(
            MidiApp::Service::attr_db, gatts_if, MidiApp::Service::MIDI_IDX_NB, MidiApp::INSTANCE_ID
        );
        if (ret) {
            ESP_LOGE(TAG, "Create attr table failed, error code = %x", ret);
        }

        break;
    }

    case ESP_GATTS_CONNECT_EVT: {
        ESP_LOGI(TAG, "ESP_GATTS_CONNECT_EVT");

        // start security connect with peer device when receive the connect event sent by the master
        // auto ret = esp_ble_set_encryption(param->connect.remote_bda, ESP_BLE_SEC_ENCRYPT);
        // if (ret) {
        //     ESP_LOGE(TAG, "Failed to set a gap parameter value: %s", esp_err_to_name(ret));
        // }

        conn_id = param->connect.conn_id;
        gatts_if = gatts_if;
        notifications_enabled = false;
        connection_start_time_ms = esp_log_timestamp();

        break;
    }

    case ESP_GATTS_DISCONNECT_EVT: {
        ESP_LOGI(TAG, "ESP_GATTS_DISCONNECT_EVT, disconnect reason 0x%x", param->disconnect.reason);

        conn_id = 0;
        notifications_enabled = false;

        esp_ble_gap_ext_adv_start(Advertising::NUM_SET, &Advertising::instances[0]);

        break;
    }

    case ESP_GATTS_CREAT_ATTR_TAB_EVT: {
        ESP_LOGI(
            TAG, "ESP_GATTS_CREAT_ATTR_TAB_EVT, the number handle = %x",
            param->add_attr_tab.num_handle
        );

        if (param->create.status == ESP_GATT_OK) {
            if (param->add_attr_tab.num_handle == MidiApp::Service::MIDI_IDX_NB) {
                memcpy(
                    profile_handle_table, param->add_attr_tab.handles, sizeof(profile_handle_table)
                );
                esp_ble_gatts_start_service(profile_handle_table[MidiApp::Service::IDX_SVC]);
            } else {
                ESP_LOGE(
                    TAG,
                    "Create attribute table abnormally, num_handle (%d) doesn't equal to "
                    "MIDI_IDX_NB(%d)",
                    param->add_attr_tab.num_handle, MidiApp::Service::MIDI_IDX_NB
                );
            }
        } else {
            ESP_LOGE(TAG, "Create attribute table failed, error code = %x", param->create.status);
        }

        break;
    }

    case ESP_GATTS_WRITE_EVT: {
        ESP_LOGI(
            TAG, "WRITE_EVT, conn_id %d, trans_id %" PRIu32 ", handle %d, len %d, need_rsp %d",
            param->write.conn_id, param->write.trans_id, param->write.handle, param->write.len,
            param->write.need_rsp
        );

        if (param->write.handle == profile_handle_table[MidiApp::Service::IDX_MIDI_CCC] &&
            param->write.len == 2) {
            uint16_t cccd_val = (param->write.value[1] << 8) | param->write.value[0];

            if (cccd_val == 0x0001) {
                ESP_LOGI(TAG, "Notifications ENABLED for MIDI Data");
                notifications_enabled = true;
            } else if (cccd_val == 0x0000) {
                ESP_LOGI(TAG, "Notifications DISABLED for MIDI Data");
                notifications_enabled = false;
            } else {
                ESP_LOGE(TAG, "Invalid CCCD value: 0x%04x", cccd_val);
            }
        } else if (param->write.handle == profile_handle_table[MidiApp::Service::IDX_MIDI_VAL]) {
            ESP_LOGI(TAG, "MIDI Data received from host:");
        }

        break;
    }

    default:
        break;
    }
}

void BleMidi::handle_gatts_event(
    esp_gatts_cb_event_t event, esp_gatt_if_t gatts_if, esp_ble_gatts_cb_param_t *param
) {
    if (event == ESP_GATTS_REG_EVT) {
        if (param->reg.status == ESP_GATT_OK) {
            this->gatts_if = gatts_if;
        } else {
            ESP_LOGI(
                TAG, "Reg app failed, app_id %04x, status %d", param->reg.app_id, param->reg.status
            );
            return;
        }
    }

    gatts_profile_event_handler(event, gatts_if, param);
}

void BleMidi::handle_gap_event(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t *param) {
    switch (event) {
    case ESP_GAP_BLE_EXT_ADV_SET_PARAMS_COMPLETE_EVT: {
        ESP_LOGI(
            TAG, "ESP_GAP_BLE_EXT_ADV_SET_PARAMS_COMPLETE_EVT status %d",
            param->ext_adv_set_params.status
        );
        esp_ble_gap_config_ext_adv_data_raw(
            Advertising::HANDLE, sizeof(Advertising::raw_data), &Advertising::raw_data[0]
        );
        break;
    }

    case ESP_GAP_BLE_EXT_ADV_DATA_SET_COMPLETE_EVT: {
        ESP_LOGI(
            TAG, "ESP_GAP_BLE_EXT_ADV_DATA_SET_COMPLETE_EVT status %d",
            param->ext_adv_data_set.status
        );
        esp_ble_gap_ext_adv_start(Advertising::NUM_SET, &Advertising::instances[0]);
        break;
    }

    case ESP_GAP_BLE_SEC_REQ_EVT:
        // esp_ble_gap_security_rsp(param->ble_security.ble_req.bd_addr, true);
        break;

    case ESP_GAP_BLE_AUTH_CMPL_EVT: {
        esp_bd_addr_t bd_addr;
        memcpy(bd_addr, param->ble_security.auth_cmpl.bd_addr, sizeof(esp_bd_addr_t));

        ESP_LOGI(
            TAG, "Remote BD_ADDR: %08x%04x",
            (bd_addr[0] << 24) + (bd_addr[1] << 16) + (bd_addr[2] << 8) + bd_addr[3],
            (bd_addr[4] << 8) + bd_addr[5]
        );
        ESP_LOGI(TAG, "Address type = %d", param->ble_security.auth_cmpl.addr_type);
        ESP_LOGI(
            TAG, "Pair status = %s", param->ble_security.auth_cmpl.success ? "success" : "fail"
        );

        if (!param->ble_security.auth_cmpl.success) {
            ESP_LOGI(TAG, "Fail reason = 0x%x", param->ble_security.auth_cmpl.fail_reason);
        }

        break;
    }

    case ESP_GAP_BLE_SET_LOCAL_PRIVACY_COMPLETE_EVT: {
        ESP_LOGI(
            TAG, "ESP_GAP_BLE_SET_LOCAL_PRIVACY_COMPLETE_EVT, status = %x",
            param->local_privacy_cmpl.status
        );

        auto ret = esp_ble_gap_ext_adv_set_params(Advertising::HANDLE, &Advertising::params_1M);
        if (ret) {
            ESP_LOGE(TAG, "Failed to set adv params, error code = %x", ret);
        }

        break;
    }

    default:
        break;
    }
}