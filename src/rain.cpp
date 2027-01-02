#include "rain.h"

#include <DFRobot_RainfallSensor.h>
#include <Preferences.h>
#include <Wire.h>
#include <rain_tracker.h>

#include "config.h"
#include "history_log.h"
#include "i2c_bus.h"
#include "local_clock.h"
#include "rain_log.h"
#include "settings.h"
#include "station.h"
#include "station_mode.h"
#include "uploader.h"

static constexpr char k_szStorageName[] = "rain";
static constexpr char k_szKeyState[] = "state2";
static constexpr char k_szKeyHistory[] = "history1";
// 10 m of rain: anything above this is a corrupt read
static constexpr uint32_t k_u32CounterMax = 100000000;

static constexpr int k_nReadAttempts = 3;

static DFRobot_RainfallSensor_I2C s_oSensor(&Wire);
static CRainTracker s_oTracker;
static TRainState s_stSavedState = {};
static TRainHistory s_stSavedHistory = {};
static uint32_t s_u32Counter = 0;
static uint32_t s_u32Tips = 0;
static uint32_t s_u32TestUnits = 0;
static uint32_t s_u32TestTips = 0;
static bool s_bSampled = false;     // since the start, or since vRainResume()
static bool s_bCounterKnown = false; // s_u32Counter and s_u32Tips are from this gauge run
static bool s_bSkipNext = false;     // the next counter is where counting starts
static uint32_t s_u32LastSampleMs = 0;
static uint32_t s_u32LastSaveMs = 0;

// The driver returns 0 when a read fails, which would look like a sensor restart
// and count the rain twice. Read the register directly to see the failure.
static bool bReadRaw(uint8_t u8Register, uint32_t &u32Raw) {
  uint8_t au8Data[4];
  if (!bI2cReadRegister(k_u8AddressRain, u8Register, au8Data, sizeof(au8Data))) {
    return false;
  }
  u32Raw = 0;
  for (int i = 3; i >= 0; i--) { // lowest byte first
    u32Raw = u32Raw << 8 | au8Data[i];
  }
  return true;
}

// The sensor sends no checksum, so a value counts only when two reads in a row agree.
// A single corrupt value could otherwise double the day's total.
static bool bReadCounter(uint8_t u8Register, uint32_t &u32Counter) {
  uint32_t u32Previous = 0;
  uint32_t u32Raw = 0;
  if (!bReadRaw(u8Register, u32Previous)) {
    return false;
  }
  for (int i = 0; i < k_nReadAttempts; i++) {
    if (!bReadRaw(u8Register, u32Raw)) {
      return false;
    }
    if (u32Raw == u32Previous) {
      u32Counter = u32Raw;
      return u32Raw <= k_u32CounterMax;
    }
    u32Previous = u32Raw;
  }
  return false;
}

static float fToMm(uint32_t u32Units) {
  return u32Units / k_fRainUnitsPerMm * g_stSettings.fRainFactor;
}

static void vLoad() {
  Preferences oStorage;
  if (!oStorage.begin(k_szStorageName, true)) {
    return; // nothing saved yet
  }
  TRainState stState = {};
  const size_t nState = oStorage.getBytes(k_szKeyState, &stState, sizeof(stState));
  // An earlier version saved the same data without the two fields at the end.
  if (nState == sizeof(stState) || nState == offsetof(TRainState, u32PeriodEnd)) {
    s_oTracker.vRestore(stState);
    s_stSavedState = stState;
  }
  static TRainHistory s_stHistory; // too large for the stack
  if (oStorage.getBytes(k_szKeyHistory, &s_stHistory, sizeof(s_stHistory)) ==
      sizeof(s_stHistory)) {
    s_oTracker.vRestore(s_stHistory);
    s_stSavedHistory = s_stHistory;
  }
  oStorage.end();
}

