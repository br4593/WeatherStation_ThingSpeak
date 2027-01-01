#include "local_clock.h"

#include <time.h>

#include "config.h"
#include "settings.h"
#include "station.h"

static uint32_t s_u32LastRequestMs = 0;

void vClockBegin() {
  // Sets the timezone too. The system then resyncs by itself every hour.
  configTzTime(g_stSettings.szTimezone, g_stSettings.szNtpServer);
  s_u32LastRequestMs = millis();
}

void vClockUpdate() {
  struct tm stTime;
  if (!getLocalTime(&stTime, 0) && bIntervalElapsed(s_u32LastRequestMs, k_u32NtpRetryMs)) {
    Serial.println("No time from NTP yet, asking again");
    vClockBegin();
  }
}

bool bGetLocalDay(uint32_t &u32Day) {
  struct tm stTime;
  if (!getLocalTime(&stTime, 0)) {
    return false;
  }
  u32Day = (stTime.tm_year + 1900) * 10000 + (stTime.tm_mon + 1) * 100 + stTime.tm_mday;
  return true;
}

String strLocalTime() {
  struct tm stTime;
  char szBuffer[40];
  if (!getLocalTime(&stTime, 0)) {
    return "not synced yet";
  }
  strftime(szBuffer, sizeof(szBuffer), "%Y-%m-%d %H:%M:%S %Z", &stTime);
  return szBuffer;
}
