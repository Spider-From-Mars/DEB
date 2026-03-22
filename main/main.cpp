#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

#include "ble_midi.hpp"
#include "midi_processor.hpp"
#include "usb.hpp"

static const char *TAG = "MAIN";

static QueueHandle_t midi_queue = xQueueCreate(10, sizeof(MidiMessage));

void midi_producer_task(void *pvParametes) {
    ESP_LOGI(TAG, "MIDI producer task started");

    AnalogMidiProcessor processor{};
    MidiMessage mod_msg{MidiType::ControlChange, 0, 1, 0};
    MidiMessage pitch_msg{MidiType::PitchBend, 0, 0, 0};

    auto try_send_msg = [](int old_value, int new_value, MidiMessage *msg) {
        if (old_value != new_value) {
            msg->value = new_value;

            xQueueSend(midi_queue, msg, 0);
        }
    };

    TickType_t xLastWakeTime = xTaskGetTickCount();
    const TickType_t xFrequency = pdMS_TO_TICKS(5);

    while (true) {
        int old_mod_value{processor.get_modulation_value()},
            old_pitch_value{processor.get_pitch_value()};
        processor.update();

        try_send_msg(old_mod_value, processor.get_modulation_value(), &mod_msg);
        // try_send_msg(old_pitch_value, processor.get_pitch_value(), &pitch_msg);

        vTaskDelayUntil(&xLastWakeTime, xFrequency);
    }
}

void midi_consumer_task(void *pvParameters) {
    ESP_LOGI(TAG, "MIDI consumer task started");

    MidiMessage incoming;

    while (true) {
        if (xQueueReceive(midi_queue, &incoming, portMAX_DELAY)) {
            // send_midi_to_usb(incoming);
            BleMidi::get_instance().send_midi(incoming);
        }
    }
}

extern "C" void app_main(void) {
    ESP_LOGI(TAG, "Initializing...");

    // init_usb();
    bool is_ble_inited = BleMidi::get_instance().init();
    if (!is_ble_inited) {
        ESP_LOGE(TAG, "Something went wrong during BLE initializing");
    }

    // xTaskCreate(usb_service_task, "usb_service_task", 2048, NULL, 7, NULL);
    xTaskCreate(midi_consumer_task, "midi_consumer_task", 4096, NULL, 6, NULL);
    xTaskCreate(midi_producer_task, "midi_producer_task", 4096, NULL, 5, NULL);
}
