#include <FreeRTOS.h>
#include <esp_log.h>
#include <nvs_flash.h>

#include <esp_bt.h>
#include <esp_bt_main.h>
#include <esp_gatts_api.h>

#include "ble_midi.hpp"
#include "ble_midi_data.hpp"

static const char *TAG = "BLE MIDI";

static MidiApp::Gatts::ProfileInst midi_control_profile_tab[MidiApp::Gatts::PROFILE_NUM]{};
static esp_ble_gap_ext_adv_t adv_instances[static_cast<int>(Advertising::NUM_EXT_ADV_SET)] = {
    {Advertising::EXT_ADV_HANDLE, Advertising::EXT_ADV_DURATION, Advertising::EXT_ADV_MAX_EVENTS}
};
static uint8_t raw_adv_data[] = {
    // Flags (длина 2, тип 0x01, значение 0x06)
    0x02, 0x01, 0x06,

    // MIDI Service UUID (128-bit)
    // Длина 17 (1 тип + 16 байт UUID), тип 0x07 (Complete 128-bit UUID)
    0x11, 0x07, 0x00, 0xC7, 0xC4, 0x4E, 0xE3, 0x6C, 0x51, 0xA7, 0x33, 0x4B, 0xE8, 0xED, 0x5A, 0x0E,
    0xB8, 0x03,

    // Local Name (Длина зависит от имени + 1 байт типа, тип 0x09)
    0x09, 0x09, 'D', 'e', 'x', 'W', 'h', 'e', 'e', 'l'
};
// static uint8_t current_midi_value[20] {0};
static uint16_t profile_handle_table[MidiApp::Gatts::Service::MIDI_IDX_NB];

static ClientConnection connected_client{};

void BleSecurityConfig::apply() {
    esp_ble_gap_set_security_param(ESP_BLE_SM_AUTHEN_REQ_MODE, &auth_req, sizeof(auth_req));
    esp_ble_gap_set_security_param(ESP_BLE_SM_IOCAP_MODE, &io_cap, sizeof(io_cap));
    esp_ble_gap_set_security_param(ESP_BLE_SM_MAX_KEY_SIZE, &key_size, sizeof(key_size));
    esp_ble_gap_set_security_param(ESP_BLE_SM_SET_INIT_KEY, &init_key, sizeof(init_key));
    esp_ble_gap_set_security_param(ESP_BLE_SM_SET_RSP_KEY, &rsp_key, sizeof(rsp_key));
}

esp_err_t init_flash() {
    auto ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }

    return ret;
}

esp_err_t init_controller() {
    auto ret = esp_bt_controller_mem_release(ESP_BT_MODE_CLASSIC_BT);

    if (ret) {
        ESP_LOGE(TAG, "%s controller memory release failed: %s", __func__, esp_err_to_name(ret));

        return ret;
    }

    esp_bt_controller_config_t bt_cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
    ret = esp_bt_controller_init(&bt_cfg);
    if (ret) {
        ESP_LOGE(TAG, "%s init controller failed: %s", __func__, esp_err_to_name(ret));

        return ret;
    }

    ret = esp_bt_controller_enable(ESP_BT_MODE_BLE);
    if (ret) {
        ESP_LOGE(TAG, "%s enable controller failed: %s", __func__, esp_err_to_name(ret));

        return ret;
    }

    return ret;
}

esp_err_t init_bluedroid() {
    ESP_LOGI(TAG, "%s init bluetooth", __func__);

    auto ret = esp_bluedroid_init();
    if (ret) {
        ESP_LOGE(TAG, "%s init bluetooth failed: %s", __func__, esp_err_to_name(ret));

        return ret;
    }

    ret = esp_bluedroid_enable();
    if (ret) {
        ESP_LOGE(TAG, "%s enable bluetooth failed: %s", __func__, esp_err_to_name(ret));

        return ret;
    }

    return ret;
}

esp_err_t init_ble() {
    ESP_ERROR_CHECK(init_flash());

    esp_err_t ret;
    ret = init_controller();
    ret = init_bluedroid();

    if (ret) {
        ESP_LOGE(TAG, "BLE cannot be used");
        return ret;
    }

    midi_control_profile_tab[static_cast<int>(MidiApp::Gatts::MidiProfile::Main)].gatts_cb =
        gatts_profile_event_handler;
    midi_control_profile_tab[static_cast<int>(MidiApp::Gatts::MidiProfile::Main)].gatts_if =
        ESP_GATT_IF_NONE;

    // TODO: Сделать inline функцию-обертку return_on_error(func(), ...log_params) над этой
    // повторяющейся операцией
    ret = esp_ble_gatts_register_callback(gatts_event_handler);
    if (ret) {
        ESP_LOGE(TAG, "gatts register error, error code = %x", ret);

        return ret;
    }

    ret = esp_ble_gap_register_callback(gap_event_handler);
    if (ret) {
        ESP_LOGE(TAG, "gap register error, error code = %x", ret);

        return ret;
    }

    ret = esp_ble_gatts_app_register(MidiApp::Gatts::APP_ID);
    if (ret) {
        ESP_LOGE(TAG, "gatts app register error, error code = %x", ret);

        return ret;
    }

    BleSecurityConfig ble_sec_cfg{};
    ble_sec_cfg.apply();

    return ret;
}

