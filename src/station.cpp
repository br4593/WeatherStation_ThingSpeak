#include "station.h"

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

void vRestartStation(const char *szReason) {
  Serial.printf("Restarting: %s\n", szReason);
  vRainSave();
  Serial.flush();
  ESP.restart();
}
