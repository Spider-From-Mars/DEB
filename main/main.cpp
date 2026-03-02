#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

#include "midi_processor.hpp"

static const char *TAG = "MAIN";

static QueueHandle_t midi_queue = xQueueCreate(10, sizeof(MidiMessage));

void midi_producer_task(void *pvParametes) {
    ESP_LOGI(TAG, "Midi producer task started");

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
        try_send_msg(old_pitch_value, processor.get_pitch_value(), &pitch_msg);

        vTaskDelayUntil(&xLastWakeTime, xFrequency);
    }
}

void midi_consumer_task(void *pvParameters) {
    ESP_LOGI(TAG, "Midi consumer task started");

    MidiMessage incoming;

    while (true) {
        if (xQueueReceive(midi_queue, &incoming, portMAX_DELAY)) {
            if (incoming.type == MidiType::ControlChange) {
                // Вызываем функцию TinyUSB: tusb_midi_packet_write(..., status | channel,
                // param_num, value)
            } else if (incoming.type == MidiType::PitchBend) {
                // У питча значение 14 бит делится на LSB и MSB
            }
        }
    }
}

extern "C" void app_main(void) {
    ESP_LOGI(TAG, "Initializing...");

    xTaskCreate(midi_producer_task, "midi_producer_task", 4096, NULL, 5, NULL);
    xTaskCreate(midi_consumer_task, "midi_consumer_task", 4096, NULL, 6, NULL);
}
