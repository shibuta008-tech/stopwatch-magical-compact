// The carrier: up to 5 voices of two detuned band-limited oscillators, five waves (Arduino-free: host tests).
#pragma once
#include <math.h>
#include <stdint.h>

#include "../voice/hot.h"
#include "../voice/music.h"

namespace synth {

static constexpr float ATTACK_SEC = 0.004f, RELEASE_SEC = 0.05f;  // of the gate; the voice's own shape does the rest

// SAW, SQUARE (odd harmonics), PULSE (10 % wide), OCTAVES (a saw with the octaves below and above), NOISE (a whisper)
enum Wave : uint8_t { SAW = 0, SQUARE, PULSE, OCTAVES, NOISE, WAVES };
static constexpr float WAVE_GAIN[WAVES] = { 1.0f, 0.53f, 0.85f, 0.52f, 2.4f };  // about equally loud through the vocoder

inline float noteHz(float midi) { return 440.0f * powf(2.0f, (midi - 69.0f) / 12.0f); }

// The modulation wheel: semitones to add, a new value for each block
struct Vibrato {
  static constexpr float HZ = 5.5f, DEPTH = 0.5f;  // semitones each way with the wheel all the way up
  float run(float mod, float sec) {
    depth_ += (mod - depth_) * 0.05f;  // the wheel's 7-bit steps, smoothed over some 30 ms
    if (mod == 0.0f && depth_ < 1e-3f) { depth_ = ph_ = 0; return 0; }  // starts again from the note's own pitch
    ph_ += HZ * sec;
    if (ph_ >= 1.0f) ph_ -= 1.0f;
    return DEPTH * depth_ * sinf(6.2831853f * ph_);
  }

 private:
  float depth_ = 0, ph_ = 0;
};

struct Carrier {
  void begin(float sr) {
    sr_ = sr;
    att_ = 1.0f - expf(-1.0f / (ATTACK_SEC * sr));
    rel_ = 1.0f - expf(-1.0f / (RELEASE_SEC * sr));
    for (int v = 0; v < music::MAX_NOTES; ++v)
      for (int o = 0; o < 2; ++o) ph_[v][o] = 0.13f * v + 0.37f * o;  // not all in phase
  }

  // Between blocks. A chord with no notes = release.
  void chord(const music::Chord& c) {
    int8_t s[music::MAX_NOTES];
    for (int v = 0; v < music::MAX_NOTES; ++v) s[v] = v < c.n ? c.note[v] : (int8_t)-1;
    notes(s);
  }
  // The same, voice by voice (-1 = silent): the others go on undisturbed
  void notes(const int8_t* s) {
    int n = 0;
    for (int v = 0; v < music::MAX_NOTES; ++v) n += s[v] >= 0;
    gate_ = n > 0;
    if (!gate_) return;  // all fade together, as they are
    count_ = n;
    for (int v = 0; v < music::MAX_NOTES; ++v) slot_[v] = s[v];
    pitch();
  }
  // bend in semitones, detune 0..1 (up to +-25 cents), shape 0 saw .. 1 pulse
  void tune(float bend, float detune) {
    if (bend == bend_ && detune == detune_) return;
    bend_ = bend;
    detune_ = detune;
    pitch();
  }
  void wave(int w) { waveT_ = (uint8_t)(w < 0 ? 0 : w >= WAVES ? WAVES - 1 : w); }  // with a short dip

