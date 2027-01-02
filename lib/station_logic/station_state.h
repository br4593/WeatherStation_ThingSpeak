#ifndef STATION_STATE_H
#define STATION_STATE_H

// The operational state of the station. No hardware access.
// The admin chooses a mode and the sensors give the health. The state follows from both, so
// a broken sensor can never end maintenance or switch the station on.

#include <stddef.h>
#include <stdint.h>

enum class EStationMode : uint8_t { Run = 0, Maintenance = 1, Off = 2 };

// The web page uses these numbers.
enum class EStationState : uint8_t {
  Init = 0,        // the sensors are not checked yet
  Oper = 1,        // every fitted sensor works
  ErrOper = 2,     // at least one fitted sensor does not respond
  Fault = 3,       // no fitted sensor responds, or none is fitted
  Maintenance = 4, // uploads and recording are paused
  Off = 5,         // nothing is measured
};

// One bit for each sensor
enum : uint8_t {
  k_u8SensorWind = 0x01,
  k_u8SensorClimate = 0x02,
  k_u8SensorPressure = 0x04,
  k_u8SensorRain = 0x08,
};

struct TSensorHealth {
  bool bChecked;     // every fitted sensor was checked at least once
  uint8_t u8Fitted;  // the sensors that should be there
  uint8_t u8Failing; // those of them that do not respond
};

const char *szStationState(EStationState eState); // for example "ERR_OPER"
// Why the state is not OPER, in English. "" when there is nothing to tell.
void vStationReason(EStationState eState, uint8_t u8Failing, char *szText, size_t nSize);

class CStationState {
public:
  // A change of the sensors' health must last this long, so one bad read changes nothing.
  static constexpr uint32_t k_u32HoldMs = 60 * 1000;

  // Call regularly. Returns true when the state changed.
  bool bUpdate(uint32_t u32NowMs, EStationMode eMode, const TSensorHealth &stHealth);
  EStationState eGetState() const { return m_eState; }
  uint8_t u8GetFailing() const { return m_u8Failing; } // the sensors that explain the state

private:
  bool bSet(EStationState eState, uint8_t u8Failing);

  EStationState m_eState = EStationState::Init;
  uint8_t m_u8Failing = 0;
  bool m_bDiffers = false; // the health does not match the state
  uint32_t m_u32DiffersMs = 0;
};

// ---- The last changes ----

struct TStateChange {
  uint32_t u32Epoch; // seconds since 1970, 0 = the time was not known
  EStationState eState;
  uint8_t u8Failing;
};

constexpr uint32_t k_u32StateLogSize = 10;

// Lives in memory that keeps its content during a restart, so it has no constructor.
struct TStateLog {
  uint32_t u32Total;
  TStateChange astChanges[k_u32StateLogSize]; // change n is at n % size
  uint32_t u32Checksum;
};

// Call at boot. Clears the log if the content is not valid, as after a power cut.
void vStateLogBegin(TStateLog &stLog);
// Init is left out, and so is a state that is already the newest one: a restart is no change.
// Returns true if the change was added.
bool bStateLogAdd(TStateLog &stLog, uint32_t u32Epoch, EStationState eState, uint8_t u8Failing);
// For a change that was added before the time was known.
void vStateLogSetTime(TStateLog &stLog, uint32_t u32Epoch);
// u32Age 0 is the newest change. Returns nullptr when there are no more.
const TStateChange *pstStateLogGet(const TStateLog &stLog, uint32_t u32Age);

#endif // STATION_STATE_H
