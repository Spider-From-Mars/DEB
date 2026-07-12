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

AnalogMidiProcessor::AnalogMidiProcessor() {}

int AnalogMidiProcessor::map_to_range(
    float input_value, int in_min, int in_max, int out_min, int out_max
) {
    static constexpr short MARGIN{30};
    if (input_value - MARGIN <= in_min)
        return out_min;
    else if (input_value + MARGIN >= in_max)
        return out_max;

    float in_range = static_cast<float>(in_max - in_min);
    float out_range = static_cast<float>(out_max - out_min);

    float mapped = out_min + ((input_value - in_min) * out_range / in_range);

    return static_cast<int>(mapped + 0.5f);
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
    static constexpr int DEADZONE_TOP{20}, DEADZONE_BOTTOM{120}, MIDI_CENTER{8192}, MIDI_MAX{16383};
    const int WHEEL_CENTER = (adc_range.first + adc_range.second) / 2;

    // При вращении колеса вверх, значение потенциометра уменьшается
    // Так же при вращении вниз, сигнал увеличивается.
    // Из-за этого надо делать перерасчет adc_value
    auto delta = WHEEL_CENTER - adc_value;
    adc_value = WHEEL_CENTER + delta;

    if ((adc_value < (WHEEL_CENTER + DEADZONE_TOP)) &&
        adc_value > (WHEEL_CENTER - DEADZONE_BOTTOM)) {
        pitch_value = MIDI_CENTER;
    } else {
        pitch_value = map_to_range(adc_value, adc_range.first, adc_range.second, 0, MIDI_MAX);
    }
}

void AnalogMidiProcessor::update() {
    update_modulation_midi_value();
    update_pitch_midi_value();
}