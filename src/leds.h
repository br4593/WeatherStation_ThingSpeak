#ifndef LEDS_H
#define LEDS_H

#include <stdint.h>

enum class ELedMode : uint8_t {
  Off,
  On,
  Blink,       // once a second
  FastBlink,   // four times a second
  DoubleBlink, // two short flashes every 2 seconds
  Flash,       // one short flash every 4 seconds
};

// Red and green are active high (MOSFET drivers) and driven only by a timer, so
// they keep blinking while the main loop is busy.
void vLedsBegin();
void vSetGreenLed(ELedMode eMode); // on = connected, blinking = no WiFi
void vSetRedLed(ELedMode eMode);   // shows the state of the station

#endif // LEDS_H
