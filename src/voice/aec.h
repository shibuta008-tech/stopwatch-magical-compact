// Takes the speaker out of what the microphone next to it hears (Arduino-free: host tests).
// The way from the speaker to the microphone is a filter of PARTS x 64 taps, applied and learned in the frequency
// domain. How far each frequency follows the error is a Kalman gain: far while its error is the filter's, hardly while
// it is a voice (Enzner and Vary, "Frequency-domain adaptive Kalman filter for acoustic echo control").
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>

#include "hot.h"

namespace aec {

static constexpr int B = 64, N = 2 * B, BINS = B + 1;

struct Spec { float re[BINS], im[BINS]; };

// Real FFT of 128 through a complex one of 64
struct Fft {
  void begin() {
    for (int i = 0; i < N; ++i) {
      c_[i] = cosf(2 * (float)M_PI * i / N);
      s_[i] = sinf(2 * (float)M_PI * i / N);
    }
    for (int i = 0; i < B; ++i) {
      rev_[i] = (uint8_t)((i & 3) << 4 | (i & 12) | i >> 4);  // base 4
    }
  }
  AUDIO_INLINE void forward(const float* x, Spec& o) {
    float a[B], b[B];
    for (int i = 0; i < B; ++i) { const int r = rev_[i]; a[r] = x[2 * i]; b[r] = x[2 * i + 1]; }
    run(a, b);
    o.re[0] = a[0] + b[0]; o.im[0] = 0;
    o.re[B] = a[0] - b[0]; o.im[B] = 0;
    for (int k = 1; k <= B / 2; ++k) {
      const int j = B - k;
      const float er = 0.5f * (a[k] + a[j]), ei = 0.5f * (b[k] - b[j]), dr = 0.5f * (b[k] + b[j]), di = -0.5f * (a[k] - a[j]);
      const float tr = dr * c_[k] + di * s_[k], ti = di * c_[k] - dr * s_[k];
      o.re[k] = er + tr; o.im[k] = ei + ti;
      o.re[j] = er - tr; o.im[j] = ti - ei;
    }
  }
  AUDIO_INLINE void inverse(const Spec& o, float* x) {
    float a[B], b[B];
    for (int k = 0; k < B; ++k) {
      const int j = B - k;
      const float er = o.re[k] + o.re[j], ei = o.im[k] - o.im[j], tr = o.re[k] - o.re[j], ti = o.im[k] + o.im[j];
      const float dr = tr * c_[k] - ti * s_[k], di = ti * c_[k] + tr * s_[k];
      const int r = rev_[k];
      a[r] = er - di;
      b[r] = -(ei + dr);  // conjugate in, conjugate out: the inverse by the same transform
    }
    run(a, b);
    constexpr float G = 1.0f / N;
    for (int i = 0; i < B; ++i) { x[2 * i] = a[i] * G; x[2 * i + 1] = -b[i] * G; }
  }

 private:
  // 64 points: three rounds of four
  AUDIO_INLINE void run(float* a, float* b) {
    for (int i = 0; i < B; i += 4) four(a + i, b + i, 1, a[i + 1], b[i + 1], a[i + 2], b[i + 2], a[i + 3], b[i + 3]);
    for (int h = 4; h < B; h *= 4) {
      const int st = 2 * B / (4 * h);  // in the table's steps of 1/128 turn
      for (int k = 0; k < h; ++k) {
        const int t1 = k * st, t2 = 2 * t1, t3 = 3 * t1;
        const float c1 = c_[t1], s1 = s_[t1], c2 = c_[t2], s2 = s_[t2], c3 = c_[t3], s3 = s_[t3];
        for (int i = k; i < B; i += 4 * h) {
          const float ar = a[i + h], ai = b[i + h], br = a[i + 2 * h], bi = b[i + 2 * h], cr = a[i + 3 * h], ci = b[i + 3 * h];
          four(a + i, b + i, h, ar * c1 + ai * s1, ai * c1 - ar * s1, br * c2 + bi * s2, bi * c2 - br * s2, cr * c3 + ci * s3,
               ci * c3 - cr * s3);
        }
      }
    }
  }
  static AUDIO_INLINE void four(float* a, float* b, int h, float r1, float i1, float r2, float i2, float r3, float i3) {
    const float r0 = a[0], i0 = b[0];
    const float pr = r0 + r2, pi = i0 + i2, mr = r0 - r2, mi = i0 - i2, qr = r1 + r3, qi = i1 + i3, nr = r1 - r3, ni = i1 - i3;
    a[0] = pr + qr; b[0] = pi + qi;
    a[h] = mr + ni; b[h] = mi - nr;
    a[2 * h] = pr - qr; b[2 * h] = pi - qi;
    a[3 * h] = mr - ni; b[3 * h] = mi + nr;
  }
  float c_[N], s_[N];
  uint8_t rev_[B];
};

struct Canceller {
  static constexpr int PARTS = 4, WAIT = 3;  // the first sound is never back before WAIT blocks
  static constexpr float REST = 0.03f;       // of the echo's power: what the speaker's distortion leaves
  static constexpr float FORGET = 1e-4f;     // how fast it expects the way to change, per block

