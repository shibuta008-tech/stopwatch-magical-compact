// Cleans a recording: takes out the buttons' clicks and finds where the sound begins and ends (Arduino-free: host tests).
// From the full StopWatch scratch firmware (backup/scratch-full-20261226), tuned there on real recordings.
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdlib.h>

#include <algorithm>
#include <vector>

namespace trim {

static constexpr uint32_t RATE = 16000;

// Short peaks that stand alone (not the consonants of a voice: that goes on) are lowered to the noise around them
inline int declick(int16_t* rec, uint32_t from, uint32_t to) {
  constexpr uint32_t BLK = RATE / 500;  // 2 ms
  constexpr int CTX = 20, LONGEST = 12, AFTER = 25;
  const int n = to > from ? (int)((to - from) / BLK) : 0;
  if (n < 2 * CTX) return 0;
  std::vector<uint16_t> pk(n);
  for (int i = 0; i < n; ++i) {
    int m = 0;
    for (uint32_t j = 0; j < BLK; ++j) m = std::max(m, abs((int)rec[from + i * BLK + j]));
    pk[i] = (uint16_t)m;
  }
  const auto around = [&](int i) {
    uint16_t t[2 * CTX + 1];
    int m = 0;
    for (int j = std::max(0, i - CTX); j < std::min(n, i + CTX + 1); ++j) t[m++] = pk[j];
    std::nth_element(t, t + m / 2, t + m);
    return std::max<float>(t[m / 2], 50.0f);
  };
  int count = 0;
  for (int i = 0; i < n;) {
    const float bg = around(i);
    if (!(pk[i] > 6 * bg && pk[i] > 2000)) { ++i; continue; }
    int s = i, e = i;
    while (s > 0 && pk[s - 1] > 2 * bg && i - s < LONGEST) --s;
    while (e + 1 < n && pk[e + 1] > 2 * bg && e - s < LONGEST) ++e;
    bool alone = e - s + 1 <= LONGEST;
    for (int j = e + 1; alone && j <= e + AFTER && j < n; ++j) if (pk[j] > 3 * bg) alone = false;
    if (alone) {
      const float g = std::min(1.0f, bg * 1.5f / *std::max_element(pk.begin() + s, pk.begin() + e + 1));
      const int32_t r0 = from + s * BLK, r1 = from + (e + 1) * BLK, b = BLK;
      for (int32_t k = std::max<int32_t>(from, r0 - b); k < std::min<int32_t>(to, r1 + b); ++k) {
        const float w = k < r0 ? 1 + (g - 1) * (k - (r0 - b)) / b : k >= r1 ? g + (1 - g) * (k - r1 + 1) / b : g;
        rec[k] = (int16_t)(rec[k] * w);
      }
      ++count;
    }
    i = e + 1;
  }
  return count;
}

// Where it is louder than the noise for 30 ms on end, with a margin. false: nowhere, or too short to be a loop (0.1 s)
inline bool findSound(const int16_t* rec, uint32_t from, uint32_t to, uint32_t& start, uint32_t& end) {
  constexpr uint32_t WIN = RATE / 100;
  constexpr int HOLD = 3;
  const int n = to > from ? (int)((to - from) / WIN) : 0;
  if (n < HOLD) return false;
  std::vector<float> rms(n);
  for (int i = 0; i < n; ++i) {
    float a = 0;
    for (uint32_t j = 0; j < WIN; ++j) { const float v = rec[from + i * WIN + j]; a += v * v; }
    rms[i] = sqrtf(a / WIN);
  }
  std::vector<float> s(rms);
  std::nth_element(s.begin(), s.begin() + n / 5, s.end());
  const float thr = std::max(s[n / 5] * 4, 400.0f);
  int on = -1, off = -1;
  for (int i = 0, r = 0; i < n && on < 0; ++i) { r = rms[i] > thr ? r + 1 : 0; if (r == HOLD) on = i - HOLD + 1; }
  for (int i = n - 1, r = 0; i >= 0 && off < 0; --i) { r = rms[i] > thr ? r + 1 : 0; if (r == HOLD) off = i + HOLD - 1; }
  if (on < 0 || off < on) return false;
  const uint32_t s0 = from + on * WIN, e0 = from + (off + 1) * WIN;
  const uint32_t a = s0 > from + RATE / 100 ? s0 - RATE / 100 : from, b = std::min(to, e0 + RATE * 30 / 1000);
  if (b - a < RATE / 10) return false;
  start = a;
  end = b;
  return true;
}

}  // namespace trim
