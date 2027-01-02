#include "rain_log.h"

#include <Arduino.h>
#include <LittleFS.h>

#include "files.h"

static constexpr char k_szPrefix[] = "rain";

class CFileStorage : public IRainStorage {
public:
  bool bFindBlocks(uint32_t &u32First, uint32_t &u32Last) override;
  size_t nRead(uint32_t u32Block, TRainEntry *pstEntries, size_t nMax) override;
  bool bAppend(uint32_t u32Block, const TRainEntry &stEntry) override;
  bool bRemove(uint32_t u32Block) override;
  bool m_bReady = false;
};

static CFileStorage s_oStorage;
static CRainQueue s_oQueue(s_oStorage);

static String strPath(uint32_t u32Block) {
  char szPath[20];
  snprintf(szPath, sizeof(szPath), "/%s%08lu", k_szPrefix, static_cast<unsigned long>(u32Block));
  return szPath;
}

bool CFileStorage::bFindBlocks(uint32_t &u32First, uint32_t &u32Last) {
  bool bFound = false;
  File oRoot = m_bReady ? LittleFS.open("/") : File();
  while (oRoot) {
    File oFile = oRoot.openNextFile();
    if (!oFile) {
      break;
    }
    const char *szName = strrchr(oFile.name(), '/');
    szName = szName != nullptr ? szName + 1 : oFile.name();
    if (strncmp(szName, k_szPrefix, strlen(k_szPrefix)) != 0) {
      continue;
    }
    const uint32_t u32Block = strtoul(szName + strlen(k_szPrefix), nullptr, 10);
    u32First = bFound ? min(u32First, u32Block) : u32Block;
    u32Last = bFound ? max(u32Last, u32Block) : u32Block;
    bFound = true;
  }
  return bFound;
}

size_t CFileStorage::nRead(uint32_t u32Block, TRainEntry *pstEntries, size_t nMax) {
  const String strFile = strPath(u32Block);
  if (!m_bReady || !LittleFS.exists(strFile)) {
    return 0;
  }
  File oFile = LittleFS.open(strFile, "r");
  return oFile.read(reinterpret_cast<uint8_t *>(pstEntries), nMax * sizeof(TRainEntry)) /
         sizeof(TRainEntry);
}

bool CFileStorage::bAppend(uint32_t u32Block, const TRainEntry &stEntry) {
  if (!m_bReady) {
    return false;
  }
  const String strFile = strPath(u32Block);
  File oFile = LittleFS.open(strFile, "a", true);
  if (!oFile) {
    return false;
  }
  const size_t nBefore = oFile.size();
  oFile.write(reinterpret_cast<const uint8_t *>(&stEntry), sizeof(stEntry));
  oFile.close();
  // The data reaches the flash on close, which reports no error: check the result.
  oFile = LittleFS.open(strFile, "r");
  return oFile && oFile.size() == nBefore + sizeof(stEntry);
}

bool CFileStorage::bRemove(uint32_t u32Block) {
  return m_bReady && LittleFS.remove(strPath(u32Block));
}

void vRainLogBegin() {
  s_oStorage.m_bReady = bFilesBegin();
  if (!s_oStorage.m_bReady) {
    Serial.println("No file area for the rain log");
  }
  s_oQueue.vBegin();
  Serial.printf("Rain log: %lu entries\n",
                static_cast<unsigned long>(s_oQueue.u32GetCount()));
}

bool bRainLogReady() { return s_oStorage.m_bReady; }
CRainQueue &oRainLog() { return s_oQueue; }
