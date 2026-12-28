// The whole way of the sound (Arduino-free: host tests): microphone -> echo canceller -> noise gate -> pitch and
// formants together, like a tape at another speed -> small speaker.
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>

#include "aec.h"
#include "hot.h"
#include "pitch.h"

namespace changer {

static constexpr int BLOCK = aec::B;
static constexpr float RANGE = 12;       // semitones, either way
static constexpr float LOUDEST = 0.9f;   // measured: up to 0.95 the speaker's distortion stays 24 dB down

AUDIO_INLINE float softClip(float x) {
  const float a = fabsf(x);
  if (a <= 0.7f) return x;
  const float t = a - 0.7f, y = 0.7f + 0.3f * t / (t + 0.3f);
  return x < 0 ? -y : y;
}

// A voice that comes back at (nearly) its own pitch howls soonest, and the canceller takes it for its echo: softer there.
// 0: -12 dB, +-1: -6.5 dB, +-2: -2.3 dB, from +-3 on: as it is
AUDIO_INLINE float nearZero(float shift, float dB) {
  const float a = 1.0f - fabsf(shift) * (1.0f / 3);
  return a <= 0 ? 1.0f : powf(10.0f, -dB / 20 * a * sqrtf(a));
}

// How far a soft voice may be raised, dB: nothing up to +-1, where it would howl; all of it from 6 down, half from 7 up
AUDIO_INLINE float raise(float shift, float dB) {
  const float a = shift < 0 ? (-shift - 1) / 5 : (shift - 1) / 6;
  return (shift < 0 ? dB : 0.5f * dB) * (a <= 0 ? 0.0f : a >= 1 ? 1.0f : a);
}

// Below 350 Hz this speaker gives hardly any sound, but distortion: two high-passes (Butterworth, fourth order)
struct Speaker {
  void begin(float sr) { *this = Speaker(); w_ = 2 * (float)M_PI * 350 / sr; }
  AUDIO_INLINE void run(float* x) {
    static constexpr float Q[2] = { 0.5412f, 1.3066f };
    const float g = w_ * 0.5f * (1 + w_ * w_ / 12);
    for (int s = 0; s < 2; ++s) {
      const float k = 1 / Q[s], h = 1 / (1 + g * (g + k));
      float a = z_[2 * s], b = z_[2 * s + 1];
      for (int i = 0; i < BLOCK; ++i) {
        const float hp = (x[i] - (g + k) * a - b) * h, bp = g * hp + a, lp = g * bp + b;
        a = g * hp + bp;
        b = g * bp + lp;
        x[i] = hp;
      }
      z_[2 * s] = fabsf(a) < 1e-15f ? 0 : a;
      z_[2 * s + 1] = fabsf(b) < 1e-15f ? 0 : b;
    }
  }

 private:
  float w_ = 0, z_[4] = {};
};

// The microphone without the speaker's sound in it
struct Ear {
  static constexpr float SCALE = 8.0f;  // of what it gives
  volatile bool echoOff = false;

  void begin(float sr) { sr_ = sr; aec_.begin(); learn(); }
  // Says nothing for a moment (the microphone warms up), then hisses softly: so the canceller knows the way from the
  // speaker to the microphone before the first word
  void learn() { left_ = (int)(sr_ * (WARM + HISS) / BLOCK); }
  bool learning() const { return left_ > 0; }
  float reduction() const { return aec_.reduction(); }  // dB of echo taken off

  // false: still learning, and out is the block for the speaker
  AUDIO_INLINE bool run(const float* mic, const float* sent, float* x, float* out, Speaker& speaker) {
    for (int i = 0; i < BLOCK; ++i) x[i] = mic[i] * SCALE;
    if (echoOff) aec_.reset();
    else aec_.run(sent, x);
    if (left_ <= 0) return true;
    left_ = left_ - 1;
    const bool hiss = left_ < (int)(sr_ * HISS / BLOCK);
    for (int i = 0; i < BLOCK; ++i) { r_ = r_ * 1664525u + 1013904223u; out[i] = hiss ? (int32_t)r_ * (HISS_LEVEL / 2147483648.0f) : 0.0f; }
    speaker.run(out);
    return false;
  }

