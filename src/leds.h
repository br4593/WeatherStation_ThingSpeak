#ifndef LEDS_H
#define LEDS_H

#include <stdint.h>

enum class ELedMode : uint8_t { Off, On, Blink };

// Red and green are active high (MOSFET drivers) and driven only by a timer, so
// they keep blinking while the main loop is busy.
void vLedsBegin();
void vSetGreenLed(ELedMode eMode); // on = connected, blinking = no WiFi
void vSetRedLed(ELedMode eMode);   // on = powered, blinking = sensor error

#endif // LEDS_H
