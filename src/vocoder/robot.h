// The vocoder's whole way of the sound (Arduino-free: host tests): microphone -> echo canceller -> 16 bands -> the chord
// speaks -> small speaker. vocoder.h and synth.h are the CoreS3 vocoder's, unchanged.
#pragma once
#include "../voice/changer.h"
#include "synth.h"
#include "vocoder.h"

namespace robot {

static constexpr int BLOCK = changer::BLOCK;

// Takes the top off: 12 dB per octave
struct LowPass {
  static constexpr float BOTTOM = 523, SPAN = 30.593f;  // Hz at 0; times that at 1: 16 kHz, as good as none. 0.51: 3 kHz
  static float hz(float v) { return BOTTOM * powf(SPAN, v); }
  AUDIO_INLINE void run(float* x, float v, float sr) {
    at_ += (v - at_) * 0.1f;  // the finger's steps, smoothed over 15 ms
    const float g = tanf((float)M_PI * hz(at_) / sr), h = 1 / (1 + g * (g + K));
    for (int i = 0; i < BLOCK; ++i) {
      const float bp = (g * (x[i] - b_) + a_) * h, lp = b_ + g * bp;
      a_ = 2 * bp - a_;
      b_ = 2 * lp - b_;
      x[i] = lp;
    }
    if (fabsf(a_) + fabsf(b_) < 1e-15f) a_ = b_ = 0;
  }

 private:
  static constexpr float K = 1.2f;  // 1 / Q
  float at_ = 1, a_ = 0, b_ = 0;
};

struct Robot {
  // Tuned by ear and by serial command
  volatile float gain = 8.0f;    // microphone
  volatile float less = 1;       // 0..1 of it: the setting
  volatile float gate = 0.02f;   // peak level, after the gain, that opens the gate
  volatile float wary = 0.2f;    // and how much more it takes while the speaker sounds: of the level sent to it
  volatile float lift = 9;       // dB a soft voice is raised at most
  volatile float noise = 0.5f;   // s, t, k
  volatile float detune = 0.3f;
  volatile float lowpass = 1;    // 0..1, see LowPass: 1 = none
  changer::Ear ear;

  void begin(float sr) {
    sr_ = sr;
    ear.begin(sr);
    speaker_.begin(sr);
    car_.begin(sr);
    voc_.begin(sr);
    voc_.times(0.004f, 0.045f);
    fall_ = expf(-BLOCK / (sr * 0.08f));
    slow_ = expf(-BLOCK / (sr * 0.25f));
  }
  // From another task; taken over at the next block. No notes: silence
  void chord(const music::Chord& c) {
    uint32_t v = 0;  // three or four notes of 7 bits
    for (int i = 0; i < c.n && i < 4; ++i) v |= (uint32_t)(c.note[i] & 127) << (8 * i);
    want_ = v;
  }

  // mic, sent, out: -1..1, BLOCK samples. sent: the block given to the speaker last. volume: 0..1
  AUDIO_INLINE void run(const float* mic, const float* sent, float* out, float volume) {
    float x[BLOCK], car[BLOCK], r[BLOCK];
    if (!ear.run(mic, sent, x, out, speaker_)) { level_ = vol_ = way_ = 0; return; }
    float peak = 0;
    const float g = gain * less / changer::Ear::SCALE;
    for (float& i : x) i *= g;

    const uint32_t want = want_;
    if (want != have_) {
      have_ = want;
      int8_t n[music::MAX_NOTES];
      for (int i = 0; i < music::MAX_NOTES; ++i) { const int k = i < 4 ? want >> (8 * i) & 127 : 0; n[i] = (int8_t)(k ? k : -1); }
      car_.notes(n);
    }
    car_.tune(0, detune);
    // What the canceller leaves of the chord must not keep it going: a held chord would sound by itself
    float told = 0;
    for (int i = 0; i < BLOCK; ++i) if (fabsf(sent[i]) > told) told = fabsf(sent[i]);
    told_ = told > told_ * fall_ ? told : told_ * fall_;
    voc_.gate(gate + wary * told_);
    voc_.noise(noise);
    voc_.listen(x, BLOCK);  // (its gate is in x afterwards)
    for (float i : x) if (fabsf(i) > peak) peak = fabsf(i);
    level_ = peak > level_ * fall_ ? peak : level_ * fall_;

    const bool sounds = car_.run(car, BLOCK);
    if (sounds) {
      voc_.speak(car, out, r, BLOCK);
      for (int i = 0; i < BLOCK; ++i) out[i] = 0.5f * (out[i] + r[i]);
    } else {
      for (int i = 0; i < BLOCK; ++i) out[i] = 0;
    }
    low_.run(out, lowpass, sr_);
    speaker_.run(out);

    // Soft words are raised, loud ones held below the speaker's limit: at once down, slowly up
    const float v1 = vol_ + (volume - vol_) * 0.05f, o1 = want ? way_ + (1 - way_) * 0.5f : way_ * 0.97f;
    float top = 0;
    for (int i = 0; i < BLOCK; ++i) if (fabsf(out[i]) > top) top = fabsf(out[i]);
    loud_ = top > loud_ * slow_ ? top : loud_ * slow_;
    const float most = v1 > 1e-3f ? 0.8f * changer::LOUDEST / v1 : 1e3f, full = powf(10.0f, lift / 20);
    const float lift1 = loud_ * full > most ? most / loud_ : full;
    const float dn = (o1 - way_) / BLOCK, dv = (v1 - vol_) / BLOCK, dl = (lift1 - lift_) / BLOCK;
    for (int i = 0; i < BLOCK; ++i) {
      way_ += dn; vol_ += dv; lift_ += dl;
      out[i] = changer::LOUDEST * changer::softClip(out[i] * way_ * vol_ * lift_ * (1.0f / changer::LOUDEST));
    }
  }

  float level() const { return level_; }  // of the voice, after the gain and the gate
  bool open() const { return voc_.gateOpen(); }

 private:
  changer::Speaker speaker_;
  synth::Carrier car_;  // a saw
  LowPass low_;
  voc::Vocoder voc_;
  volatile uint32_t want_ = 0;
  uint32_t have_ = 0;
  float sr_ = 44100, fall_ = 0, slow_ = 0, level_ = 0, told_ = 0, vol_ = 0, way_ = 0, loud_ = 0, lift_ = 1;
};

}  // namespace robot
