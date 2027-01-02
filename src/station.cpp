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
static constexpr uint32_t k_u32ReasonMarker = 0x57535400; // the last byte is the reason
RTC_NOINIT_ATTR static uint32_t s_u32SavedReason;
static ERestart s_eReason = ERestart::Unknown;

static ERestart eSavedReason() {
  const uint32_t u32Reason = s_u32SavedReason ^ k_u32ReasonMarker;
  return u32Reason < k_nRestartReasons ? static_cast<ERestart>(u32Reason) : ERestart::Software;
}

void vRecordRestartReason() {
  switch (esp_reset_reason()) {
  case ESP_RST_POWERON: s_eReason = ERestart::PowerOn; break;
  case ESP_RST_EXT: s_eReason = ERestart::ResetButton; break;
  case ESP_RST_SW: s_eReason = eSavedReason(); break;
  case ESP_RST_PANIC: s_eReason = ERestart::Crash; break;
  case ESP_RST_INT_WDT:
  case ESP_RST_TASK_WDT:
  case ESP_RST_WDT: s_eReason = ERestart::Watchdog; break;
  case ESP_RST_BROWNOUT: s_eReason = ERestart::Brownout; break;
  default: break;
  }
  s_u32SavedReason = 0;
  Serial.printf("Last restart: %s\n", szRestartText(s_eReason));
}

ERestart eRestartReason() { return s_eReason; }

void vSetRestartReason(ERestart eReason) {
  s_u32SavedReason = k_u32ReasonMarker | static_cast<uint32_t>(eReason);
}

void vRestartStation(ERestart eReason, bool bFirmwareOk) {
  Serial.printf("Restarting: %s\n", szRestartText(eReason));
  vSetRestartReason(eReason);
  if (bFirmwareOk) {
    vFirmwareConfirm();
  }
  vRainSave();
  Serial.flush();
  ESP.restart();
}