void gatts_profile_event_handler(
    esp_gatts_cb_event_t event, esp_gatt_if_t gatts_if, esp_ble_gatts_cb_param_t *param
) {
    switch (event) {
    case ESP_GATTS_REG_EVT: {
        ESP_LOGI(TAG, "ESP_GATTS_REG_EVT");

        esp_err_t ret = esp_ble_gap_config_local_privacy(true);
        if (ret) {
            ESP_LOGE(TAG, "%s failed to enable local privacy, error code = %x", __func__, ret);
        }

        ret = esp_ble_gatts_create_attr_tab(
            MidiApp::Gatts::Service::db, gatts_if, MidiApp::Gatts::Service::MIDI_IDX_NB,
            MidiApp::Gatts::Service::INSTANCE_ID
        );
        if (ret) {
            ESP_LOGE(TAG, "%s create attr table failed, error code = %x", __func__, ret);
        }

        break;
    }

    case ESP_GATTS_CONNECT_EVT: {
        ESP_LOGI(TAG, "ESP_GATTS_CONNECT_EVT");

        // start security connect with peer device when receive the connect event sent by the master
        esp_err_t ret = esp_ble_set_encryption(param->connect.remote_bda, ESP_BLE_SEC_ENCRYPT);
        if (ret) {
            ESP_LOGE(
                TAG, "%s failed to set a gap parameter value: %s", __func__, esp_err_to_name(ret)
            );
        }

        connected_client.conn_id = param->connect.conn_id;
        connected_client.gatts_if = gatts_if;
        connected_client.notifications_enabled = false;
        connected_client.connection_start_time_ms = esp_log_timestamp();

        break;
    }

    case ESP_GATTS_DISCONNECT_EVT: {
        ESP_LOGI(TAG, "ESP_GATTS_DISCONNECT_EVT, disconnect reason 0x%x", param->disconnect.reason);

        connected_client.conn_id = 0;
        connected_client.notifications_enabled = false;

        esp_ble_gap_ext_adv_start(Advertising::NUM_EXT_ADV_SET, &adv_instances[0]);

        break;
    }

    case ESP_GATTS_CREAT_ATTR_TAB_EVT: {
        ESP_LOGI(TAG, "the number handle = %x", param->add_attr_tab.num_handle);

        if (param->create.status == ESP_GATT_OK) {
            if (param->add_attr_tab.num_handle == MidiApp::Gatts::Service::MIDI_IDX_NB) {
                memcpy(
                    profile_handle_table, param->add_attr_tab.handles, sizeof(profile_handle_table)
                );
                esp_ble_gatts_start_service(profile_handle_table[MidiApp::Gatts::Service::IDX_SVC]);
            } else {
                ESP_LOGE(
                    TAG,
                    "create attribute table abnormally, num_handle (%d) doesn't equal to "
                    "MIDI_IDX_NB(%d)",
                    param->add_attr_tab.num_handle, MidiApp::Gatts::Service::MIDI_IDX_NB
                );
            }
        } else {
            ESP_LOGE(TAG, "create attribute table failed, error code = %x", param->create.status);
        }

        break;
    }

    case ESP_GATTS_WRITE_EVT: {
        ESP_LOGI(
            TAG, "WRITE_EVT, conn_id %d, trans_id %" PRIu32 ", handle %d, len %d, need_rsp %d",
            param->write.conn_id, param->write.trans_id, param->write.handle, param->write.len,
            param->write.need_rsp
        );

        if (param->write.handle == profile_handle_table[MidiApp::Gatts::Service::IDX_MIDI_CCC] &&
            param->write.len == 2) {
            uint16_t cccd_val = (param->write.value[1] << 8) | param->write.value[0];
            if (cccd_val == 0x0001) {
                ESP_LOGI(TAG, "Notifications ENABLED for MIDI Data");
                connected_client.notifications_enabled = true;
            } else if (cccd_val == 0x0000) {
                ESP_LOGI(TAG, "Notifications DISABLED for MIDI Data");
                connected_client.notifications_enabled = false;
            } else {
                ESP_LOGE(TAG, "Invalid CCCD value: 0x%04x", cccd_val);
            }
        } else if (param->write.handle ==
                   profile_handle_table[MidiApp::Gatts::Service::IDX_MIDI_VAL]) {
            ESP_LOGI(TAG, "MIDI Data received from host:");
            ESP_LOG_BUFFER_HEX(TAG, param->write.value, param->write.len);
        }

        break;
    }

    default:
        break;
    }
}