 private:
  static constexpr float WARM = 1.3f, HISS = 0.8f, HISS_LEVEL = 0.05f;
  aec::Canceller aec_;
  float sr_ = 44100;
  volatile int left_ = 0;
  uint32_t r_ = 1;
};

struct Changer {
  // Tuned by ear and by serial command
  volatile float gain = 8.0f;    // microphone
  volatile float gate = 0.02f;   // peak level, after the gain, that opens the gate
  volatile float softer = 12;    // dB at a shift of 0
  volatile float lift = 12;      // dB a soft voice is raised at most (see raise())
  volatile float bright = 1.2f;  // dB per semitone down, above 1 kHz
  Ear ear;

  void begin(float sr) {
    sr_ = sr;
    shifter_.begin(sr);
    speaker_.begin(sr);
    dcK_ = 1.0f - expf(-2 * (float)M_PI * 70.0f / sr);
    fall_ = expf(-BLOCK / (sr * 0.08f));
    slow_ = expf(-BLOCK / (sr * 0.25f));
    lowK_ = 1.0f - expf(-2 * (float)M_PI * 1000.0f / sr);
    ear.begin(sr);
  }

  // mic, sent, out: -1..1, BLOCK samples. sent: the block given to the speaker last. shift: semitones. volume: 0..1
  AUDIO_INLINE void run(const float* mic, const float* sent, float* out, float shift, float volume) {
    float x[BLOCK], y[BLOCK];
    if (!ear.run(mic, sent, x, out, speaker_)) {
      vol_ = level_ = 0;
      return;
    }

    float peak = 0;
    const float g = gain / Ear::SCALE;
    for (float& i : x) {
      i *= g;
      dc_ += (i - dc_) * dcK_;
      i -= dc_;
      if (fabsf(i) > peak) peak = fabsf(i);
    }
    level_ = peak > level_ * fall_ ? peak : level_ * fall_;
    if (level_ >= gate) open_ = true;
    else if (level_ < 0.6f * gate) open_ = false;

    shift_ += (shift - shift_) * 0.15f;  // the finger's steps, smoothed over 10 ms
    if (fabsf(shift - shift_) < 0.01f) shift_ = shift;
    shifter_.run(x, y, BLOCK, shift_, 0, shift_, 0, (music::Scale)0);

    // The speaker gives little below 1 kHz, and that is where a lowered voice goes: what is above is raised instead
    const float s1 = shift_ < 0 ? powf(10.0f, -shift_ * bright / 20) - 1 : 0.0f, ds = (s1 - shelf_) / BLOCK;
    for (float& i : y) { shelf_ += ds; low_ += (i - low_) * lowK_; i += (i - low_) * shelf_; }
    speaker_.run(y);

    // Soft words are raised, loud ones held below the speaker's limit: at once down, slowly up
    const float o1 = open_ ? 1.0f : 0.96f * way_, v1 = vol_ + (volume * nearZero(shift_, softer) - vol_) * 0.05f;
    float top = 0;
    for (float i : y) if (fabsf(i) > top) top = fabsf(i);
    loud_ = top > loud_ * slow_ ? top : loud_ * slow_;
    const float most = v1 > 1e-3f ? 0.8f * LOUDEST / v1 : 1e3f, full = powf(10.0f, raise(shift_, lift) / 20);
    const float lift1 = loud_ * full > most ? most / loud_ : full;
    const float dn = (o1 - way_) / BLOCK, dv = (v1 - vol_) / BLOCK, dl = (lift1 - lift_) / BLOCK;
    for (int i = 0; i < BLOCK; ++i) {
      way_ += dn; vol_ += dv; lift_ += dl;
      out[i] = LOUDEST * softClip(y[i] * way_ * vol_ * lift_ * (1.0f / LOUDEST));
    }
  }

  float level() const { return level_; }  // of the voice, after the gain
  bool open() const { return open_; }
  float sung() const { return shifter_.sung(); }

 private:
  Speaker speaker_;
  pitch::Shifter shifter_;
  float sr_ = 44100, dcK_ = 0, dc_ = 0, fall_ = 0, level_ = 0, way_ = 0, vol_ = 0, shift_ = 0;
  float shelf_ = 0, low_ = 0, lowK_ = 0, loud_ = 0, slow_ = 0, lift_ = 1;
  bool open_ = false;
};

}  // namespace changer
