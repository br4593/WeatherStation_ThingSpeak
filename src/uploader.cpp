#include "uploader.h"

#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <station_logic.h>

// Both must come before ThingSpeak.h, or the library falls back to plain HTTP.
#define TS_ENABLE_SSL
#include <ThingSpeak.h>

#include "config.h"
#include "local_clock.h"
#include "network.h"
#include "rain.h"
#include "rain_log.h"
#include "settings.h"
#include "station.h"
#include "station_mode.h"
#include "thingspeak_ca.h"

static constexpr uint32_t k_u32SocketTimeoutS = 8;
static constexpr uint32_t k_u32HandshakeTimeoutS = 10;

static WiFiClientSecure s_oClient;
static CUploadQueue s_oQueue(0); // vUploaderBegin() sets the interval
static CUploadQueue s_oLogQueue(0);
static int s_nLastStatus = 0;
static int s_nLastLogStatus = 0;
static bool s_bRequested = false;
static bool s_bLastWasLog = false;
static uint32_t s_u32LastRequestMs = 0;
static uint32_t s_u32StartMs = 0;
RTC_NOINIT_ATTR static TUploadLog s_stLog;
static uint32_t s_u32LastOkMs = 0;
static uint32_t s_u32LastReplyMs = 0;

static bool bSetField(uint32_t u32Field, float fValue) {
  return u32Field != 0 && isfinite(fValue) &&
         ThingSpeak.setField(u32Field, fValue) == TS_OK_SUCCESS;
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
  const bool bDirection =
      bSetField(g_stSettings.u32FieldWindDirection, g_stReadings.fWindDirectionDeg);
  return bSpeed || bDirection;
}

void vUploaderBegin() {
  vUploadLogBegin(s_stLog);
  s_oQueue.vSetMinInterval(g_stSettings.u32UploadMinS * k_u32SecondMs);
  s_oLogQueue.vSetMinInterval(g_stSettings.u32UploadMinS * k_u32SecondMs);
  s_oClient.setCACert(k_szThingSpeakCa);
  s_oClient.setTimeout(k_u32SocketTimeoutS);
  s_oClient.setHandshakeTimeout(k_u32HandshakeTimeoutS);
}

bool bUploadConfigured() {
  return g_stSettings.u32Channel != 0 && g_stSettings.szWriteKey[0] != '\0';
}

static void vBeforeRequest(bool bLog) {
  TLocalTime stTime;
  vWatchdogFeed();
  vUploadLogStart(s_stLog, bGetLocalTime(stTime) ? stTime.u32Epoch : 0, bLog);
  s_u32StartMs = millis();
}

static void vAfterRequest(bool bLog, int nStatus, EUploadResult eResult) {
  vWatchdogFeed();
  vUploadLogFinish(s_stLog, millis() - s_u32StartMs, nStatus, eResult);
  s_bRequested = true;
  s_bLastWasLog = bLog;
  s_u32LastRequestMs = millis();
  // A refused upload is still a reply. Without any reply for hours, the network code
  // itself may be stuck although WiFi looks connected.
  if (eResult == EUploadResult::Ok || eResult == EUploadResult::Refused) {
    s_u32LastReplyMs = millis();
  } else if (millis() - s_u32LastReplyMs >= k_u32NoReplyRestartMs) {
    vRestartStation("no reply from ThingSpeak for 2 hours");
  }
}

static EUploadResult eLogResult(int nStatus) {
  if (nStatus > 0) {
    return nStatus >= 200 && nStatus < 300 ? EUploadResult::Ok : EUploadResult::Refused;
  }
  switch (nStatus) {
  case HTTPC_ERROR_CONNECTION_REFUSED: return EUploadResult::NoConnection;
  case HTTPC_ERROR_READ_TIMEOUT: return EUploadResult::Timeout;
  default: return EUploadResult::NoReply;
  }
}

static EUploadResult eReadingsResult(int nStatus) {
  switch (nStatus) {
  case TS_OK_SUCCESS: return EUploadResult::Ok;
  case TS_ERR_NOT_INSERTED: return EUploadResult::Refused;
  case TS_ERR_CONNECT_FAILED: return EUploadResult::NoConnection;
  case TS_ERR_TIMEOUT: return EUploadResult::Timeout;
  default: return nStatus > 0 ? EUploadResult::Refused : EUploadResult::NoReply;
  }
}

