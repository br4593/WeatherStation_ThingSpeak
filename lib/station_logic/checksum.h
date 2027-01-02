#ifndef CHECKSUM_H
#define CHECKSUM_H

#include <stddef.h>
#include <stdint.h>

// FNV-1a. Shows whether memory or a file still holds what was stored.
inline uint32_t u32Fnv1a(const void *pData, size_t nSize) {
  const uint8_t *pu8Data = static_cast<const uint8_t *>(pData);
  uint32_t u32Hash = 2166136261u;
  for (size_t i = 0; i < nSize; i++) {
    u32Hash = (u32Hash ^ pu8Data[i]) * 16777619u;
  }
  return u32Hash;
}

#endif // CHECKSUM_H
