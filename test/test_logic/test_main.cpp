#include <algorithm>
#include <api_text.h>
#include <calibration.h>
#include <health_log.h>
#include <history.h>
#include <i2c_devices.h>
#include <initializer_list>
#include <map>
#include <jump_filter.h>
#include <measure_time.h>
#include <math.h>
#include <rain_queue.h>
#include <rain_tracker.h>
#include <json_text.h>
#include <session.h>
#include <settings_schema.h>
#include <station_logic.h>
#include <station_state.h>
#include <stdio.h>
#include <string.h>
#include <unity.h>
#include <upload_log.h>
#include <vector>
#include <wifi_signal.h>

void setUp() {}
void tearDown() {}

static void test_wind_speed_follows_datasheet() {
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, fVoltsToWindSpeedKmph(0.0f, 0.0f, 5.0f, 30.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 21.6f, fVoltsToWindSpeedKmph(1.0f, 0.0f, 5.0f, 30.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 54.0f, fVoltsToWindSpeedKmph(2.5f, 0.0f, 5.0f, 30.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 108.0f, fVoltsToWindSpeedKmph(5.0f, 0.0f, 5.0f, 30.0f));
}

static void test_wind_speed_is_clamped() {
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, fVoltsToWindSpeedKmph(-0.1f, 0.0f, 5.0f, 30.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 108.0f, fVoltsToWindSpeedKmph(5.4f, 0.0f, 5.0f, 30.0f));
}

static void test_direction_matches_table_with_noise() {
  const float afVolts[] = {0.0f, 0.7143f, 1.4286f, 2.1429f, 2.8571f, 3.5714f, 4.2857f, 5.0f};
  for (int i = 0; i < 8; i++) {
    for (float fNoise : {-0.2f, 0.0f, 0.2f}) {
      int nDegrees = -1;
      TEST_ASSERT_TRUE(bVoltsToWindDirection(afVolts[i] + fNoise, 5.0f, nDegrees));
      TEST_ASSERT_EQUAL_INT(i * 45, nDegrees);
    }
  }
}

static void test_direction_rejects_out_of_range() {
  int nDegrees = 7;
  TEST_ASSERT_FALSE(bVoltsToWindDirection(-1.0f, 5.0f, nDegrees));
  TEST_ASSERT_FALSE(bVoltsToWindDirection(6.0f, 5.0f, nDegrees));
  TEST_ASSERT_FALSE(bVoltsToWindDirection(NAN, 5.0f, nDegrees));
  TEST_ASSERT_EQUAL_INT(7, nDegrees);
}

static void test_direction_average_wraps_north() {
  CDirectionAverager oAverager;
  float fDegrees = -1.0f;
  oAverager.vAdd(0);
  oAverager.vAdd(315);
  TEST_ASSERT_TRUE(oAverager.bTakeAverage(fDegrees));
  TEST_ASSERT_FLOAT_WITHIN(0.1f, 337.5f, fDegrees);
  oAverager.vAdd(45);
  oAverager.vAdd(315);
  TEST_ASSERT_TRUE(oAverager.bTakeAverage(fDegrees));
  TEST_ASSERT_FLOAT_WITHIN(0.1f, 0.0f, fDegrees);
}

static void test_averages_without_data() {
  CDirectionAverager oDirection;
  CMeanAverager oMean;
  float fValue = 42.0f;
  TEST_ASSERT_FALSE(oDirection.bTakeAverage(fValue));
  TEST_ASSERT_FALSE(oMean.bTakeAverage(fValue));
  oDirection.vAdd(90);
  oDirection.vAdd(270);
  TEST_ASSERT_FALSE(oDirection.bTakeAverage(fValue));
  TEST_ASSERT_EQUAL_FLOAT(42.0f, fValue);
}

static void test_mean_resets_after_take() {
  CMeanAverager oMean;
  float fValue = 0.0f;
  oMean.vAdd(10);
  oMean.vAdd(20);
  TEST_ASSERT_TRUE(oMean.bTakeAverage(fValue));
  TEST_ASSERT_EQUAL_FLOAT(15.0f, fValue);
  oMean.vAdd(4);
  TEST_ASSERT_TRUE(oMean.bTakeAverage(fValue));
  TEST_ASSERT_EQUAL_FLOAT(4.0f, fValue);
}

static void test_vpd() {
  TEST_ASSERT_FLOAT_WITHIN(0.03f, 1.58f, fVapourPressureDeficit(25.0f, 50.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, fVapourPressureDeficit(25.0f, 100.0f));
}

static void test_heat_index() {
  TEST_ASSERT_EQUAL_FLOAT(20.0f, fHeatIndexC(20.0f, 90.0f));
  TEST_ASSERT_EQUAL_FLOAT(35.0f, fHeatIndexC(35.0f, 20.0f));
  // US weather service table: 90 F at 70 % feels like 105-106 F.
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 41.0f, fHeatIndexC(32.222f, 70.0f));
}

// Local time that is 2 hours ahead of UTC.
static TLocalTime stAt(int nYear, int nMonth, int nDay, int nHour = 12, int nMinute = 0) {
  TLocalTime stTime = {nYear, nMonth, nDay, static_cast<uint32_t>(nHour * 60 + nMinute), 0};
  stTime.u32Epoch = static_cast<uint32_t>(n32DayNumber(nYear, nMonth, nDay)) * 86400u +
                    stTime.u32MinuteOfDay * 60u - 7200u;
  return stTime;
}

static void test_rain_counts_sensor_restart() {
  CRainTracker oRain;
  oRain.bSetTime(stAt(2027, 1, 1));
  oRain.vAddCounter(10000);
  oRain.vAddCounter(30000);
  oRain.vAddCounter(5000); // the sensor restarted from zero
  TEST_ASSERT_EQUAL_UINT32(35000, oRain.stGetState().u32Today);
}

static void test_rain_survives_restart() {
  CRainTracker oBefore;
  oBefore.bSetTime(stAt(2027, 1, 1, 12));
  oBefore.vAddCounter(20000);
  CRainTracker oAfter;
  oAfter.vRestore(oBefore.stGetState());
  oAfter.vRestore(oBefore.stGetHistory());
  oAfter.vAddCounter(25000); // the sensor kept its power, and the time is not known yet
  TEST_ASSERT_EQUAL_UINT32(20000, oAfter.stGetState().u32Today);
  oAfter.bSetTime(stAt(2027, 1, 1, 12, 20));
  TEST_ASSERT_EQUAL_UINT32(25000, oAfter.stGetState().u32Today);
  TEST_ASSERT_EQUAL_UINT32(25000, oAfter.u32GetLastMinutes(60));
  TEST_ASSERT_EQUAL_UINT32(5000, oAfter.u32GetLastMinutes(10));
}

static void test_rain_after_long_power_cut() {
  CRainTracker oRain;
  oRain.bSetTime(stAt(2027, 1, 10));
  oRain.vAddCounter(10000);
  oRain.bSetTime(stAt(2027, 3, 20)); // off for more than a month
  const TRainState &stState = oRain.stGetState();
  TEST_ASSERT_EQUAL_UINT32(0, stState.u32Yesterday);
  TEST_ASSERT_EQUAL_UINT32(0, stState.u32LastWeek);
  TEST_ASSERT_EQUAL_UINT32(0, stState.u32LastMonth);
  TEST_ASSERT_EQUAL_UINT32(10000, stState.u32Year);
  TEST_ASSERT_EQUAL_UINT32(0, oRain.u32GetLastMinutes(1440));
}

static void test_rain_ignores_small_steps_back() {
  CRainTracker oRain;
  oRain.bSetTime(stAt(2027, 1, 2, 0, 30));
  oRain.vAddCounter(10000);
  TEST_ASSERT_FALSE(oRain.bSetTime(stAt(2027, 1, 1, 23, 30))); // other timezone
  TEST_ASSERT_FALSE(oRain.bSetTime(stAt(2027, 1, 2, 0, 30)));
  TEST_ASSERT_EQUAL_UINT32(10000, oRain.stGetState().u32Today);
  TEST_ASSERT_EQUAL_UINT32(0, oRain.stGetState().u32Yesterday);
}

static void test_day_number() {
  TEST_ASSERT_EQUAL_INT32(0, n32DayNumber(1970, 1, 1));
  TEST_ASSERT_EQUAL_INT32(20819, n32DayNumber(2027, 1, 1));
  TEST_ASSERT_EQUAL_INT32(1, n32DayNumber(2028, 3, 1) - n32DayNumber(2028, 2, 29));
  TEST_ASSERT_EQUAL_INT32(1, n32DayNumber(2027, 3, 1) - n32DayNumber(2027, 2, 28));
}

// Three years of random rain, compared with totals that are added up independently.
static void test_rain_three_year_simulation() {
  static const int anDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  for (int nFirstWeekday = 0; nFirstWeekday < 2; nFirstWeekday++) {
    CRainTracker oRain;
    oRain.vConfigure(nFirstWeekday, 60, ERainUpload::Today);
    uint32_t u32Random = 1, u32Counter = 0;
    uint32_t u32Day = 0, u32Week = 0, u32Month = 0, u32Year = 0;
    uint32_t u32OldDay = 0, u32OldWeek = 0, u32OldMonth = 0, u32OldYear = 0;
    uint32_t au32Hours[24] = {};
    int nWeekday = 5; // 2027-01-01 is a Friday
    for (int nYear = 2027; nYear < 2030; nYear++) {
      u32OldYear = u32Year;
      u32Year = 0;
      for (int nMonth = 1; nMonth <= 12; nMonth++) {
        u32OldMonth = u32Month;
        u32Month = 0;
        const int nDays = anDays[nMonth - 1] + (nMonth == 2 && nYear == 2028);
        for (int nDay = 1; nDay <= nDays; nDay++, nWeekday = (nWeekday + 1) % 7) {
          u32OldDay = u32Day;
          u32Day = 0;
          if (nWeekday == nFirstWeekday) {
            u32OldWeek = u32Week;
            u32Week = 0;
          }
          for (int nHour = 0; nHour < 24; nHour++) {
            u32Random = u32Random * 1103515245u + 12345u;
            const uint32_t u32Units = (u32Random >> 16) % 5 == 0 ? 2794 * (u32Random >> 28) : 0;
            oRain.bSetTime(stAt(nYear, nMonth, nDay, nHour));
            if ((u32Random >> 20) % 97 == 0) {
              u32Counter = 0; // sensor and station restart
              oRain.vAddCounter(0);
              CRainTracker oNew;
              oNew.vConfigure(nFirstWeekday, 60, ERainUpload::Today);
              oNew.vRestore(oRain.stGetState());
              oNew.vRestore(oRain.stGetHistory());
              oRain = oNew;
              oRain.bSetTime(stAt(nYear, nMonth, nDay, nHour));
            }
            u32Counter += u32Units;
            oRain.vAddCounter(u32Counter);
            u32Day += u32Units;
            u32Week += u32Units;
            u32Month += u32Units;
            u32Year += u32Units;
            au32Hours[nHour] = u32Units;
            uint32_t u32Last24 = 0;
            for (uint32_t u32Hour : au32Hours) {
              u32Last24 += u32Hour;
            }
            const TRainState &stState = oRain.stGetState();
            TEST_ASSERT_EQUAL_UINT32(u32Day, stState.u32Today);
            TEST_ASSERT_EQUAL_UINT32(u32Week, stState.u32Week);
            TEST_ASSERT_EQUAL_UINT32(u32Month, stState.u32Month);
            TEST_ASSERT_EQUAL_UINT32(u32Year, stState.u32Year);
            TEST_ASSERT_EQUAL_UINT32(u32OldDay, stState.u32Yesterday);
            TEST_ASSERT_EQUAL_UINT32(u32OldWeek, stState.u32LastWeek);
            TEST_ASSERT_EQUAL_UINT32(u32OldMonth, stState.u32LastMonth);
            TEST_ASSERT_EQUAL_UINT32(u32OldYear, stState.u32LastYear);
            TEST_ASSERT_EQUAL_UINT32(u32Units, stState.u32Period);
            TEST_ASSERT_EQUAL_UINT32(u32Units, oRain.u32GetLastMinutes(60));
            TEST_ASSERT_EQUAL_UINT32(u32Last24, oRain.u32GetLastMinutes(1440));
          }
        }
      }
    }
  }
}

// Whatever fails or restarts, the uploaded values must add up to the rain that fell.
static void test_rain_uploads_add_up() {
  for (ERainUpload eMode : {ERainUpload::SinceLastUpload, ERainUpload::PerPeriod}) {
    CRainTracker oRain;
    oRain.vConfigure(0, 30, eMode);
    uint32_t u32Random = 7, u32Counter = 0, u32Sent = 0, u32Value = 0;
    int nUploads = 0;
    for (int nMinute = 0; nMinute < 2880; nMinute++) {
      u32Random = u32Random * 1103515245u + 12345u;
      const int nOfDay = nMinute % 1440;
      oRain.bSetTime(stAt(2027, 1, 1 + nMinute / 1440, nOfDay / 60, nOfDay % 60));
      if (nMinute < 2800) {
        u32Counter += (u32Random >> 16) % 3 == 0 ? 2794 : 0;
      }
      oRain.vAddCounter(u32Counter);
      if (nMinute % 200 == 0) {
        CRainTracker oNew;
        oNew.vConfigure(0, 30, eMode);
        oNew.vRestore(oRain.stGetState());
        oRain = oNew;
      }
      TRainEntry stEntry = {};
      const bool bPeriod = oRain.bGetFinished(stEntry);
      if (bPeriod) {
        u32Value = stEntry.u32Units;
      }
      if ((bPeriod || oRain.bGetUpload(u32Value)) &&
          ((u32Random >> 24) % 2 == 0 || nMinute > 2860)) {
        u32Sent += u32Value;
        oRain.vOnUploaded(u32Value);
        nUploads++;
      }
    }
    TEST_ASSERT_EQUAL_UINT32(u32Counter, u32Sent);
    if (eMode == ERainUpload::PerPeriod) {
      TEST_ASSERT_TRUE(nUploads <= 95); // at most once per period
    }
  }
}

static void test_rain_today_upload_waits_for_time() {
  CRainTracker oRain;
  uint32_t u32Value = 0;
  oRain.vAddCounter(2794);
  TEST_ASSERT_FALSE(oRain.bGetUpload(u32Value));
  oRain.bSetTime(stAt(2027, 1, 1));
  TEST_ASSERT_TRUE(oRain.bGetUpload(u32Value));
  TEST_ASSERT_EQUAL_UINT32(2794, u32Value);
  oRain.vOnUploaded(u32Value); // a running total stays
  TEST_ASSERT_TRUE(oRain.bGetUpload(u32Value));
  TEST_ASSERT_EQUAL_UINT32(2794, u32Value);
}

static void test_upload_keeps_data_until_success() {
  CUploadQueue oQueue(25000);
  TEST_ASSERT_FALSE(oQueue.bIsDue(0));
  oQueue.vMark(k_u8PendingWind | k_u8PendingClimate);
  TEST_ASSERT_TRUE(oQueue.bIsDue(0));
  oQueue.vOnAttempt(1000, oQueue.u8GetPending(), false);
  TEST_ASSERT_FALSE(oQueue.bIsDue(25999));
  TEST_ASSERT_TRUE(oQueue.bIsDue(26000));
  oQueue.vOnAttempt(26000, k_u8PendingWind, true);
  TEST_ASSERT_EQUAL_UINT8(k_u8PendingClimate, oQueue.u8GetPending());
  oQueue.vOnAttempt(60000, k_u8PendingClimate, true);
  TEST_ASSERT_FALSE(oQueue.bIsDue(100000));
}

static void test_upload_timer_survives_rollover() {
  CUploadQueue oQueue(25000);
  oQueue.vMark(k_u8PendingWind);
  oQueue.vOnAttempt(0xFFFFF000u, k_u8PendingWind, false);
  TEST_ASSERT_FALSE(oQueue.bIsDue(100));
  TEST_ASSERT_TRUE(oQueue.bIsDue(25000));
}

static const TSettingInfo &stFind(const char *szKey) {
  const TSettingInfo *pstInfo = pstFindSetting(szKey);
  TEST_ASSERT_NOT_NULL_MESSAGE(pstInfo, szKey);
  return *pstInfo;
}

static void test_wind_calibration() {
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, fVoltsToWindSpeedKmph(1.0f, 1.0f, 5.0f, 30.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 54.0f, fVoltsToWindSpeedKmph(3.0f, 1.0f, 5.0f, 30.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 10.0f, fWrapDegrees(350.0f + 20.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 350.0f, fWrapDegrees(10.0f - 380.0f));
}

static void test_settings_table_is_consistent() {
  const TSettings stDefault;
  TEST_ASSERT_NULL(szSettingsConflict(stDefault));
  for (size_t i = 0; i < k_nSettingCount; i++) {
    const TSettingInfo &stInfo = k_astSettings[i];
    TEST_ASSERT_TRUE_MESSAGE(strlen(stInfo.szKey) <= 15, stInfo.szKey); // flash storage limit
    for (size_t j = 0; j < i; j++) {
      TEST_ASSERT_TRUE_MESSAGE(strcmp(stInfo.szKey, k_astSettings[j].szKey) != 0, stInfo.szKey);
      TEST_ASSERT_TRUE_MESSAGE(stInfo.nOffset != k_astSettings[j].nOffset, stInfo.szKey);
    }
    if (stInfo.eType == ESettingType::Text || stInfo.eType == ESettingType::Secret) {
      TEST_ASSERT_TRUE_MESSAGE(stInfo.dMax < k_nSettingTextMax, stInfo.szKey);
      continue;
    }
    // Every numeric default must pass its own validation and survive a round trip.
    char szBefore[k_nSettingTextMax];
    char szAfter[k_nSettingTextMax];
    TSettings stCopy;
    vSettingToText(stInfo, stDefault, szBefore, sizeof(szBefore));
    TEST_ASSERT_TRUE_MESSAGE(bSettingFromText(stInfo, szBefore, stCopy), stInfo.szKey);
    vSettingToText(stInfo, stCopy, szAfter, sizeof(szAfter));
    TEST_ASSERT_EQUAL_STRING(szBefore, szAfter);
  }
}

static void test_settings_reject_bad_numbers() {
  TSettings stSettings;
  for (const char *szBad : {"", " ", "-1", "9", "2x", "abc", "99999999999999999999"}) {
    TEST_ASSERT_FALSE_MESSAGE(bSettingFromText(stFind("f_rain"), szBad, stSettings), szBad);
  }
  for (const char *szBad : {"", "nan", "inf", "1,5", "21", "-21"}) {
    TEST_ASSERT_FALSE_MESSAGE(bSettingFromText(stFind("t_offset"), szBad, stSettings), szBad);
  }
  TEST_ASSERT_EQUAL_UINT32(8, stSettings.u32FieldRain);
  TEST_ASSERT_TRUE(bSettingFromText(stFind("t_offset"), "-1.5", stSettings));
  TEST_ASSERT_EQUAL_FLOAT(-1.5f, stSettings.fTemperatureOffsetC);
  TEST_ASSERT_TRUE(bSettingFromText(stFind("a_bme"), "0x77", stSettings));
  TEST_ASSERT_EQUAL_UINT32(0x77, stSettings.u32AddressBme280);
  TEST_ASSERT_TRUE(bSettingFromText(stFind("ts_channel"), "4294967295", stSettings));
  TEST_ASSERT_EQUAL_UINT32(4294967295u, stSettings.u32Channel);
}

static void test_settings_text_limits() {
  TSettings stSettings;
  char szLong[80];
  memset(szLong, 'a', sizeof(szLong));
  szLong[64] = '\0';
  TEST_ASSERT_FALSE(bSettingFromText(stFind("web_pass"), szLong, stSettings));
  szLong[63] = '\0';
  TEST_ASSERT_TRUE(bSettingFromText(stFind("web_pass"), szLong, stSettings));
  TEST_ASSERT_EQUAL_STRING(szLong, stSettings.szWebPassword);
  TEST_ASSERT_EQUAL_STRING("WeatherStation",
                           stSettings.szPortalName); // the next member is untouched
  TEST_ASSERT_FALSE(bSettingFromText(stFind("web_pass"), "short", stSettings));
  TEST_ASSERT_FALSE(bSettingFromText(stFind("ts_key"), "KEY\r\nHost: x", stSettings));
}

static void test_settings_conflicts() {
  TSettings stSettings;
  stSettings.u32FieldRain = 1;
  TEST_ASSERT_NOT_NULL(szSettingsConflict(stSettings));
  stSettings.u32FieldRain = 0;
  stSettings.u32FieldVpd = 0;
  TEST_ASSERT_NULL(szSettingsConflict(stSettings));
  stSettings.fWindVoltsMin = 4.9f;
  TEST_ASSERT_NOT_NULL(szSettingsConflict(stSettings));
}

static void test_wind_range_changes_as_a_whole() {
  TSettings stSettings;
  TEST_ASSERT_NULL(szWindRangeFromText("1", "5", "30", stSettings));
  TEST_ASSERT_EQUAL_FLOAT(1.0f, stSettings.fWindVoltsMin);
  TEST_ASSERT_EQUAL_FLOAT(5.0f, stSettings.fWindVoltsMax);
  TEST_ASSERT_NULL(szWindRangeFromText("0", "5", "30", stSettings));
  TEST_ASSERT_EQUAL_FLOAT(0.0f, stSettings.fWindVoltsMin);
  // Valid only together: 3 V would conflict with the old maximum of 2 V.
  TEST_ASSERT_NULL(szWindRangeFromText("0.4", "2", "32.4", stSettings));
  TEST_ASSERT_NULL(szWindRangeFromText("3", "5", "50", stSettings));

  const char *const aaszBad[][3] = {{"", "5", "30"},  {"1", "", "30"},   {"1", "5", ""},
                                     {"-1", "5", "30"}, {"1", "7", "30"},  {"1", "5", "0"},
                                     {"1", "5", "101"}, {"2", "2.4", "30"}, {"5", "1", "30"},
                                     {"1,5", "5", "30"}, {"nan", "5", "30"}};
  for (const auto &aszBad : aaszBad) {
    TEST_ASSERT_NOT_NULL(szWindRangeFromText(aszBad[0], aszBad[1], aszBad[2], stSettings));
    TEST_ASSERT_EQUAL_FLOAT(3.0f, stSettings.fWindVoltsMin);
    TEST_ASSERT_EQUAL_FLOAT(5.0f, stSettings.fWindVoltsMax);
    TEST_ASSERT_EQUAL_FLOAT(50.0f, stSettings.fWindSpeedMaxMps);
  }
}

static void test_settings_problems_name_the_field() {
  TSettings stSettings;
  const char *szKey = nullptr;
  TEST_ASSERT_NULL(szSettingsConflict(stSettings, &szKey));
  TEST_ASSERT_NULL(szKey);
  stSettings.u32FieldRain = 4;
  TEST_ASSERT_NOT_NULL(szSettingsConflict(stSettings, &szKey));
  TEST_ASSERT_EQUAL_STRING("f_rain", szKey);
  stSettings.fWindVoltsMax = 0.2f;
  TEST_ASSERT_NOT_NULL(szSettingsConflict(stSettings, &szKey));
  TEST_ASSERT_EQUAL_STRING("w_vmax", szKey);

  char szText[64];
  vSettingProblem(stFind("w_vmax"), szText, sizeof(szText));
  TEST_ASSERT_EQUAL_STRING("Enter a number from 0.5 to 6.", szText);
  vSettingProblem(stFind("ts_channel"), szText, sizeof(szText));
  TEST_ASSERT_EQUAL_STRING("Enter a whole number from 0 to 4294967295.", szText);
  vSettingProblem(stFind("web_pass"), szText, sizeof(szText));
  TEST_ASSERT_EQUAL_STRING("Use 8 to 63 characters.", szText);
}

static void test_unit_settings() {
  TSettings stSettings;
  TEST_ASSERT_TRUE(bSettingFromText(stFind("u_wind"), "3", stSettings));
  TEST_ASSERT_EQUAL_UINT32(3, stSettings.u32UnitWind);
  TEST_ASSERT_FALSE(bSettingFromText(stFind("u_wind"), "4", stSettings));
  TEST_ASSERT_FALSE(bSettingFromText(stFind("u_temp"), "2", stSettings));
  TEST_ASSERT_EQUAL_UINT32(static_cast<uint32_t>(ELanguage::Browser), stSettings.u32Language);
  TEST_ASSERT_TRUE(bSettingFromText(stFind("u_lang"), "2", stSettings));
  TEST_ASSERT_EQUAL_UINT32(static_cast<uint32_t>(ELanguage::Hebrew), stSettings.u32Language);
  TEST_ASSERT_FALSE(bSettingFromText(stFind("u_lang"), "3", stSettings));
  for (size_t i = 0; i < k_nSettingCount; i++) { // every choice needs a name
    const TSettingInfo &stInfo = k_astSettings[i];
    TEST_ASSERT_NOT_NULL(stInfo.szUnit);
    TEST_ASSERT_NOT_NULL(stInfo.szNote);
    if (stInfo.eType == ESettingType::Choice) {
      int nNames = 1;
      for (const char *szChar = stInfo.szChoices; *szChar != '\0'; szChar++) {
        nNames += *szChar == '|';
      }
      TEST_ASSERT_EQUAL_INT_MESSAGE(static_cast<int>(stInfo.dMax) + 1, nNames, stInfo.szKey);
    }
  }
}

static void test_json_escape() {
  char szOut[32];
  vJsonEscape("My \"net\" \\ \n", szOut, sizeof(szOut));
  TEST_ASSERT_EQUAL_STRING("My \\\"net\\\" \\\\ \\u000a", szOut);
  char szShort[4];
  vJsonEscape("ab\"c", szShort, sizeof(szShort));
  TEST_ASSERT_EQUAL_STRING("ab", szShort); // the escape does not fit and is not cut in half
}

static const char k_szIdA[] = "0123456789abcdef0123456789abcdef";
static const char k_szIdB[] = "fedcba9876543210fedcba9876543210";

static void test_session_ends_without_activity() {
  const uint32_t u32Idle = CSessions::k_u32IdleMs;
  CSessions oSessions;
  TEST_ASSERT_EQUAL_UINT32(15 * 60 * 1000, u32Idle);
  TEST_ASSERT_FALSE(oSessions.bCheck("", 0, true)); // a free place is not a login
  TEST_ASSERT_FALSE(oSessions.bCheck(k_szIdA, 0, true));
  oSessions.vOpen(k_szIdA, 1000);
  TEST_ASSERT_TRUE(oSessions.bCheck(k_szIdA, 1000 + u32Idle - 1, false)); // refreshing pages
  TEST_ASSERT_FALSE(oSessions.bCheck(k_szIdA, 1000 + u32Idle, false));    // do not extend it
  TEST_ASSERT_FALSE(oSessions.bCheck(k_szIdA, 1001, true));               // and it stays ended

  oSessions.vOpen(k_szIdA, 0);
  TEST_ASSERT_TRUE(oSessions.bCheck(k_szIdA, u32Idle - 1000, true));
  TEST_ASSERT_TRUE(oSessions.bCheck(k_szIdA, 2 * u32Idle - 2000, false));
  TEST_ASSERT_EQUAL_UINT32(60, oSessions.u32GetSecondsLeft(k_szIdA, 2 * u32Idle - 61000));
  oSessions.vClose(k_szIdA);
  TEST_ASSERT_FALSE(oSessions.bCheck(k_szIdA, u32Idle, false));
}

static void test_session_places_and_rollover() {
  CSessions oSessions;
  char szId[] = "0123456789abcdef0123456789abcde0";
  for (char c = '0'; c < '5'; c++) { // one more than there are places
    szId[31] = c;
    oSessions.vOpen(szId, c - '0');
  }
  szId[31] = '0';
  TEST_ASSERT_FALSE(oSessions.bCheck(szId, 10, false)); // the longest unused one made room
  szId[31] = '4';
  TEST_ASSERT_TRUE(oSessions.bCheck(szId, 10, false));

  CSessions oRollover;
  oRollover.vOpen(k_szIdB, UINT32_MAX - 5);
  TEST_ASSERT_TRUE(oRollover.bCheck(k_szIdB, 100, false));
}

static void test_login_guard() {
  CLoginGuard oGuard;
  for (int i = 0; i < 4; i++) {
    oGuard.vOnFailure(i);
  }
  TEST_ASSERT_FALSE(oGuard.bIsBlocked(10));
  oGuard.vOnFailure(10);
  TEST_ASSERT_TRUE(oGuard.bIsBlocked(11));
  TEST_ASSERT_TRUE(oGuard.bIsBlocked(10 + CLoginGuard::k_u32BlockMs - 1));
  TEST_ASSERT_FALSE(oGuard.bIsBlocked(10 + CLoginGuard::k_u32BlockMs));

  TEST_ASSERT_TRUE(bSecretEquals("secret", "secret"));
  TEST_ASSERT_FALSE(bSecretEquals("secret", "secre"));
  TEST_ASSERT_FALSE(bSecretEquals("secret", "secret1"));
  TEST_ASSERT_FALSE(bSecretEquals("secret", ""));
}

static void test_cookie() {
  char szValue[8] = "";
  TEST_ASSERT_TRUE(bCookieGet("a=1; session=abc; b=2", "session", szValue, sizeof(szValue)));
  TEST_ASSERT_EQUAL_STRING("abc", szValue);
  TEST_ASSERT_FALSE(bCookieGet("xsession=abc", "session", szValue, sizeof(szValue)));
  TEST_ASSERT_FALSE(bCookieGet("session", "session", szValue, sizeof(szValue)));
  TEST_ASSERT_FALSE(bCookieGet("session=12345678", "session", szValue, sizeof(szValue)));
  TEST_ASSERT_FALSE(bCookieGet("", "session", szValue, sizeof(szValue)));
}

static void test_history() {
  static THistory s_stHistory;
  memset(&s_stHistory, 0x5A, sizeof(s_stHistory)); // as after a power cut
  bHistoryBegin(s_stHistory);
  TEST_ASSERT_TRUE(isnan(fHistoryGet(s_stHistory, 0, EHistory::Rain)));

  const uint32_t u32First = 3000000;
  const float afValues[k_nHistoryValues] = {-3.25f, 60.0f, NAN, 12.3f, 25.0f, 315.0f, 0.28f};
  vHistoryAdd(s_stHistory, u32First, afValues);
  vHistoryAdd(s_stHistory, u32First + 3, afValues);
  bHistoryBegin(s_stHistory); // a restart keeps it
  TEST_ASSERT_FLOAT_WITHIN(0.06f, -3.25f, fHistoryGet(s_stHistory, u32First, EHistory::Temperature));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.28f, fHistoryGet(s_stHistory, u32First, EHistory::Rain));
  TEST_ASSERT_TRUE(isnan(fHistoryGet(s_stHistory, u32First, EHistory::Pressure)));
  TEST_ASSERT_TRUE(isnan(fHistoryGet(s_stHistory, u32First + 1, EHistory::Rain))); // a gap, not 0
  TEST_ASSERT_TRUE(isnan(fHistoryGet(s_stHistory, u32First + 4, EHistory::Rain)));

  const float afOther[k_nHistoryValues] = {9, 9, 9, 9, 9, 9, 9};
  vHistoryAdd(s_stHistory, u32First + 2, afOther); // the clock went back a little
  TEST_ASSERT_TRUE(isnan(fHistoryGet(s_stHistory, u32First + 2, EHistory::Wind)));
  vHistoryAdd(s_stHistory, u32First + k_nHistoryPoints, afOther);
  TEST_ASSERT_TRUE(isnan(fHistoryGet(s_stHistory, u32First, EHistory::Wind))); // older than 24 h
  TEST_ASSERT_FLOAT_WITHIN(0.06f, 12.3f, fHistoryGet(s_stHistory, u32First + 3, EHistory::Wind));
  vHistoryAdd(s_stHistory, u32First + 1000, afOther);
  TEST_ASSERT_TRUE(
      isnan(fHistoryGet(s_stHistory, u32First + k_nHistoryPoints, EHistory::Wind)));
  s_stHistory.an16Points[0][0]++; // damaged
  bHistoryBegin(s_stHistory);
  TEST_ASSERT_TRUE(isnan(fHistoryGet(s_stHistory, u32First + 1000, EHistory::Wind)));
}

static void test_i2c_devices() {
  TEST_ASSERT_EQUAL_STRING("a_bme", stI2cIdentify(0x77, 0x60).szSetting);
  const TI2cDevice stBmp280 = stI2cIdentify(0x76, 0x58);
  TEST_ASSERT_FALSE(stBmp280.bSupported);
  TEST_ASSERT_TRUE(stBmp280.bCertain);
  TEST_ASSERT_NULL(stBmp280.szSetting);
  TEST_ASSERT_FALSE(stI2cIdentify(0x76, -1).bSupported);
  TEST_ASSERT_EQUAL_STRING("a_ads", stI2cIdentify(0x4B, -1).szSetting);
  TEST_ASSERT_TRUE(stI2cIdentify(0x1D, -1).bSupported);
  TEST_ASSERT_EQUAL_STRING("Unknown device", stI2cIdentify(0x0A, -1).szName);
  for (int i = k_u8I2cFirst; i <= k_u8I2cLast; i++) { // each address must fit its setting
    const TI2cDevice stDevice = stI2cIdentify(static_cast<uint8_t>(i), 0x60);
    if (stDevice.szSetting != nullptr) {
      TSettings stSettings;
      char szAddress[8];
      snprintf(szAddress, sizeof(szAddress), "0x%02X", i);
      TEST_ASSERT_TRUE(bSettingFromText(stFind(stDevice.szSetting), szAddress, stSettings));
    }
  }
}

static void test_measure_time() {
  CMeasureTime oTime;
  TEST_ASSERT_EQUAL_UINT32(0, oTime.u32GetEpoch(1000, 1800000000)); // never measured
  oTime.vMark(UINT32_MAX - 4999, 0); // before the clock was set, and millis() wraps around
  TEST_ASSERT_EQUAL_UINT32(0, oTime.u32GetEpoch(1000, 0));
  TEST_ASSERT_EQUAL_UINT32(1800000000 - 30, oTime.u32GetEpoch(25000, 1800000000));
  TEST_ASSERT_EQUAL_UINT32(1800000000 - 30, oTime.u32GetEpoch(99999, 1800000076)); // stays
  oTime.vMark(100000, 1800000100);
  TEST_ASSERT_EQUAL_UINT32(1800000100, oTime.u32GetEpoch(900000, 1800000900));
}

static void test_api_text() {
  TApiData stData = {};
  stData.szTime = "2027-02-18T14:32:05+02:00";
  stData.szVersion = "1.4.0";
  stData.szClimateTime = stData.szWindTime = stData.szRainTime = "2027-02-18T14:30:00+02:00";
  stData.szPressureTime = "";
  stData.szState = "ERR_OPER";
  stData.szStateReason = "pressure sensor";
  stData.szStateSince = "";
  stData.u8Checked = k_u8SensorWind | k_u8SensorPressure | k_u8SensorRain;
  stData.u8Failing = k_u8SensorPressure;
  stData.fTemperatureC = 13.14f;
  stData.fPressureHpa = NAN;
  stData.fToday = 4.2f;
  stData.nUploadAgeS = -1;
  char szText[k_nApiTextMax];
  vApiReadings(stData, szText, sizeof(szText));
  TEST_ASSERT_NOT_NULL(strstr(szText, "{\"time\":\"2027-02-18T14:32:05+02:00\",\"temperature_c\":13.14,"));
  TEST_ASSERT_NOT_NULL(strstr(szText, "\"pressure_hpa\":null,"));
  TEST_ASSERT_NOT_NULL(strstr(
      szText, "\"temperature_humidity_measured_at\":\"2027-02-18T14:30:00+02:00\","
              "\"pressure_measured_at\":null,\"wind_measured_at\":\"2027"));
  vApiStatus(stData, szText, sizeof(szText));
  TEST_ASSERT_NOT_NULL(strstr(szText, "\"last_upload_age_s\":null}"));
  TEST_ASSERT_NOT_NULL(strstr(szText, "\"state\":\"ERR_OPER\",\"state_reason\":\"pressure sensor\","
                                      "\"state_since\":null,\"wind_sensors_ok\":true,"
                                      "\"temperature_humidity_sensor_ok\":null,"
                                      "\"pressure_sensor_ok\":false,\"rain_sensor_ok\":true,"));

  // The longest possible answer must fit.
  stData.szPressureTime = stData.szStateSince = stData.szTime;
  stData.szStateReason = "wind sensors, temperature sensor, pressure sensor, rain gauge";
  stData.u8Checked = stData.u8Failing = 0x0F;
  float *const apfValues[] = {&stData.fTemperatureC, &stData.fHumidityPct, &stData.fPressureHpa,
                              &stData.fWindSpeedKmh, &stData.fWindDirectionDeg, &stData.fVpdKpa,
                              &stData.fHeatIndexC,   &stData.fLastHour,    &stData.fLastDay,
                              &stData.fToday,        &stData.fYesterday,   &stData.fWeek,
                              &stData.fLastWeek,     &stData.fMonth,       &stData.fLastMonth,
                              &stData.fYear,         &stData.fLastYear};
  for (float *pfValue : apfValues) {
    *pfValue = -12345.678f;
  }
  stData.nUploadAgeS = 2000000000;
  vApiAll(stData, szText, sizeof(szText));
  TEST_ASSERT_TRUE(strlen(szText) + 1 < sizeof(szText));
  TEST_ASSERT_EQUAL_STRING("}}", szText + strlen(szText) - 2);
  stData.szTime = "";
  vApiRain(stData, szText, sizeof(szText));
  TEST_ASSERT_NOT_NULL(strstr(szText, "{\"time\":null,"));
}

static void test_wifi_signal() {
  const struct {
    int nDbm;
    int nLevel;
  } astCases[] = {{-40, 4}, {-60, 4}, {-61, 3}, {-67, 3}, {-68, 2}, {-75, 2}, {-76, 1}, {-90, 1}};
  for (const auto &stCase : astCases) {
    CWifiSignal oSignal;
    oSignal.vAdd(stCase.nDbm);
    TEST_ASSERT_EQUAL_INT(stCase.nLevel, oSignal.u8GetLevel());
  }
  CWifiSignal oSignal;
  oSignal.vAdd(0); // a failed reading
  TEST_ASSERT_EQUAL_INT(0, oSignal.u8GetLevel());
  TEST_ASSERT_EQUAL_INT(0, oSignal.nGetWeakest());
  for (int i = 0; i < 40; i++) { // around a limit
    oSignal.vAdd(i % 2 ? -62 : -59);
    TEST_ASSERT_EQUAL_INT(4, i == 0 ? 4 : oSignal.u8GetLevel());
  }
  oSignal.vAdd(-90); // one bad reading
  TEST_ASSERT_TRUE(oSignal.u8GetLevel() >= 2);
  for (int i = 0; i < 20; i++) {
    oSignal.vAdd(-85);
  }
  TEST_ASSERT_EQUAL_INT(1, oSignal.u8GetLevel());
  TEST_ASSERT_EQUAL_INT(-85, oSignal.nGetDbm());
  oSignal.vDisconnected();
  TEST_ASSERT_EQUAL_INT(0, oSignal.u8GetLevel());
  TEST_ASSERT_EQUAL_INT(0, oSignal.nGetDbm());
  oSignal.vAdd(-50); // no trace of the old average
  TEST_ASSERT_EQUAL_INT(4, oSignal.u8GetLevel());
  TEST_ASSERT_EQUAL_INT(-90, oSignal.nGetWeakest());
  TEST_ASSERT_EQUAL_INT(-50, oSignal.nGetStrongest());
}

static void test_wifi_details() {
  TEST_ASSERT_TRUE(bWifiDetailsValid("home", "12345678"));
  TEST_ASSERT_TRUE(bWifiDetailsValid("cafe", ""));
  TEST_ASSERT_FALSE(bWifiDetailsValid("home", "1234567"));
  TEST_ASSERT_FALSE(bWifiDetailsValid("", "12345678"));
  TEST_ASSERT_FALSE(bWifiDetailsValid("123456789012345678901234567890123", "12345678"));
}

static void test_setup_network_password() {
  TSettings stSettings;
  TEST_ASSERT_EQUAL_STRING("11223344", szPortalPasswordInUse(stSettings));
  TEST_ASSERT_NULL(pstFindSetting("wifi_min"));
  TEST_ASSERT_TRUE(bSettingFromText(stFind("web_pass"), "web-password", stSettings));
  TEST_ASSERT_EQUAL_STRING("web-password", szPortalPasswordInUse(stSettings));
  TEST_ASSERT_TRUE(bSettingFromText(stFind("ap_pass"), "other-password", stSettings));
  TEST_ASSERT_EQUAL_STRING("other-password", szPortalPasswordInUse(stSettings));
  stSettings = TSettings{};
  TEST_ASSERT_EQUAL_STRING("11223344", szPortalPasswordInUse(stSettings));
}

static void test_host_name() {
  TEST_ASSERT_EQUAL_STRING("WeatherStation", k_szStationHostName);
}

static void test_upload_backs_off_and_recovers() {
  CUploadQueue oQueue(25000);
  oQueue.vMark(k_u8PendingWind);
  const uint32_t au32WaitMs[] = {25000, 50000, 100000, 200000, 400000, 600000, 600000};
  uint32_t u32Now = 0;
  for (uint32_t u32WaitMs : au32WaitMs) {
    oQueue.vOnAttempt(u32Now, k_u8PendingWind, false);
    TEST_ASSERT_FALSE(oQueue.bIsDue(u32Now + u32WaitMs - 1));
    TEST_ASSERT_TRUE(oQueue.bIsDue(u32Now + u32WaitMs));
    u32Now += u32WaitMs;
  }
  oQueue.vOnAttempt(u32Now, k_u8PendingWind, true);
  oQueue.vMark(k_u8PendingWind);
  TEST_ASSERT_TRUE(oQueue.bIsDue(u32Now + 25000));

  CUploadQueue oSlow(3600000); // the chosen interval is longer than the retry limit
  oSlow.vMark(k_u8PendingWind);
  oSlow.vOnAttempt(0, k_u8PendingWind, false);
  oSlow.vOnAttempt(0, k_u8PendingWind, false);
  TEST_ASSERT_FALSE(oSlow.bIsDue(3599999));
  TEST_ASSERT_TRUE(oSlow.bIsDue(3600000));
}

struct TButtonRun {
  CButtonDecoder oDecoder;
  uint32_t u32Now = 0;
  int nPortal = 0;
  int nReset = 0;

  void vHold(bool bDown, uint32_t u32Ms) {
    for (const uint32_t u32End = u32Now + u32Ms; u32Now < u32End; u32Now += 20) {
      const EButtonEvent eEvent = oDecoder.eUpdate(bDown, u32Now);
      nPortal += eEvent == EButtonEvent::OpenPortal;
      nReset += eEvent == EButtonEvent::ResetSettings;
    }
  }
};

static void test_button_left_down_opens_portal_once() {
  TButtonRun oRun;
  oRun.vHold(false, 500);
  oRun.vHold(true, 2500);
  TEST_ASSERT_EQUAL_INT(0, oRun.nPortal);
  oRun.vHold(true, 3600000); // a latching button, forgotten for an hour
  TEST_ASSERT_EQUAL_INT(1, oRun.nPortal);
  oRun.vHold(false, 500);
  TEST_ASSERT_EQUAL_INT(0, oRun.nReset);
  oRun.vHold(true, 4000);
  TEST_ASSERT_EQUAL_INT(2, oRun.nPortal);
}

static void test_button_down_at_boot_is_ignored() {
  TButtonRun oRun;
  oRun.vHold(true, 60000);
  oRun.vHold(false, 500);
  TEST_ASSERT_EQUAL_INT(0, oRun.nPortal + oRun.nReset);
  oRun.vHold(true, 4000);
  TEST_ASSERT_EQUAL_INT(1, oRun.nPortal);
}

static void test_button_three_presses_reset() {
  TButtonRun oRun;
  oRun.vHold(false, 500);
  for (int i = 0; i < 2; i++) {
    oRun.vHold(true, 1000);
    oRun.vHold(false, 1000);
  }
  TEST_ASSERT_EQUAL_INT(0, oRun.nReset);
  oRun.vHold(true, 1000);
  oRun.vHold(false, 1000);
  TEST_ASSERT_EQUAL_INT(1, oRun.nReset);
  TEST_ASSERT_EQUAL_INT(0, oRun.nPortal);
}

static void test_button_slow_presses_and_bounce_do_not_reset() {
  TButtonRun oRun;
  oRun.vHold(false, 500);
  for (int i = 0; i < 6; i++) {
    oRun.vHold(true, 500);
    oRun.vHold(false, 6000);
  }
  for (int i = 0; i < 50; i++) { // contact bounce
    oRun.vHold(true, 20);
    oRun.vHold(false, 20);
  }
  TEST_ASSERT_EQUAL_INT(0, oRun.nPortal + oRun.nReset);
}

static void test_calibration_maths() {
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 45.0f, fDirectionOffset(0, 315));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, -90.0f, fDirectionOffset(270, 0));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 90.0f, fWrapDegrees(45 + fDirectionOffset(90, 45)));

  // The corrected reading must come out as the known value, as the firmware calculates it.
  const float fOffset = fPressureOffset(1013.2f, 1004.0f, 63.0f);
  const float fShown = (1004.0f + fOffset) / powf(1.0f - 63.0f / 44330.0f, 5.255f);
  TEST_ASSERT_FLOAT_WITHIN(0.02f, 1013.2f, fShown);

  TEST_ASSERT_FLOAT_WITHIN(0.001f, 20.0f, fWaterTestExpectedMm(100, 50));
  float fFactor = 0.0f;
  TEST_ASSERT_FALSE(bWaterTestFactor(20, 5.3f, 19, fFactor));
  TEST_ASSERT_FALSE(bWaterTestFactor(0, 5.6f, 20, fFactor));
  TEST_ASSERT_FALSE(bWaterTestFactor(20, 0, 20, fFactor));
  TEST_ASSERT_TRUE(bWaterTestFactor(20, 16, 57, fFactor));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.25f, fFactor);
}

