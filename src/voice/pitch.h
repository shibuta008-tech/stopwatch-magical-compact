// The pitch mode: the voice itself, higher or lower, pulled to the notes of the scale (Arduino-free: host tests).
//
// Detector: the normalized autocorrelation (McLeod) of the voice at a quarter of the rate, refined at the full rate; a
// new value every 10 blocks (15 ms), its work spread over them.
// Shifter: pitch-synchronous overlap-add (Lent): grains two periods long, one period apart in the voice, laid out as far
// apart as the new pitch wants them. A grain keeps its shape, so the formants stay where they are. Each grain is read as
// it plays, so the voice comes out no more than about one period late.
#pragma once
#include <math.h>
#include <stdint.h>

#include "hot.h"
#include "music.h"

namespace pitch {

static constexpr float PI2 = 6.2831853f;
static constexpr int HIST = 4096;           // frames of voice kept (93 ms)
static constexpr float MIN_HZ = 70.0f;      // the lowest voice followed; the highest is about 1000 Hz

inline float noteOf(float hz) { return 69.0f + 12.0f * log2f(hz * (1.0f / 440.0f)); }

// The note of the scale nearest to n; stays at `have` (< 0: none) until another is clearly nearer
inline float nearest(float n, int key, music::Scale s, float have) {
  float best = -1, bd = 99;
  const int c = (int)floorf(n);
  for (int m = c - 2; m <= c + 3; ++m) {
    const int pc = ((m - key) % 12 + 12) % 12;
    bool in = false;
    for (int d = 0; d < music::DEGREES; ++d) in |= music::STEPS[s][d] == pc;
    if (!in) continue;
    const float dist = fabsf(n - m) + (m == (int)have ? -0.15f : 0.0f);
    if (dist < bd) { bd = dist; best = (float)m; }
  }
  return best;
}

// Everything is kept twice, HIST apart: any stretch of it can be read without wrapping
struct Voice {
  float x[2 * HIST] = {};
  int w = 0;  // the next one goes here
  AUDIO_INLINE void push(const float* in, int n) {
    for (int i = 0; i < n; ++i) { x[w] = x[w + HIST] = in[i]; w = (w + 1) & (HIST - 1); }
  }
  // k samples before the next one to come (1 .. HIST); all up to that one follow
  AUDIO_INLINE const float* back(int k) const { return x + w + HIST - k; }
};

struct Detector {
  static constexpr int THIN = 4, W = 220, LAGS = 161, LAG_STEPS = 7, STEPS = 10, FW = 512;

  void begin(float sr) {
    sr_ = sr;
    // two second-order low-passes (Butterworth, 2.2 kHz) before leaving out three samples of four, and a high-pass
    const float q[2] = { 0.5412f, 1.3066f }, w0 = PI2 * 2200.0f / sr, c = cosf(w0);
    for (int i = 0; i < 2; ++i) {
      const float al = sinf(w0) / (2 * q[i]), a0 = 1 + al;
      b0_[i] = (1 - c) / 2 / a0; a1_[i] = -2 * c / a0; a2_[i] = (1 - al) / a0;
    }
    hp_ = 1.0f - expf(-PI2 * 50.0f / sr);
  }
  float hz() const { return hz_; }          // 0 = no pitch: a consonant, a breath, silence
  uint32_t count() const { return count_; }  // goes up with every new value

