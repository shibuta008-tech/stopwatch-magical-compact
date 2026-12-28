// The record: plays a loop of a recording forwards, backwards or as a finger turns it (Arduino-free: host tests).
// Taken from the full StopWatch scratch firmware (backup/scratch-full-20261226), with its tuning.
#pragma once
#include <math.h>
#include <stdint.h>

namespace disc {

static constexpr int IN_RATE = 16000, OUT_RATE = 44100;
static constexpr float SEC_PER_REV = 1.4f;                      // one turn of the finger, in seconds of sound
static constexpr float SAMPLES_PER_REV = IN_RATE * SEC_PER_REV;

struct Player {
  // Only while run() is not running. [from, to): the loop
  void load(const int16_t* buf, int32_t from, int32_t to) {
    buf_ = buf; ls_ = from; le_ = to;
    pos_ = from; frac_ = 0; h_ = from;
    speed_ = motor_ = dcX_ = dcY_ = 0;
    was_ = false;
  }
  bool loaded() const { return buf_ && le_ - ls_ >= 2; }
  float head() const { return (float)(h_ - ls_); }                    // samples from the loop's start, may be past its ends
  float where() const { return loaded() ? (pos_ - ls_ + frac_) / (le_ - ls_) : 0; }  // 0..1

  // touch: how far the finger turned the record since it was set down, in samples
  // drive: how fast a disc turned by hand or motor has the sound go (1 = as recorded); null: the record turns by itself
  void run(int16_t* out, int n, bool playing, bool touching, float touch, const float* drive = nullptr) {
    static constexpr float RATIO = (float)IN_RATE / OUT_RATE, LIM = 8 * RATIO;
    static constexpr float FOLLOW = 0.02f * OUT_RATE;  // the finger is followed within about 20 ms, without overshoot
    static constexpr float FADE_IN = IN_RATE * 0.005f, FADE_OUT = IN_RATE * 0.015f;  // at the loop's ends: no click
    if (!loaded()) { for (int i = 0; i < n; ++i) out[i] = 0; return; }
    const int32_t len = le_ - ls_, pos0 = pos_;
    const float frac0 = frac_;
    motor_ += ((playing ? 1.0f : 0.0f) - motor_) * (playing ? 0.07f : 0.035f);  // like a turntable starting and stopping
    if (!touching) h_ = pos_ + frac_;
    if (touching && !was_) grab_ = h_ - touch;
    was_ = touching;
    const float err = touching ? (float)(grab_ + touch - h_) : 0;
    float moved = 0;
    int32_t wraps = 0;
    for (int i = 0; i < n; ++i) {
      float to = touching ? (err - moved) / FOLLOW : drive ? *drive * RATIO : motor_ * RATIO;
      to = to > LIM ? LIM : to < -LIM ? -LIM : to;
      speed_ += (to - speed_) * (touching ? 4 / FOLLOW : 0.002f);
      moved += speed_;
      const int32_t p1 = pos_ + 1 == le_ ? ls_ : pos_ + 1;
      float s = buf_[pos_] + (buf_[p1] - buf_[pos_]) * frac_;
      const float a = pos_ - ls_ + frac_, b = le_ - 1 - pos_ - frac_;
      if (a < FADE_IN) s *= a / FADE_IN;
      if (b < FADE_OUT) s *= (b > 0 ? b : 0) / FADE_OUT;
      frac_ += speed_;
      while (frac_ >= 1) { frac_ -= 1; if (++pos_ >= le_) { pos_ = ls_; ++wraps; } }
      while (frac_ < 0) { frac_ += 1; if (--pos_ < ls_) { pos_ = le_ - 1; --wraps; } }
      dcY_ = s - dcX_ + 0.995f * dcY_;  // no direct current while it stands still
      dcX_ = s;
      out[i] = (int16_t)(dcY_ > 32767 ? 32767 : dcY_ < -32768 ? -32768 : dcY_);
    }
    h_ += (double)wraps * len + (pos_ - pos0) + (double)(frac_ - frac0);
  }

 private:
  const int16_t* buf_ = nullptr;
  int32_t ls_ = 0, le_ = 0, pos_ = 0;
  float frac_ = 0, speed_ = 0, motor_ = 0, dcX_ = 0, dcY_ = 0;
  double h_ = 0, grab_ = 0;
  bool was_ = false;
};

}  // namespace disc
