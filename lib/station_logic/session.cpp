#include "session.h"

#include <string.h>

const CSessions::TSession *CSessions::pstFind(const char *szId) const {
  if (strlen(szId) != k_nSessionIdLength) {
    return nullptr; // also keeps "" from matching a free place
  }
  for (const TSession &stSession : m_astSessions) {
    if (bSecretEquals(stSession.szId, szId)) {
      return &stSession;
    }
  }
  return nullptr;
}

void CSessions::vOpen(const char *szId, uint32_t u32NowMs) {
  if (strlen(szId) != k_nSessionIdLength) {
    return;
  }
  vExpire(u32NowMs);
  TSession *pstPlace = &m_astSessions[0];
  for (TSession &stSession : m_astSessions) {
    if (stSession.szId[0] == '\0') {
      pstPlace = &stSession;
      break;
    }
    if (u32NowMs - stSession.u32ActiveMs > u32NowMs - pstPlace->u32ActiveMs) {
      pstPlace = &stSession;
    }
  }
  memcpy(pstPlace->szId, szId, k_nSessionIdLength + 1);
  pstPlace->u32ActiveMs = u32NowMs;
}

bool CSessions::bCheck(const char *szId, uint32_t u32NowMs, bool bActivity) {
  vExpire(u32NowMs);
  TSession *pstSession = const_cast<TSession *>(pstFind(szId));
  if (pstSession == nullptr) {
    return false;
  }
  if (bActivity) {
    pstSession->u32ActiveMs = u32NowMs;
  }
  return true;
}

uint32_t CSessions::u32GetSecondsLeft(const char *szId, uint32_t u32NowMs) const {
  const TSession *pstSession = pstFind(szId);
  if (pstSession == nullptr || u32NowMs - pstSession->u32ActiveMs >= k_u32IdleMs) {
    return 0;
  }
  return (k_u32IdleMs - (u32NowMs - pstSession->u32ActiveMs)) / 1000;
}

void CSessions::vClose(const char *szId) {
  TSession *pstSession = const_cast<TSession *>(pstFind(szId));
  if (pstSession != nullptr) {
    *pstSession = {};
  }
}

void CSessions::vExpire(uint32_t u32NowMs) {
  for (TSession &stSession : m_astSessions) {
    if (stSession.szId[0] != '\0' && u32NowMs - stSession.u32ActiveMs >= k_u32IdleMs) {
      stSession = {};
    }
  }
}

bool CLoginGuard::bIsBlocked(uint32_t u32NowMs) {
  if (m_u8Failures >= k_u8Attempts && u32NowMs - m_u32LastMs >= k_u32BlockMs) {
    m_u8Failures = 0;
  }
  return m_u8Failures >= k_u8Attempts;
}

void CLoginGuard::vOnFailure(uint32_t u32NowMs) {
  if (m_u8Failures < k_u8Attempts) {
    m_u8Failures++;
  }
  m_u32LastMs = u32NowMs;
}

bool bSecretEquals(const char *szSecret, const char *szInput) {
  const size_t nSecret = strlen(szSecret);
  const size_t nInput = strlen(szInput);
  uint8_t u8Difference = nSecret != nInput;
  for (size_t i = 0; i < nInput; i++) {
    u8Difference |= static_cast<uint8_t>(szInput[i] ^ szSecret[i < nSecret ? i : nSecret]);
  }
  return u8Difference == 0;
}

bool bCookieGet(const char *szHeader, const char *szName, char *szValue, size_t nSize) {
  const size_t nName = strlen(szName);
  while (*szHeader != '\0') {
    while (*szHeader == ' ' || *szHeader == ';') {
      szHeader++;
    }
    const size_t nPart = strcspn(szHeader, ";");
    if (nPart > nName && strncmp(szHeader, szName, nName) == 0 && szHeader[nName] == '=') {
      const size_t nValue = nPart - nName - 1;
      if (nValue >= nSize) {
        return false;
      }
      memcpy(szValue, szHeader + nName + 1, nValue);
      szValue[nValue] = '\0';
      return true;
    }
    szHeader += nPart;
  }
  return false;
}
