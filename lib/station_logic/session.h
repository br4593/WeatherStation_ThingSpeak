#ifndef SESSION_H
#define SESSION_H

// Admin logins that end by themselves. No hardware access.

#include <stddef.h>
#include <stdint.h>

constexpr size_t k_nSessionIdLength = 32;

class CSessions {
public:
  static constexpr uint32_t k_u32IdleMs = 15 * 60 * 1000;
  static constexpr size_t k_nMax = 4; // for example a phone and a PC

  // The ID must be random. With all places taken, the longest unused login ends.
  void vOpen(const char *szId, uint32_t u32NowMs);
  // True while the login is valid. bActivity starts the 15 minutes again: use it for what the
  // admin does, not for pages that refresh by themselves.
  bool bCheck(const char *szId, uint32_t u32NowMs, bool bActivity);
  uint32_t u32GetSecondsLeft(const char *szId, uint32_t u32NowMs) const;
  void vClose(const char *szId);
  // Call regularly, so that an old login cannot return when millis() wraps around.
  void vExpire(uint32_t u32NowMs);

private:
  struct TSession {
    char szId[k_nSessionIdLength + 1]; // "" = free
    uint32_t u32ActiveMs;
  };
  const TSession *pstFind(const char *szId) const;

  TSession m_astSessions[k_nMax] = {};
};

// Slows down guessing: five wrong logins block further attempts for a minute.
class CLoginGuard {
public:
  static constexpr uint8_t k_u8Attempts = 5;
  static constexpr uint32_t k_u32BlockMs = 60 * 1000;

  bool bIsBlocked(uint32_t u32NowMs);
  void vOnFailure(uint32_t u32NowMs);
  void vOnSuccess() { m_u8Failures = 0; }

private:
  uint8_t m_u8Failures = 0;
  uint32_t m_u32LastMs = 0;
};

// Takes equally long wherever the first difference is.
bool bSecretEquals(const char *szSecret, const char *szInput);
// Finds one cookie in a Cookie header. Returns false if it is missing or too long.
bool bCookieGet(const char *szHeader, const char *szName, char *szValue, size_t nSize);

#endif // SESSION_H
