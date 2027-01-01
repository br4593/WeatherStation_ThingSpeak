#include "test_mode.h"

#include <Arduino.h>
#include <calibration.h>

#include "rain.h"
#include "wind.h"

static CTestTimer s_oTimer;

void vTestModeStart() {
  vRainTestBegin(); // still counts what fell until now
  s_oTimer.vStart(millis());
  Serial.println("Test mode started");
}

void vTestModeStop() {
  if (!s_oTimer.bIsActive()) {
    return;
  }
  vRainSave(); // the last test water is skipped while test mode is still on
  s_oTimer.vStop();
  vWindDiscard();
  Serial.println("Test mode ended");
}

void vTestModeUpdate() {
  if (s_oTimer.bIsExpired(millis())) {
    vTestModeStop();
  }
}

bool bTestMode() { return s_oTimer.bIsActive(); }
uint32_t u32TestSecondsLeft() { return s_oTimer.u32GetSecondsLeft(millis()); }
