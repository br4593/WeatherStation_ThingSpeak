#ifndef RAIN_H
#define RAIN_H

#include <Arduino.h>

// Rain totals by hour, day, week, month and year. They are stored in flash, so
// restarts do not lose them.
void vRainBegin();
void vRainUpdate(); // also called while the setup portal is open
void vRainSave(); // takes a last sample first

// Maintenance: water counts here, but not in the totals. Starts from zero on every call.
void vRainTestBegin();
// While the station is off. The time goes on, so the totals still change at midnight.
void vRainPause();
void vRainResume(); // rain that fell since vRainPause() is not counted
bool bRainChecked();  // the gauge was read at least once since the start, or is not fitted

struct TRainTest {
  uint32_t u32Counter; // the sensor's own values, since it started
  uint32_t u32Tips;
  uint32_t u32TestTips; // since vRainTestBegin()
  float fTestSensorMm;  // without the rain multiplier
};
TRainTest stRainGetTest();

// For ThingSpeak. Returns false when there is nothing to send. Pass u32Units to
// vRainOnUploaded() after ThingSpeak confirmed the upload.
bool bRainGetUpload(float &fMm, uint32_t &u32Units);
void vRainOnUploaded(uint32_t u32Units);

// Corrects a total, for example with rain measured before the station was installed.
// fFactor is the rain multiplier that will be in use afterwards.
void vRainSetMonthTotal(float fMm, float fFactor);
void vRainSetYearTotal(float fMm, float fFactor);

// Removes measured rain for good. Both return nullptr, or a text that tells what went wrong.
const char *szRainResetToday(); // also from this week, month and year
const char *szRainResetAll();   // every total, and what waits for its upload

// For the web pages, in mm
struct TRainReport {
  bool bTimeKnown; // the totals wait until the time is known
  float fLastHour;
  float fLastDay;
  float fToday;
  float fYesterday;
  float fWeek;
  float fLastWeek;
  float fMonth;
  float fLastMonth;
  float fYear;
  float fLastYear;
  float fPeriod;
  float fLastPeriod;
};
TRainReport stRainGetReport();
float fRainInStep(uint32_t u32Step); // mm in a 10-minute step since 1970, for the history
String strRainFirmwareVersion();
float fRainSensorHours();

#endif // RAIN_H