static void test_steady_sampler() {
  CSteadySampler oSampler;
  oSampler.vAdd(1.0f);
  TEST_ASSERT_TRUE(oSampler.eGetState() == CSteadySampler::EState::Idle);
  oSampler.vStart();
  for (int i = 0; i < 10; i++) {
    TEST_ASSERT_TRUE(oSampler.eGetState() == CSteadySampler::EState::Running);
    oSampler.vAdd(i % 2 == 0 ? 0.98f : 1.02f);
  }
  TEST_ASSERT_TRUE(oSampler.eGetState() == CSteadySampler::EState::Steady);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, oSampler.fGetAverage());
  oSampler.vStart(); // the cups turned
  for (int i = 0; i < 10; i++) {
    oSampler.vAdd(i * 0.1f);
  }
  TEST_ASSERT_TRUE(oSampler.eGetState() == CSteadySampler::EState::Failed);
  oSampler.vStart();
  oSampler.vAdd(NAN);
  TEST_ASSERT_TRUE(oSampler.eGetState() == CSteadySampler::EState::Failed);
}

static void test_maintenance_ends_by_itself() {
  CTestTimer oTimer;
  TEST_ASSERT_FALSE(oTimer.bIsExpired(99999999));
  const uint32_t u32Start = 0xFFFFF000u; // millis() wraps around during the test
  oTimer.vStart(u32Start, 900000);
  TEST_ASSERT_EQUAL_UINT32(900, oTimer.u32GetSecondsLeft(u32Start));
  TEST_ASSERT_FALSE(oTimer.bIsExpired(u32Start + 899999));
  TEST_ASSERT_TRUE(oTimer.bIsExpired(u32Start + 900000));
  TEST_ASSERT_EQUAL_UINT32(0, oTimer.u32GetSecondsLeft(u32Start + 900001));
  oTimer.vStop();
  TEST_ASSERT_FALSE(oTimer.bIsExpired(u32Start + 900001));
  oTimer.vStart(u32Start, 4 * 3600 * 1000);
  TEST_ASSERT_EQUAL_UINT32(14400, oTimer.u32GetSecondsLeft(u32Start));
  TEST_ASSERT_FALSE(oTimer.bIsExpired(u32Start + 14399999));
  TEST_ASSERT_TRUE(oTimer.bIsExpired(u32Start + 14400000));
}

