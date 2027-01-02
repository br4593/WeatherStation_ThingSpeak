#include "jump_filter.h"

#include <math.h>

bool CJumpFilter::bNear(float fValue, float fOther) const {
  return fabsf(fValue - fOther) <= m_fMaxStep; // false for NAN
}

float CJumpFilter::fFilter(float fValue) {
  if (!isfinite(fValue)) {
    m_fCandidate = NAN;
    m_u8Doubts = 0;
    return NAN;
  }
  const bool bWaiting = isfinite(m_fCandidate);
  const bool bConfirmed = bNear(fValue, m_fCandidate);
  m_bWrongJump |= bWaiting && !bConfirmed;
  if (!isfinite(m_fLast) || bConfirmed || bNear(fValue, m_fLast)) {
    m_fLast = fValue;
    m_fCandidate = NAN;
    m_u8Doubts = 0;
    return fValue;
  }
  m_fCandidate = fValue;
  if (m_u8Doubts < k_u8MaxDoubts) {
    m_u8Doubts++;
  }
  return m_u8Doubts < k_u8MaxDoubts ? m_fLast : NAN;
}

bool CJumpFilter::bTakeWrongJump() {
  const bool bWrong = m_bWrongJump;
  m_bWrongJump = false;
  return bWrong;
}
