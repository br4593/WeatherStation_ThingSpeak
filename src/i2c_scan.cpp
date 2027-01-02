#include "i2c_scan.h"

#include <Preferences.h>
#include <i2c_devices.h>

#include "config.h"
#include "i2c_bus.h"
#include "settings.h"
#include "station_mode.h"
#include "web_json.h"

static constexpr char k_szStorageName[] = "i2c";
static constexpr char k_szKeySeen[] = "seen";
static constexpr uint8_t k_u8ProbesPerCall = 4;
static constexpr uint32_t k_u32LimitMs = 3000; // a stuck bus answers slowly

struct TAddressSet {
  uint8_t au8Bits[16];
  bool bHas(uint8_t u8Address) const { return au8Bits[u8Address / 8] >> (u8Address % 8) & 1; }
  void vAdd(uint8_t u8Address) { au8Bits[u8Address / 8] |= 1 << (u8Address % 8); }
};

static EI2cScan s_eState = EI2cScan::None;
static uint8_t s_u8Next = k_u8I2cFirst;
static uint32_t s_u32BusyMs = 0;
static TAddressSet s_stFound = {};
static TAddressSet s_stBefore = {}; // the result of the scan before this one
static bool s_bHasBefore = false;
static int16_t s_an16ChipIds[2] = {-1, -1}; // 0x76 and 0x77

void vI2cScanStart() {
  Preferences oStorage;
  s_bHasBefore = false;
  if (oStorage.begin(k_szStorageName, true)) {
    s_bHasBefore = oStorage.getBytes(k_szKeySeen, &s_stBefore, sizeof(s_stBefore)) ==
                   sizeof(s_stBefore);
    oStorage.end();
  }
  s_stFound = {};
  s_an16ChipIds[0] = s_an16ChipIds[1] = -1;
  s_u8Next = k_u8I2cFirst;
  s_u32BusyMs = 0;
  s_eState = EI2cScan::Running;
}

static void vFinish() {
  s_eState = EI2cScan::Done;
  if (s_bHasBefore && memcmp(&s_stFound, &s_stBefore, sizeof(s_stFound)) == 0) {
    return; // nothing changed: spare the flash
  }
  Preferences oStorage;
  if (oStorage.begin(k_szStorageName, false)) {
    oStorage.putBytes(k_szKeySeen, &s_stFound, sizeof(s_stFound));
    oStorage.end();
  }
}

void vI2cScanUpdate() {
  if (s_eState != EI2cScan::Running) {
    return;
  }
  const uint32_t u32StartMs = millis();
  for (uint8_t i = 0; i < k_u8ProbesPerCall && s_u8Next <= k_u8I2cLast; i++, s_u8Next++) {
    if (!bI2cProbe(s_u8Next)) {
      continue;
    }
    s_stFound.vAdd(s_u8Next);
    uint8_t u8Id = 0;
    if (bI2cHasChipId(s_u8Next) && bI2cReadRegister(s_u8Next, k_u8ChipIdRegister, &u8Id, 1)) {
      s_an16ChipIds[s_u8Next - 0x76] = u8Id;
    }
  }
  s_u32BusyMs += millis() - u32StartMs;
  if (s_u32BusyMs > k_u32LimitMs) {
    s_eState = EI2cScan::BusError;
  } else if (s_u8Next > k_u8I2cLast) {
    vFinish();
  }
}

static bool bIsInUse(uint8_t u8Address) {
  const uint8_t u8Fitted = u8SensorsFitted();
  return (u8Address == g_stSettings.u32AddressAds1115 && (u8Fitted & k_u8SensorWind)) ||
         (u8Address == g_stSettings.u32AddressSht31 && (u8Fitted & k_u8SensorClimate)) ||
         (u8Address == g_stSettings.u32AddressBme280 && (u8Fitted & k_u8SensorPressure)) ||
         (u8Address == k_u8AddressRain && (u8Fitted & k_u8SensorRain));
}

static String strDevice(uint8_t u8Address) {
  const bool bFound = s_stFound.bHas(u8Address);
  const bool bInUse = bIsInUse(u8Address);
  int nChipId = bI2cHasChipId(u8Address) ? s_an16ChipIds[u8Address - 0x76] : -1;
  if (!bFound && bInUse) {
    nChipId = k_u8ChipIdBme280; // name the sensor that should be there
  }
  const TI2cDevice stDevice = stI2cIdentify(u8Address, nChipId);
  char szAddress[8];
  snprintf(szAddress, sizeof(szAddress), "0x%02X", u8Address);
  String strJson = "{";
  vAddText(strJson, "address", szAddress);
  vAddText(strJson, "name", stDevice.szName);
  vAddBool(strJson, "supported", stDevice.bSupported);
  vAddBool(strJson, "certain", stDevice.bCertain);
  vAddBool(strJson, "found", bFound);
  vAddBool(strJson, "inUse", bInUse);
  vAddBool(strJson, "isNew", bFound && s_bHasBefore && !s_stBefore.bHas(u8Address));
  vAddText(strJson, "key", stDevice.szSetting != nullptr ? stDevice.szSetting : "");
  return strJson + "}";
}

void vI2cScanAddJson(String &strJson) {
  vAddInteger(strJson, "scan", static_cast<long>(s_eState));
  vAddInteger(strJson, "progress",
              100L * (s_u8Next - k_u8I2cFirst) / (k_u8I2cLast - k_u8I2cFirst + 1));
  String strList = "[";
  if (s_eState == EI2cScan::Done) {
    for (uint8_t i = k_u8I2cFirst; i <= k_u8I2cLast; i++) {
      if (s_stFound.bHas(i) || bIsInUse(i) || (s_bHasBefore && s_stBefore.bHas(i))) {
        strList += (strList.length() > 1 ? "," : "") + strDevice(i);
      }
    }
  }
  vAddJson(strJson, "devices", (strList + "]").c_str());
}