static constexpr uint8_t k_u8AllSensors = 0x0F;

static void vExpectState(EStationState eExpected, const CStationState &oState) {
  TEST_ASSERT_EQUAL_STRING(szStationState(eExpected), szStationState(oState.eGetState()));
}

static void test_state_follows_the_sensors() {
  const struct {
    uint8_t u8Fitted;
    uint8_t u8Failing;
    EStationState eExpected;
    uint8_t u8Reason;
  } astCases[] = {
      {k_u8AllSensors, 0, EStationState::Oper, 0},
      {k_u8AllSensors, k_u8SensorRain, EStationState::ErrOper, k_u8SensorRain},
      {k_u8AllSensors, 0x07, EStationState::ErrOper, 0x07},
      {k_u8AllSensors, k_u8AllSensors, EStationState::Fault, k_u8AllSensors},
      {0x0B, k_u8SensorPressure, EStationState::Oper, 0}, // the failing one is not fitted
      {0x0B, 0x0F, EStationState::Fault, 0x0B},
      {k_u8SensorWind, k_u8SensorWind, EStationState::Fault, k_u8SensorWind},
      {0, 0, EStationState::Fault, 0}, // nothing is fitted
  };
  for (const auto &stCase : astCases) {
    CStationState oState;
    TEST_ASSERT_FALSE(oState.bUpdate(5, EStationMode::Run,
                                     {false, stCase.u8Fitted, stCase.u8Failing}));
    vExpectState(EStationState::Init, oState); // not checked yet
    TEST_ASSERT_TRUE(oState.bUpdate(6, EStationMode::Run,
                                    {true, stCase.u8Fitted, stCase.u8Failing}));
    vExpectState(stCase.eExpected, oState); // the first result counts at once
    TEST_ASSERT_EQUAL_UINT8(stCase.u8Reason, oState.u8GetFailing());
  }
}

