#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <tinyusb.h>

#include "usb.hpp"

static const char *TAG = "USB";

static SemaphoreHandle_t usb_mutex = xSemaphoreCreateMutex();

void init_usb() {
    const tinyusb_config_t tusb_cfg{};
    ESP_ERROR_CHECK(tinyusb_driver_install(&tusb_cfg));

    ESP_LOGI(TAG, "USB Ready");
}

void usb_service_task(void *pvParameters) {
    ESP_LOGI(TAG, "USB service task started");

    while (true) {
        if (xSemaphoreTake(usb_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
            tud_task();

            while (tud_midi_available()) {
                uint8_t packet[4];
                tud_midi_packet_read(packet);
            }

            xSemaphoreGive(usb_mutex);
        }

        vTaskDelay(pdMS_TO_TICKS(2));
    }
}

void send_midi_to_usb(const MidiMessage &incoming) {
    static constexpr uint8_t MIDI_7BIT_MASK = 0x7F;

    uint8_t midi_msg[3];

    if (xSemaphoreTake(usb_mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        if (tud_midi_mounted()) {
            midi_msg[0] = static_cast<uint8_t>(incoming.type) | incoming.channel;

            switch (incoming.type) {
            case MidiType::ControlChange: {
                midi_msg[1] = incoming.param_num & MIDI_7BIT_MASK;
                midi_msg[2] = incoming.value & MIDI_7BIT_MASK;
            };
            case MidiType::PitchBend: {
                midi_msg[1] = incoming.value & MIDI_7BIT_MASK;
                midi_msg[2] = (incoming.value >> 7) & MIDI_7BIT_MASK;
            }
            }

            tud_midi_stream_write(0, midi_msg, 3);
        }

        xSemaphoreGive(usb_mutex);
    } else {
        ESP_LOGW(TAG, "Could not send MIDI: USB bus busy");
    }
}