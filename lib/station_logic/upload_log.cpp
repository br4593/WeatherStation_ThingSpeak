#include "upload_log.h"

#include <string.h>

static uint32_t u32Checksum(const TUploadLog &stLog) { // FNV-1a
  const uint8_t *pu8Data = reinterpret_cast<const uint8_t *>(&stLog);
  uint32_t u32Hash = 2166136261u;
  for (size_t i = 0; i < offsetof(TUploadLog, u32Checksum); i++) {
    u32Hash = (u32Hash ^ pu8Data[i]) * 16777619u;
  }
  return u32Hash;
}

static TUploadAttempt &stNewest(TUploadLog &stLog) {
  return stLog.astAttempts[(stLog.u32Total - 1) % k_u32UploadLogSize];
}

void vUploadLogFinish(TUploadLog &stLog, uint32_t u32DurationMs, int nStatus,
                      EUploadResult eResult) {
  if (stLog.u32Total == 0) {
    return;
  }
  TUploadAttempt &stAttempt = stNewest(stLog);
  stAttempt.u32DurationMs = u32DurationMs;
  stAttempt.n16Status = static_cast<int16_t>(nStatus);
  stAttempt.eResult = eResult;
  stLog.u32Failed += eResult != EUploadResult::Ok;
  stLog.u32Timeouts += eResult == EUploadResult::Timeout;
  if (u32DurationMs > stLog.u32LongestMs) {
    stLog.u32LongestMs = u32DurationMs;
  }
  stLog.u32Checksum = u32Checksum(stLog);
}

void vUploadLogBegin(TUploadLog &stLog) {
  if (stLog.u32Checksum != u32Checksum(stLog)) {
    memset(&stLog, 0, sizeof(stLog));
    stLog.u32Checksum = u32Checksum(stLog);
  }
  if (stLog.u32Total > 0 && stNewest(stLog).eResult == EUploadResult::Running) {
    vUploadLogFinish(stLog, 0, 0, EUploadResult::Interrupted);
  }
}

void vUploadLogStart(TUploadLog &stLog, uint32_t u32Epoch, bool bIsRainLog) {
  stLog.u32Total++;
  stNewest(stLog) = {u32Epoch, 0, 0, EUploadResult::Running, static_cast<uint8_t>(bIsRainLog)};
  stLog.u32Checksum = u32Checksum(stLog);
}

const TUploadAttempt *pstUploadLogGet(const TUploadLog &stLog, uint32_t u32Age) {
  if (u32Age >= stLog.u32Total || u32Age >= k_u32UploadLogSize) {
    return nullptr;
  }
  return &stLog.astAttempts[(stLog.u32Total - 1 - u32Age) % k_u32UploadLogSize];
}
