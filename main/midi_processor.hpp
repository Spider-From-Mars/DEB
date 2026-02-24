#pragma once

#include <FreeRTOS.h>
#include <freertos/queue.h>

#include "adc.hpp"

struct MidiMessage {
    int value;
};

class EMAFilter {
  public:
    EMAFilter(float _alpha) : alpha{_alpha} {};

    /**
     * Применяет экспоненциальное скользящее среднее (EMA) для фильтрации шума АЦП.
     * @param new_value Значение для фильтрации.
     * @return Отфильтрованное значение.
     */
    float process(float new_value);

  private:
    float filtered_value{0}, alpha{0};
    bool is_initialized{false};
};

class AnalogMidiProcessor {
  public:
    AnalogMidiProcessor();
    const QueueHandle_t &get_queue() const { return midi_queue; }
    void process();

    static int map_to_range(float input_value, int in_min, int in_max, int out_min, int out_max);

  private:
    void update_modulation_midi_value();
    void update_pitch_midi_value();

    QueueHandle_t midi_queue{NULL};
    ADCDriver &adc{ADCDriver::get_instance()};
    EMAFilter modulation_filter{0.1}, pitch_filter{0.08};

    static constexpr int DEADZONE{20}, MIDI_CENTER{8192}, MIDI_MAX{16383};
    int modulation_value{127}, pitch_value{0};
};