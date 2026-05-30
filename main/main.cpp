#include <driver/gpio.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <nvs_flash.h>

#include "ble_midi.hpp"
#include "main.hpp"
#include "midi_processor.hpp"
#include "ota.hpp"
#include "usb.hpp"

static const char *TAG = "MAIN";
static SemaphoreHandle_t ota_semaphore = xSemaphoreCreateBinary();
static TX_MODE current_tx_mode = TX_MODE::USB;

static QueueHandle_t midi_queue = xQueueCreate(10, sizeof(MidiMessage));

TX_MODE get_tx_mode() {
    const auto MODE_SWICH_GPIO = GPIO_NUM_10;

    gpio_config_t io_conf{
        .pin_bit_mask = 1ULL << MODE_SWICH_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    gpio_config(&io_conf);

    if (!gpio_get_level(MODE_SWICH_GPIO)) {
        ESP_LOGI(TAG, "Using BLE mode");

        return TX_MODE::BLE;
    }

    ESP_LOGI(TAG, "Using USB mode");

    return TX_MODE::USB;
}

esp_err_t init_flash() {
    ESP_LOGI(TAG, "Init flash");

    auto ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }

    return ret;
}

// void blink_led_task(void *pvParameters) {
//     const auto LED_GPIO = GPIO_NUM_21;

//     gpio_config_t io_conf{
//         .pin_bit_mask = 1ULL << LED_GPIO,
//         .mode = GPIO_MODE_OUTPUT,
//         .pull_up_en = GPIO_PULLUP_DISABLE,
//         .pull_down_en = GPIO_PULLDOWN_DISABLE,
//         .intr_type = GPIO_INTR_DISABLE
//     };
//     gpio_config(&io_conf);

//     TickType_t xLastWakeTime = xTaskGetTickCount();
//     const TickType_t xFrequency = pdMS_TO_TICKS(1000);

//     while (true) {
//         gpio_set_level(LED_GPIO, 1);
//         vTaskDelayUntil(&xLastWakeTime, xFrequency);
//         gpio_set_level(LED_GPIO, 0);
//     }
// }

void ota_task(void *pvParameters) {
    ESP_LOGI(TAG, "OTA update task started");
    Ota::get_instance().init();
    Ota::get_instance().update();

    xSemaphoreGive(ota_semaphore);
    Ota::get_instance().deinit();
    vTaskDelete(NULL);
}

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
            // TODO: попробовать работать через указатель на функцию, которая будет посылать
            // миди-сообщение (можно сделать функции-обертки для общей сигнатуры)
            switch (current_tx_mode) {
            case TX_MODE::BLE:
                BleMidi::get_instance().send_midi(incoming);
                break;

            case TX_MODE::USB:
                send_midi_to_usb(incoming);
                break;
            }
        }
    }
}

extern "C" void app_main(void) {
    ESP_LOGI(TAG, "Initializing...");

    if (init_flash()) {
        ESP_LOGE(TAG, "Failed to init flash");
        abort();
    }

    xTaskCreate(ota_task, "ota_task", 8192, NULL, 8, NULL);

    xSemaphoreTake(ota_semaphore, portMAX_DELAY);
    // TODO: Добавить проверку состояния основных узлов системы
    Ota::get_instance().mark_current_version_valid();

    current_tx_mode = get_tx_mode();

    if (current_tx_mode == TX_MODE::BLE) {
        bool is_ble_inited = BleMidi::get_instance().init();
        if (!is_ble_inited) {
            ESP_LOGE(TAG, "Something went wrong during BLE initializing, using USB mode instead");
            current_tx_mode = TX_MODE::USB;
        }
    }

    if (current_tx_mode == TX_MODE::USB) {
        init_usb();
        xTaskCreate(usb_service_task, "usb_service_task", 2048, NULL, 7, NULL);
    }

    // xTaskCreate(blink_led_task, "blink_led_task", 2048, NULL, 3, NULL);
    xTaskCreate(midi_consumer_task, "midi_consumer_task", 4096, NULL, 6, NULL);
    xTaskCreate(midi_producer_task, "midi_producer_task", 4096, NULL, 5, NULL);
}
