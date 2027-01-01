#include "rain_tracker.h"

#include <string.h>

static constexpr uint32_t k_u32SlotSeconds = 300;
static constexpr uint32_t k_u32MinutesPerDay = 1440;

// Howard Hinnant's calendar algorithms, for dates after 1970.
int32_t n32DayNumber(int nYear, int nMonth, int nDay) {
  nYear -= nMonth <= 2;
  const int nEra = nYear / 400;
  const int nYearOfEra = nYear - nEra * 400;
  const int nDayOfYear = (153 * (nMonth + (nMonth > 2 ? -3 : 9)) + 2) / 5 + nDay - 1;
  const int nDayOfEra = nYearOfEra * 365 + nYearOfEra / 4 - nYearOfEra / 100 + nDayOfYear;
  return nEra * 146097 + nDayOfEra - 719468;
}

// Months since year 0
static int nMonthNumber(int32_t n32Day) {
  const int nShifted = n32Day + 719468;
  const int nEra = nShifted / 146097;
  const int nDayOfEra = nShifted - nEra * 146097;
  const int nYearOfEra =
      (nDayOfEra - nDayOfEra / 1460 + nDayOfEra / 36524 - nDayOfEra / 146096) / 365;
  const int nDayOfYear = nDayOfEra - (365 * nYearOfEra + nYearOfEra / 4 - nYearOfEra / 100);
  const int nShiftedMonth = (5 * nDayOfYear + 2) / 153; // March = 0
  return (nYearOfEra + nEra * 400) * 12 + nShiftedMonth + 2;
}

// Moves a total to "previous" when its number changes. After a longer gap the
// previous one had no measurements.
static void vRollTotal(int nOld, int nNew, uint32_t &u32Current, uint32_t &u32Previous) {
  if (nOld != nNew) {
    u32Previous = nNew == nOld + 1 ? u32Current : 0;
    u32Current = 0;
  }
}

void CRainTracker::vConfigure(uint32_t u32FirstWeekday, uint32_t u32PeriodMinutes,
                              ERainUpload eUpload) {
  m_u32FirstWeekday = u32FirstWeekday;
  m_u32PeriodMinutes = u32PeriodMinutes;
  m_eUpload = eUpload;
}

void CRainTracker::vRestore(const TRainState &stState) {
  m_stState = stState;
  if (m_eUpload == ERainUpload::Today) { // do not send old rain when the mode changes later
    m_stState.u32ToUpload = 0;
    m_stState.u32PeriodReady = 0;
  }
}

bool CRainTracker::bSetTime(const TLocalTime &stTime) {
  const int32_t n32Day = n32DayNumber(stTime.nYear, stTime.nMonth, stTime.nDay);
  vRollCalendar(n32Day);
  const uint32_t u32Start =
      static_cast<uint32_t>(n32Day) * k_u32MinutesPerDay +
      stTime.u32MinuteOfDay / m_u32PeriodMinutes * m_u32PeriodMinutes;
  const uint32_t u32StartEpoch = stTime.u32Epoch - stTime.u32Epoch % 60 -
                                 stTime.u32MinuteOfDay % m_u32PeriodMinutes * 60;
  const bool bPeriodEnded = bRollPeriod(u32Start, u32StartEpoch);
  vRollHistory(stTime.u32Epoch / k_u32SlotSeconds);

  m_bTimeKnown = true;
  if (m_stState.u32Undated != 0) {
    vBook(m_stState.u32Undated);
    m_stState.u32Undated = 0;
  }
  return bPeriodEnded;
}

