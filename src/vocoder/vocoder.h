// 16-band channel vocoder (Arduino-free: host tests).
// The bands are evenly spaced in pitch, so moving the formants by s semitones is reading the voice's band levels
// s / (semitones per band) bands away: no filter changes, no clicks.
#pragma once
#include <math.h>
#include <stdint.h>

#include "../voice/hot.h"

namespace voc {

static constexpr int BANDS = 16;
static constexpr int MAX_BLOCK = 128;
static constexpr float F_LO = 110.0f, F_HI = 8000.0f;
static constexpr float STAGE_Q = 2.25f;         // two in a row: neighbours cross at about -3 dB
static constexpr float SMOOTH_SEC = 0.002f;     // takes the ripple of the rectified voice off
static constexpr float OUT_GAIN = 45.0f;        // a voice at -20 dBFS comes out about as loud (test: level)
static constexpr int NOISE_FROM = 9;            // bands that get noise for s, t, k (2 kHz and up)
static constexpr float PAN = 0.35f;             // odd bands a little left, even ones right
static constexpr float GATE_HYST = 0.7f;        // the noise gate closes 3 dB below where it opens

inline float bandHz(int b) { return F_LO * powf(F_HI / F_LO, b / (float)(BANDS - 1)); }
inline float semitonesPerBand() { return 12.0f * log2f(F_HI / F_LO) / (BANDS - 1); }

// Equalizer: 8 knobs over the 16 bands, each on the middle of its pair, straight lines (in dB) between them
static constexpr int EQ_KNOBS = 8;
inline float eqDb(const float* knobDb, int b) {
  float x = (b - 0.5f) * 0.5f;
  x = x < 0 ? 0 : x > EQ_KNOBS - 1 ? EQ_KNOBS - 1 : x;
  const int i = x >= EQ_KNOBS - 1 ? EQ_KNOBS - 2 : (int)x;
  return knobDb[i] + (knobDb[i + 1] - knobDb[i]) * (x - i);
}

struct Band {
  float b0 = 0, a1 = 0, a2 = 0;
  void design(float hz, float q, float sr) {
    const float w = 2.0f * (float)M_PI * hz / sr, al = sinf(w) / (2.0f * q), a0 = 1.0f + al;
    b0 = al / a0;
    a1 = -2.0f * cosf(w) / a0;
    a2 = (1.0f - al) / a0;
  }
};
struct State { float a = 0, b = 0, c = 0, d = 0; };  // two stages, transposed direct form II

struct Vocoder {
  void begin(float sr) {
    sr_ = sr;
    for (int b = 0; b < BANDS; ++b) {
      const float f = bandHz(b);
      f_[b].design(f, STAGE_Q, sr);
      tilt_[b] = OUT_GAIN * sqrtf(f / 1000.0f);  // a saw loses 3 dB per octave in bands of equal pitch width
    }
    smooth_ = 1.0f - expf(-1.0f / (SMOOTH_SEC * sr));
    hp_ = 1.0f - expf(-2.0f * (float)M_PI * 70.0f / sr);
    for (int b = 0; b < BANDS; ++b) eq_[b] = eqT_[b] = 1.0f;
    times(0.003f, 0.05f);
  }
  void times(float attack, float release) {
    if (attack == attS_ && release == relS_) return;
    attS_ = attack;
    relS_ = release;
    att_ = 1.0f - expf(-1.0f / (attack * sr_));
    rel_ = 1.0f - expf(-1.0f / (release * sr_));
  }
  void equalizer(int b, float gain) { eqT_[b] = gain; }  // linear
  void formant(float semitones) { shiftT_ = semitones / semitonesPerBand(); }
  void noise(float amount) { noiseT_ = amount; }
  void gate(float threshold) { gateOn_ = threshold; }  // the voice's peak level that opens it; 0 = always open

  // voice: conditioned in place (DC and rumble removed, noise gate); outL / outR overwritten. n <= MAX_BLOCK
  AUDIO_INLINE void run(float* voice, const float* carrier, float* outL, float* outR, int n) {
    listen(voice, n);
    speak(carrier, outL, outR, n);
  }

  // The first half alone: the voice conditioned, its levels for the display
  AUDIO_INLINE void listen(float* voice, int n) {
    condition(voice, n);
    // ---- the voice's level in each band
    for (int b = 0; b < BANDS; ++b) {
      const Band f = f_[b];
      State z = mz_[b];
      float e = e1_[b], s = e2_[b];
      float* ev = env_[b];
      const float at = att_, re = rel_, sm = smooth_;
      for (int i = 0; i < n; ++i) {
        const float y = fabsf(filter(f, z, voice[i]));
        e += (y - e) * (y > e ? at : re);
        s += (e - s) * sm;
        ev[i] = s;
      }
      flush(z);
      mz_[b] = z;
      e1_[b] = e < 1e-9f ? 0.0f : e;
      e2_[b] = s < 1e-9f ? 0.0f : s;
    }
  }

