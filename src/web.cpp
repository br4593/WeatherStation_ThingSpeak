#include "web.h"

#include <ElegantOTA.h>
#include <WebServer.h>

#include "config.h"
#include "local_clock.h"
#include "rain.h"
#include "settings.h"
#include "station.h"
#include "uploader.h"
#include "web_config.h"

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

static void vHandleSensors() {
  if (!s_oServer.authenticate(g_stSettings.szWebUser, g_stSettings.szWebPassword)) {
    s_oServer.requestAuthentication();
    return;
  }

  String strHtml;
  strHtml.reserve(2048);
  strHtml += "<html><head><meta http-equiv=\"refresh\" content=\"10\"></head><body>"
             "<h1>Sensor Data</h1><p><a href=\"/config\">Settings</a></p>";
  vAddRow(strHtml, "Temperature", g_stReadings.fTemperatureC, " &deg;C");
  vAddRow(strHtml, "Humidity", g_stReadings.fHumidityPct, " %");
  vAddRow(strHtml, "Pressure", g_stReadings.fPressureHpa, " hPa");
  vAddRow(strHtml, "Wind Speed", g_stReadings.fWindSpeedKmph, " km/h");
  vAddRow(strHtml, "Wind Speed Voltage", g_stReadings.fWindSpeedVolts, " V");
  vAddRow(strHtml, "Wind Direction", g_stReadings.fWindDirectionDeg, " degrees");
  vAddRow(strHtml, "Wind Direction Voltage", g_stReadings.fWindDirectionVolts, " V");
  vAddRow(strHtml, "Rain today", g_stReadings.fRainTodayMm, " mm");
  if (!g_stErrors.bRain) {
    vAddRow(strHtml, "Rain in the last hour", fRainLastHourMm(), " mm");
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
  vAddRow(strHtml, "Local time", strLocalTime());
  vAddRow(strHtml, "Uptime", String(millis() / k_u32MinuteMs) + " min");
  vAddRow(strHtml, "Free memory", String(ESP.getFreeHeap()) + " bytes, lowest " +
                                      String(ESP.getMinFreeHeap()));
  strHtml += "</body></html>";
  s_oServer.send(200, "text/html", strHtml);
}

static void vOnOtaStart() {
  Serial.println("OTA update started");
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
  s_oServer.on("/", []() {
    s_oServer.send(200, "text/html",
                   "<h1>Weather station</h1><p><a href=\"/sensors\">Sensors</a></p>"
                   "<p><a href=\"/config\">Settings</a></p>"
                   "<p><a href=\"/update\">Firmware update</a></p>");
  });
  s_oServer.on("/sensors", HTTP_GET, vHandleSensors);
  vWebConfigBegin(s_oServer);

  ElegantOTA.begin(&s_oServer, g_stSettings.szWebUser, g_stSettings.szWebPassword);
  ElegantOTA.onStart(vOnOtaStart);
  ElegantOTA.onProgress(vOnOtaProgress);
  ElegantOTA.onEnd(vOnOtaEnd);
  s_oServer.begin();
}

void vWebUpdate() {
  s_oServer.handleClient();
  ElegantOTA.loop();
  vWebConfigUpdate();
}

void vWebStop() { s_oServer.stop(); }
