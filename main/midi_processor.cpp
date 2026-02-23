#include <esp_log.h>

#include "midi_processor.hpp"

AnalogMidiProcessor::AnalogMidiProcessor() { midi_queue = xQueueCreate(10, sizeof(MidiMessage)); }

int AnalogMidiProcessor::map_to_range(
    float input_value, int in_min, int in_max, int out_min, int out_max
) {
    if (input_value <= in_min)
        return 0;
    else if (input_value >= in_max)
        return out_max;

    return static_cast<int>(out_min + (input_value - in_min) * out_max / (in_max - in_min) + 0.5f);
}

void AnalogMidiProcessor::update_modulation_midi_value() {
    auto adc_value = adc.read_adc(adc.ADC_MOD_CHAN);
    if (adc_value < 0)
        return;

    auto adc_range = adc.get_adc_range();
    modulation_value = map_to_range(adc_value, adc_range.first, adc_range.second, 0, 127);
}

void AnalogMidiProcessor::update_pitch_midi_value() {}

void AnalogMidiProcessor::process() {
    update_modulation_midi_value();
    ESP_LOGI("AnalogMidiProcessor", "Current Mod Value: %d", modulation_value);
}