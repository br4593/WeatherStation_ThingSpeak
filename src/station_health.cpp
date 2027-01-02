#include "station_health.h"

#include <Arduino.h>

#include "config.h"
#include "files.h"
#include "local_clock.h"
#include "rain.h"
#include "station.h"
#include "station_mode.h"

static constexpr char k_szPath[] = "/health";

RTC_NOINIT_ATTR static THealthLog s_stLog;
static bool s_bUnsaved = false;
static bool s_bSavedOnce = false;
static uint32_t s_u32LastSaveMs = 0;

void vHealthLogBegin() {
  if (!bHealthBegin(s_stLog)) {
    bFileLoad(k_szPath, &s_stLog, sizeof(s_stLog));
    bHealthBegin(s_stLog); // clears it again if the file is missing or damaged
  }
  vHealthAddRestart(s_stLog, eRestartReason());
  s_bUnsaved = true;
}

void vHealthLogSave() {
  s_u32LastSaveMs = millis();
  s_bSavedOnce = true;
  if (s_bUnsaved && bFileSave(k_szPath, &s_stLog, sizeof(s_stLog))) {
    s_bUnsaved = false;
  }
}

static void vCount(EProblem eProblem) {
  if (bRecording()) { // in maintenance the sensors are unplugged on purpose
    vHealthCount(s_stLog, eProblem);
    s_bUnsaved = true;
  }
}

void vHealthLogJump() { vCount(EProblem::Jump); }

static void vCountFailures() {
  static uint8_t s_u8Failing = 0;
  if (!bRainChecked()) {
    return; // just started, not every sensor is checked
  }
  const uint8_t u8Failing = u8SensorsFailing();
  const uint8_t u8New = u8Failing & ~s_u8Failing;
  s_u8Failing = u8Failing;
  for (uint8_t i = 0; i < 4; i++) {
    if (u8New & (1 << i)) {
      vCount(static_cast<EProblem>(i));
    }
  }
}

void vHealthLogUpdate() {
  static uint32_t s_u32LastMs = 0;
  vCountFailures();
  if (!bIntervalElapsed(s_u32LastMs, k_u32SecondMs)) {
    return;
  }
  TLocalTime stTime;
  const bool bTime = bGetLocalTime(stTime);
  if (bTime) {
    s_bUnsaved |= bHealthSetRestartTime(s_stLog, stTime.u32Epoch - millis() / k_u32SecondMs);
    s_bUnsaved |= bHealthSetDay(
        s_stLog, stTime.nYear * 10000 + stTime.nMonth * 100 + stTime.nDay);
  }
  // Soon after a start, but not at once: a station that keeps restarting would wear the flash.
  const bool bFirst = !s_bSavedOnce && millis() >= (bTime ? 1 : 5) * k_u32MinuteMs;
  if (bFirst || millis() - s_u32LastSaveMs >= k_u32FileSaveMs) {
    vHealthLogSave();
  }
}

const THealthLog &stHealthLog() { return s_stLog; }
