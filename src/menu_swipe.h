// The menu's row of cards under a finger, round and round (Arduino-free: host tests).
#pragma once
#include <math.h>
#include <stdint.h>

struct Swipe {
  static constexpr float PITCH = 268;       // pixels from card to card
  static constexpr float TAP = 12;          // moved less than this: a tap
  static constexpr float FLICK = 0.25f;     // pixels per ms: goes on to the next card
  static constexpr float SEC = 0.075f;      // how quickly it settles
  static constexpr float CARD_MIDDLE = 224, CARD_HALF = 128;  // from top to bottom, as in menu_face.h
  enum { NOTHING = -1 };

  int cards = 1;
  float at = 0;  // the card in the middle; between two: a fraction. Goes on beyond either end

  int middle() const { return wrap((int)lroundf(to_)); }  // where it is going
  bool still() const { return !held_ && at == to_; }
  void set(int i) { at = to_ = i; }
  void next(int by = 1) { to_ = roundf(to_) + by; }

  void down(float x, float y, uint32_t ms) {
    held_ = true;
    tap_ = at == to_ && fabsf(y - CARD_MIDDLE) <= CARD_HALF;  // a finger that only stops the row chooses nothing
    x0_ = lx_ = x;
    y0_ = y;
    from_ = at;
    ms_ = ms;
    speed_ = 0;
  }
  void move(float x, float y, uint32_t ms) {
    if (!held_) return;
    if (fabsf(x - x0_) >= TAP || fabsf(y - y0_) >= TAP) tap_ = false;
    if (ms != ms_) {
      speed_ += ((x - lx_) / (float)(ms - ms_) - speed_) * 0.4f;
      lx_ = x;
      ms_ = ms;
    }
    if (!tap_) at = to_ = from_ - (x - x0_) / PITCH;
  }
  // The card that was tapped, if it is the middle one; one beside it comes to the middle
  int up(uint32_t ms) {
    if (!held_) return NOTHING;
    held_ = false;
    if (tap_) {
      const int side = (int)lroundf((x0_ - 233) / PITCH);
      if (!side) return middle();
      next(side);
      return NOTHING;
    }
    if (ms - ms_ > 100) speed_ = 0;  // it rested before it was lifted
    const float here = at, start = roundf(from_);
    float t = roundf(here);
    if (fabsf(speed_) > FLICK) {
      const float way = speed_ < 0 ? 1 : -1;
      if ((t - start) * way < 1) t = start + way;
    }
    to_ = t;
    return NOTHING;
  }
  void tick(float sec) {
    if (held_) return;
    at += (to_ - at) * (1 - expf(-sec / SEC));
    if (fabsf(to_ - at) < 0.004f) { to_ = wrap((int)lroundf(to_)); at = to_; }
  }
  int wrap(int i) const { return (i % cards + cards) % cards; }

 private:
  bool held_ = false, tap_ = false;
  float to_ = 0, x0_ = 0, y0_ = 0, lx_ = 0, from_ = 0, speed_ = 0;
  uint32_t ms_ = 0;
};
