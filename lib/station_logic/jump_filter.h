#ifndef JUMP_FILTER_H
#define JUMP_FILTER_H

// Holds back a reading that is far from the previous one until a second reading confirms
// it. A real change is delayed, a wrong reading is dropped. No hardware access.

#include <stdint.h>

class CJumpFilter {
public:
  explicit CJumpFilter(float fMaxStep) : m_fMaxStep(fMaxStep) {}

  // Returns the value to use: the new one, or the last good one while a jump is not
  // confirmed. NAN = no reading, or k_u8MaxDoubts readings in a row that do not agree.
  float fFilter(float fValue);
  // True = read again soon, to confirm a jump.
  bool bUnconfirmed() const { return m_u8Doubts > 0 && m_u8Doubts < k_u8MaxDoubts; }
  // True once for every jump that turned out to be wrong.
  bool bTakeWrongJump();

private:
  static constexpr uint8_t k_u8MaxDoubts = 4;
  bool bNear(float fValue, float fOther) const;

  const float m_fMaxStep;
  float m_fLast = __builtin_nanf("");      // the last good reading
  float m_fCandidate = __builtin_nanf(""); // the jump that waits for a second reading
  uint8_t m_u8Doubts = 0;
  bool m_bWrongJump = false;
};

#endif // JUMP_FILTER_H
