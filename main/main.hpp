#include "esp_err.h"

enum class TX_MODE {
    BLE,
    USB
};

TX_MODE get_tx_mode();
esp_err_t init_flash();

// void blink_led_task(void* pvParameters);
void ota_task(void* pvParameters);
void midi_producer_task(void* pvParameters);
void midi_consumer_task(void* pvParameters);