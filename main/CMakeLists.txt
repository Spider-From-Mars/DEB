idf_component_register(SRCS "wifi.cpp" "ota.cpp" "ble_midi.cpp" "usb.cpp" "midi_processor.cpp" "main.cpp" "adc.cpp"
                    INCLUDE_DIRS "."
                    REQUIRES esp_adc bt nvs_flash esp_wifi esp_http_client lwip app_update mbedtls
                    esp_https_ota esp_netif
                    )