static void test_state_ignores_short_changes() {
  const TSensorHealth stGood = {true, k_u8AllSensors, 0};
  const TSensorHealth stBad = {true, k_u8AllSensors, k_u8SensorPressure};
  const TSensorHealth stDead = {true, k_u8AllSensors, k_u8AllSensors};
  const uint32_t u32Start = 0xFFFFF000u; // millis() wraps around during the wait
  const auto bRun = [](CStationState &oState, uint32_t u32NowMs, const TSensorHealth &stHealth) {
    return oState.bUpdate(u32NowMs, EStationMode::Run, stHealth);
  };
  CStationState oState;
  bRun(oState, u32Start - 10, stGood);

  TEST_ASSERT_FALSE(bRun(oState, u32Start, stBad));
  TEST_ASSERT_FALSE(bRun(oState, u32Start + 59999, stBad));
  TEST_ASSERT_FALSE(bRun(oState, u32Start + 60000, stGood)); // recovered just in time
  TEST_ASSERT_FALSE(bRun(oState, u32Start + 60001, stBad));  // so the wait starts again
  TEST_ASSERT_FALSE(bRun(oState, u32Start + 120000, stBad));
  TEST_ASSERT_TRUE(bRun(oState, u32Start + 120001, stBad));
  vExpectState(EStationState::ErrOper, oState);

  // Another sensor is the same state, but a new reason.
  const TSensorHealth stOther = {true, k_u8AllSensors, k_u8SensorRain};
  TEST_ASSERT_FALSE(bRun(oState, u32Start + 120002, stOther));
  TEST_ASSERT_EQUAL_UINT8(k_u8SensorRain, oState.u8GetFailing());

  // The way back also takes a minute, and keeps the reason until then.
  TEST_ASSERT_FALSE(bRun(oState, u32Start + 200000, stGood));
  TEST_ASSERT_EQUAL_UINT8(k_u8SensorRain, oState.u8GetFailing());
  TEST_ASSERT_TRUE(bRun(oState, u32Start + 260000, stGood));
  vExpectState(EStationState::Oper, oState);
  TEST_ASSERT_EQUAL_UINT8(0, oState.u8GetFailing());

  // Changing between two kinds of bad does not hide that something is wrong.
  for (uint32_t i = 0; i < 60; i++) {
    TEST_ASSERT_FALSE(bRun(oState, u32Start + 300000 + i * 1000, i % 2 ? stBad : stDead));
  }
  TEST_ASSERT_TRUE(bRun(oState, u32Start + 360000, stDead));
  vExpectState(EStationState::Fault, oState);
}

