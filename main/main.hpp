enum class TX_MODE {
    BLE,
    USB
};

TX_MODE get_tx_mode();

void midi_producer_task(void* pvParameters);
void midi_consumer_task(void* pvParameters);