#ifndef HISTORY_H
#define HISTORY_H

// The readings of the last 24 hours, one point every 10 minutes. No hardware access.

#include <stddef.h>
#include <stdint.h>

enum class EHistory : uint8_t {
  Temperature, // C
  Humidity,    // %
  Pressure,    // hPa
  Wind,        // km/h, average
  Gust,        // km/h, highest
  Direction,   // degrees
  Rain,        // mm
  Count
};

constexpr uint32_t k_u32HistoryStepS = 600;
constexpr size_t k_nHistoryPoints = 144;
constexpr size_t k_nHistoryValues = static_cast<size_t>(EHistory::Count);

// Lives in memory that keeps its content during a restart, so it has no constructor.
// A step is the number of 10-minute periods since 1970; step n is at n % points.
struct THistory {
  uint32_t u32LastStep; // 0 = empty
  int16_t an16Points[k_nHistoryPoints][k_nHistoryValues];
  uint32_t u32Checksum;
};

// Returns false, and clears the history, if the content is not valid, as after a power cut.
bool bHistoryBegin(THistory &stHistory);
// Adds a finished step. NAN = no reading. Steps that were missed stay empty.
void vHistoryAdd(THistory &stHistory, uint32_t u32Step, const float (&afValues)[k_nHistoryValues]);
// Sets the rain of this step and all later ones to zero. Missing values stay missing.
void vHistoryClearRain(THistory &stHistory, uint32_t u32FirstStep);
// NAN for a missing value and for steps outside the last 24 hours.
float fHistoryGet(const THistory &stHistory, uint32_t u32Step, EHistory eValue);

#endif // HISTORY_H
