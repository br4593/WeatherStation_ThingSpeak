#include "station.h"

#include <esp_ota_ops.h>
#include <esp_task_wdt.h>

#include "config.h"
#include "rain.h"

TReadings g_stReadings;
TSensorErrors g_stErrors;

bool bIntervalElapsed(uint32_t &u32LastMs, uint32_t u32IntervalMs) {
  const uint32_t u32Now = millis();
  if (u32Now - u32LastMs < u32IntervalMs) {
    return false;
  }
  u32LastMs = u32Now;
  return true;
}

void vWatchdogBegin() {
  esp_task_wdt_init(k_u32WatchdogTimeoutS, true); // true = restart on timeout
  esp_task_wdt_add(NULL);
}

void vWatchdogFeed() { esp_task_wdt_reset(); }

// Overrides the Arduino core, which would accept new firmware as soon as it starts.
extern "C" bool verifyRollbackLater() { return true; }

void vFirmwareConfirm() { esp_ota_mark_app_valid_cancel_rollback(); }

// This memory survives a software restart, but not a power cut.
static constexpr uint32_t k_u32ReasonMarker = 0x57535431;
RTC_NOINIT_ATTR static uint32_t s_u32ReasonMarker;
RTC_NOINIT_ATTR static char s_szSavedReason[64];
static char s_szReason[64] = "unknown";

void vRecordRestartReason() {
  const char *szReason = "unknown";
  switch (esp_reset_reason()) {
  case ESP_RST_POWERON: szReason = "power on or reset button"; break;
  case ESP_RST_EXT: szReason = "reset button"; break;
  case ESP_RST_SW: szReason = "software restart"; break;
  case ESP_RST_PANIC: szReason = "CRASH"; break;
  case ESP_RST_INT_WDT:
  case ESP_RST_TASK_WDT:
  case ESP_RST_WDT: szReason = "WATCHDOG (the firmware was stuck)"; break;
  case ESP_RST_BROWNOUT: szReason = "BROWNOUT (supply voltage too low)"; break;
  default: break;
  }
  if (esp_reset_reason() == ESP_RST_SW && s_u32ReasonMarker == k_u32ReasonMarker) {
    s_szSavedReason[sizeof(s_szSavedReason) - 1] = '\0';
    szReason = s_szSavedReason;
  }
  strlcpy(s_szReason, szReason, sizeof(s_szReason));
  s_u32ReasonMarker = 0;
  Serial.printf("Last restart: %s\n", s_szReason);
}

const char *szRestartReason() { return s_szReason; }

void vRestartStation(const char *szReason, bool bFirmwareOk) {
  Serial.printf("Restarting: %s\n", szReason);
  strlcpy(s_szSavedReason, szReason, sizeof(s_szSavedReason));
  s_u32ReasonMarker = k_u32ReasonMarker;
  if (bFirmwareOk) {
    vFirmwareConfirm();
  }
  vRainSave();
  Serial.flush();
  ESP.restart();
}
