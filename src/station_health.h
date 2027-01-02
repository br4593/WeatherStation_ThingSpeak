#ifndef STATION_HEALTH_H
#define STATION_HEALTH_H

#include <health_log.h>

// Counts sensor failures per day and records the restarts. Kept over power cuts, except for
// the last half hour.
void vHealthLogBegin(); // after the file area is ready
void vHealthLogUpdate();
void vHealthLogSave();
void vHealthLogJump(); // a wrong temperature or pressure was dropped
const THealthLog &stHealthLog();

#endif // STATION_HEALTH_H
