#pragma once

#include <FreeRTOS.h>
#include <freertos/queue.h>

#include "adc.hpp"

struct MidiMessage {
    int value;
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

    static constexpr int DEADZONE{20}, MIDI_CENTER{8192}, MIDI_MAX{16383};
    int modulation_value{127};
};