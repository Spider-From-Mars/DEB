idf_component_register(SRCS "midi_processor.cpp" "main.cpp" "adc.cpp"
                    INCLUDE_DIRS "."
                    REQUIRES esp_adc
                    )
