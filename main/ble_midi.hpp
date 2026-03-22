#pragma once

#include <esp_err.h>
#include <esp_gap_ble_api.h>
#include <esp_gatts_api.h>

namespace AttributeTableDeclaration {
    constexpr int CHAR_DECLARATION_SIZE{sizeof(uint8_t)};
    constexpr uint16_t PRIMARY_SERVICE_UUID{ESP_GATT_UUID_PRI_SERVICE};
    constexpr uint16_t CHARACTER_DECLARATION_UUID{ESP_GATT_UUID_CHAR_DECLARE};
    constexpr uint16_t CHARACTER_CLIENT_CONFIG_UUID{ESP_GATT_UUID_CHAR_CLIENT_CONFIG};
    constexpr uint8_t CHAR_PROP_READ_WRITE{
        ESP_GATT_CHAR_PROP_BIT_READ | ESP_GATT_CHAR_PROP_BIT_WRITE
    };
    constexpr uint8_t CHAR_PROP_READ_WRITE_NOTIFY{
        ESP_GATT_CHAR_PROP_BIT_WRITE | ESP_GATT_CHAR_PROP_BIT_READ | ESP_GATT_CHAR_PROP_BIT_NOTIFY
    };
    constexpr uint8_t GATT_PERM_READ_WRITE{ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE};
} // namespace AttributeTableDeclaration

namespace MidiApp {
    constexpr uint16_t APP_ID{0x55};
    constexpr uint8_t INSTANCE_ID{0};

    namespace Service {
        constexpr uint16_t _cccd_value{0x0000};

        enum {
            IDX_SVC,
            IDX_MIDI_CHAR, // MIDI Data I/O Characteristic Declaration
            IDX_MIDI_VAL,  // MIDI Data I/O Characteristic Value
            IDX_MIDI_CCC,  // MIDI Data I/O CCCD

            MIDI_IDX_NB,
        };

    }; // namespace Service

} // namespace MidiApp

namespace Advertising {
    constexpr uint8_t HANDLE{0};
    constexpr int NUM_SET{1};
    constexpr int DURATION{0};
    constexpr int MAX_EVENTS{0};
} // namespace Advertising

esp_err_t init_flash();

// Forward Declaration
class MidiMessage;

class BleMidi {
  public:
    static BleMidi &get_instance();
    BleMidi(const BleMidi &) = delete;
    BleMidi &operator=(const BleMidi &) = delete;

    static void gatts_event_handler(
        esp_gatts_cb_event_t event, esp_gatt_if_t gatts_if, esp_ble_gatts_cb_param_t *param
    ) {
        get_instance().handle_gatts_event(event, gatts_if, param);
    }
    static void gap_event_handler(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t *param) {
        get_instance().handle_gap_event(event, param);
    }

    bool init();
    esp_err_t send_midi(const MidiMessage &incoming);

  private:
    BleMidi() {};

    esp_err_t init_controller();
    esp_err_t init_bluedroid();
    void set_security_parameters() const;

    void gatts_profile_event_handler(
        esp_gatts_cb_event_t event, esp_gatt_if_t gatts_if, esp_ble_gatts_cb_param_t *param
    );
    void handle_gatts_event(
        esp_gatts_cb_event_t event, esp_gatt_if_t gatts_if, esp_ble_gatts_cb_param_t *param
    );
    void handle_gap_event(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t *param);

    uint16_t profile_handle_table[MidiApp::Service::MIDI_IDX_NB];
    static constexpr int MIDI_MSG_SIZE{5};
    uint8_t midi_msg[MIDI_MSG_SIZE];

    bool is_initialized{false};
    uint16_t gatts_if{ESP_GATT_IF_NONE};
    uint16_t conn_id{0};
    bool notifications_enabled{false};
    uint32_t connection_start_time_ms{0};
};
