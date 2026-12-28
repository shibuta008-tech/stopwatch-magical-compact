// The one knob: a finger drawn straight across the screen, or along the ring (Arduino-free: host tests).
#pragma once
#include <math.h>

struct Knob {
  static constexpr float TOP = 12, REST = 0.6f;      // semitones; how wide the resting place at 0 is, either way
  static constexpr float TURN = 135, REST_DEG = 5;   // degrees from the top to either end of the ring; resting place
  static constexpr float PER_PIXEL = 2 * (TOP + REST) / 400;  // 400 of the 466 pixels: all of it

  void set(float v) { at_ = v > 0 ? v + REST : v < 0 ? v - REST : 0; clamp(); }
  void drag(float dx) { at_ += dx * PER_PIXEL; clamp(); }  // from where it is: touching alone changes nothing
  void turnTo(float deg) { set(fabsf(deg) < REST_DEG ? 0 : deg * (TOP / TURN)); }  // from the top, right is +
  float value() const { return at_ > REST ? at_ - REST : at_ < -REST ? at_ + REST : 0; }

 private:
  void clamp() { at_ = fminf(TOP + REST, fmaxf(-TOP - REST, at_)); }
  float at_ = 0;
};

// One finger. Set down on the ring and moved along it, the knob stays under the finger; anywhere else, or straight
// across the ring, only the way sideways counts. Touching alone changes nothing.
struct Finger {
  static constexpr float MIDDLE = 233, RING = 150;  // pixels; from here outwards it may be meant for the ring
  static constexpr float DECIDE = 10;               // pixels moved before that is clear

  void down(float x, float y) {
    x0_ = x; y0_ = y;
    way_ = hypotf(x - MIDDLE, y - MIDDLE) >= RING ? UNCLEAR : ACROSS;
  }
  // true: the knob was moved
  bool move(Knob& k, float x, float y) {
    if (way_ == UNCLEAR) {
      const float dx = x - x0_, dy = y - y0_;
      if (hypotf(dx, dy) < DECIDE) return false;
      const float rx = x0_ - MIDDLE, ry = y0_ - MIDDLE, r = hypotf(rx, ry);
      way_ = fabsf(dy * rx - dx * ry) > fabsf(dx * rx + dy * ry) ? ALONG : ACROSS;
      deg_ = angle(x0_, y0_);
      if (r < 1) way_ = ACROSS;
    }
    if (way_ == ACROSS) {
      if (x == x0_) return false;
      k.drag(x - x0_);
      x0_ = x;
      return true;
    }
    if (hypotf(x - MIDDLE, y - MIDDLE) < 40) return false;  // too near the middle to tell a direction
    // Counted on through the gap at the bottom: past one end the knob stays there, and does not leap to the other
    float d = angle(x, y) - deg_;
    d -= 360 * roundf(d / 360);
    if (d == 0 && along_) return false;
    along_ = true;
    deg_ += d;
    if (deg_ > 225) deg_ -= 360;   // all the way round the gap: it is on the ring's other side now
    if (deg_ < -225) deg_ += 360;
    k.turnTo(fminf(Knob::TURN, fmaxf(-Knob::TURN, deg_)));
    return true;
  }
  void up() { along_ = false; }

 private:
  enum Way { ACROSS, ALONG, UNCLEAR };
  static float angle(float x, float y) { return atan2f(x - MIDDLE, MIDDLE - y) * (180 / (float)M_PI); }  // 0 = top
  Way way_ = ACROSS;
  bool along_ = false;
  float x0_ = 0, y0_ = 0, deg_ = 0;
};
