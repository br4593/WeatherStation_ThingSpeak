#include "local_clock.h"

#include <time.h>

#include "config.h"
#include "settings.h"
#include "station.h"

static uint32_t s_u32LastRequestMs = 0;

void vClockSetTimezone() {
  setenv("TZ", g_stSettings.szTimezone, 1);
  tzset();
}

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

bool bGetLocalTime(TLocalTime &stLocal) {
  struct tm stTime;
  if (!getLocalTime(&stTime, 0)) {
    return false;
  }
  stLocal.nYear = stTime.tm_year + 1900;
  stLocal.nMonth = stTime.tm_mon + 1;
  stLocal.nDay = stTime.tm_mday;
  stLocal.u32MinuteOfDay = stTime.tm_hour * 60 + stTime.tm_min;
  stLocal.u32Epoch = static_cast<uint32_t>(time(nullptr));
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

static uint32_t u32NowEpoch() {
  TLocalTime stNow;
  return bGetLocalTime(stNow) ? stNow.u32Epoch : 0;
}

void vMarkMeasured(CMeasureTime &oTime) { oTime.vMark(millis(), u32NowEpoch()); }
uint32_t u32MeasuredEpoch(CMeasureTime &oTime) {
  return oTime.u32GetEpoch(millis(), u32NowEpoch());
}
