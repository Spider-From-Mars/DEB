#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <tinyusb.h>
#include <tinyusb_default_config.h>

#include "usb.hpp"

static const char *TAG = "USB";

static SemaphoreHandle_t usb_mutex = xSemaphoreCreateMutex();

enum InterfaceCount {
#if CFG_TUD_MIDI
    ITF_NUM_MIDI = 0,       // Audio Control Interface
    ITF_NUM_MIDI_STREAMING, // MIDI Streaming Interface
#endif
    ITF_COUNT
};

enum Endpoints {
    EP_EMPTY = 0,
#if CFG_TUD_MIDI
    EPNUM_MIDI
#endif
};

void init_usb() {
    ESP_LOGI(TAG, "USB initialization");

    constexpr auto TUSB_DESCRIPTOR_TOTAL_LEN =
        TUD_CONFIG_DESC_LEN + CFG_TUD_MIDI * TUD_MIDI_DESC_LEN;
    const uint8_t s_midi_cfg_desc[] = {
        // Configuration number, interface count, string index, total length, attribute, power in mA
        TUD_CONFIG_DESCRIPTOR(1, ITF_COUNT, 0, TUSB_DESCRIPTOR_TOTAL_LEN, 0, 100),

        // Interface number, string index, EP Out & EP In address, EP size
        TUD_MIDI_DESCRIPTOR(ITF_NUM_MIDI, 4, EPNUM_MIDI, (0x80 | EPNUM_MIDI), 64),
    };

    tinyusb_config_t tusb_cfg = TINYUSB_DEFAULT_CONFIG();
    tusb_cfg.descriptor.full_speed_config = s_midi_cfg_desc;

    ESP_ERROR_CHECK(tinyusb_driver_install(&tusb_cfg));

    ESP_LOGI(TAG, "USB initialization DONE");
}

void usb_service_task(void *pvParameters) {
    ESP_LOGI(TAG, "USB service task started");

    while (true) {
        if (xSemaphoreTake(usb_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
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

    static uint8_t midi_msg[3];

    if (xSemaphoreTake(usb_mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        if (tud_midi_mounted()) {
            midi_msg[0] = static_cast<uint8_t>(incoming.type) | incoming.channel;

            switch (incoming.type) {
            case MidiType::ControlChange: {
                midi_msg[1] = incoming.param_num & MIDI_7BIT_MASK;
                midi_msg[2] = incoming.value & MIDI_7BIT_MASK;
                break;
            };
            case MidiType::PitchBend: {
                midi_msg[1] = incoming.value & MIDI_7BIT_MASK;
                midi_msg[2] = (incoming.value >> 7) & MIDI_7BIT_MASK;
                break;
            }
            }

            tud_midi_stream_write(0, midi_msg, 3);
        }

        xSemaphoreGive(usb_mutex);
    }
}