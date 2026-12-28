// The screen dims and the device goes off when nobody uses it (the times: idle_watch.h). No setting: the user's wish.
// watch() goes right after M5.update(), light() where the screen is drawn, off() last, when the app has put its things away.
#pragma once
#include <M5Unified.h>

#include "idle_watch.h"

namespace idle {

constexpr uint8_t DIM = 24;  // of 255
inline Watch g_watch;
inline volatile bool g_dim = false;

inline bool watch(bool busy = false, bool moved = false) {
  static bool first = true;
  const uint32_t now = millis();
  if (first) { first = false; g_watch.start(now); }
  const bool was = g_watch.dim;
  const bool ignore = g_watch.step(now, M5.Touch.getCount() > 0 || M5.BtnA.isPressed() || M5.BtnB.isPressed(), moved, busy);
  if (g_watch.dim != was) Serial.printf("idle: %s\n", g_watch.dim ? "dim" : "lit");
  g_dim = g_watch.dim;
  return ignore;
}
inline bool over() { return g_watch.over(millis()); }

inline void light() {
  static bool dim = false;
  static uint8_t full = 0;
  if (g_dim == dim) return;
  dim = !dim;
  if (dim) full = M5.Display.getBrightness();
  M5.Display.setBrightness(dim ? DIM : full);
}

// The clock (RX8130) has only a small capacitor of its own and stopped while the device was off (measured 2026-12-28).
// Bit 5 of HOLD_CFG in the power chip (M5PM1) leaves its 3.3 V on, however the device is switched off; M5Stack's own
// firmware for the StopWatch does the same. The chip forgets it at power off, so the menu sets it at every start.
inline bool keepClock() { return M5.In_I2C.bitOn(0x6E, 0x07, 1 << 5, 100000); }

[[noreturn]] inline void off() {
  keepClock();
  Serial.println("idle: off");
  Serial.flush();
  delay(20);
  M5.Power.powerOff();
  for (;;) delay(1000);
}

}  // namespace idle
