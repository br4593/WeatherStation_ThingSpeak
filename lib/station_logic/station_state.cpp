#include "station_state.h"

#include <stdio.h>
#include <string.h>

const char *szStationState(EStationState eState) {
  switch (eState) {
  case EStationState::Init: return "INIT";
  case EStationState::Oper: return "OPER";
  case EStationState::ErrOper: return "ERR_OPER";
  case EStationState::Fault: return "FAULT";
  case EStationState::Maintenance: return "MAINT";
  case EStationState::Off: return "OFF";
  }
  return "";
}

void vStationReason(EStationState eState, uint8_t u8Failing, char *szText, size_t nSize) {
  static const struct {
    uint8_t u8Sensor;
    const char *szName;
  } k_astSensors[] = {{k_u8SensorWind, "wind sensors"},
                      {k_u8SensorClimate, "temperature sensor"},
                      {k_u8SensorPressure, "pressure sensor"},
                      {k_u8SensorRain, "rain gauge"}};
  szText[0] = '\0';
  if (eState == EStationState::Fault) {
    snprintf(szText, nSize, "%s", u8Failing == 0 ? "no sensor is fitted" : "no sensor responds");
  } else if (eState == EStationState::ErrOper) {
    for (const auto &stSensor : k_astSensors) {
      if (u8Failing & stSensor.u8Sensor) {
        const size_t nUsed = strlen(szText);
        snprintf(szText + nUsed, nSize - nUsed, "%s%s", nUsed > 0 ? ", " : "", stSensor.szName);
      }
    }
  }
}

bool CStationState::bSet(EStationState eState, uint8_t u8Failing) {
  const bool bChanged = eState != m_eState;
  m_eState = eState;
  m_u8Failing = u8Failing;
  m_bDiffers = false;
  return bChanged;
}

bool CStationState::bUpdate(uint32_t u32NowMs, EStationMode eMode, const TSensorHealth &stHealth) {
  if (eMode != EStationMode::Run) {
    return bSet(eMode == EStationMode::Off ? EStationState::Off : EStationState::Maintenance, 0);
  }
  if (m_eState == EStationState::Off || m_eState == EStationState::Maintenance) {
    return bSet(EStationState::Init, 0);
  }

  const uint8_t u8Failing = stHealth.u8Failing & stHealth.u8Fitted;
  const EStationState eHealth = u8Failing == stHealth.u8Fitted ? EStationState::Fault
                                : u8Failing != 0               ? EStationState::ErrOper
                                                               : EStationState::Oper;
  if (m_eState == EStationState::Init) {
    return stHealth.bChecked && bSet(eHealth, u8Failing);
  }
  if (eHealth == m_eState) {
    return bSet(eHealth, u8Failing); // perhaps another sensor than before
  }
  // Measured from the first difference: a health that keeps changing is not a healthy one.
  if (!m_bDiffers) {
    m_bDiffers = true;
    m_u32DiffersMs = u32NowMs;
  }
  return u32NowMs - m_u32DiffersMs >= k_u32HoldMs && bSet(eHealth, u8Failing);
}

// ---- The last changes ----

static uint32_t u32Checksum(const TStateLog &stLog) { // FNV-1a
  const uint8_t *pu8Data = reinterpret_cast<const uint8_t *>(&stLog);
  uint32_t u32Hash = 2166136261u;
  for (size_t i = 0; i < offsetof(TStateLog, u32Checksum); i++) {
    u32Hash = (u32Hash ^ pu8Data[i]) * 16777619u;
  }
  return u32Hash;
}

static TStateChange &stNewest(TStateLog &stLog) {
  return stLog.astChanges[(stLog.u32Total - 1) % k_u32StateLogSize];
}

void vStateLogBegin(TStateLog &stLog) {
  if (stLog.u32Checksum != u32Checksum(stLog)) {
    memset(&stLog, 0, sizeof(stLog));
    stLog.u32Checksum = u32Checksum(stLog);
  }
}

bool bStateLogAdd(TStateLog &stLog, uint32_t u32Epoch, EStationState eState, uint8_t u8Failing) {
  if (eState == EStationState::Init ||
      (stLog.u32Total > 0 && stNewest(stLog).eState == eState)) {
    return false;
  }
  stLog.u32Total++;
  TStateChange &stChange = stNewest(stLog);
  stChange.u32Epoch = u32Epoch;
  stChange.eState = eState;
  stChange.u8Failing = u8Failing;
  stLog.u32Checksum = u32Checksum(stLog);
  return true;
}

void vStateLogSetTime(TStateLog &stLog, uint32_t u32Epoch) {
  if (stLog.u32Total > 0) {
    stNewest(stLog).u32Epoch = u32Epoch;
    stLog.u32Checksum = u32Checksum(stLog);
  }
}

const TStateChange *pstStateLogGet(const TStateLog &stLog, uint32_t u32Age) {
  if (u32Age >= stLog.u32Total || u32Age >= k_u32StateLogSize) {
    return nullptr;
  }
  return &stLog.astChanges[(stLog.u32Total - 1 - u32Age) % k_u32StateLogSize];
}