  // n: a multiple of THIN; v already holds this block
  AUDIO_INLINE void run(const Voice& v, const float* in, int n) {
    for (int i = 0; i < n; ++i) {
      low_ += (in[i] - low_) * hp_;
      float y = in[i] - low_;
      for (int k = 0; k < 2; ++k) {
        const float o = b0_[k] * y + z1_[k];
        z1_[k] = 2 * b0_[k] * y - a1_[k] * o + z2_[k];
        z2_[k] = b0_[k] * y - a2_[k] * o;
        y = o;
      }
      if ((i & (THIN - 1)) == THIN - 1) { d_[dw_] = y; dw_ = (dw_ + 1) & (RING - 1); }
    }
    if (step_ == 0) {  // the last 35 ms, in order
      for (int i = 0; i < W + LAGS; ++i) b_[i] = d_[(dw_ - (W + LAGS) + i) & (RING - 1)];
      e0_ = 1e-9f;
      for (int i = 0; i < W; ++i) e0_ += b_[i] * b_[i];
      eT_ = e0_;
      lag_ = 0;
    }
    const int end = lag_ + (LAGS + LAG_STEPS - 1) / LAG_STEPS;
    for (; lag_ < end && lag_ < LAGS; ++lag_) {
      if (lag_) eT_ += b_[lag_ + W - 1] * b_[lag_ + W - 1] - b_[lag_ - 1] * b_[lag_ - 1];
      float s = 0;
      const float* p = b_ + lag_;
      for (int i = 0; i < W; i += 4) s += b_[i] * p[i] + b_[i + 1] * p[i + 1] + b_[i + 2] * p[i + 2] + b_[i + 3] * p[i + 3];
      nsdf_[lag_] = 2.0f * s / (e0_ + eT_);
    }
    // the rest one piece per block, too: together they would take most of a block's time
    if (step_ == LAG_STEPS) pick();
    if (step_ == LAG_STEPS + 1 && per_ > 0) per_ = best(v, per_);
    if (step_ == LAG_STEPS + 2) {
      const int k = per_ > 0 ? (int)(360 / per_) : 0;  // short periods: several at once, which divides the error
      if (k > 1) per_ = best(v, per_ * k) / k;
      decide();
    }
    if (++step_ >= STEPS) step_ = 0;
  }

 private:
  static constexpr int RING = 512;

  // The coarse period and how clear it is
  void pick() {
    float per = 0, clear = 0;
    if (e0_ > W * 1e-6f) {  // -60 dBFS
      // the highest point of each hump after the first dip; the first hump nearly as high as the highest is the period
      int at[24], n = 0, i = 1;
      float top = 0;
      while (i < LAGS && nsdf_[i] > 0) ++i;
      while (i < LAGS - 1 && n < 24) {
        while (i < LAGS - 1 && nsdf_[i] <= 0) ++i;
        int m = 0;
        for (; i < LAGS - 1 && nsdf_[i] > 0; ++i)
          if (nsdf_[i] >= nsdf_[i - 1] && nsdf_[i] > nsdf_[i + 1] && (!m || nsdf_[i] > nsdf_[m])) m = i;
        if (!m) continue;
        at[n++] = m;
        if (nsdf_[m] > top) top = nsdf_[m];
      }
      for (int k = 0; k < n; ++k) {
        if (nsdf_[at[k]] < 0.87f * top) continue;
        per = THIN * (at[k] + peak(nsdf_[at[k] - 1], nsdf_[at[k]], nsdf_[at[k] + 1]));
        clear = nsdf_[at[k]];
        break;
      }
    }
    per_ = clear > (hz_ > 0 ? 0.6f : 0.75f) ? per : 0;
  }

  void decide() {
    if (per_ <= 0) {
      if (hz_ > 0 && !doubt_) { doubt_ = true; ++count_; return; }  // one bad value does not end a note
      hz_ = 0;
      doubt_ = false;
      ++count_;
      return;
    }
    const float f = sr_ / per_;
    // a sudden leap has to be seen twice: mostly it is a slip to an octave
    if (hz_ > 0 && (f > 1.45f * hz_ || f < 0.69f * hz_) && !doubt_) { doubt_ = true; ++count_; return; }
    doubt_ = false;
    hz_ = f;
    ++count_;
  }
  static float peak(float a, float b, float c) {
    const float d = a - 2 * b + c;
    return d < -1e-9f ? 0.5f * (a - c) / d : 0.0f;
  }
  // The highest point within 3 samples of a lag, between two samples
  float best(const Voice& v, float at) const {
    const int c = (int)lroundf(at);
    const float* a = v.back(FW);
    const float* b = a - (c - 3);
    float ea = 1e-9f, eb = 0, r[7];
    for (int i = 0; i < FW; ++i) { ea += a[i] * a[i]; eb += b[i] * b[i]; }
    int m = 0;
    for (int k = 0; k < 7; ++k, --b) {
      if (k) eb += b[0] * b[0] - b[FW] * b[FW];
      float s = 0;
      for (int i = 0; i < FW; i += 4) s += a[i] * b[i] + a[i + 1] * b[i + 1] + a[i + 2] * b[i + 2] + a[i + 3] * b[i + 3];
      r[k] = 2 * s / (ea + eb);
      if (r[k] > r[m]) m = k;
    }
    return m == 0 || m == 6 ? at : c - 3 + m + peak(r[m - 1], r[m], r[m + 1]);
  }