static void test_state_mode_comes_first() {
  const TSensorHealth ast[] = {{true, k_u8AllSensors, 0},
                               {true, k_u8AllSensors, k_u8SensorWind},
                               {true, k_u8AllSensors, k_u8AllSensors},
                               {false, k_u8AllSensors, 0}};
  const struct {
    EStationMode eMode;
    EStationState eState;
  } astModes[] = {{EStationMode::Off, EStationState::Off},
                  {EStationMode::Maintenance, EStationState::Maintenance}};
  for (const auto &stFrom : ast) {
    for (const auto &stMode : astModes) {
      CStationState oState;
      uint32_t u32Now = 0;
      oState.bUpdate(u32Now, EStationMode::Run, stFrom);
      TEST_ASSERT_TRUE(oState.bUpdate(++u32Now, stMode.eMode, stFrom)); // at once
      for (const auto &stHealth : ast) { // no health can end it, however long it lasts
        u32Now += 100000;
        TEST_ASSERT_FALSE(oState.bUpdate(u32Now, stMode.eMode, stHealth));
        vExpectState(stMode.eState, oState);
        TEST_ASSERT_EQUAL_UINT8(0, oState.u8GetFailing());
      }
      TEST_ASSERT_TRUE(oState.bUpdate(++u32Now, EStationMode::Run, ast[1]));
      vExpectState(EStationState::Init, oState); // the sensors are judged again
      TEST_ASSERT_TRUE(oState.bUpdate(++u32Now, EStationMode::Run, ast[1]));
      vExpectState(EStationState::ErrOper, oState);
    }
    CStationState oState; // straight from one mode to the other
    oState.bUpdate(1, EStationMode::Maintenance, stFrom);
    TEST_ASSERT_TRUE(oState.bUpdate(2, EStationMode::Off, stFrom));
    vExpectState(EStationState::Off, oState);
  }
}

static void test_state_reason() {
  char szText[80];
  vStationReason(EStationState::ErrOper, k_u8SensorPressure, szText, sizeof(szText));
  TEST_ASSERT_EQUAL_STRING("pressure sensor", szText);
  vStationReason(EStationState::ErrOper, k_u8AllSensors, szText, sizeof(szText)); // the longest
  TEST_ASSERT_EQUAL_STRING("wind sensors, temperature sensor, pressure sensor, rain gauge", szText);
  vStationReason(EStationState::Fault, k_u8AllSensors, szText, sizeof(szText));
  TEST_ASSERT_EQUAL_STRING("no sensor responds", szText);
  vStationReason(EStationState::Fault, 0, szText, sizeof(szText));
  TEST_ASSERT_EQUAL_STRING("no sensor is fitted", szText);
  vStationReason(EStationState::Oper, 0, szText, sizeof(szText));
  TEST_ASSERT_EQUAL_STRING("", szText);
}

static void test_state_log() {
  TStateLog stLog;
  memset(&stLog, 0xA5, sizeof(stLog)); // as after a power cut
  vStateLogBegin(stLog);
  TEST_ASSERT_NULL(pstStateLogGet(stLog, 0));
  vStateLogSetTime(stLog, 5); // nothing to change
  TEST_ASSERT_NULL(pstStateLogGet(stLog, 0));

  TEST_ASSERT_FALSE(bStateLogAdd(stLog, 100, EStationState::Init, 0));
  TEST_ASSERT_TRUE(bStateLogAdd(stLog, 0, EStationState::Oper, 0));
  vStateLogSetTime(stLog, 100);
  vStateLogBegin(stLog); // a restart keeps it, and is no change
  TEST_ASSERT_FALSE(bStateLogAdd(stLog, 200, EStationState::Oper, 0));
  TEST_ASSERT_EQUAL_UINT32(100, pstStateLogGet(stLog, 0)->u32Epoch);
  TEST_ASSERT_NULL(pstStateLogGet(stLog, 1));

  for (uint32_t i = 0; i < 24; i++) {
    TEST_ASSERT_TRUE(bStateLogAdd(stLog, 1000 + i,
                                  i % 2 ? EStationState::Oper : EStationState::ErrOper,
                                  i % 2 ? 0 : k_u8SensorRain));
  }
  vStateLogBegin(stLog);
  for (uint32_t i = 0; i < k_u32StateLogSize; i++) {
    TEST_ASSERT_EQUAL_UINT32(1023 - i, pstStateLogGet(stLog, i)->u32Epoch);
  }
  TEST_ASSERT_EQUAL_UINT8(k_u8SensorRain, pstStateLogGet(stLog, 1)->u8Failing);
  TEST_ASSERT_NULL(pstStateLogGet(stLog, k_u32StateLogSize));
}

