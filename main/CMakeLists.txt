idf_component_register(SRCS "ble_midi.cpp" "usb.cpp" "midi_processor.cpp" "main.cpp" "adc.cpp"
                    INCLUDE_DIRS "."
                    REQUIRES esp_adc bt nvs_flash
                    )
