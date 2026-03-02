#include "midi_processor.hpp"

void init_usb();
void usb_service_task(void *pvParameters);
void send_midi_to_usb(const MidiMessage &incoming);