static void test_rain_ignores_test_water() {
  for (int nCase = 0; nCase < 3; nCase++) {
    CRainTracker oRain;
    oRain.bSetTime(stAt(2027, 1, 1));
    oRain.vAddCounter(10000);
    oRain.vSkipCounter(200000); // test water
    uint32_t u32Counter = 200000;
    if (nCase > 0) { // restart during the test, with and without a sensor restart
      CRainTracker oNew;
      oNew.vRestore(oRain.stGetState());
      oRain = oNew;
      oRain.bSetTime(stAt(2027, 1, 1));
      u32Counter = nCase == 2 ? 0 : u32Counter;
    }
    oRain.vAddCounter(u32Counter);
    oRain.vAddCounter(u32Counter + 2794); // real rain afterwards
    TEST_ASSERT_EQUAL_UINT32(12794, oRain.stGetState().u32Today);
  }
}

static void test_rain_period_end_times() {
  CRainTracker oRain;
  oRain.vConfigure(0, 60, ERainUpload::PerPeriod);
  TLocalTime stTime = stAt(2027, 1, 1, 12, 20);
  oRain.bSetTime(stTime);
  oRain.vAddCounter(2794);
  const uint32_t u32End = stTime.u32Epoch + 40 * 60;
  TRainEntry stEntry = {};
  TEST_ASSERT_TRUE(oRain.bSetTime(stAt(2027, 1, 1, 13, 1)));
  TEST_ASSERT_TRUE(oRain.bGetFinished(stEntry));
  TEST_ASSERT_EQUAL_UINT32(u32End, stEntry.u32EndEpoch);
  TEST_ASSERT_EQUAL_UINT32(2794, stEntry.u32Units);
  oRain.vOnUploaded(stEntry.u32Units);
  TEST_ASSERT_FALSE(oRain.bGetFinished(stEntry));

  // A power cut from 13:30 to the next day: the period still ended at 14:00.
  oRain.vAddCounter(5588);
  CRainTracker oNew;
  oNew.vConfigure(0, 60, ERainUpload::PerPeriod);
  oNew.vRestore(oRain.stGetState());
  uint32_t u32Value = 0;
  TEST_ASSERT_FALSE(oNew.bGetUpload(u32Value));
  stTime = stAt(2027, 1, 2, 9, 30);
  TEST_ASSERT_TRUE(oNew.bSetTime(stTime));
  TEST_ASSERT_TRUE(oNew.bGetFinished(stEntry));
  TEST_ASSERT_EQUAL_UINT32(u32End + 3600, stEntry.u32EndEpoch);
  TEST_ASSERT_EQUAL_UINT32(2794, stEntry.u32Units);
}

class CFakeStorage : public IRainStorage {
public:
  std::map<uint32_t, std::vector<TRainEntry>> oBlocks;
  bool bBroken = false;

  bool bFindBlocks(uint32_t &u32First, uint32_t &u32Last) override {
    if (oBlocks.empty()) {
      return false;
    }
    u32First = oBlocks.begin()->first;
    u32Last = oBlocks.rbegin()->first;
    return true;
  }
  size_t nRead(uint32_t u32Block, TRainEntry *pstEntries, size_t nMax) override {
    const auto oFound = oBlocks.find(u32Block);
    if (oFound == oBlocks.end()) {
      return 0;
    }
    const size_t nCount = oFound->second.size() < nMax ? oFound->second.size() : nMax;
    std::copy_n(oFound->second.begin(), nCount, pstEntries);
    return nCount;
  }
  bool bAppend(uint32_t u32Block, const TRainEntry &stEntry) override {
    if (!bBroken) {
      oBlocks[u32Block].push_back(stEntry);
    }
    return !bBroken;
  }
  bool bRemove(uint32_t u32Block) override { return !bBroken && oBlocks.erase(u32Block) > 0; }
};

static void test_rain_queue_full_and_damaged() {
  CFakeStorage oStorage;
  static TRainEntry s_astBatch[CRainQueue::k_nBlockEntries];
  CRainQueue oQueue(oStorage);
  oQueue.vBegin();
  TEST_ASSERT_EQUAL_UINT32(0, oQueue.nPeek(s_astBatch));
  for (uint32_t i = 1; i <= 2050; i++) {
    TEST_ASSERT_TRUE(oQueue.bAppend({i, i}));
  }
  TEST_ASSERT_TRUE(oQueue.bAppend({2050, 7})); // repeated after a restart
  TEST_ASSERT_EQUAL_UINT32(20, oStorage.oBlocks.size());
  TEST_ASSERT_EQUAL_UINT32(1950, oQueue.u32GetCount());
  TEST_ASSERT_EQUAL_UINT32(100, oQueue.nPeek(s_astBatch));
  TEST_ASSERT_EQUAL_UINT32(101, s_astBatch[0].u32EndEpoch); // the oldest 100 were dropped

  oStorage.bBroken = true;
  TEST_ASSERT_FALSE(oQueue.bAppend({30000, 1}));
  TEST_ASSERT_FALSE(oQueue.bRemoveOldest());
  oStorage.bBroken = false;
  oStorage.oBlocks.erase(1); // a missing file is skipped
  oStorage.oBlocks[2].clear();
  CRainQueue oAgain(oStorage);
  oAgain.vBegin();
  TEST_ASSERT_EQUAL_UINT32(100, oAgain.nPeek(s_astBatch));
  TEST_ASSERT_EQUAL_UINT32(301, s_astBatch[0].u32EndEpoch);
  while (oAgain.nPeek(s_astBatch) > 0) {
    TEST_ASSERT_TRUE(oAgain.bRemoveOldest());
  }
  TEST_ASSERT_EQUAL_UINT32(0, oAgain.u32GetCount());
  TEST_ASSERT_TRUE(oStorage.oBlocks.empty());
}

static void test_rain_reset_today() {
  CRainTracker oRain;
  oRain.vConfigure(0, 60, ERainUpload::SinceLastUpload);
  oRain.vAddCounter(500);
  TLocalTime stNow = stAt(2027, 1, 6, 23, 30);
  TEST_ASSERT_FALSE(oRain.bResetToday(stNow)); // the time is not known
  oRain.bSetTime(stNow);
  oRain.vAddCounter(1000);
  stNow = stAt(2027, 1, 7, 0, 20);
  oRain.bSetTime(stNow);
  oRain.vAddCounter(4000); // not rain
  oRain.vSetMonthTotal(2000); // corrected by hand to less than today
  TEST_ASSERT_TRUE(oRain.bResetToday(stNow));
  const TRainState &stState = oRain.stGetState();
  TEST_ASSERT_EQUAL_UINT32(0, stState.u32Today);
  TEST_ASSERT_EQUAL_UINT32(0, stState.u32Period);
  TEST_ASSERT_EQUAL_UINT32(1000, stState.u32Yesterday);
  TEST_ASSERT_EQUAL_UINT32(1000, stState.u32Week);
  TEST_ASSERT_EQUAL_UINT32(0, stState.u32Month); // not below zero
  TEST_ASSERT_EQUAL_UINT32(1000, stState.u32Year);
  TEST_ASSERT_EQUAL_UINT32(1000, stState.u32ToUpload);
  TEST_ASSERT_EQUAL_UINT32(1000, oRain.u32GetLastMinutes(60)); // before midnight

  CRainTracker oAfter; // a restart does not bring it back
  oAfter.vRestore(stState);
  oAfter.vRestore(oRain.stGetHistory());
  oAfter.bSetTime(stNow);
  oAfter.vAddCounter(4000);
  oAfter.vAddCounter(4300);
  TEST_ASSERT_EQUAL_UINT32(300, oAfter.stGetState().u32Today);
}

static void test_rain_reset_today_keeps_finished_period() {
  CRainTracker oRain;
  oRain.vConfigure(0, 60, ERainUpload::PerPeriod);
  oRain.bSetTime(stAt(2027, 1, 6, 12, 30));
  oRain.vAddCounter(700);
  const TLocalTime stNow = stAt(2027, 1, 6, 13, 1);
  TEST_ASSERT_TRUE(oRain.bSetTime(stNow));
  oRain.vAddCounter(900);
  oRain.bResetToday(stNow);
  TRainEntry stEntry = {};
  TEST_ASSERT_TRUE(oRain.bGetFinished(stEntry));
  TEST_ASSERT_EQUAL_UINT32(700, stEntry.u32Units);
  TEST_ASSERT_EQUAL_UINT32(0, oRain.stGetState().u32Period);

  oRain.vResetAll();
  TEST_ASSERT_FALSE(oRain.bGetFinished(stEntry));
  oRain.vAddCounter(1000);
  TEST_ASSERT_TRUE(oRain.bSetTime(stAt(2027, 1, 6, 14, 0))); // the running period goes on
  TEST_ASSERT_TRUE(oRain.bGetFinished(stEntry));
  TEST_ASSERT_EQUAL_UINT32(100, stEntry.u32Units);
}

static void test_rain_reset_all() {
  CRainTracker oRain;
  oRain.vAddCounter(500);
  oRain.vResetAll(); // also before the time is known
  TEST_ASSERT_EQUAL_UINT32(0, oRain.stGetState().u32Undated);
  oRain.bSetTime(stAt(2026, 12, 31));
  oRain.vAddCounter(1500);
  oRain.bSetTime(stAt(2027, 1, 1));
  oRain.vAddCounter(2500);
  oRain.vResetAll();
  oRain.vAddCounter(2500); // the sensor's count does not come back
  const TRainState &stState = oRain.stGetState();
  for (uint32_t u32Total : {stState.u32Today, stState.u32Week, stState.u32Month, stState.u32Year,
                            stState.u32Yesterday, stState.u32LastWeek, stState.u32LastMonth,
                            stState.u32LastYear, stState.u32Period, stState.u32LastPeriod,
                            stState.u32ToUpload, oRain.u32GetLastMinutes(1440)}) {
    TEST_ASSERT_EQUAL_UINT32(0, u32Total);
  }
  oRain.vAddCounter(2800);
  oRain.bSetTime(stAt(2027, 1, 2));
  TEST_ASSERT_EQUAL_UINT32(300, stState.u32Yesterday); // the calendar goes on
}