// Writes only what changed, to spare the flash.
static void vStore() {
  const TRainState &stState = s_oTracker.stGetState();
  const TRainHistory &stHistory = s_oTracker.stGetHistory();
  const bool bState = memcmp(&stState, &s_stSavedState, sizeof(stState)) != 0;
  // The step number alone does not matter: vRestore() followed by bSetTime() clears old steps.
  const bool bHistory = memcmp(stHistory.au32Slots, s_stSavedHistory.au32Slots,
                               sizeof(stHistory.au32Slots)) != 0;
  Preferences oStorage;
  if ((!bState && !bHistory) || !oStorage.begin(k_szStorageName, false)) {
    return;
  }
  if (bState &&
      oStorage.putBytes(k_szKeyState, &stState, sizeof(stState)) == sizeof(stState)) {
    s_stSavedState = stState;
  }
  if (bHistory &&
      oStorage.putBytes(k_szKeyHistory, &stHistory, sizeof(stHistory)) == sizeof(stHistory)) {
    s_stSavedHistory = stHistory;
  }
  oStorage.end();
}

static bool bGaugeInUse() { return bMeasuring() && (u8SensorsFitted() & k_u8SensorRain) != 0; }

void vRainBegin() {
  delay(k_u32RainSettleMs); // the sensor got power together with the ESP32: let it start
  s_oTracker.vConfigure(g_stSettings.u32FirstWeekday, g_stSettings.u32RainPeriodMinutes,
                        static_cast<ERainUpload>(g_stSettings.u32RainUpload));
  vLoad();
}

// Moves a finished period to the log, from where it is uploaded with its end time.
static void vLogFinished() {
  TRainEntry stEntry;
  if (!s_oTracker.bGetFinished(stEntry)) {
    return;
  }
  // Without a working sensor or without counting, zero does not mean that it was dry.
  const bool bNoData = (g_stErrors.bRain || !bRecording()) && stEntry.u32Units == 0;
  if (g_stSettings.u32FieldRain == 0 || bNoData || oRainLog().bAppend(stEntry)) {
    s_oTracker.vOnUploaded(stEntry.u32Units);
    vStore();
  }
}

static void vAddTestCounts(uint32_t u32Counter) {
  if (s_bCounterKnown) { // not after a restart: the increase is not known then
    s_u32TestUnits += u32CounterIncrease(s_u32Counter, u32Counter);
  }
  if (!s_bCounterKnown || u32Counter != s_u32Counter) {
    s_oTracker.vSkipCounter(u32Counter);
    vStore(); // a restart during the test must not count this water
  }
}

static void vSample() {
  uint32_t u32Counter = 0;
  g_stErrors.bRain = !bGaugeInUse() || !bReadCounter(I2C_REG_CUMULATIVE_RAINFALL, u32Counter);
  s_bSampled = true;

  TLocalTime stTime;
  if (bGetLocalTime(stTime)) {
    vLogFinished(); // from before a restart
    if (s_oTracker.bSetTime(stTime)) {
      vUploadMarkRain();
      vLogFinished(); // the period may have ended during a power cut
    }
  }

  if (!g_stErrors.bRain) {
    if (s_bSkipNext) {
      s_bSkipNext = false;
      s_oTracker.vSkipCounter(u32Counter);
      vStore();
    } else if (bMaintenance()) {
      vAddTestCounts(u32Counter);
    } else {
      s_oTracker.vAddCounter(u32Counter);
    }
    s_u32Counter = u32Counter;
    vMarkMeasured(g_stReadings.oRainTime);
  }
  uint32_t u32Tips = 0;
  if (!g_stErrors.bRain && bReadCounter(I2C_REG_RAW_DATA, u32Tips)) {
    if (s_bCounterKnown) {
      s_u32TestTips += u32CounterIncrease(s_u32Tips, u32Tips);
    }
    s_u32Tips = u32Tips;
    s_bCounterKnown = true;
  }
  g_stReadings.fRainTodayMm = g_stErrors.bRain || !s_oTracker.bTimeKnown()
                                  ? NAN
                                  : fToMm(s_oTracker.stGetState().u32Today);
}

void vRainUpdate() {
  const uint32_t u32SampleMs = bMaintenance() ? k_u32RainTestSampleMs : k_u32RainSampleMs;
  if (!s_bSampled || bIntervalElapsed(s_u32LastSampleMs, u32SampleMs)) {
    vSample();
  }
  if (bIntervalElapsed(s_u32LastSaveMs, k_u32RainSaveMs)) {
    vStore();
  }
}

void vRainSave() {
  vSample();
  vStore();
}

void vRainTestBegin() {
  vRainSave();
  s_u32TestUnits = 0;
  s_u32TestTips = 0;
}

