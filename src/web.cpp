#include "web.h"

#include <ElegantOTA.h>
#include <WebServer.h>

#include "config.h"
#include "local_clock.h"
#include "network.h"
#include "rain.h"
#include "settings.h"
#include "station.h"
#include "test_mode.h"
#include "uploader.h"
#include "web_auth.h"
#include "web_config.h"
#include "web_debug.h"

static WebServer s_oServer(80);

static void vAddRow(String &strHtml, const char *szName, const String &strValue) {
  strHtml += "<p>";
  strHtml += szName;
  strHtml += ": ";
  strHtml += strValue;
  strHtml += "</p>";
}

static void vAddRow(String &strHtml, const char *szName, float fValue, const char *szUnit) {
  vAddRow(strHtml, szName, isfinite(fValue) ? String(fValue, 2) + szUnit : String("no reading"));
}

static void vAddRow(String &strHtml, const char *szName, bool bError) {
  vAddRow(strHtml, szName, String(bError ? "ERROR" : "OK"));
}

static void vAddRainTotals(String &strHtml) {
  const TRainReport stRain = stRainGetReport();
  if (!stRain.bTimeKnown) {
    vAddRow(strHtml, "Rain totals", String("waiting for the time"));
    return;
  }
  const String strPeriod = String(g_stSettings.u32RainPeriodMinutes) + "-minute period";
  const struct {
    String strName;
    float fMm;
  } astRows[] = {
      {"Rain in the last hour", stRain.fLastHour},
      {"Rain in the last 24 hours", stRain.fLastDay},
      {"Rain today", stRain.fToday},
      {"Rain yesterday", stRain.fYesterday},
      {"Rain this week", stRain.fWeek},
      {"Rain last week", stRain.fLastWeek},
      {"Rain this month", stRain.fMonth},
      {"Rain last month", stRain.fLastMonth},
      {"Rain this year", stRain.fYear},
      {"Rain last year", stRain.fLastYear},
      {"Rain in this " + strPeriod, stRain.fPeriod},
      {"Rain in the previous " + strPeriod, stRain.fLastPeriod},
  };
  for (const auto &stRow : astRows) {
    vAddRow(strHtml, stRow.strName.c_str(), stRow.fMm, " mm");
  }
}

static void vHandleSensors() {
  if (!bWebAuthorized()) {
    return;
  }

  String strHtml;
  strHtml.reserve(3072);
  strHtml += "<html><head><meta http-equiv=\"refresh\" content=\"10\"></head><body>"
             "<h1>Sensor Data</h1><p><a href=\"/config\">Settings</a> | "
             "<a href=\"/debug\">Sensor test</a></p>";
  if (bTestMode()) {
    strHtml += "<p><b>Test mode is on: uploads and rain counting are paused.</b></p>";
  }
  vAddRow(strHtml, "Temperature", g_stReadings.fTemperatureC, " &deg;C");
  vAddRow(strHtml, "Humidity", g_stReadings.fHumidityPct, " %");
  vAddRow(strHtml, "Pressure", g_stReadings.fPressureHpa, " hPa");
  vAddRow(strHtml, "Wind Speed", g_stReadings.fWindSpeedKmph, " km/h");
  vAddRow(strHtml, "Wind Speed Voltage", g_stReadings.fWindSpeedVolts, " V");
  vAddRow(strHtml, "Wind Direction", g_stReadings.fWindDirectionDeg, " degrees");
  vAddRow(strHtml, "Wind Direction Voltage", g_stReadings.fWindDirectionVolts, " V");
  vAddRainTotals(strHtml);
  if (!g_stErrors.bRain) {
    vAddRow(strHtml, "Rain sensor version", strRainFirmwareVersion());
    vAddRow(strHtml, "Rain sensor working time", fRainSensorHours(), " hours");
  }
  vAddRow(strHtml, "ADS1115", g_stErrors.bAds1115);
  vAddRow(strHtml, "SHT31", g_stErrors.bSht31);
  vAddRow(strHtml, "BME280", g_stErrors.bBme280);
  vAddRow(strHtml, "Rain sensor", g_stErrors.bRain);
  vAddRow(strHtml, "Last ThingSpeak status", bUploadConfigured() ? String(nLastUploadStatus())
                              : String("channel or write key not set"));
  vAddRow(strHtml, "Last successful upload",
          u32LastUploadOkMs() == 0 ? String("none yet")
                                   : String((millis() - u32LastUploadOkMs()) / 1000) + " s ago");
  const TUploadLog &stLog = stUploadLog();
  vAddRow(strHtml, "Uploads",
          String(stLog.u32Total) + ", failed " + String(stLog.u32Failed) + ", timeouts " +
              String(stLog.u32Timeouts) + " (<a href=\"/debug#uploads\">history</a>)");
  vAddRow(strHtml, "Local time", strLocalTime());
  vAddRow(strHtml, "Uptime", String(millis() / k_u32MinuteMs) + " min");
  vAddRow(strHtml, "Last restart", String(szRestartReason()));
  vAddRow(strHtml, "Free memory", String(ESP.getFreeHeap()) + " bytes, lowest " +
                                      String(ESP.getMinFreeHeap()));
  strHtml += "</body></html>";
  s_oServer.send(200, "text/html", strHtml);
}

static void vOnOtaStart() {
  Serial.println("OTA update started");
  if (Update.isRunning()) {
    Update.abort(); // left over from an upload that was interrupted
  }
  vFirmwareConfirm(); // good enough to receive an update
  vRainSave();
}

static void vOnOtaProgress(size_t nCurrent, size_t nTotal) {
  static uint32_t s_u32LastPrintMs = 0;
  (void)nTotal;
  vWatchdogFeed(); // the whole upload runs inside one handleClient() call
  if (bIntervalElapsed(s_u32LastPrintMs, k_u32SecondMs)) {
    Serial.printf("OTA progress: %u bytes\n", static_cast<unsigned>(nCurrent));
  }
}

static void vOnOtaEnd(bool bSuccess) {
  Serial.println(bSuccess ? "OTA update finished" : "OTA update failed");
  vRainSave(); // ElegantOTA restarts the ESP32 shortly after this
}

void vWebBegin() {
  static bool s_bRegistered = false;
  if (s_bRegistered) {
    s_oServer.begin();
    return;
  }
  s_bRegistered = true;
  s_oServer.on("/", []() {
    s_oServer.send(200, "text/html",
                   "<h1>Weather station</h1><p><a href=\"/sensors\">Sensors</a></p>"
                   "<p><a href=\"/config\">Settings</a></p>"
                   "<p><a href=\"/debug\">Sensor test and calibration</a></p>"
                   "<p><a href=\"/update\">Firmware update</a></p>");
  });
  s_oServer.on("/sensors", HTTP_GET, vHandleSensors);
  vWebAuthBegin(s_oServer);
  vWebConfigBegin(s_oServer);
  vWebDebugBegin(s_oServer);

  ElegantOTA.begin(&s_oServer, g_stSettings.szWebUser, g_stSettings.szWebPassword);
  ElegantOTA.onStart(vOnOtaStart);
  ElegantOTA.onProgress(vOnOtaProgress);
  ElegantOTA.onEnd(vOnOtaEnd);
  s_oServer.begin();
}

void vWebUpdate() {
  if (bNetworkOnline()) {
    s_oServer.handleClient();
  }
  ElegantOTA.loop();
  vWebConfigUpdate();
}

void vWebStop() { s_oServer.stop(); }
