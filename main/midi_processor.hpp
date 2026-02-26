#pragma once

#include <FreeRTOS.h>
#include <freertos/queue.h>

#include "adc.hpp"

enum class MidiType : uint8_t { ControlChange = 0xB0, PitchBend = 0xE0 };

struct MidiMessage {
    MidiType type;     // Тип сообщения (CC или Pitch Bend)
    uint8_t channel;   // MIDI канал (обычно 0-15, что соответствует 1-16)
    uint8_t param_num; // Номер контроллера (для модуляции это 1)
    uint16_t value;    // Само значение (7 бит для CC или 14 бит для Pitch)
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

    int get_modulation_value() const { return modulation_value; }
    int get_pitch_value() const { return pitch_value; }
    void update();

    static int map_to_range(float input_value, int in_min, int in_max, int out_min, int out_max);

  private:
    void update_modulation_midi_value();
    void update_pitch_midi_value();

    ADCDriver &adc{ADCDriver::get_instance()};
    EMAFilter modulation_filter{0.1}, pitch_filter{0.08};

    int modulation_value{127}, pitch_value{0};
};