static void test_rain_gauge_test_results() {
  TEST_ASSERT_TRUE(ERainTest::Passed == eCheckTips(true, 10, 10));
  TEST_ASSERT_TRUE(ERainTest::TooFew == eCheckTips(true, 10, 9));
  TEST_ASSERT_TRUE(ERainTest::TooMany == eCheckTips(true, 10, 11));
  TEST_ASSERT_TRUE(ERainTest::NoTips == eCheckTips(true, 10, 0));
  TEST_ASSERT_TRUE(ERainTest::NoSensor == eCheckTips(false, 10, 10));

  const float fExpected = fWaterTestExpectedMm(100.0f, 55.0f);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 18.18f, fExpected);
  TEST_ASSERT_TRUE(ERainTest::Passed == eCheckWater(true, fExpected, 16.5f, 59));
  TEST_ASSERT_TRUE(ERainTest::TooFew == eCheckWater(true, fExpected, 16.2f, 58));
  TEST_ASSERT_TRUE(ERainTest::TooMany == eCheckWater(true, fExpected, 20.1f, 72));
  TEST_ASSERT_TRUE(ERainTest::Passed == eCheckWater(true, 1.0f, 0.84f, 3)); // within one tip
  TEST_ASSERT_TRUE(ERainTest::NoTips == eCheckWater(true, fExpected, 0.0f, 0));
  TEST_ASSERT_TRUE(ERainTest::NoSensor == eCheckWater(false, fExpected, 18.0f, 64));
}

static void test_history_clear_rain() {
  static THistory s_stHistory;
  memset(&s_stHistory, 0, sizeof(s_stHistory));
  s_stHistory.u32Checksum = 1;
  bHistoryBegin(s_stHistory);
  vHistoryClearRain(s_stHistory, 0); // empty
  const float afRain[k_nHistoryValues] = {5, 5, 5, 5, 5, 5, 5};
  const float afNone[k_nHistoryValues] = {5, 5, 5, 5, 5, 5, NAN};
  vHistoryAdd(s_stHistory, 1000, afRain);
  vHistoryAdd(s_stHistory, 1001, afNone);
  vHistoryAdd(s_stHistory, 1002, afRain);
  vHistoryClearRain(s_stHistory, 1001);
  bHistoryBegin(s_stHistory); // still valid
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 5, fHistoryGet(s_stHistory, 1000, EHistory::Rain));
  TEST_ASSERT_TRUE(isnan(fHistoryGet(s_stHistory, 1001, EHistory::Rain)));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 0, fHistoryGet(s_stHistory, 1002, EHistory::Rain));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 5, fHistoryGet(s_stHistory, 1002, EHistory::Wind));
}

static void test_health_days() {
  static THealthLog s_stLog;
  memset(&s_stLog, 0xA5, sizeof(s_stLog)); // as after a power cut
  TEST_ASSERT_FALSE(bHealthBegin(s_stLog));
  TEST_ASSERT_NULL(pstHealthDay(s_stLog, 0));
  vHealthCount(s_stLog, EProblem::Rain); // the date is not known yet
  TEST_ASSERT_TRUE(bHealthSetDay(s_stLog, 20261231));
  TEST_ASSERT_FALSE(bHealthSetDay(s_stLog, 20261231)); // nothing to store
  vHealthCount(s_stLog, EProblem::Rain);
  vHealthCount(s_stLog, EProblem::Jump);
  TEST_ASSERT_TRUE(bHealthBegin(s_stLog)); // a restart keeps it
  TEST_ASSERT_TRUE(bHealthSetDay(s_stLog, 20261231));
  TEST_ASSERT_EQUAL(2, pstHealthDay(s_stLog, 0)->au16Counts[3]);
  TEST_ASSERT_EQUAL(1, pstHealthDay(s_stLog, 0)->au16Counts[4]);
  TEST_ASSERT_TRUE(bHealthSetDay(s_stLog, 20270101));
  TEST_ASSERT_EQUAL(0, pstHealthDay(s_stLog, 0)->au16Counts[3]);
  TEST_ASSERT_FALSE(bHealthSetDay(s_stLog, 20261231)); // the clock went back a little
  TEST_ASSERT_EQUAL(20270101, pstHealthDay(s_stLog, 0)->u32Date);
  for (uint32_t i = 2; i <= 20; i++) {
    bHealthSetDay(s_stLog, 20270100 + i);
  }
  TEST_ASSERT_EQUAL(20270120, pstHealthDay(s_stLog, 0)->u32Date);
  TEST_ASSERT_EQUAL(20270107, pstHealthDay(s_stLog, k_u32HealthDays - 1)->u32Date);
  TEST_ASSERT_NULL(pstHealthDay(s_stLog, k_u32HealthDays));
  for (uint32_t i = 0; i < 70000; i++) {
    vHealthCount(s_stLog, EProblem::Wind);
  }
  bHealthSetDay(s_stLog, 20270120);
  vHealthCount(s_stLog, EProblem::Wind);
  bHealthSetDay(s_stLog, 20270120);
  TEST_ASSERT_EQUAL(65535, pstHealthDay(s_stLog, 0)->au16Counts[0]); // stays at the top
}

static void test_health_restarts() {
  static THealthLog s_stLog;
  s_stLog.u32Checksum = 1;
  bHealthBegin(s_stLog);
  TEST_ASSERT_FALSE(bHealthSetRestartTime(s_stLog, 1000)); // no restart yet
  vHealthAddRestart(s_stLog, ERestart::PowerOn);
  vHealthAddRestart(s_stLog, ERestart::Crash); // before the time of the first was known
  TEST_ASSERT_FALSE(bHealthSetRestartTime(s_stLog, 0));
  TEST_ASSERT_TRUE(bHealthSetRestartTime(s_stLog, 2000));
  TEST_ASSERT_FALSE(bHealthSetRestartTime(s_stLog, 3000));
  TEST_ASSERT_EQUAL(2000, pstHealthRestart(s_stLog, 0)->u32Epoch);
  TEST_ASSERT_EQUAL(0, pstHealthRestart(s_stLog, 1)->u32Epoch);
  TEST_ASSERT_TRUE(pstHealthRestart(s_stLog, 0)->eReason == ERestart::Crash);
  TEST_ASSERT_NULL(pstHealthRestart(s_stLog, 2));
  for (int i = 0; i < 30; i++) {
    vHealthAddRestart(s_stLog, ERestart::Routine);
  }
  TEST_ASSERT_TRUE(bHealthBegin(s_stLog));
  TEST_ASSERT_NULL(pstHealthRestart(s_stLog, k_u32HealthRestarts));
  TEST_ASSERT_EQUAL(30, s_stLog.au16Reasons[static_cast<size_t>(ERestart::Routine)]);
  TEST_ASSERT_EQUAL(1, s_stLog.au16Reasons[static_cast<size_t>(ERestart::Crash)]);
  TEST_ASSERT_EQUAL(2000, s_stLog.u32Since);
  for (size_t i = 1; i < k_nRestartReasons; i++) { // every reason has a text
    TEST_ASSERT_TRUE(strcmp("unknown", szRestartText(static_cast<ERestart>(i))) != 0);
  }
}

static void test_history_from_file() {
  static THistory s_stHistory, s_stFile;
  s_stHistory.u32Checksum = 1;
  bHistoryBegin(s_stHistory);
  const float afValues[k_nHistoryValues] = {5, 5, 5, 5, 5, 5, 5};
  vHistoryAdd(s_stHistory, 1000, afValues);
  memcpy(&s_stFile, &s_stHistory, sizeof(s_stFile));
  memset(&s_stHistory, 0xFF, sizeof(s_stHistory)); // power cut
  TEST_ASSERT_FALSE(bHistoryBegin(s_stHistory));
  memcpy(&s_stHistory, &s_stFile, sizeof(s_stFile));
  TEST_ASSERT_TRUE(bHistoryBegin(s_stHistory));
  vHistoryAdd(s_stHistory, 1010, afValues); // the time without power is a gap
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 5, fHistoryGet(s_stHistory, 1000, EHistory::Wind));
  TEST_ASSERT_TRUE(isnan(fHistoryGet(s_stHistory, 1005, EHistory::Wind)));
}

static void test_jump_dropped() {
  CJumpFilter oFilter(5.0f);
  TEST_ASSERT_EQUAL_FLOAT(20, oFilter.fFilter(20)); // the first one is accepted
  TEST_ASSERT_EQUAL_FLOAT(24, oFilter.fFilter(24));
  TEST_ASSERT_FALSE(oFilter.bUnconfirmed());
  TEST_ASSERT_EQUAL_FLOAT(24, oFilter.fFilter(-40));
  TEST_ASSERT_TRUE(oFilter.bUnconfirmed());
  TEST_ASSERT_FALSE(oFilter.bTakeWrongJump()); // not known yet
  TEST_ASSERT_EQUAL_FLOAT(23, oFilter.fFilter(23));
  TEST_ASSERT_FALSE(oFilter.bUnconfirmed());
  TEST_ASSERT_TRUE(oFilter.bTakeWrongJump());
  TEST_ASSERT_FALSE(oFilter.bTakeWrongJump()); // told once
  TEST_ASSERT_TRUE(isnan(oFilter.fFilter(NAN)));
  TEST_ASSERT_EQUAL_FLOAT(22, oFilter.fFilter(22)); // works again
}

static void test_jump_confirmed() {
  CJumpFilter oFilter(5.0f);
  oFilter.fFilter(30);
  TEST_ASSERT_EQUAL_FLOAT(30, oFilter.fFilter(20)); // a storm front
  TEST_ASSERT_EQUAL_FLOAT(19, oFilter.fFilter(19));
  TEST_ASSERT_FALSE(oFilter.bUnconfirmed());
  TEST_ASSERT_FALSE(oFilter.bTakeWrongJump());
  oFilter.fFilter(80);
  TEST_ASSERT_TRUE(isnan(oFilter.fFilter(NAN))); // the sensor failed: nothing left to confirm
  TEST_ASSERT_FALSE(oFilter.bUnconfirmed());
  TEST_ASSERT_EQUAL_FLOAT(19, oFilter.fFilter(80));
}

static void test_jump_noise() { // readings that never agree must not keep an old value alive
  CJumpFilter oFilter(5.0f);
  oFilter.fFilter(20);
  TEST_ASSERT_EQUAL_FLOAT(20, oFilter.fFilter(40));
  TEST_ASSERT_EQUAL_FLOAT(20, oFilter.fFilter(60));
  TEST_ASSERT_EQUAL_FLOAT(20, oFilter.fFilter(80));
  TEST_ASSERT_TRUE(oFilter.bUnconfirmed());
  TEST_ASSERT_TRUE(isnan(oFilter.fFilter(100)));
  TEST_ASSERT_FALSE(oFilter.bUnconfirmed()); // back to the normal interval
  TEST_ASSERT_TRUE(isnan(oFilter.fFilter(40)));
  TEST_ASSERT_EQUAL_FLOAT(21, oFilter.fFilter(21));
}

static void test_rain_queue_clear() {
  CFakeStorage oStorage;
  CRainQueue oQueue(oStorage);
  oQueue.vBegin();
  TEST_ASSERT_TRUE(oQueue.bClear());
  for (uint32_t i = 1; i <= 250; i++) {
    oQueue.bAppend({i * 3600, i});
  }
  TEST_ASSERT_TRUE(oQueue.bClear());
  TEST_ASSERT_EQUAL_UINT32(0, oQueue.u32GetCount());
  TEST_ASSERT_TRUE(oQueue.bAppend({3600, 1}));
  TEST_ASSERT_EQUAL_UINT32(1, oQueue.u32GetCount());
}

