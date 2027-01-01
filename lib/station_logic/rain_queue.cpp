#include "rain_queue.h"

#include <stdio.h>
#include <time.h>

void CRainQueue::vBegin() {
  uint32_t u32Last = 0;
  m_u32Count = 0;
  m_u32First = 0;
  m_u32Next = 0;
  if (!m_oStorage.bFindBlocks(m_u32First, u32Last)) {
    return;
  }
  m_u32Next = u32Last + 1;
  for (uint32_t i = m_u32First; i < m_u32Next; i++) {
    m_u32Count += static_cast<uint32_t>(m_oStorage.nRead(i, m_astNewest, k_nBlockEntries));
  }
}

bool CRainQueue::bAppend(const TRainEntry &stEntry) {
  size_t nEntries = k_nBlockEntries; // no block yet: start a new one
  if (m_u32First != m_u32Next) {
    nEntries = m_oStorage.nRead(m_u32Next - 1, m_astNewest, k_nBlockEntries);
    for (size_t i = 0; i < nEntries; i++) {
      if (m_astNewest[i].u32EndEpoch == stEntry.u32EndEpoch) {
        return true;
      }
    }
  }
  const bool bNewBlock = nEntries >= k_nBlockEntries;
  if (bNewBlock && m_u32Next - m_u32First >= k_u32MaxBlocks && !bRemoveOldest()) {
    return false;
  }
  if (!m_oStorage.bAppend(bNewBlock ? m_u32Next : m_u32Next - 1, stEntry)) {
    return false;
  }
  m_u32Next += bNewBlock;
  m_u32Count++;
  return true;
}

size_t CRainQueue::nPeek(TRainEntry (&astEntries)[k_nBlockEntries]) {
  while (m_u32First != m_u32Next) {
    const size_t nEntries = m_oStorage.nRead(m_u32First, astEntries, k_nBlockEntries);
    if (nEntries > 0) {
      return nEntries;
    }
    m_oStorage.bRemove(m_u32First); // missing or unreadable
    m_u32First++;
  }
  m_u32Count = 0;
  return 0;
}

bool CRainQueue::bRemoveOldest() {
  if (m_u32First == m_u32Next) {
    return true;
  }
  const uint32_t u32Entries =
      static_cast<uint32_t>(m_oStorage.nRead(m_u32First, m_astNewest, k_nBlockEntries));
  if (!m_oStorage.bRemove(m_u32First)) {
    return false;
  }
  m_u32First++;
  m_u32Count -= u32Entries < m_u32Count ? u32Entries : m_u32Count;
  return true;
}

bool CRainQueue::bClear() {
  while (m_u32First != m_u32Next) {
    if (!bRemoveOldest()) {
      return false;
    }
  }
  return true;
}

size_t nRainEntryToJson(const TRainEntry &stEntry, uint32_t u32Field, float fFactor, char *szText,
                        size_t nSize) {
  const time_t nTime = static_cast<time_t>(stEntry.u32EndEpoch);
  char szTime[24] = "";
  if (const struct tm *pstTime = gmtime(&nTime)) {
    strftime(szTime, sizeof(szTime), "%Y-%m-%d %H:%M:%S", pstTime);
  }
  const double dMm = static_cast<double>(stEntry.u32Units) / k_fRainUnitsPerMm * fFactor;
  const int nLength = snprintf(szText, nSize, "{\"created_at\":\"%s +0000\",\"field%u\":%.4f}",
                               szTime, static_cast<unsigned>(u32Field), dMm);
  return nLength > 0 && static_cast<size_t>(nLength) < nSize ? static_cast<size_t>(nLength) : 0;
}
