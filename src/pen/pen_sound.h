// The pen factory's sounds, made by tools/pen_files.py from recordings (or by tools/pen_sound.py
// from nothing): the hall all the time, the belt while a pen moves, the cap.
// As loud as the effects are set in the menu's settings (0: silent).
#pragma once
#include <M5Unified.h>
#include <Preferences.h>

extern const uint8_t PEN_PCM[] asm("_binary_assets_pen_pcm_start");

namespace pensound {

constexpr uint32_t RATE = 24000;
enum Sound { CAP, BELT, COME, HALL };  // assets/pen.pcm: how many samples each has, then the samples
enum Channel { HALL_CH, BELT_CH, CAP_CH };
inline bool g_on = false;

inline void play(Channel ch, Sound s) {
  if (!g_on) return;
  const uint32_t* const n = (const uint32_t*)PEN_PCM;
  const int16_t* x = (const int16_t*)(n + 4);
  for (int i = 0; i < s; ++i) x += n[i];
  M5.Speaker.playRaw(x, n[s], RATE, false, s == HALL ? ~0u : 1, ch, true);
}

inline void begin() {
  Preferences p;
  p.begin("menu", true);
  const int v = constrain((int)p.getInt("volume", 6), 0, 10);
  p.end();
  if (!v) return;
  auto k = M5.Speaker.config();
  k.sample_rate = 48000;
  k.task_priority = 10;
  k.task_pinned_core = 0;  // the drawing is on core 1
  M5.Speaker.config(k);
  M5.Speaker.setVolume(12 * v);
  g_on = M5.Speaker.begin();
  play(HALL_CH, HALL);
}
inline void comes() { play(BELT_CH, COME); }  // the first pen
inline void capped() {                                    // on with the cap; this pen goes, the next one comes
  play(CAP_CH, CAP);
  play(BELT_CH, BELT);
}
inline void end() {
  if (!g_on) return;
  g_on = false;
  M5.Speaker.stop();
  M5.Speaker.end();  // turns the amplifier off
}

}  // namespace pensound
