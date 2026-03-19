#pragma once

#include <esp_err.h>

#include <esp_bt_defs.h>
#include <esp_gap_ble_api.h>
#include <esp_gatts_api.h>

#include "midi_processor.hpp"

struct ClientConnection {
    esp_gatt_if_t gatts_if;
    uint16_t conn_id;
    bool notifications_enabled;
    uint32_t connection_start_time_ms;
};

esp_err_t init_flash();
esp_err_t init_controller();
esp_err_t init_bluedroid();
esp_err_t init_ble();

void gatts_profile_event_handler(
    esp_gatts_cb_event_t event, esp_gatt_if_t gatts_if, esp_ble_gatts_cb_param_t *param
);
void gap_event_handler(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t *param);
void gatts_event_handler(
    esp_gatts_cb_event_t event, esp_gatt_if_t gatts_if, esp_ble_gatts_cb_param_t *param
);

void send_midi_to_ble(const MidiMessage &incoming);