// Sends the oldest block of the rain log with the end times of its periods. Sending it
// again after a lost reply is harmless: ThingSpeak rejects a time that it already has.
static void vSendLog() {
  static TRainEntry s_astEntries[CRainQueue::k_nBlockEntries]; // too large for the stack
  const size_t nEntries = oRainLog().nPeek(s_astEntries);
  if (nEntries == 0) {
    s_oLogQueue.vOnAttempt(millis(), k_u8PendingRain, true);
    return;
  }

  String strBody;
  strBody.reserve(80 + nEntries * 72);
  strBody += "{\"write_api_key\":\"";
  strBody += g_stSettings.szWriteKey;
  strBody += "\",\"updates\":[";
  for (size_t i = 0; i < nEntries; i++) {
    char szEntry[96];
    nRainEntryToJson(s_astEntries[i], g_stSettings.u32FieldRain, g_stSettings.fRainFactor, szEntry,
                     sizeof(szEntry));
    strBody += i > 0 ? "," : "";
    strBody += szEntry;
  }
  strBody += "]}";

  char szUrl[80];
  snprintf(szUrl, sizeof(szUrl), "https://api.thingspeak.com/channels/%lu/bulk_update.json",
           static_cast<unsigned long>(g_stSettings.u32Channel));
  vBeforeRequest(true);
  HTTPClient oHttp;
  oHttp.setReuse(false);
  oHttp.setConnectTimeout(k_u32SocketTimeoutS * k_u32SecondMs);
  oHttp.setTimeout(k_u32SocketTimeoutS * k_u32SecondMs);
  s_nLastLogStatus = HTTPC_ERROR_CONNECTION_REFUSED;
  if (oHttp.begin(s_oClient, szUrl)) {
    oHttp.addHeader("Content-Type", "application/json");
    s_nLastLogStatus = oHttp.POST(strBody);
    oHttp.end();
  }
  s_oClient.stop();

  const EUploadResult eResult = eLogResult(s_nLastLogStatus);
  Serial.printf("Rain upload, %u entries: %d\n", static_cast<unsigned>(nEntries),
                s_nLastLogStatus);
  const bool bSuccess = eResult == EUploadResult::Ok && oRainLog().bRemoveOldest();
  s_oLogQueue.vOnAttempt(millis(), k_u8PendingRain, bSuccess);
  vAfterRequest(true, s_nLastLogStatus, eResult);
}

static void vSendReadings() {
  ThingSpeak.begin(s_oClient); // also clears fields left over from a failed attempt
  const uint8_t u8Flags = s_oQueue.u8GetPending();
  float fRainMm = NAN;
  uint32_t u32RainUnits = 0;
  const bool bRain = bRainGetUpload(fRainMm, u32RainUnits);
  bool bAny = bRain && bSetField(g_stSettings.u32FieldRain, fRainMm);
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

  vBeforeRequest(false);
  s_nLastStatus = ThingSpeak.writeFields(g_stSettings.u32Channel, g_stSettings.szWriteKey);
  s_oClient.stop();

  const bool bSuccess = s_nLastStatus == TS_OK_SUCCESS;
  s_oQueue.vOnAttempt(millis(), u8Flags, bSuccess);
  if (bSuccess) {
    s_u32LastOkMs = millis();
    if (bRain) {
      vRainOnUploaded(u32RainUnits);
    }
    Serial.println("ThingSpeak upload done");
  } else {
    Serial.printf("ThingSpeak upload failed (%d), will retry\n", s_nLastStatus);
  }

  vAfterRequest(false, s_nLastStatus, eReadingsResult(s_nLastStatus));
}

void vUploaderUpdate() {
  if (!bNetworkOnline() || !bRecording()) {
    s_u32LastReplyMs = millis(); // time offline or paused is not a ThingSpeak timeout
    return;
  }
  if (!bUploadConfigured() || WiFi.status() != WL_CONNECTED ||
      (s_bRequested && millis() - s_u32LastRequestMs < k_u32RequestGapMs)) {
    return;
  }
  const bool bPerPeriod =
      g_stSettings.u32RainUpload == static_cast<uint32_t>(ERainUpload::PerPeriod);
  if (bPerPeriod && g_stSettings.u32FieldRain != 0 && oRainLog().u32GetCount() > 0) {
    s_oLogQueue.vMark(k_u8PendingRain);
  }
  TLocalTime stTime;
  const bool bKeepFree = bPerPeriod && bGetLocalTime(stTime) &&
                         bNearPeriodEnd(stTime, g_stSettings.u32RainPeriodMinutes);
  // Take turns, so that neither can hold up the other.
  const bool bReadingsDue = !bKeepFree && s_oQueue.bIsDue(millis());
  if (s_oLogQueue.bIsDue(millis()) && !(bReadingsDue && s_bLastWasLog)) {
    vSendLog();
  } else if (bReadingsDue) {
    vSendReadings();
  }
}

void vUploadMarkClimate() { s_oQueue.vMark(k_u8PendingClimate); }
void vUploadMarkWind() { s_oQueue.vMark(k_u8PendingWind); }
void vUploadMarkRain() { s_oQueue.vMark(k_u8PendingRain); }

const TUploadLog &stUploadLog() { return s_stLog; }
int nLastUploadStatus() { return s_nLastStatus; }
int nLastLogStatus() { return s_nLastLogStatus; }
uint32_t u32LastUploadOkMs() { return s_u32LastOkMs; }
