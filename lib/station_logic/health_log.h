#ifndef HEALTH_LOG_H
#define HEALTH_LOG_H

// How often the sensors failed on each day, and why the station restarted. No hardware access.

#include <stddef.h>
#include <stdint.h>

// Stored as numbers: add new reasons before Count, and never change the order.
enum class ERestart : uint8_t {
  Unknown,
  PowerOn,
  ResetButton,
  Software, // without a reason from this firmware
  Crash,
  Watchdog,
  Brownout,
  Routine,
  SettingsReset,
  NewWifiFailed,
  SetupComplete,
  NoReply,
  SettingsChanged,
  FirmwareUpdate,
  Count
};
constexpr size_t k_nRestartReasons = static_cast<size_t>(ERestart::Count);
const char *szRestartText(ERestart eReason);

// The first four follow the sensor bits in station_state.h.
enum class EProblem : uint8_t { Wind, Climate, Pressure, Rain, Jump, Count };
constexpr size_t k_nProblems = static_cast<size_t>(EProblem::Count);
constexpr uint32_t k_u32HealthDays = 14;
constexpr uint32_t k_u32HealthRestarts = 20;

struct THealthDay {
  uint32_t u32Date; // local date as YYYYMMDD
  uint16_t au16Counts[k_nProblems];
  uint16_t u16Unused;
};

struct TRestart {
  uint32_t u32Epoch; // 0 = not known
  ERestart eReason;
  uint8_t au8Unused[3];
};

// Lives in memory that keeps its content during a restart, so it has no constructor.
struct THealthLog {
  uint32_t u32Since; // the first restart with a known time
  uint32_t u32Days;  // days recorded so far, day n is at (n - 1) % k_u32HealthDays
  uint32_t u32Restarts;
  uint16_t au16Reasons[k_nRestartReasons]; // since u32Since
  uint16_t au16Waiting[k_nProblems];       // counted before the date was known
  uint8_t au8Unused[2];
  THealthDay astDays[k_u32HealthDays];
  TRestart astRestarts[k_u32HealthRestarts];
  uint32_t u32Checksum;
};

// Returns false, and clears the log, if the content is not valid, as after a power cut.
bool bHealthBegin(THealthLog &stLog);
void vHealthAddRestart(THealthLog &stLog, ERestart eReason);
// Gives the newest restart its time. Returns false if it already has one.
bool bHealthSetRestartTime(THealthLog &stLog, uint32_t u32Epoch);
void vHealthCount(THealthLog &stLog, EProblem eProblem);
// Call with the date of now: moves what was counted to that day. Returns true on a change.
bool bHealthSetDay(THealthLog &stLog, uint32_t u32Date);

// Age 0 is the newest. Returns nullptr when there are no more.
const THealthDay *pstHealthDay(const THealthLog &stLog, uint32_t u32Age);
const TRestart *pstHealthRestart(const THealthLog &stLog, uint32_t u32Age);

#endif // HEALTH_LOG_H