void vRainPause() { vSample(); } // marks the gauge as having no data

void vRainResume() {
  s_bSampled = false;
  s_bCounterKnown = false;
  s_bSkipNext = true; // the gauge has power all the time, so it went on counting
  vSample();
}

bool bRainChecked() { return s_bSampled; }

TRainTest stRainGetTest() {
  return {s_u32Counter, s_u32Tips, s_u32TestTips, s_u32TestUnits / k_fRainUnitsPerMm};
}

bool bRainGetUpload(float &fMm, uint32_t &u32Units) {
  if (g_stErrors.bRain || !s_oTracker.bGetUpload(u32Units)) {
    return false;
  }
  fMm = fToMm(u32Units);
  return true;
}

void vRainOnUploaded(uint32_t u32Units) {
  s_oTracker.vOnUploaded(u32Units);
  if (u32Units != 0 && g_stSettings.u32RainUpload != static_cast<uint32_t>(ERainUpload::Today)) {
    vStore(); // a power cut must not make the station send this rain again
  }
}

void vRainSetMonthTotal(float fMm, float fFactor) {
  s_oTracker.vSetMonthTotal(static_cast<uint32_t>(lroundf(fMm / fFactor * k_fRainUnitsPerMm)));
}

void vRainSetYearTotal(float fMm, float fFactor) {
  s_oTracker.vSetYearTotal(static_cast<uint32_t>(lroundf(fMm / fFactor * k_fRainUnitsPerMm)));
}

// Saves at once, so that a power cut does not bring the old totals back.
static const char *szStoreReset() {
  vStore();
  const bool bStored =
      memcmp(&s_oTracker.stGetState(), &s_stSavedState, sizeof(s_stSavedState)) == 0 &&
      memcmp(s_oTracker.stGetHistory().au32Slots, s_stSavedHistory.au32Slots,
             sizeof(s_stSavedHistory.au32Slots)) == 0;
  return bStored ? nullptr : "The totals are reset, but could not be stored. Please try again.";
}

const char *szRainResetToday() {
  vSample(); // what fell until now belongs to the old totals
  TLocalTime stTime;
  if (!bGetLocalTime(stTime) || !s_oTracker.bResetToday(stTime)) {
    return "The station does not know the time yet, so it cannot tell which rain is today's.";
  }
  vHistoryLogClearRain(stTime.u32Epoch - stTime.u32MinuteOfDay * 60);
  return szStoreReset();
}

const char *szRainResetAll() {
  vSample();
  s_oTracker.vResetAll();
  vHistoryLogClearRain(0);
  const bool bCleared = oRainLog().bClear();
  const char *szProblem = szStoreReset();
  return szProblem != nullptr ? szProblem
         : bCleared           ? nullptr
                              : "The totals are reset, but some rain still waits for its upload.";
}

TRainReport stRainGetReport() {
  const TRainState &stState = s_oTracker.stGetState();
  TRainReport stReport;
  stReport.bTimeKnown = s_oTracker.bTimeKnown();
  stReport.fLastHour = fToMm(s_oTracker.u32GetLastMinutes(60));
  stReport.fLastDay = fToMm(s_oTracker.u32GetLastMinutes(24 * 60));
  stReport.fToday = fToMm(stState.u32Today);
  stReport.fYesterday = fToMm(stState.u32Yesterday);
  stReport.fWeek = fToMm(stState.u32Week);
  stReport.fLastWeek = fToMm(stState.u32LastWeek);
  stReport.fMonth = fToMm(stState.u32Month);
  stReport.fLastMonth = fToMm(stState.u32LastMonth);
  stReport.fYear = fToMm(stState.u32Year);
  stReport.fLastYear = fToMm(stState.u32LastYear);
  stReport.fPeriod = fToMm(stState.u32Period);
  stReport.fLastPeriod = fToMm(stState.u32LastPeriod);
  return stReport;
}

float fRainInStep(uint32_t u32Step) {
  return fToMm(s_oTracker.u32GetSlot(u32Step * 2) + s_oTracker.u32GetSlot(u32Step * 2 + 1));
}

String strRainFirmwareVersion() { return s_oSensor.getFirmwareVersion(); }
float fRainSensorHours() { return s_oSensor.getSensorWorkingTime(); }