  // Mono block; returns false (and zeros) when silent
  AUDIO_INLINE bool run(float* out, int n) {
    for (int i = 0; i < n; ++i) out[i] = 0;
    if (!gate_ && env_ < 1e-4f) {
      env_ = 0;
      for (auto& l : lvl_) l = 0;
      return false;
    }
    const float x0 = xf_;
    if (waveT_ != wave_ && xf_ <= 0.0f) wave_ = waveT_;
    xf_ += waveT_ != wave_ ? -0.25f : 0.25f;
    xf_ = xf_ < 0 ? 0 : xf_ > 1 ? 1 : xf_;
    for (int v = 0; v < music::MAX_NOTES; ++v) {
      const float l0 = lvl_[v];
      const float lt = slot_[v] >= 0 ? norm_ : 0.0f;
      lvl_[v] += (lt - l0) * 0.25f;
      if (lt == 0.0f && lvl_[v] < 1e-4f) { lvl_[v] = 0; continue; }
      const float dl = (lvl_[v] - l0) / n;
      for (int o = 0; o < 2; ++o) {
        if (o && mix2_ == 0.0f) continue;
        const float inc = inc_[v][o], inv = 1.0f / inc, om = o ? mix2_ : 1.0f;
        float p = ph_[v][o], l = l0 * om;
        const float d = dl * om;
        if (wave_ == SAW) {
          for (int i = 0; i < n; ++i, l += d) {
            out[i] += l * saw(p, inc, inv);
            step(p, inc);
          }
        } else if (wave_ == OCTAVES) {  // p runs an octave down
          for (int i = 0; i < n; ++i, l += d) {
            const float q = frac(2.0f * p), u = frac(2.0f * q);
            out[i] += l * (saw(p, 0.5f * inc, 2.0f * inv) + saw(q, inc, inv) + saw(u, 2.0f * inc, 0.5f * inv));
            step(p, 0.5f * inc);
          }
        } else if (wave_ != NOISE) {
          const float w = wave_ == SQUARE ? 0.5f : 0.1f;
          for (int i = 0; i < n; ++i, l += d) {
            out[i] += l * (saw(p, inc, inv) - saw(frac(p + w), inc, inv));
            step(p, inc);
          }
        }
        ph_[v][o] = p;
      }
    }
    const float k = gate_ ? att_ : rel_, t = gate_ ? 1.0f : 0.0f;
    float e = env_;
    float g = x0 * WAVE_GAIN[wave_];
    const float dg = (xf_ - x0) * WAVE_GAIN[wave_] / n;
    if (wave_ == NOISE) {
      for (int i = 0; i < n; ++i) {
        rng_ = rng_ * 1664525u + 1013904223u;
        out[i] = 0.5f * ((int32_t)rng_ * (1.0f / 2147483648.0f));
      }
    }
    for (int i = 0; i < n; ++i, g += dg) {
      e += (t - e) * k;
      out[i] *= e * g;
    }
    env_ = e;
    return true;
  }

 private:
  static AUDIO_INLINE float frac(float x) { return x >= 1.0f ? x - 1.0f : x; }
  static AUDIO_INLINE void step(float& p, float inc) {
    p += inc;
    if (p >= 1.0f) p -= 1.0f;
  }
  // -1..1 rising ramp with a polynomial band-limited step
  static AUDIO_INLINE float saw(float p, float inc, float inv) {
    float y = 2.0f * p - 1.0f;
    if (p < inc) {
      const float t = p * inv;
      y -= t + t - t * t - 1.0f;
    } else if (p > 1.0f - inc) {
      const float t = (p - 1.0f) * inv;
      y -= t * t + t + t + 1.0f;
    }
    return y;
  }
  void pitch() {
    // the second oscillator fades in with the detune: two at one pitch would only cancel some harmonics
    mix2_ = detune_ < 0.1f ? detune_ * 10.0f : 1.0f;
    norm_ = count_ ? 0.5f / sqrtf(count_ * (1.0f + mix2_ * mix2_)) : 0.0f;
    for (int v = 0; v < music::MAX_NOTES; ++v) {
      if (slot_[v] < 0) continue;  // fades at the pitch it had
      const float m = slot_[v] + bend_;
      for (int o = 0; o < 2; ++o) inc_[v][o] = noteHz(m + (o ? 0.25f : -0.25f) * detune_) / sr_;
    }
  }
  float sr_ = 44100, att_ = 1, rel_ = 1;
  int8_t slot_[music::MAX_NOTES] = { -1, -1, -1, -1, -1 };
  int count_ = 0;
  bool gate_ = false;
  uint8_t wave_ = SAW, waveT_ = SAW;
  uint32_t rng_ = 22222;
  float bend_ = 0, detune_ = 0, xf_ = 1, env_ = 0, norm_ = 0, mix2_ = 0;
  float lvl_[music::MAX_NOTES] = {}, ph_[music::MAX_NOTES][2] = {};
  float inc_[music::MAX_NOTES][2] = { { .01f, .01f }, { .01f, .01f }, { .01f, .01f }, { .01f, .01f }, { .01f, .01f } };
};

}  // namespace synth