void CRainTracker::vRollCalendar(int32_t n32Day) {
  const int32_t n32Old = m_stState.n32Day;
  // One day back happens when the timezone is changed: wait until the day is reached again.
  if (n32Day == n32Old || n32Day == n32Old - 1) {
    return;
  }
  m_stState.n32Day = n32Day;
  if (n32Old == 0 || n32Day < n32Old) {
    return; // first use, or the old date was wrong: keep the totals
  }
  // 1970-01-01 was a Thursday (4).
  const int nWeekShift = 4 + 7 - static_cast<int>(m_u32FirstWeekday);
  const int nOldMonth = nMonthNumber(n32Old);
  const int nNewMonth = nMonthNumber(n32Day);
  vRollTotal(n32Old, n32Day, m_stState.u32Today, m_stState.u32Yesterday);
  vRollTotal((n32Old + nWeekShift) / 7, (n32Day + nWeekShift) / 7, m_stState.u32Week,
             m_stState.u32LastWeek);
  vRollTotal(nOldMonth, nNewMonth, m_stState.u32Month, m_stState.u32LastMonth);
  vRollTotal(nOldMonth / 12, nNewMonth / 12, m_stState.u32Year, m_stState.u32LastYear);
}

bool CRainTracker::bRollPeriod(uint32_t u32Start, uint32_t u32StartEpoch) {
  const uint32_t u32Old = m_stState.u32PeriodStart;
  const uint32_t u32OldEnd = m_stState.u32PeriodEnd;
  // An hour back happens when summer time ends: stay in the current period.
  if (u32Start == u32Old || (u32Start < u32Old && u32Old - u32Start <= k_u32MinutesPerDay)) {
    return false;
  }
  m_stState.u32PeriodStart = u32Start;
  m_stState.u32PeriodEnd = u32StartEpoch + m_u32PeriodMinutes * 60;
  if (u32Old == 0 || u32Start < u32Old) {
    return false;
  }
  const bool bAdjacent = u32Start - u32Old <= m_u32PeriodMinutes + 60; // 60: summer time starts
  m_stState.u32LastPeriod = bAdjacent ? m_stState.u32Period : 0;
  if (m_eUpload == ERainUpload::PerPeriod) {
    m_stState.u32ToUpload += m_stState.u32Period; // adds up if the queue cannot store it
    m_stState.u32PeriodReady = 1;
    // After a power cut, the period ended long before now.
    m_stState.u32ReadyEnd = u32OldEnd != 0 && u32OldEnd < u32StartEpoch ? u32OldEnd : u32StartEpoch;
  }
  m_stState.u32Period = 0;
  return true;
}

void CRainTracker::vRollHistory(uint32_t u32Slot) {
  const uint32_t u32Old = m_stHistory.u32LastSlot;
  if (u32Slot == u32Old || (u32Slot < u32Old && u32Old - u32Slot < 12)) {
    return; // same step, or a small clock correction
  }
  if (u32Slot < u32Old || u32Slot - u32Old >= k_nRainSlots) {
    memset(m_stHistory.au32Slots, 0, sizeof(m_stHistory.au32Slots));
  } else {
    for (uint32_t i = u32Old + 1; i <= u32Slot; i++) {
      m_stHistory.au32Slots[i % k_nRainSlots] = 0;
    }
  }
  m_stHistory.u32LastSlot = u32Slot;
}

uint32_t u32CounterIncrease(uint32_t u32Last, uint32_t u32Counter) {
  return u32Counter >= u32Last ? u32Counter - u32Last : u32Counter;
}

void CRainTracker::vAddCounter(uint32_t u32Counter) {
  const uint32_t u32Units = u32CounterIncrease(m_stState.u32LastCounter, u32Counter);
  m_stState.u32LastCounter = u32Counter;
  if (u32Units == 0) {
    return;
  }
  if (m_eUpload == ERainUpload::SinceLastUpload) {
    m_stState.u32ToUpload += u32Units;
  }
  if (m_bTimeKnown) {
    vBook(u32Units);
  } else {
    m_stState.u32Undated += u32Units;
  }
}

void CRainTracker::vBook(uint32_t u32Units) {
  m_stState.u32Today += u32Units;
  m_stState.u32Week += u32Units;
  m_stState.u32Month += u32Units;
  m_stState.u32Year += u32Units;
  m_stState.u32Period += u32Units;
  m_stHistory.au32Slots[m_stHistory.u32LastSlot % k_nRainSlots] += u32Units;
}

static void vSubtract(uint32_t &u32Total, uint32_t u32Units) {
  u32Total -= u32Units < u32Total ? u32Units : u32Total; // never below zero
}

