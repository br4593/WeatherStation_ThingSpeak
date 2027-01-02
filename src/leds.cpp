#include "leds.h"

#include <Arduino.h>
#include <Ticker.h>

#include "config.h"
#include "settings.h"

static constexpr uint32_t k_u32StepMs = 125;
static constexpr uint8_t k_u8Steps = 32; // a pattern repeats after 4 seconds

static Ticker s_oTicker;
static volatile ELedMode s_eGreenMode = ELedMode::Blink;
static volatile ELedMode s_eRedMode = ELedMode::On;

// One bit for each step, the lowest first
static uint32_t u32Pattern(ELedMode eMode) {
  switch (eMode) {
  case ELedMode::On: return 0xFFFFFFFF;
  case ELedMode::Blink: return 0x0F0F0F0F;
  case ELedMode::FastBlink: return 0x55555555;
  case ELedMode::DoubleBlink: return 0x00050005;
  case ELedMode::Flash: return 0x00000001;
  default: return 0;
  }
}

static void vApply(uint8_t u8Pin, ELedMode eMode, uint8_t u8Brightness, uint8_t u8Step,
                   int &nLastDuty) {
  const bool bOn = u32Pattern(eMode) >> u8Step & 1;
  const int nDuty = bOn ? u8Brightness : 0;
  if (nDuty != nLastDuty) { // analogWrite() sets up the PWM hardware again on every call
    nLastDuty = nDuty;
    analogWrite(u8Pin, nDuty);
  }
}

static void vOnTick() {
  static uint8_t s_u8Step = k_u8Steps - 1;
  static int s_nGreenDuty = -1;
  static int s_nRedDuty = -1;
  s_u8Step = (s_u8Step + 1) % k_u8Steps;
  digitalWrite(k_u8PinBuiltinLed, u32Pattern(ELedMode::Blink) >> s_u8Step & 1);
  vApply(k_u8PinGreenLed, s_eGreenMode, g_stSettings.u32GreenBrightness, s_u8Step, s_nGreenDuty);
  vApply(k_u8PinRedLed, s_eRedMode, g_stSettings.u32RedBrightness, s_u8Step, s_nRedDuty);
}

void vLedsBegin() {
  pinMode(k_u8PinBuiltinLed, OUTPUT);
  vOnTick(); // show the red power light at once
  s_oTicker.attach_ms(k_u32StepMs, vOnTick);
}

void vSetGreenLed(ELedMode eMode) { s_eGreenMode = eMode; }
void vSetRedLed(ELedMode eMode) { s_eRedMode = eMode; }