static void test_rain_entry_json() {
  char szText[96];
  const TRainEntry stEntry = {static_cast<uint32_t>(n32DayNumber(2027, 1, 1)) * 86400u + 46800u,
                              27940};
  TEST_ASSERT_TRUE(nRainEntryToJson(stEntry, 8, 1.5f, szText, sizeof(szText)) > 0);
  TEST_ASSERT_EQUAL_STRING("{\"created_at\":\"2027-01-01 13:00:00 +0000\",\"field8\":4.1910}",
                           szText);
  TEST_ASSERT_EQUAL_UINT32(0, nRainEntryToJson(stEntry, 8, 1.5f, szText, 20));
}

// 60 days with long outages, lost replies and restarts that lose the last minutes of the
// stored state. ThingSpeak must end up with the rain of every hour, at the right time.
static void test_rain_offline_simulation() {
  CFakeStorage oStorage;
  CRainQueue oQueue(oStorage);
  oQueue.vBegin();
  CRainTracker oRain;
  oRain.vConfigure(0, 60, ERainUpload::PerPeriod);
  TRainState stSaved = {};
  std::map<uint32_t, uint32_t> oTrue;       // end of the hour -> rain that fell
  std::map<uint32_t, uint32_t> oThingSpeak; // the same, as received
  static TRainEntry s_astBatch[CRainQueue::k_nBlockEntries];
  uint32_t u32Random = 99, u32Counter = 0;

  const auto vRestart = [&]() { // the sensor keeps its power and its counter
    CRainTracker oNew;
    oNew.vConfigure(0, 60, ERainUpload::PerPeriod);
    oNew.vRestore(stSaved);
    oRain = oNew;
    oQueue.vBegin();
  };
  int nLogged = 0, nCrashes = 0;
  const auto vStoreFinished = [&]() {
    TRainEntry stEntry;
    if (oRain.bGetFinished(stEntry) && oQueue.bAppend(stEntry)) {
      nLogged++;
      if (nLogged % 5 == 0) { // a restart before the state could be saved
        nCrashes++;
        vRestart();
        return;
      }
      oRain.vOnUploaded(stEntry.u32Units);
      stSaved = oRain.stGetState();
    }
  };
  const int nMinutes = 60 * 1440;
  for (int nMinute = 0; nMinute <= nMinutes; nMinute++) {
    u32Random = u32Random * 1103515245u + 12345u;
    const uint32_t u32Bits = u32Random >> 16;
    const bool bOnline = nMinute / 1440 % 9 < 3 || nMinute > nMinutes - 1440; // 6 days offline
    TLocalTime stTime = stAt(2027, 1, 1, nMinute % 1440 / 60, nMinute % 60);
    const int nDay = nMinute / 1440;
    stTime.nMonth = nDay < 31 ? 1 : nDay < 59 ? 2 : 3;
    stTime.nDay = nDay < 31 ? nDay + 1 : nDay < 59 ? nDay - 30 : nDay - 58;
    stTime.u32Epoch += nDay * 86400u;

    if (u32Bits % 211 == 0) {
      vRestart();
    }
    vStoreFinished();
    oRain.bSetTime(stTime);
    vStoreFinished();
    oRain.vAddCounter(u32Counter);

    const uint32_t u32End = stTime.u32Epoch / 3600 * 3600 + 3600;
    if (nMinute < nMinutes) {
      // Rain in the first half hour only, so a restart cannot move it to the next hour.
      const uint32_t u32Units = nMinute % 60 < 30 && u32Bits % 11 == 0 ? 2794 : 0;
      u32Counter += u32Units;
      oRain.vAddCounter(u32Counter);
      oTrue[u32End] += u32Units;
    }
    if (nMinute % 60 % 5 == 4) {
      stSaved = oRain.stGetState();
    }
    if (bOnline) {
      const size_t nEntries = oQueue.nPeek(s_astBatch);
      for (size_t i = 0; i < nEntries; i++) { // ThingSpeak rejects a time it already has
        oThingSpeak.insert({s_astBatch[i].u32EndEpoch, s_astBatch[i].u32Units});
      }
      if (u32Bits % 3 != 0) { // otherwise the reply was lost
        TEST_ASSERT_TRUE(oQueue.bRemoveOldest());
      }
    }
  }
  TEST_ASSERT_TRUE(nCrashes > 50);
  TEST_ASSERT_EQUAL_UINT32(0, oQueue.u32GetCount());
  TEST_ASSERT_EQUAL_UINT32(oTrue.size(), oThingSpeak.size());
  for (const auto &oHour : oTrue) {
    TEST_ASSERT_EQUAL_UINT32(oHour.second, oThingSpeak[oHour.first]);
  }
}

static void test_upload_log() {
  TUploadLog stLog;
  memset(&stLog, 0xA5, sizeof(stLog)); // memory content after a power cut
  vUploadLogBegin(stLog);
  TEST_ASSERT_EQUAL_UINT32(0, stLog.u32Total);
  TEST_ASSERT_NULL(pstUploadLogGet(stLog, 0));
  for (uint32_t i = 1; i <= 25; i++) {
    vUploadLogStart(stLog, i, i % 2 == 0);
    vUploadLogFinish(stLog, i * 100, i == 7 ? -304 : 200,
                     i == 7 ? EUploadResult::Timeout : EUploadResult::Ok);
  }
  vUploadLogBegin(stLog); // a restart keeps the content
  TEST_ASSERT_EQUAL_UINT32(25, stLog.u32Total);
  TEST_ASSERT_EQUAL_UINT32(1, stLog.u32Failed);
  TEST_ASSERT_EQUAL_UINT32(1, stLog.u32Timeouts);
  TEST_ASSERT_EQUAL_UINT32(2500, stLog.u32LongestMs);
  TEST_ASSERT_EQUAL_UINT32(25, pstUploadLogGet(stLog, 0)->u32Epoch);
  TEST_ASSERT_EQUAL_UINT32(6, pstUploadLogGet(stLog, 19)->u32Epoch);
  TEST_ASSERT_EQUAL_INT(-304, pstUploadLogGet(stLog, 18)->n16Status);
  TEST_ASSERT_NULL(pstUploadLogGet(stLog, 20));

  vUploadLogStart(stLog, 26, false);
  vUploadLogBegin(stLog); // the watchdog restarted the station during the upload
  TEST_ASSERT_TRUE(pstUploadLogGet(stLog, 0)->eResult == EUploadResult::Interrupted);
  TEST_ASSERT_EQUAL_UINT32(2, stLog.u32Failed);
  vUploadLogBegin(stLog);
  TEST_ASSERT_EQUAL_UINT32(2, stLog.u32Failed); // counted only once

  stLog.u32Total ^= 1;
  vUploadLogBegin(stLog);
  TEST_ASSERT_EQUAL_UINT32(0, stLog.u32Total);
}

static void test_uploads_keep_period_end_free() {
  TLocalTime stTime = stAt(2027, 1, 1, 12, 59);
  const uint32_t u32Minute = stTime.u32Epoch;
  const auto bNear = [&](int nHour, int nMinute, uint32_t u32Second, uint32_t u32Period) {
    stTime.u32MinuteOfDay = static_cast<uint32_t>(nHour * 60 + nMinute);
    stTime.u32Epoch = u32Minute + u32Second;
    return bNearPeriodEnd(stTime, u32Period);
  };
  TEST_ASSERT_FALSE(bNear(12, 59, 29, 60));
  TEST_ASSERT_TRUE(bNear(12, 59, 30, 60));
  TEST_ASSERT_TRUE(bNear(13, 0, 0, 60));
  TEST_ASSERT_TRUE(bNear(13, 0, 2, 60));
  TEST_ASSERT_FALSE(bNear(13, 0, 3, 60));
  TEST_ASSERT_FALSE(bNear(12, 59, 40, 1440));
  TEST_ASSERT_TRUE(bNear(23, 59, 40, 1000)); // midnight ends a period that does not fit
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_wind_speed_follows_datasheet);
  RUN_TEST(test_wind_speed_is_clamped);
  RUN_TEST(test_direction_matches_table_with_noise);
  RUN_TEST(test_direction_rejects_out_of_range);
  RUN_TEST(test_direction_average_wraps_north);
  RUN_TEST(test_averages_without_data);
  RUN_TEST(test_mean_resets_after_take);
  RUN_TEST(test_vpd);
  RUN_TEST(test_heat_index);
  RUN_TEST(test_rain_counts_sensor_restart);
  RUN_TEST(test_rain_survives_restart);
  RUN_TEST(test_rain_after_long_power_cut);
  RUN_TEST(test_rain_ignores_small_steps_back);
  RUN_TEST(test_day_number);
  RUN_TEST(test_rain_three_year_simulation);
  RUN_TEST(test_rain_uploads_add_up);
  RUN_TEST(test_rain_today_upload_waits_for_time);
  RUN_TEST(test_upload_keeps_data_until_success);
  RUN_TEST(test_upload_timer_survives_rollover);
  RUN_TEST(test_wind_calibration);
  RUN_TEST(test_settings_table_is_consistent);
  RUN_TEST(test_settings_reject_bad_numbers);
  RUN_TEST(test_settings_text_limits);
  RUN_TEST(test_settings_conflicts);
  RUN_TEST(test_wind_range_changes_as_a_whole);
  RUN_TEST(test_settings_problems_name_the_field);
  RUN_TEST(test_unit_settings);
  RUN_TEST(test_json_escape);
  RUN_TEST(test_session_ends_without_activity);
  RUN_TEST(test_session_places_and_rollover);
  RUN_TEST(test_login_guard);
  RUN_TEST(test_cookie);
  RUN_TEST(test_history);
  RUN_TEST(test_i2c_devices);
  RUN_TEST(test_measure_time);
  RUN_TEST(test_api_text);
  RUN_TEST(test_wifi_signal);
  RUN_TEST(test_wifi_details);
  RUN_TEST(test_setup_network_password);
  RUN_TEST(test_host_name);
  RUN_TEST(test_upload_backs_off_and_recovers);
  RUN_TEST(test_button_left_down_opens_portal_once);
  RUN_TEST(test_button_down_at_boot_is_ignored);
  RUN_TEST(test_button_three_presses_reset);
  RUN_TEST(test_button_slow_presses_and_bounce_do_not_reset);
  RUN_TEST(test_calibration_maths);
  RUN_TEST(test_steady_sampler);
  RUN_TEST(test_maintenance_ends_by_itself);
  RUN_TEST(test_state_follows_the_sensors);
  RUN_TEST(test_state_ignores_short_changes);
  RUN_TEST(test_state_mode_comes_first);
  RUN_TEST(test_state_reason);
  RUN_TEST(test_state_log);
  RUN_TEST(test_rain_ignores_test_water);
  RUN_TEST(test_rain_period_end_times);
  RUN_TEST(test_rain_queue_full_and_damaged);
  RUN_TEST(test_rain_reset_today);
  RUN_TEST(test_rain_reset_today_keeps_finished_period);
  RUN_TEST(test_rain_reset_all);
  RUN_TEST(test_rain_gauge_test_results);
  RUN_TEST(test_history_clear_rain);
  RUN_TEST(test_rain_queue_clear);
  RUN_TEST(test_rain_entry_json);
  RUN_TEST(test_rain_offline_simulation);
  RUN_TEST(test_upload_log);
  RUN_TEST(test_health_days);
  RUN_TEST(test_health_restarts);
  RUN_TEST(test_history_from_file);
  RUN_TEST(test_jump_dropped);
  RUN_TEST(test_jump_confirmed);
  RUN_TEST(test_jump_noise);
  RUN_TEST(test_uploads_keep_period_end_free);
  return UNITY_END();
}
