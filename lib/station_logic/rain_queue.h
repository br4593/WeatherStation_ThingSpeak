#ifndef RAIN_QUEUE_H
#define RAIN_QUEUE_H

// Rain periods that wait for their upload. No hardware access: the storage is passed in.

#include <stddef.h>
#include <stdint.h>

#include "rain_tracker.h"

// Numbered blocks of entries, for example files. All functions return false or 0 on failure.
class IRainStorage {
public:
  virtual ~IRainStorage() = default;
  // First and last block number that exist. Returns false when there are none.
  virtual bool bFindBlocks(uint32_t &u32First, uint32_t &u32Last) = 0;
  virtual size_t nRead(uint32_t u32Block, TRainEntry *pstEntries, size_t nMax) = 0;
  virtual bool bAppend(uint32_t u32Block, const TRainEntry &stEntry) = 0;
  virtual bool bRemove(uint32_t u32Block) = 0;
};

// One block is one upload, and is removed after ThingSpeak confirmed it. Nothing is ever
// rewritten, so a power cut cannot damage entries that were already stored.
class CRainQueue {
public:
  static constexpr size_t k_nBlockEntries = 100;
  // 2000 entries: 83 days of hourly values. Every block takes 4 KB of the 128 KB file area,
  // which also needs some room for itself.
  static constexpr uint32_t k_u32MaxBlocks = 20;

  explicit CRainQueue(IRainStorage &oStorage) : m_oStorage(oStorage) {}
  void vBegin();

  // An entry with a time that is already in the newest block is a repeat after a restart,
  // and is ignored. When the queue is full, the oldest block is dropped.
  bool bAppend(const TRainEntry &stEntry);
  // The oldest block. Returns the number of entries, 0 = nothing is waiting.
  size_t nPeek(TRainEntry (&astEntries)[k_nBlockEntries]);
  bool bRemoveOldest(); // after the entries from nPeek() were confirmed
  bool bClear();
  uint32_t u32GetCount() const { return m_u32Count; }

private:
  IRainStorage &m_oStorage;
  TRainEntry m_astNewest[k_nBlockEntries] = {}; // work buffer, too large for the stack
  uint32_t m_u32First = 0;
  uint32_t m_u32Next = 0; // blocks m_u32First to m_u32Next - 1 exist
  uint32_t m_u32Count = 0;
};

// One entry as JSON for ThingSpeak's bulk update. Returns the length.
size_t nRainEntryToJson(const TRainEntry &stEntry, uint32_t u32Field, float fFactor, char *szText,
                        size_t nSize);

#endif // RAIN_QUEUE_H
