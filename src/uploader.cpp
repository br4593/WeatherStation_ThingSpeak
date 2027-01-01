#include "uploader.h"

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <station_logic.h>

// Both must come before ThingSpeak.h, or the library falls back to plain HTTP.
#define TS_ENABLE_SSL
#include <ThingSpeak.h>

#include "config.h"
#include "settings.h"
#include "station.h"
#include "thingspeak_ca.h"

static constexpr uint32_t k_u32SocketTimeoutS = 8;
static constexpr uint32_t k_u32HandshakeTimeoutS = 10;

static WiFiClientSecure s_oClient;
static CUploadQueue s_oQueue(0); // vUploaderBegin() sets the interval
static int s_nLastStatus = 0;
static uint32_t s_u32LastOkMs = 0;

static bool bSetField(uint32_t u32Field, float fValue) {
  return u32Field != 0 && isfinite(fValue) && ThingSpeak.setField(u32Field, fValue) == TS_OK_SUCCESS;
}

static bool bSetClimateFields() {
  const float fTemperatureC = g_stReadings.fTemperatureC;
  const float fHumidityPct = g_stReadings.fHumidityPct;
  bool bAny = bSetField(g_stSettings.u32FieldTemperature, fTemperatureC);
  bAny |= bSetField(g_stSettings.u32FieldHumidity, fHumidityPct);
  bAny |= bSetField(g_stSettings.u32FieldPressure, g_stReadings.fPressureHpa);
  bAny |= bSetField(g_stSettings.u32FieldVpd, fVapourPressureDeficit(fTemperatureC, fHumidityPct));
  if (isfinite(fTemperatureC) && isfinite(fHumidityPct)) {
    bAny |= bSetField(g_stSettings.u32FieldHeatIndex, fHeatIndexC(fTemperatureC, fHumidityPct));
  }
  return bAny;
}

static bool bSetWindFields() {
  const bool bSpeed = bSetField(g_stSettings.u32FieldWindSpeed, g_stReadings.fWindSpeedKmph);
  const bool bDirection = bSetField(g_stSettings.u32FieldWindDirection, g_stReadings.fWindDirectionDeg);
  return bSpeed || bDirection;
}

void vUploaderBegin() {
  s_oQueue.vSetMinInterval(g_stSettings.u32UploadMinS * k_u32SecondMs);
  s_oClient.setCACert(k_szThingSpeakCa);
  s_oClient.setTimeout(k_u32SocketTimeoutS);
  s_oClient.setHandshakeTimeout(k_u32HandshakeTimeoutS);
}

bool bUploadConfigured() {
  return g_stSettings.u32Channel != 0 && g_stSettings.szWriteKey[0] != '\0';
}

void vUploaderUpdate() {
  if (!bUploadConfigured() || WiFi.status() != WL_CONNECTED || !s_oQueue.bIsDue(millis())) {
    return;
  }

  ThingSpeak.begin(s_oClient); // also clears fields left over from a failed attempt
  const uint8_t u8Flags = s_oQueue.u8GetPending();
  bool bAny = bSetField(g_stSettings.u32FieldRain, g_stReadings.fRainTodayMm);
  if (u8Flags & k_u8PendingClimate) {
    bAny |= bSetClimateFields();
  }
  if (u8Flags & k_u8PendingWind) {
    bAny |= bSetWindFields();
  }
  if (!bAny) {
    s_oQueue.vOnAttempt(millis(), u8Flags, true); // every value is invalid: nothing to keep
    return;
  }

  vWatchdogFeed();
  s_nLastStatus = ThingSpeak.writeFields(g_stSettings.u32Channel, g_stSettings.szWriteKey);
  s_oClient.stop();
  vWatchdogFeed();

  const bool bSuccess = s_nLastStatus == TS_OK_SUCCESS;
  s_oQueue.vOnAttempt(millis(), u8Flags, bSuccess);
  if (bSuccess) {
    s_u32LastOkMs = millis();
    Serial.println("ThingSpeak upload done");
  } else {
    Serial.printf("ThingSpeak upload failed (%d), will retry\n", s_nLastStatus);
  }
}

void vUploadMarkClimate() { s_oQueue.vMark(k_u8PendingClimate); }
void vUploadMarkWind() { s_oQueue.vMark(k_u8PendingWind); }

int nLastUploadStatus() { return s_nLastStatus; }
uint32_t u32LastUploadOkMs() { return s_u32LastOkMs; }
