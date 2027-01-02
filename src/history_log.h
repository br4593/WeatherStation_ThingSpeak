#ifndef HISTORY_LOG_H
#define HISTORY_LOG_H

#include <history.h>

// Records the readings of the last 24 hours. They are kept over restarts. A power
// cut loses the last half hour at most.
void vHistoryLogBegin(); // after the file area is ready
void vHistoryLogUpdate();
void vHistoryLogWind(float fSpeedKmh, float fDirectionDeg); // every sample, NAN = no reading
void vHistoryLogClearRain(uint32_t u32FirstEpoch); // 0 = all of it
void vHistoryLogSave();
const THistory &stHistoryLog();

#endif // HISTORY_LOG_H
