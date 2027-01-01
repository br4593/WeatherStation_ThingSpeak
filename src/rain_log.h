#ifndef RAIN_LOG_H
#define RAIN_LOG_H

#include <rain_queue.h>

// Finished rain periods that wait for their upload, kept as files in flash.
void vRainLogBegin(); // formats the file area on first use, which takes a few seconds
bool bRainLogReady(); // false = the file area cannot be used
CRainQueue &oRainLog();

#endif // RAIN_LOG_H