  float sr_ = 44100, hz_ = 0, low_ = 0, hp_ = 0, e0_ = 0, eT_ = 0, per_ = 0;
  float b0_[2] = {}, a1_[2] = {}, a2_[2] = {}, z1_[2] = {}, z2_[2] = {};
  float d_[RING] = {}, b_[W + LAGS] = {}, nsdf_[LAGS] = {};
  int dw_ = 0, step_ = 0, lag_ = 0;
  uint32_t count_ = 0;
  bool doubt_ = false;
};

// One voice of the output, or several at different pitches
struct Shifter {
  static constexpr int LAYERS = music::MAX_NOTES, GRAINS = 9, TAB = 512;

  void begin(float sr) {
    sr_ = sr;
    det_.begin(sr);
    for (int i = 0; i <= TAB; ++i) win_[i] = 0.5f - 0.5f * cosf(PI2 * 0.5f * i / TAB);  // half a Hann window, rising
    win_[TAB + 1] = 1;
    t_ = sr * 0.005f;
  }
  float sung() const { return sung_; }      // MIDI notes, 0 = none
  float target() const { return shown_; }   // where the scale pulls it to, 0 = nowhere
  int late() const { return (int)late_; }   // samples the grain begun last is behind the voice

  // The voice, shift semitones higher, pulled to the scale. tune: 0 = no correction, 1 = at once.
  // formant: semitones. n <= 64, a multiple of 4.
  AUDIO_INLINE void run(const float* in, float* out, int n, float shift, float tune, float formant, int key, music::Scale scale) {
    listen(in, n, formant);
    static constexpr int8_t ONE[LAYERS] = { 0, -1, -1, -1, -1 };
    choose(ONE, false);
    Layer& y = y_[0];
    if (sung_ > 0) {
      const float want = sung_ + shift;
      if (tune > 0) {
        y.goal = nearest(want, key, scale, y.goal);
        y.pull += (y.goal - want - y.pull) * glide(0.4f * (1 - tune) * (1 - tune), n);
        shown_ = y.goal;
      } else {
        y.pull = shown_ = 0;
        y.goal = -1;
      }
      y.ratio = ratioOf(shift + y.pull);
    } else {
      y.pull = shown_ = 0;
      y.goal = -1;
    }
    speak(out, n);
  }

  // The voice at the pitches of notes (MIDI, -1 = none; a place keeps its voice), silent without one.
  // tune: how fast it gets there, 0 = 120 ms (some of the singer's own movement stays) .. 1 = at once
  AUDIO_INLINE void play(const float* in, float* out, int n, const int8_t* notes, float bend, float tune, float formant) {
    listen(in, n, formant);
    choose(notes, true);
    shown_ = 0;
    const float k = glide(0.12f * (1 - tune) * (1 - tune), n);
    for (int i = 0; i < LAYERS; ++i) {
      Layer& y = y_[i];
      if (notes[i] >= 0) y.goal = notes[i];
      if (sung_ <= 0) { y.fresh = true; continue; }
      if (!y.on && y.level == 0) continue;
      const float want = y.goal - sung_;
      y.pull = y.fresh ? want : y.pull + (want - y.pull) * k;  // a new note starts where it belongs
      y.fresh = false;
      y.ratio = ratioOf(y.pull + bend);
    }
    speak(out, n);
  }

