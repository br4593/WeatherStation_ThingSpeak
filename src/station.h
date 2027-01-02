#ifndef STATION_H
#define STATION_H

#include <Arduino.h>
#include <health_log.h>
#include <measure_time.h>

// Latest values. NAN means "no valid reading".
struct TReadings {
  float fTemperatureC = NAN;
  float fHumidityPct = NAN;
  float fPressureHpa = NAN;
  float fWindSpeedKmph = NAN;
  float fWindDirectionDeg = NAN;
  float fWindSpeedVolts = NAN;
  float fWindDirectionVolts = NAN;
  float fRainTodayMm = NAN;
  // The last successful measurements
  CMeasureTime oClimateTime;
  CMeasureTime oPressureTime;
  CMeasureTime oWindTime;
  CMeasureTime oRainTime;
};

// True = no data from this sensor: it does not respond, is not fitted, or the station is off.
struct TSensorErrors {
  bool bAds1115 = true;
  bool bSht31 = true;
  bool bBme280 = true;
  bool bRain = true;
};

extern TReadings g_stReadings;
extern TSensorErrors g_stErrors;

// True once per interval. Safe when millis() wraps around.
bool bIntervalElapsed(uint32_t &u32LastMs, uint32_t u32IntervalMs);

// The watchdog restarts the ESP32 if it is not fed for k_u32WatchdogTimeoutS.
void vWatchdogBegin();
void vWatchdogFeed();

// Saves the rain total, then restarts. bFirmwareOk = false leaves new firmware
// unconfirmed, so that the ESP32 goes back to the previous version.
void vRestartStation(ERestart eReason, bool bFirmwareOk = true);

// Why the last restart happened, for the log and the /system page.
void vRecordRestartReason();
ERestart eRestartReason();
// Tells the next start why, when something else does the restart.
void vSetRestartReason(ERestart eReason);

// New firmware must be confirmed once. If it crashes, hangs or loses WiFi before
// that, the ESP32 starts the previous version again.
void vFirmwareConfirm();

#endif // STATION_H
