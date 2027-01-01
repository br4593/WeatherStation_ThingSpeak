#include "leds.h"

#include <Arduino.h>
#include <Ticker.h>

#include "config.h"
#include "settings.h"

static constexpr uint32_t k_u32BlinkMs = 500;

static Ticker s_oTicker;
static volatile ELedMode s_eGreenMode = ELedMode::Blink;
static volatile ELedMode s_eRedMode = ELedMode::On;

static void vApply(uint8_t u8Pin, ELedMode eMode, uint8_t u8Brightness, bool bBlinkPhase,
                   int &nLastDuty) {
  const bool bOn = eMode == ELedMode::On || (eMode == ELedMode::Blink && bBlinkPhase);
  const int nDuty = bOn ? u8Brightness : 0;
  if (nDuty != nLastDuty) { // analogWrite() sets up the PWM hardware again on every call
    nLastDuty = nDuty;
    analogWrite(u8Pin, nDuty);
  }
}

static void vOnTick() {
  static bool s_bPhase = false;
  static int s_nGreenDuty = -1;
  static int s_nRedDuty = -1;
  s_bPhase = !s_bPhase;
  digitalWrite(k_u8PinBuiltinLed, s_bPhase);
  vApply(k_u8PinGreenLed, s_eGreenMode, g_stSettings.u32GreenBrightness, s_bPhase, s_nGreenDuty);
  vApply(k_u8PinRedLed, s_eRedMode, g_stSettings.u32RedBrightness, s_bPhase, s_nRedDuty);
}

void vLedsBegin() {
  pinMode(k_u8PinBuiltinLed, OUTPUT);
  vOnTick(); // show the red power light at once
  s_oTicker.attach_ms(k_u32BlinkMs, vOnTick);
}

void vSetGreenLed(ELedMode eMode) { s_eGreenMode = eMode; }
void vSetRedLed(ELedMode eMode) { s_eRedMode = eMode; }