  // way: TAPS values to begin with, or none
  static constexpr int TAPS = PARTS * B;
  void begin(const float* way = nullptr) {
    fft_.begin();
    way_ = way;
    reset();
  }
  void reset() {
    const bool blank = !way_;
    memset(x_, 0, sizeof(x_));
    memset(old_, 0, sizeof(old_));
    memset(X_, 0, sizeof(X_));
    memset(W_, 0, sizeof(W_));
    at_ = turn_ = 0;
    in_ = out_ = near_ = far_ = 0;
    open_ = 1;
    for (int k = 0; k < BINS; ++k) s_[k] = 1e-3f;
    for (int p = 0; p < PARTS; ++p) {
      float t[N] = {};
      if (!blank) { memcpy(t, way_ + p * B, B * sizeof(float)); fft_.forward(t, W_[p]); }
      for (int k = 0; k < BINS; ++k) P_[p][k] = !blank ? 0.05f * (W_[p].re[k] * W_[p].re[k] + W_[p].im[k] * W_[p].im[k]) + 0.01f : 4.0f;
    }
  }

  // sent: the block given to the speaker last. mic: cleaned in place.
  AUDIO_INLINE void run(const float* sent, float* mic) {
    // ---- the speaker's signal, WAIT blocks ago
    memmove(old_, old_ + B, (WAIT) * B * sizeof(float));
    memcpy(old_ + WAIT * B, sent, B * sizeof(float));
    memcpy(x_, x_ + B, B * sizeof(float));
    memcpy(x_ + B, old_, B * sizeof(float));
    at_ = at_ ? at_ - 1 : PARTS - 1;
    fft_.forward(x_, X_[at_]);
    // ---- what of it the microphone hears
    Spec y;
    float d[BINS];
    memset(&y, 0, sizeof(y));
    memset(d, 0, sizeof(d));
    for (int p = 0; p < PARTS; ++p) {
      const Spec& X = X_[(at_ + p) % PARTS];
      const Spec& W = W_[p];
      const float* const P = P_[p];
      for (int k = 0; k < BINS; ++k) {
        const float a = X.re[k], b = X.im[k], c = W.re[k], e = W.im[k];
        y.re[k] += a * c - b * e;
        y.im[k] += a * e + b * c;
        d[k] += (a * a + b * b) * P[k];
      }
    }
    float t[N], heard[B];
    memcpy(heard, mic, sizeof(heard));
    fft_.inverse(y, t);
    float e2 = 0, m2 = 0, y2 = 0;
    for (int i = 0; i < B; ++i) {
      m2 += mic[i] * mic[i];
      y2 += t[B + i] * t[B + i];
      mic[i] -= t[B + i];
      t[B + i] = mic[i];
      t[i] = 0;
      e2 += mic[i] * mic[i];
    }
    in_ += (m2 - in_) * 0.02f;
    out_ += (e2 - out_) * 0.02f;
    const bool wrong = out_ > 1.5f * in_ + 1e-5f;  // it adds more than it takes: not used, and learned anew quickly
    if (wrong) memcpy(mic, heard, sizeof(heard));
    // Nothing but the rest of the echo: turned down, or it would go round and round
    near_ += (e2 - near_) * 0.2f;
    far_ += (y2 - far_) * 0.2f;
    const float t1 = 1.0f - 1.5f * REST * far_ / (near_ + 1e-9f), to = t1 > 0 ? t1 : 0.0f;
    const float dg = (to - open_) * (to < open_ ? 0.5f : 0.2f) / B;
    for (int i = 0; i < B; ++i) { open_ += dg; mic[i] *= open_; }
    if (wrong) {
      for (int p = 0; p < PARTS; ++p) for (int k = 0; k < BINS; ++k) {
        const float w = 0.1f * (W_[p].re[k] * W_[p].re[k] + W_[p].im[k] * W_[p].im[k]) + 1e-3f;
        if (P_[p][k] < w) P_[p][k] = w;
      }
    }
    // ---- learn
    Spec E;
    fft_.forward(t, E);
    float g[BINS];
    for (int k = 0; k < BINS; ++k) {
      const float e = E.re[k] * E.re[k] + E.im[k] * E.im[k];
      s_[k] += (e - s_[k]) * (e > s_[k] ? 0.3f : 0.03f);  // a voice is taken for one at once
      g[k] = 1.0f / (0.5f * d[k] + s_[k] + 1e-6f);
    }
    for (int p = 0; p < PARTS; ++p) {
      const Spec& X = X_[(at_ + p) % PARTS];
      Spec& W = W_[p];
      float* const P = P_[p];
      for (int k = 0; k < BINS; ++k) {
        const float a = X.re[k], b = X.im[k], m = P[k] * g[k];
        W.re[k] += m * (a * E.re[k] + b * E.im[k]);
        W.im[k] += m * (a * E.im[k] - b * E.re[k]);
        const float q = 1.0f - 0.5f * m * (a * a + b * b);
        P[k] = P[k] * q * (1.0f - FORGET) + FORGET * (W.re[k] * W.re[k] + W.im[k] * W.im[k]);
      }
    }
    // each part is 64 taps long: one of them in turn is cut to that
    fft_.inverse(W_[turn_], t);
    memset(t + B, 0, B * sizeof(float));
    fft_.forward(t, W_[turn_]);
    turn_ = turn_ + 1 < PARTS ? turn_ + 1 : 0;
  }

  // The filter as it is now (TAPS values)
  void way(float* h) {
    for (int p = 0; p < PARTS; ++p) {
      float t[N];
      fft_.inverse(W_[p], t);
      memcpy(h + p * B, t, B * sizeof(float));
    }
  }
  float reduction() const { return in_ > 1e-9f && out_ > 1e-9f ? 10.0f * log10f(in_ / out_) : 0; }  // dB

 private:
  Fft fft_;
  const float* way_ = nullptr;
  float x_[N], old_[(WAIT + 1) * B];
  Spec X_[PARTS], W_[PARTS];
  float P_[PARTS][BINS], s_[BINS];
  float in_ = 0, out_ = 0, near_ = 0, far_ = 0, open_ = 1;
  int at_ = 0, turn_ = 0;
};

}  // namespace aec