 private:
  struct Grain {
    bool on = false;
    float at, back;         // its middle: when it plays, and how much earlier the voice had it (samples)
    float left, right;      // half lengths
    float step, gain;       // step through the voice: the formant
  };
  struct Layer {
    Grain g[GRAINS];
    float next = 0, left = 220, mark = 0;  // the next grain's middle, its rising half; the last period mark of the voice
    float ratio = 1, pull = 0, goal = -1, level = 0;
    bool on = false, fresh = true;
  };

  AUDIO_INLINE float glide(float sec, int n) const { return sec < 0.002f ? 1.0f : 1.0f - expf(-n / (sr_ * sec)); }
  AUDIO_INLINE float ratioOf(float semis) const {
    float r = powf(2.0f, semis / 12.0f);
    const float top = 2100.0f * t_ / sr_;  // no higher than 2100 Hz
    const float hi = top < 6.0f ? (top > 1.2f ? top : 1.2f) : 6.0f;
    while (r > hi) r *= 0.5f;  // too far from the voice: the same note in the next octave
    while (r < 0.25f) r *= 2.0f;
    return r;
  }

  AUDIO_INLINE void listen(const float* in, int n, float formant) {
    v_.push(in, n);
    det_.run(v_, in, n);
    const float hz = det_.hz();
    sung_ = hz > 0 ? noteOf(hz) : 0;
    if (hz > 0) t_ = sr_ / hz;
    if (det_.count() != seen_ && hz > 0) {  // where the last period is loudest: short grains are cut around it
      seen_ = det_.count();
      const int len = (int)t_;
      const float* x = v_.back(len);
      int m = 0;
      for (int i = 1; i < len; ++i) if (fabsf(x[i]) > fabsf(x[m])) m = i;
      burst_ = (float)(n - len + m);
    }
    if (formant != formant_) { formant_ = formant; stretch_ = powf(2.0f, formant / 12.0f); }
  }

  // Which layers sound
  AUDIO_INLINE void choose(const int8_t* notes, bool byNotes) {
    int cnt = 0;
    for (int i = 0; i < LAYERS; ++i) cnt += notes[i] >= 0;
    if (cnt) norm_ = 1.0f / sqrtf((float)cnt);
    lead_ = -1;
    for (int i = 0; i < LAYERS; ++i) {
      Layer& y = y_[i];
      const bool on = notes[i] >= 0;
      if (on && y.level == 0) {
        for (auto& g : y.g) g.on = false;
        y.next = y.mark = 0;
        y.left = t_;
        y.fresh = true;
      }
      if (byNotes != byNotes_) { y.fresh = true; y.pull = 0; y.goal = byNotes ? 60 : -1; }
      y.on = on;
      if (lead_ < 0 && (on || (!cnt && y.level > 0))) lead_ = i;
    }
    byNotes_ = byNotes;
  }

  AUDIO_INLINE void speak(float* out, int n) {
    for (int i = 0; i < n; ++i) out[i] = 0;
    for (int k = 0; k < LAYERS; ++k) {
      Layer& y = y_[k];
      if (!y.on && y.level == 0) continue;
      const float l0 = y.level, to = y.on ? norm_ : 0.0f;
      y.level += (to - y.level) * (to > y.level ? 0.3f : 0.06f);
      if (fabsf(to - y.level) < 1e-4f) y.level = to;
      if (sung_ <= 0) y.ratio = 1;  // consonants and breath pass as they are, once
      const float gain = sung_ > 0 ? 1.0f / sqrtf(y.ratio) : k == lead_ ? 1.0f / norm_ : 0.0f;
      while (y.next - y.left < n) spawn(y, gain);
      float sum[64] = {};
      for (auto& g : y.g) if (g.on) grain(g, sum, n);
      float l = l0;
      const float dl = (y.level - l0) / n;
      for (int i = 0; i < n; ++i) { l += dl; out[i] += sum[i] * l; }
      y.next -= n;
      y.mark -= n;
    }
    burst_ -= n;
  }