bool CRainTracker::bResetToday(const TLocalTime &stTime) {
  if (!m_bTimeKnown) {
    return false;
  }
  const uint32_t u32Units = m_stState.u32Today;
  m_stState.u32Today = 0;
  m_stState.u32Period = 0;
  vSubtract(m_stState.u32Week, u32Units);
  vSubtract(m_stState.u32Month, u32Units);
  vSubtract(m_stState.u32Year, u32Units);
  if (m_eUpload == ERainUpload::SinceLastUpload) {
    vSubtract(m_stState.u32ToUpload, u32Units);
  }
  const uint32_t u32Midnight = (stTime.u32Epoch - stTime.u32MinuteOfDay * 60) / k_u32SlotSeconds;
  for (size_t i = 0; i < k_nRainSlots && m_stHistory.u32LastSlot - i >= u32Midnight; i++) {
    m_stHistory.au32Slots[(m_stHistory.u32LastSlot - i) % k_nRainSlots] = 0;
  }
  return true;
}

void CRainTracker::vResetAll() {
  const TRainState stOld = m_stState;
  m_stState = {};
  m_stState.u32LastCounter = stOld.u32LastCounter; // or the sensor's whole count is added again
  m_stState.n32Day = stOld.n32Day;
  m_stState.u32PeriodStart = stOld.u32PeriodStart;
  m_stState.u32PeriodEnd = stOld.u32PeriodEnd;
  memset(m_stHistory.au32Slots, 0, sizeof(m_stHistory.au32Slots));
}

uint32_t CRainTracker::u32GetLastMinutes(uint32_t u32Minutes) const {
  uint32_t u32Slots = u32Minutes / 5;
  if (u32Slots > k_nRainSlots) {
    u32Slots = k_nRainSlots;
  }
  uint32_t u32Sum = 0;
  for (uint32_t i = 0; i < u32Slots; i++) {
    u32Sum += m_stHistory.au32Slots[(m_stHistory.u32LastSlot + k_nRainSlots - i) % k_nRainSlots];
  }
  return u32Sum;
}

uint32_t CRainTracker::u32GetSlot(uint32_t u32Slot) const {
  const uint32_t u32Last = m_stHistory.u32LastSlot;
  return u32Slot <= u32Last && u32Last - u32Slot < k_nRainSlots
             ? m_stHistory.au32Slots[u32Slot % k_nRainSlots]
             : 0;
}

bool CRainTracker::bGetUpload(uint32_t &u32Units) const {
  switch (m_eUpload) {
  case ERainUpload::Today: u32Units = m_stState.u32Today; return m_bTimeKnown;
  case ERainUpload::SinceLastUpload: u32Units = m_stState.u32ToUpload; return true;
  case ERainUpload::PerPeriod: break; // goes through the queue, with its own time
  }
  return false;
}

bool CRainTracker::bGetFinished(TRainEntry &stEntry) const {
  if (m_eUpload != ERainUpload::PerPeriod || m_stState.u32PeriodReady == 0) {
    return false;
  }
  stEntry.u32EndEpoch = m_stState.u32ReadyEnd;
  stEntry.u32Units = m_stState.u32ToUpload;
  return true;
}

bool bNearPeriodEnd(const TLocalTime &stTime, uint32_t u32PeriodMinutes) {
  static constexpr uint32_t k_u32BeforeS = 30; // an upload can take a while to arrive
  static constexpr uint32_t k_u32AfterS = 3;
  const uint32_t u32SecondOfDay = stTime.u32MinuteOfDay * 60 + stTime.u32Epoch % 60;
  const uint32_t u32Since = u32SecondOfDay % (u32PeriodMinutes * 60);
  const uint32_t u32Left = u32PeriodMinutes * 60 - u32Since;
  const uint32_t u32DayLeft = k_u32MinutesPerDay * 60 - u32SecondOfDay; // ends a period too
  return u32Since < k_u32AfterS || u32Left <= k_u32BeforeS || u32DayLeft <= k_u32BeforeS;
}

void CRainTracker::vOnUploaded(uint32_t u32Units) {
  if (m_eUpload != ERainUpload::Today) {
    m_stState.u32ToUpload -= u32Units;
    m_stState.u32PeriodReady = 0;
  }
}
