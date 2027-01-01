#include "history.h"

#include <math.h>

static constexpr int16_t k_n16NoValue = INT16_MIN;
// Stored as whole numbers: 0.1 for most values, 1 degree, 0.01 mm
static constexpr float k_afScale[k_nHistoryValues] = {10, 10, 10, 10, 10, 1, 100};

static uint32_t u32Checksum(const THistory &stHistory) { // FNV-1a
  const uint8_t *pu8Data = reinterpret_cast<const uint8_t *>(&stHistory);
  uint32_t u32Hash = 2166136261u;
  for (size_t i = 0; i < offsetof(THistory, u32Checksum); i++) {
    u32Hash = (u32Hash ^ pu8Data[i]) * 16777619u;
  }
  return u32Hash;
}

static void vClearStep(THistory &stHistory, uint32_t u32Step) {
  for (int16_t &n16Value : stHistory.an16Points[u32Step % k_nHistoryPoints]) {
    n16Value = k_n16NoValue;
  }
}

static void vClear(THistory &stHistory) {
  stHistory.u32LastStep = 0;
  for (size_t i = 0; i < k_nHistoryPoints; i++) {
    vClearStep(stHistory, i);
  }
}

void vHistoryBegin(THistory &stHistory) {
  if (stHistory.u32Checksum != u32Checksum(stHistory)) {
    vClear(stHistory);
    stHistory.u32Checksum = u32Checksum(stHistory);
  }
}

void vHistoryAdd(THistory &stHistory, uint32_t u32Step,
                 const float (&afValues)[k_nHistoryValues]) {
  const uint32_t u32Last = stHistory.u32LastStep;
  if (u32Step <= u32Last && u32Last - u32Step < 6) {
    return; // a small clock correction: keep what is there
  }
  if (u32Step < u32Last || u32Step - u32Last >= k_nHistoryPoints) {
    vClear(stHistory); // all of it is too old, or the clock was wrong
  } else {
    for (uint32_t i = u32Last + 1; i < u32Step; i++) {
      vClearStep(stHistory, i);
    }
  }
  for (size_t i = 0; i < k_nHistoryValues; i++) {
    const float fScaled = roundf(afValues[i] * k_afScale[i]);
    stHistory.an16Points[u32Step % k_nHistoryPoints][i] =
        !isfinite(fScaled) ? k_n16NoValue
                           : static_cast<int16_t>(fmaxf(-32767.0f, fminf(32767.0f, fScaled)));
  }
  stHistory.u32LastStep = u32Step;
  stHistory.u32Checksum = u32Checksum(stHistory);
}

void vHistoryClearRain(THistory &stHistory, uint32_t u32FirstStep) {
  const uint32_t u32Last = stHistory.u32LastStep;
  for (size_t i = 0; i < k_nHistoryPoints && i <= u32Last && u32Last - i >= u32FirstStep; i++) {
    int16_t &n16Rain = stHistory.an16Points[(u32Last - i) % k_nHistoryPoints]
                                           [static_cast<size_t>(EHistory::Rain)];
    n16Rain = n16Rain == k_n16NoValue ? k_n16NoValue : 0;
  }
  stHistory.u32Checksum = u32Checksum(stHistory);
}

float fHistoryGet(const THistory &stHistory, uint32_t u32Step, EHistory eValue) {
  if (u32Step > stHistory.u32LastStep || stHistory.u32LastStep - u32Step >= k_nHistoryPoints) {
    return NAN;
  }
  const size_t nValue = static_cast<size_t>(eValue);
  const int16_t n16Value = stHistory.an16Points[u32Step % k_nHistoryPoints][nValue];
  return n16Value == k_n16NoValue ? NAN : n16Value / k_afScale[nValue];
}