  AUDIO_INLINE void spawn(Layer& y, float gain) {
    const float t = t_, st = stretch_;
    const float half = y.ratio > 3.0f ? t * 3.0f / y.ratio : t;  // never more than six at once
    const float longest = half > y.left ? half : y.left;
    const float least = 4.0f + longest * fabsf(st - 1.0f);  // read nothing that has not been said yet
    // the last period mark of the voice that is old enough
    if (half < t) y.mark = burst_;
    y.mark += floorf((y.next - least - y.mark) / t) * t;
    float back = y.next - y.mark;
    if (y.ratio == 1.0f && st == 1.0f) {  // untouched: a whole number of samples, no interpolation
      back = roundf(back);
      y.mark = y.next - back;
    }
    Grain* g = &y.g[0];
    for (auto& q : y.g) if (!q.on) { g = &q; break; }
    *g = { gain > 0, y.next, back, y.left, half, st, gain };
    late_ = back;
    y.left = half;  // its falling half and the next one's rising half add up to 1 at a ratio of 1
    y.next += t / y.ratio;
  }

  // Places in the window and in the voice run in fixed point: this is the innermost loop, up to 30 of them at a time
  AUDIO_INLINE void grain(Grain& g, float* out, int n) {
    int a = (int)ceilf(g.at - g.left), m = (int)ceilf(g.at), e = (int)ceilf(g.at + g.right);
    a = a < 0 ? 0 : a;
    m = m < a ? a : m > n ? n : m;
    if (e > n) e = n;
    else g.on = false;
    if (a < m) part(g, out, a, m, (a - g.at + g.left) / g.left, 1.0f / g.left, n);
    if (m < e) part(g, out, m, e, (g.at + g.right - m) / g.right, -1.0f / g.right, n);
    g.at -= n;
  }
  // Samples a .. b, the window going from w (0..1 of its half) by dw
  AUDIO_INLINE void part(const Grain& g, float* out, int a, int b, float w, float dw, int n) {
    constexpr float ONE = (float)(TAB << 16);
    int32_t ph = (int32_t)(w * ONE);
    const int32_t dph = (int32_t)(dw * ONE);
    const float gain = g.gain;
    const float* const now = v_.back(n);  // this block's first sample
    if (g.step == 1.0f) {
      // between two samples, but the same way all along: four constant weights (cubic)
      const int k = (int)ceilf(g.back);
      const float f = k - g.back;
      const float* x = now + a - k;
      if (f == 0) {
        for (int i = a; i < b; ++i, ++x, ph += dph) out[i] += win_[ph >> 16] * gain * x[0];
        return;
      }
      const float c0 = gain * 0.5f * f * (-1 + f * (2 - f)), c1 = gain * (1 + 0.5f * f * f * (3 * f - 5));
      const float c2 = gain * 0.5f * f * (1 + f * (4 - 3 * f)), c3 = gain * 0.5f * f * f * (f - 1);
      for (int i = a; i < b; ++i, ++x, ph += dph) out[i] += win_[ph >> 16] * (c0 * x[-1] + c1 * x[0] + c2 * x[1] + c3 * x[2]);
      return;
    }
    const float p0 = g.at - g.back + (a - g.at) * g.step;
    const int q0 = (int)floorf(p0);
    const float* const x = now + q0;
    uint32_t q = (uint32_t)((p0 - q0) * 65536.0f);
    const uint32_t dq = (uint32_t)(g.step * 65536.0f);
    for (int i = a; i < b; ++i, ph += dph, q += dq) {
      const float* const y = x + (q >> 16);
      const float f = (float)(int32_t)(q & 0xFFFF) * (1.0f / 65536);
      const float x0 = y[-1], x1 = y[0], x2 = y[1], x3 = y[2];
      out[i] += win_[ph >> 16] * gain * (x1 + 0.5f * f * (x2 - x0 + f * (2 * x0 - 5 * x1 + 4 * x2 - x3 + f * (3 * (x1 - x2) + x3 - x0))));
    }
  }

  Voice v_;
  Detector det_;
  Layer y_[LAYERS];
  float win_[TAB + 2] = {};
  float sr_ = 44100, t_ = 220, stretch_ = 1, formant_ = 0, norm_ = 1;
  float late_ = 0, sung_ = 0, shown_ = 0;
  float burst_ = 0;
  uint32_t seen_ = 0;
  int lead_ = -1;
  bool byNotes_ = false;
};

}  // namespace pitch
