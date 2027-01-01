#ifndef RAIN_TRACKER_H
#define RAIN_TRACKER_H

// Adds up rain by hour, day, week, month and year. No hardware access.
// All amounts are in the sensor's own unit of 1/10000 mm, so nothing is rounded.

#include <stddef.h>
#include <stdint.h>

constexpr float k_fRainUnitsPerMm = 10000.0f;

struct TLocalTime {
  int nYear;
  int nMonth; // 1-12
  int nDay;
  uint32_t u32MinuteOfDay;
  uint32_t u32Epoch; // seconds since 1970, UTC
};

// What the ThingSpeak rain field contains.
enum class ERainUpload : uint8_t { Today = 0, SinceLastUpload = 1, PerPeriod = 2 };

// Saved to flash as raw bytes: change the storage key if the layout changes.
struct TRainState {
  uint32_t u32LastCounter; // last value read from the sensor
  uint32_t u32Undated;     // rain measured before the time was known
  int32_t n32Day;          // local day number, 0 = not known yet
  uint32_t u32Today;
  uint32_t u32Week;
  uint32_t u32Month;
  uint32_t u32Year;
  uint32_t u32Yesterday;
  uint32_t u32LastWeek;
  uint32_t u32LastMonth;
  uint32_t u32LastYear;
  uint32_t u32PeriodStart; // local minutes since 1970, 0 = not known yet
  uint32_t u32Period;
  uint32_t u32LastPeriod;
  uint32_t u32ToUpload; // not yet confirmed by ThingSpeak
  uint32_t u32PeriodReady; // 1 = a period ended and waits for its upload
  uint32_t u32PeriodEnd;   // when the current period ends, seconds since 1970
  uint32_t u32ReadyEnd;    // when the waiting period ended
};

// The rain of one finished period
struct TRainEntry {
  uint32_t u32EndEpoch; // seconds since 1970, UTC
  uint32_t u32Units;
};

constexpr size_t k_nRainSlots = 288; // 24 hours in steps of 5 minutes
struct TRainHistory {
  uint32_t u32LastSlot; // number of 5-minute steps since 1970, 0 = not known yet
  uint32_t au32Slots[k_nRainSlots];
};

int32_t n32DayNumber(int nYear, int nMonth, int nDay); // days since 1970-01-01

// Rain since the last read. A lower counter means that the sensor restarted from zero.
uint32_t u32CounterIncrease(uint32_t u32Last, uint32_t u32Counter);

// True shortly before and after a period ends. ThingSpeak refuses a time that it already
// has, so other uploads must not take the second in which a period ends.
bool bNearPeriodEnd(const TLocalTime &stTime, uint32_t u32PeriodMinutes);

class CRainTracker {
public:
  // nFirstWeekday: 0 = Sunday
  void vConfigure(uint32_t u32FirstWeekday, uint32_t u32PeriodMinutes, ERainUpload eUpload);
  void vRestore(const TRainState &stState);
  void vRestore(const TRainHistory &stHistory) { m_stHistory = stHistory; }
  const TRainState &stGetState() const { return m_stState; }
  const TRainHistory &stGetHistory() const { return m_stHistory; }

  // Call both for every sample, the time first. Until the time is known, rain is kept
  // aside and booked later. Returns true when a period ended.
  bool bSetTime(const TLocalTime &stTime);
  void vAddCounter(uint32_t u32Counter);
  // For test water: the counter is remembered, but nothing is added.
  void vSkipCounter(uint32_t u32Counter) { m_stState.u32LastCounter = u32Counter; }

  bool bTimeKnown() const { return m_bTimeKnown; }
  uint32_t u32GetLastMinutes(uint32_t u32Minutes) const; // up to 24 hours, in 5-minute steps
  uint32_t u32GetSlot(uint32_t u32Slot) const; // one 5-minute step since 1970, 0 if too old
  // Removes the rain since midnight from every total, for water that was not rain. Periods
  // that ended keep their value. Returns false until the time is known.
  bool bResetToday(const TLocalTime &stTime);
  void vResetAll(); // also what waits for its upload, but not the rain log
  void vSetMonthTotal(uint32_t u32Units) { m_stState.u32Month = u32Units; }
  void vSetYearTotal(uint32_t u32Units) { m_stState.u32Year = u32Units; }

  // For the other two modes. Returns false when there is nothing to send. Pass the amount to
  // vOnUploaded() after ThingSpeak confirmed it.
  bool bGetUpload(uint32_t &u32Units) const;
  void vOnUploaded(uint32_t u32Units);
  // For ERainUpload::PerPeriod: true when a finished period waits. Call it before and after
  // bSetTime(), and vOnUploaded() once the entry is stored in the queue.
  bool bGetFinished(TRainEntry &stEntry) const;

private:
  void vBook(uint32_t u32Units);
  void vRollCalendar(int32_t n32Day);
  bool bRollPeriod(uint32_t u32Start, uint32_t u32StartEpoch);
  void vRollHistory(uint32_t u32Slot);

  TRainState m_stState = {};
  TRainHistory m_stHistory = {};
  uint32_t m_u32FirstWeekday = 0;
  uint32_t m_u32PeriodMinutes = 60;
  ERainUpload m_eUpload = ERainUpload::Today;
  bool m_bTimeKnown = false;
};

#endif // RAIN_TRACKER_H
