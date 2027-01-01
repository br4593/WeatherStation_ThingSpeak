#ifndef UPLOAD_LOG_H
#define UPLOAD_LOG_H

// The last upload attempts: when, how long and with what result. No hardware access.

#include <stddef.h>
#include <stdint.h>

enum class EUploadResult : uint8_t {
  Running = 0,
  Ok = 1,
  Refused = 2,      // ThingSpeak replied, but did not accept the data
  NoConnection = 3, // DNS, connecting or encryption failed
  Timeout = 4,      // connected, but no reply in time
  NoReply = 5,      // the connection was lost or the reply was unreadable
  Interrupted = 6,  // the station restarted during the upload
};

struct TUploadAttempt {
  uint32_t u32Epoch; // start, seconds since 1970, 0 = the time was not known
  uint32_t u32DurationMs;
  int16_t n16Status; // the library's or the HTTP status code
  EUploadResult eResult;
  uint8_t u8IsRainLog;
};

constexpr uint32_t k_u32UploadLogSize = 20;

// Lives in memory that keeps its content during a restart, so it has no constructor.
struct TUploadLog {
  uint32_t u32Total;
  uint32_t u32Failed;
  uint32_t u32Timeouts;
  uint32_t u32LongestMs;
  TUploadAttempt astAttempts[k_u32UploadLogSize]; // attempt n is at n % size
  uint32_t u32Checksum;
};

// Call at boot. Clears the log if the content is not valid, as after a power cut.
void vUploadLogBegin(TUploadLog &stLog);
void vUploadLogStart(TUploadLog &stLog, uint32_t u32Epoch, bool bIsRainLog);
void vUploadLogFinish(TUploadLog &stLog, uint32_t u32DurationMs, int nStatus,
                      EUploadResult eResult);
// u32Age 0 is the newest attempt. Returns nullptr when there are no more.
const TUploadAttempt *pstUploadLogGet(const TUploadLog &stLog, uint32_t u32Age);

#endif // UPLOAD_LOG_H