void gap_event_handler(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t *param) {
    switch (event) {
    case ESP_GAP_BLE_EXT_ADV_SET_PARAMS_COMPLETE_EVT: {
        ESP_LOGI(
            TAG, "ESP_GAP_BLE_EXT_ADV_SET_PARAMS_COMPLETE_EVT status %d",
            param->ext_adv_set_params.status
        );
        esp_ble_gap_config_ext_adv_data_raw(
            Advertising::EXT_ADV_HANDLE, sizeof(raw_adv_data), &raw_adv_data[0]
        );
        break;
    }

    case ESP_GAP_BLE_EXT_ADV_DATA_SET_COMPLETE_EVT: {
        ESP_LOGI(
            TAG, "ESP_GAP_BLE_EXT_ADV_DATA_SET_COMPLETE_EVT status %d",
            param->ext_adv_data_set.status
        );
        esp_ble_gap_ext_adv_start(Advertising::NUM_EXT_ADV_SET, &adv_instances[0]);
        break;
    }

    case ESP_GAP_BLE_SEC_REQ_EVT:
        // esp_ble_gap_security_rsp(param->ble_security.ble_req.bd_addr, true);
        break;

    case ESP_GAP_BLE_AUTH_CMPL_EVT: {
        esp_bd_addr_t bd_addr;
        memcpy(bd_addr, param->ble_security.auth_cmpl.bd_addr, sizeof(esp_bd_addr_t));

        ESP_LOGI(
            TAG, "remote BD_ADDR: %08x%04x",
            (bd_addr[0] << 24) + (bd_addr[1] << 16) + (bd_addr[2] << 8) + bd_addr[3],
            (bd_addr[4] << 8) + bd_addr[5]
        );
        ESP_LOGI(TAG, "address type = %d", param->ble_security.auth_cmpl.addr_type);
        ESP_LOGI(
            TAG, "pair status = %s", param->ble_security.auth_cmpl.success ? "success" : "fail"
        );

        if (!param->ble_security.auth_cmpl.success) {
            ESP_LOGI(TAG, "fail reason = 0x%x", param->ble_security.auth_cmpl.fail_reason);
        } else {
            ESP_LOGI(TAG, "Bonded devices count: %d", esp_ble_get_bond_device_num());
        }

        break;
    }

    case ESP_GAP_BLE_SET_LOCAL_PRIVACY_COMPLETE_EVT: {
        ESP_LOGI(
            TAG, "ESP_GAP_BLE_SET_LOCAL_PRIVACY_COMPLETE_EVT, status = %x",
            param->local_privacy_cmpl.status
        );
        esp_err_t ret =
            esp_ble_gap_ext_adv_set_params(Advertising::EXT_ADV_HANDLE, &Advertising::params_1M);

        if (ret) {
            ESP_LOGE(TAG, "Failed to set adv params, error code = %x", ret);
        }

        break;
    }

    default:
        break;
    }
}

void gatts_event_handler(
    esp_gatts_cb_event_t event, esp_gatt_if_t gatts_if, esp_ble_gatts_cb_param_t *param
) {
    if (event == ESP_GATTS_REG_EVT) {
        if (param->reg.status == ESP_GATT_OK) {
            midi_control_profile_tab[static_cast<int>(MidiApp::Gatts::MidiProfile::Main)].gatts_if =
                gatts_if;
            connected_client.gatts_if = gatts_if;
        } else {
            ESP_LOGI(
                TAG, "Reg app failed, app_id %04x, status %d", param->reg.app_id, param->reg.status
            );
            return;
        }
    }

    for (int idx = 0; idx < MidiApp::Gatts::PROFILE_NUM; idx++) {
        if (gatts_if == ESP_GATT_IF_NONE || gatts_if == midi_control_profile_tab[idx].gatts_if) {
            if (midi_control_profile_tab[idx].gatts_cb) {
                midi_control_profile_tab[idx].gatts_cb(event, gatts_if, param);
            }
        }
    }
}

void send_midi_to_ble(const MidiMessage &incoming) {
    if (!connected_client.notifications_enabled) {
        ESP_LOGW(TAG, "Client not connected or notifications not enabled.");
        return;
    }

    uint32_t current_time_ms = esp_log_timestamp();
    uint32_t timestamp_ms =
        (current_time_ms - connected_client.connection_start_time_ms) & 0x1FFF; // 13-bit timestamp

    static constexpr uint8_t MIDI_7BIT_MASK = 0x7F;
    static uint8_t midi_msg[5]; // Header + Timestamp Low + MIDI data
    midi_msg[0] = 0x80 | ((timestamp_ms >> 7) & 0x3F);
    midi_msg[1] = 0x80 | (timestamp_ms & 0x7F);
    midi_msg[2] = static_cast<uint8_t>(incoming.type) | incoming.channel;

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

    esp_err_t ret = esp_ble_gatts_send_indicate(
        midi_control_profile_tab[0].gatts_if, midi_control_profile_tab[0].conn_id,
        profile_handle_table[MidiApp::Gatts::Service::IDX_MIDI_VAL], sizeof(midi_msg), midi_msg,
        false
    );
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Error sending MIDI notification: %s", esp_err_to_name(ret));
    } else {
        ESP_LOGI(TAG, "Sent MIDI packet, TS: %lu ms", timestamp_ms);
    }
}