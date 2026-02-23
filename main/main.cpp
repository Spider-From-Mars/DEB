#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "midi_processor.hpp"

static const char *TAG = "MAIN";

void midi_producer_task(void *pvParametes) {
    ESP_LOGI(TAG, "Midi producer task started");

    AnalogMidiProcessor processor{};

    TickType_t xLastWakeTime = xTaskGetTickCount();
    const TickType_t xFrequency = pdMS_TO_TICKS(5);

    while (true) {
        processor.process();
        vTaskDelayUntil(&xLastWakeTime, xFrequency);
    }
}

extern "C" void app_main(void) {
    ESP_LOGI(TAG, "Initializing...");

    xTaskCreate(midi_producer_task, "midi_producer_task", 4096, NULL, 5, NULL);
}
