#include "health_log.h"

#include <string.h>

#include "checksum.h"

const char *szRestartText(ERestart eReason) {
  switch (eReason) {
  case ERestart::PowerOn: return "power on or reset button";
  case ERestart::ResetButton: return "reset button";
  case ERestart::Software: return "software restart";
  case ERestart::Crash: return "CRASH";
  case ERestart::Watchdog: return "WATCHDOG (the firmware was stuck)";
  case ERestart::Brownout: return "BROWNOUT (supply voltage too low)";
  case ERestart::Routine: return "routine restart";
  case ERestart::SettingsReset: return "settings reset with the config button";
  case ERestart::NewWifiFailed: return "new WiFi network failed, going back to the previous one";
  case ERestart::SetupComplete: return "first setup complete";
  case ERestart::NoReply: return "no reply from ThingSpeak for 2 hours";
  case ERestart::SettingsChanged: return "settings changed";
  case ERestart::FirmwareUpdate: return "firmware update";
  default: return "unknown";
  }
}

static uint32_t u32Checksum(const THealthLog &stLog) {
  return u32Fnv1a(&stLog, offsetof(THealthLog, u32Checksum));
}

static void vIncrease(uint16_t &u16Count, uint16_t u16More = 1) {
  u16Count = u16More > UINT16_MAX - u16Count ? UINT16_MAX : u16Count + u16More;
}

bool bHealthBegin(THealthLog &stLog) {
  if (stLog.u32Checksum == u32Checksum(stLog)) {
    return true;
  }
  memset(&stLog, 0, sizeof(stLog));
  stLog.u32Checksum = u32Checksum(stLog);
  return false;
}

void vHealthAddRestart(THealthLog &stLog, ERestart eReason) {
  if (eReason >= ERestart::Count) {
    eReason = ERestart::Unknown;
  }
  TRestart &stRestart = stLog.astRestarts[stLog.u32Restarts % k_u32HealthRestarts];
  stRestart.u32Epoch = 0;
  stRestart.eReason = eReason;
  stLog.u32Restarts++;
  vIncrease(stLog.au16Reasons[static_cast<size_t>(eReason)]);
  stLog.u32Checksum = u32Checksum(stLog);
}

bool bHealthSetRestartTime(THealthLog &stLog, uint32_t u32Epoch) {
  if (stLog.u32Restarts == 0 || u32Epoch == 0) {
    return false;
  }
  TRestart &stRestart = stLog.astRestarts[(stLog.u32Restarts - 1) % k_u32HealthRestarts];
  if (stRestart.u32Epoch != 0) {
    return false;
  }
  stRestart.u32Epoch = u32Epoch;
  if (stLog.u32Since == 0) {
    stLog.u32Since = u32Epoch;
  }
  stLog.u32Checksum = u32Checksum(stLog);
  return true;
}

void vHealthCount(THealthLog &stLog, EProblem eProblem) {
  vIncrease(stLog.au16Waiting[static_cast<size_t>(eProblem)]);
  stLog.u32Checksum = u32Checksum(stLog);
}

bool bHealthSetDay(THealthLog &stLog, uint32_t u32Date) {
  bool bChanged = false;
  // A clock that goes back a little at midnight must not start the old day again.
  if (stLog.u32Days == 0 || u32Date > pstHealthDay(stLog, 0)->u32Date) {
    THealthDay &stNew = stLog.astDays[stLog.u32Days % k_u32HealthDays];
    memset(&stNew, 0, sizeof(stNew));
    stNew.u32Date = u32Date;
    stLog.u32Days++;
    bChanged = true;
  }
  THealthDay &stDay = stLog.astDays[(stLog.u32Days - 1) % k_u32HealthDays];
  for (size_t i = 0; i < k_nProblems; i++) {
    if (stLog.au16Waiting[i] != 0) {
      vIncrease(stDay.au16Counts[i], stLog.au16Waiting[i]);
      stLog.au16Waiting[i] = 0;
      bChanged = true;
    }
  }
  if (bChanged) {
    stLog.u32Checksum = u32Checksum(stLog);
  }
  return bChanged;
}

const THealthDay *pstHealthDay(const THealthLog &stLog, uint32_t u32Age) {
  if (u32Age >= stLog.u32Days || u32Age >= k_u32HealthDays) {
    return nullptr;
  }
  return &stLog.astDays[(stLog.u32Days - 1 - u32Age) % k_u32HealthDays];
}

const TRestart *pstHealthRestart(const THealthLog &stLog, uint32_t u32Age) {
  if (u32Age >= stLog.u32Restarts || u32Age >= k_u32HealthRestarts) {
    return nullptr;
  }
  return &stLog.astRestarts[(stLog.u32Restarts - 1 - u32Age) % k_u32HealthRestarts];
}