  AUDIO_INLINE void speak(const float* carrier, float* outL, float* outR, int n) {
    // ---- s, t, k: more level above 3 kHz than below 1 kHz -> noise instead of the chord in the high bands
    float lo = 1e-6f, hi = 0;
    for (int b = 0; b < 8; ++b) lo += e2_[b];
    for (int b = 12; b < BANDS; ++b) hi += e2_[b];
    float uv = hi / lo - 0.4f;
    uv = uv < 0 ? 0 : uv > 1 ? 1 : uv;
    unvoiced_ += (uv - unvoiced_) * 0.4f;
    const float nz0 = nz_;
    nz_ += (noiseT_ * (0.08f + 0.92f * unvoiced_) - nz_) * 0.5f;
    const float dnz = (nz_ - nz0) / n;
    float hiCar[MAX_BLOCK];
    {
      float g = nz0;
      uint32_t r = rng_;
      for (int i = 0; i < n; ++i) {
        r = r * 1664525u + 1013904223u;
        hiCar[i] = carrier[i] + g * 0.35f * ((int32_t)r * (1.0f / 2147483648.0f));
        g += dnz;
      }
      rng_ = r;
    }
    // ---- the carrier through the same bands, each at the voice's level (moved by the formant shift)
    shift_ += (shiftT_ - shift_) * 0.1f;
    for (int i = 0; i < n; ++i) outL[i] = outR[i] = 0;
    for (int b = 0; b < BANDS; ++b) {
      const float pos = b - shift_;
      const int k = (int)floorf(pos);
      const float fr = pos - k;
      const float* e0 = k >= 0 && k < BANDS ? env_[k] : zero_;
      const float* e1 = k + 1 >= 0 && k + 1 < BANDS ? env_[k + 1] : zero_;
      const float* x = b >= NOISE_FROM ? hiCar : carrier;
      eq_[b] += (eqT_[b] - eq_[b]) * 0.1f;
      const float tl = tilt_[b] * eq_[b];
      const float gl = tl * ((b & 1) ? 1.0f : 1.0f - PAN), gr = tl * ((b & 1) ? 1.0f - PAN : 1.0f);
      const Band f = f_[b];
      State z = cz_[b];
      for (int i = 0; i < n; ++i) {
        const float y = filter(f, z, x[i]) * (e0[i] + (e1[i] - e0[i]) * fr);
        outL[i] += y * gl;
        outR[i] += y * gr;
      }
      flush(z);
      cz_[b] = z;
    }
  }

  float level(int b) const { return e2_[b]; }  // for the display
  float unvoiced() const { return unvoiced_; }
  bool gateOpen() const { return open_; }

 private:
  static AUDIO_INLINE float filter(const Band& f, State& z, float x) {
    const float u = f.b0 * x, y = u + z.a;
    z.a = z.b - f.a1 * y;
    z.b = -u - f.a2 * y;
    const float w = f.b0 * y, o = w + z.c;
    z.c = z.d - f.a1 * o;
    z.d = -w - f.a2 * o;
    return o;
  }
  static AUDIO_INLINE void flush(State& z) {  // no denormals in the tails
    if (fabsf(z.a) + fabsf(z.b) + fabsf(z.c) + fabsf(z.d) < 1e-15f) z = State{};
  }
  AUDIO_INLINE void condition(float* v, int n) {
    float pk = 0;
    float d1 = dc1_, d2 = dc2_;
    for (int i = 0; i < n; ++i) {
      d1 += (v[i] - d1) * hp_;
      float y = v[i] - d1;
      d2 += (y - d2) * hp_;
      y -= d2;
      v[i] = y;
      const float a = fabsf(y);
      if (a > pk) pk = a;
    }
    dc1_ = d1;
    dc2_ = d2;
    det_ = pk > det_ ? pk : det_ * (1.0f - n / (0.08f * sr_));
    if (det_ >= gateOn_) open_ = true;
    else if (det_ < gateOn_ * GATE_HYST) open_ = false;
    const float g0 = gg_, t = open_ ? 1.0f : 0.0f;
    gg_ += (t - gg_) * (open_ ? 0.5f : 0.05f);
    const float dg = (gg_ - g0) / n;
    float g = g0;
    for (int i = 0; i < n; ++i) { v[i] *= g; g += dg; }
  }
  float sr_ = 44100;
  Band f_[BANDS];
  State mz_[BANDS], cz_[BANDS];
  float eq_[BANDS] = {}, eqT_[BANDS] = {};
  float tilt_[BANDS] = {}, e1_[BANDS] = {}, e2_[BANDS] = {};
  float env_[BANDS][MAX_BLOCK] = {};
  float zero_[MAX_BLOCK] = {};
  float att_ = 1, rel_ = 1, smooth_ = 1, hp_ = 0, attS_ = 0, relS_ = 0;
  float dc1_ = 0, dc2_ = 0, det_ = 0, gg_ = 0, gateOn_ = 0;
  bool open_ = false;
  float shift_ = 0, shiftT_ = 0, noiseT_ = 0, nz_ = 0, unvoiced_ = 0;
  uint32_t rng_ = 1;
};

// The output's ceiling: straight up to 0.7, then bent towards 1
AUDIO_INLINE float softClip(float x) {
  const float a = fabsf(x);
  if (a <= 0.7f) return x;
  const float t = a - 0.7f, y = 0.7f + 0.3f * t / (t + 0.3f);
  return x < 0 ? -y : y;
}

}  // namespace voc
