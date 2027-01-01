#include <initializer_list>
#include <math.h>
#include <settings_schema.h>
#include <station_logic.h>
#include <string.h>
#include <unity.h>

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

static void test_rain_accumulates_and_survives_sensor_restart() {
  CRainTracker oRain;
  TEST_ASSERT_FALSE(oRain.bSetDay(20270101));
  oRain.vAddCounter(1.0f);
  oRain.vAddCounter(3.0f);
  oRain.vAddCounter(0.5f); // the sensor restarted from zero
  TEST_ASSERT_EQUAL_FLOAT(3.5f, oRain.stGetState().fTotalMm);
}

static void test_rain_restored_after_reboot() {
  CRainTracker oBefore;
  oBefore.bSetDay(20270101);
  oBefore.vAddCounter(2.0f);
  CRainTracker oAfter;
  oAfter.vRestore(oBefore.stGetState());
  oAfter.vAddCounter(2.5f); // the sensor kept its power
  TEST_ASSERT_FALSE(oAfter.bSetDay(20270101));
  TEST_ASSERT_EQUAL_FLOAT(2.5f, oAfter.stGetState().fTotalMm);
}

static void test_rain_clears_at_midnight_only() {
  CRainTracker oRain;
  oRain.vAddCounter(1.0f); // clock not set yet
  TEST_ASSERT_FALSE(oRain.bSetDay(20270101));
  TEST_ASSERT_EQUAL_FLOAT(1.0f, oRain.stGetState().fTotalMm);
  TEST_ASSERT_TRUE(oRain.bSetDay(20270102));
  TEST_ASSERT_EQUAL_FLOAT(0.0f, oRain.stGetState().fTotalMm);
  oRain.vCounterCleared();
  oRain.vAddCounter(0.25f);
  TEST_ASSERT_EQUAL_FLOAT(0.25f, oRain.stGetState().fTotalMm);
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
  for (size_t i = 0; i < k_nSettingCount; i++) {
    if (strcmp(k_astSettings[i].szKey, szKey) == 0) {
      return k_astSettings[i];
    }
  }
  TEST_FAIL_MESSAGE(szKey);
  return k_astSettings[0];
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
  szLong[65] = '\0';
  TEST_ASSERT_FALSE(bSettingFromText(stFind("web_pass"), szLong, stSettings));
  szLong[64] = '\0';
  TEST_ASSERT_TRUE(bSettingFromText(stFind("web_pass"), szLong, stSettings));
  TEST_ASSERT_EQUAL_STRING(szLong, stSettings.szWebPassword);
  TEST_ASSERT_EQUAL_STRING("", stSettings.szPortalName); // the next member is untouched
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

static void test_wifi_details() {
  TEST_ASSERT_TRUE(bWifiDetailsValid("home", "12345678"));
  TEST_ASSERT_TRUE(bWifiDetailsValid("cafe", ""));
  TEST_ASSERT_FALSE(bWifiDetailsValid("home", "1234567"));
  TEST_ASSERT_FALSE(bWifiDetailsValid("", "12345678"));
  TEST_ASSERT_FALSE(bWifiDetailsValid("123456789012345678901234567890123", "12345678"));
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
  RUN_TEST(test_rain_accumulates_and_survives_sensor_restart);
  RUN_TEST(test_rain_restored_after_reboot);
  RUN_TEST(test_rain_clears_at_midnight_only);
  RUN_TEST(test_upload_keeps_data_until_success);
  RUN_TEST(test_upload_timer_survives_rollover);
  RUN_TEST(test_wind_calibration);
  RUN_TEST(test_settings_table_is_consistent);
  RUN_TEST(test_settings_reject_bad_numbers);
  RUN_TEST(test_settings_text_limits);
  RUN_TEST(test_settings_conflicts);
  RUN_TEST(test_wifi_details);
  return UNITY_END();
}
