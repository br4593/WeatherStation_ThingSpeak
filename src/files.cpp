#include "files.h"

#include <LittleFS.h>

static bool s_bReady = false;

bool bFilesBegin() {
  s_bReady = LittleFS.begin(true);
  return s_bReady;
}

bool bFileSave(const char *szPath, const void *pData, size_t nSize) {
  if (!s_bReady) {
    return false;
  }
  // Written under another name first: opening a file for writing empties it.
  const String strNew = String(szPath) + ".new";
  File oFile = LittleFS.open(strNew, "w");
  if (!oFile) {
    return false;
  }
  oFile.write(static_cast<const uint8_t *>(pData), nSize);
  oFile.close();
  // The data reaches the flash on close, which reports no error: check the result.
  oFile = LittleFS.open(strNew, "r");
  const bool bComplete = oFile && oFile.size() == nSize;
  oFile.close();
  if (!bComplete) {
    LittleFS.remove(strNew);
    return false;
  }
  return LittleFS.rename(strNew, szPath); // replaces the old file in one step
}

bool bFileLoad(const char *szPath, void *pData, size_t nSize) {
  if (!s_bReady || !LittleFS.exists(szPath)) {
    return false;
  }
  File oFile = LittleFS.open(szPath, "r");
  return oFile && oFile.size() == nSize &&
         oFile.read(static_cast<uint8_t *>(pData), nSize) == nSize;
}
