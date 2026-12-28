// The circle of fifths under a finger (Arduino-free: host tests): twelve major chords outside, their relative minors
// inside, the settings in the middle.
#pragma once
#include <math.h>

#include "../voice/music.h"

namespace circle {

static constexpr float MIDDLE = 233, R0 = 74, R1 = 164, R2 = 231;  // the button, the minor ring, the major ring
static constexpr int NONE = -1, CHORDS = 24, BUTTON = 24;          // 0..11 major, 12..23 minor, from the top to the right

inline const char* name(int s) {
  static const char* const N[CHORDS] = { "C", "G", "D", "A", "E", "B", "F#", "Db", "Ab", "Eb", "Bb", "F",
                                         "Am", "Em", "Bm", "F#m", "C#m", "G#m", "Ebm", "Bbm", "Fm", "Cm", "Gm", "Dm" };
  return N[s];
}
inline bool minor(int s) { return s >= 12; }
inline int root(int s) { return (s % 12 * 7 + (minor(s) ? 9 : 0)) % 12; }  // 0 = C

// Three notes, close position from G4 up: this speaker gives little below that
inline music::Chord chord(int s) {
  static constexpr int LOWEST = 67;
  music::Chord c;
  if (s < 0 || s >= CHORDS) return c;
  const int step[3] = { 0, minor(s) ? 3 : 4, 7 };
  c.n = 3;
  for (int i = 0; i < c.n; ++i) {
    int m = LOWEST + ((root(s) + step[i] - LOWEST) % 12 + 12) % 12, j = i;
    for (; j > 0 && c.note[j - 1] > m; --j) c.note[j] = c.note[j - 1];
    c.note[j] = (int8_t)m;
  }
  return c;
}

inline int at(float x, float y) {
  const float dx = x - MIDDLE, dy = MIDDLE - y, r = hypotf(dx, dy);
  if (r < R0) return BUTTON;
  const int k = ((int)floorf((atan2f(dx, dy) * (180 / (float)M_PI) + 15) / 30) + 12) % 12;
  return r < R1 ? 12 + k : k;
}
// Still on chord s, or so little beside it that it is not meant
inline bool on(int s, float x, float y) {
  const float dx = x - MIDDLE, dy = MIDDLE - y, r = hypotf(dx, dy);
  float d = atan2f(dx, dy) * (180 / (float)M_PI) - 30 * (s % 12);
  d -= 360 * roundf(d / 360);
  return fabsf(d) < 18 && (minor(s) ? r < R1 + 8 : r > R1 - 8);
}

// What sounds: the chord under the finger; held (hold), the last one goes on until it is touched again
struct Keys {
  int sounding = NONE;
  bool hold = false;

  void down(float x, float y) {
    const int s = at(x, y);
    if (s == BUTTON) return;
    finger_ = s;
    sounding = hold && s == sounding ? (int)NONE : s;
  }
  void move(float x, float y) {
    if (finger_ < 0 || on(finger_, x, y)) return;
    const int s = at(x, y);
    if (s == BUTTON || s == finger_) return;
    finger_ = sounding = s;
  }
  void up() {
    finger_ = NONE;
    if (!hold) sounding = NONE;
  }
  void setHold(bool h) {
    hold = h;
    if (!h && finger_ < 0) sounding = NONE;
  }

 private:
  int finger_ = NONE;
};

}  // namespace circle
