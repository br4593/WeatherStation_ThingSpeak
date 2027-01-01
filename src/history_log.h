#ifndef HISTORY_LOG_H
#define HISTORY_LOG_H

#include <history.h>

// Records the readings of the last 24 hours. They are kept over restarts, but not over a
// power cut, so nothing is written to flash.
void vHistoryLogBegin();
void vHistoryLogUpdate();
void vHistoryLogWind(float fSpeedKmh, float fDirectionDeg); // every sample, NAN = no reading
void vHistoryLogClearRain(uint32_t u32FirstEpoch); // 0 = all of it
const THistory &stHistoryLog();

#endif // HISTORY_LOG_H
