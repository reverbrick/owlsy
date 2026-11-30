#include "device.h"
#include "Owl.h"
#include "qspicontrol.h"

// Minimal GuitarPedal1590b glue: audio + USB MIDI + patch storage only.
// No screen, encoder, ADC knobs, footswitches or LEDs in this initial version.

void setup(){
  qspi_init(QSPI_MODE_MEMORY_MAPPED);
  owl.setup();
}

void loop(){
  owl.loop();
}
