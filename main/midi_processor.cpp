#include <esp_log.h>

#include "midi_processor.hpp"

float EMAFilter::process(float new_value) {
    if (!is_initialized) {
        filtered_value = new_value;
        is_initialized = true;
    }
    filtered_value = (alpha * new_value) + (1.f - alpha) * filtered_value;

    return filtered_value;
}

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
    float adc_value = adc.read(adc.ADC_MOD_CHAN);
    if (adc_value < 0)
        return;

    adc_value = modulation_filter.process(adc_value);
    auto adc_range = adc.get_adc_range();
    modulation_value = map_to_range(adc_value, adc_range.first, adc_range.second, 0, 127);
}

void AnalogMidiProcessor::update_pitch_midi_value() {
    float adc_value = adc.read(adc.ADC_PITCH_CHAN);
    if (adc_value < 0)
        return;

    adc_value = pitch_filter.process(adc_value);
    auto adc_range = adc.get_adc_range();

    static constexpr int WHEEL_DEADZONE{20}, MIDI_CENTER{8192}, MIDI_MAX{16383}, WHEEL_CENTER{2047};

    if (adc_value > (WHEEL_CENTER - WHEEL_DEADZONE) &&
        adc_value < (WHEEL_CENTER + WHEEL_DEADZONE)) {
        pitch_value = MIDI_CENTER;
    } else if (adc_value < WHEEL_CENTER) {
        pitch_value = map_to_range(
            adc_value, adc_range.first, adc_range.second - WHEEL_DEADZONE, 0, MIDI_CENTER
        );
    } else {
        pitch_value = map_to_range(
            adc_value, adc_range.first + WHEEL_DEADZONE, adc_range.second, MIDI_CENTER, MIDI_MAX
        );
    }
}

void AnalogMidiProcessor::process() {
    update_modulation_midi_value();
    update_pitch_midi_value();
}