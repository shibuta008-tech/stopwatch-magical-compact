// The clock. On the cable it stays on; on the battery it dims and goes off like the other apps.
// The time is that of the device's own clock chip; the screen to set it is the astrology's.
#include <M5Unified.h>

#include "../app.h"
#include "../astro/screens.h"
#include "../idle.h"
#include "clock_face.h"

namespace {

using princessclock::Now;
constexpr uint32_t FRAME_MS = 100, HINT_MS = 8000;

M5Canvas s_c(&M5.Display), s_still, s_ground;
App s_app;  // what the astrology's screen wants
bool s_setting = false, s_hint = true, s_drawn = false;
Now s_now, s_shown;
bool s_good = false;
uint32_t s_second = 0, s_touched = 0;  // when the second began, when somebody was last there
princessclock::Plug s_plug;

bool onCable() { return M5.Power.M5pm1.getPowerSource() & m5::M5PM1_Class::vin; }

// The screen's light: full; a little less after a minute on the cable (it stands there for hours); dim on the battery
void light() {
  static const int full = M5.Display.getBrightness();
  static int is = full;
  const int want = !idle::g_watch.dim ? full : s_plug.in ? full * 6 / 10 : idle::DIM;
  if (want == is) return;
  is = want;
  M5.Display.setBrightness(is);
}

void readTime(uint32_t now) {
  m5::rtc_datetime_t t;
  if (!M5.Rtc.getDateTime(&t)) return;  // the next time, then
  const int was = s_now.second;
  s_now = { t.date.year, t.date.month, t.date.date, t.time.hours, t.time.minutes, t.time.seconds };
  s_good = s_now.good();
  if (s_now.second != was) s_second = now;
}

void openSetting() {
  s_setting = true;
  s_app.screenChanged = false;
  screens::kClock.enter(s_app, s_c);
}

void setting(const InputState& in) {
  screens::kClock.update(s_app, in);
  if (s_app.screenChanged) {
    s_setting = s_drawn = false;
    s_touched = millis();
    readTime(s_touched);
    return;
  }
  ui::drawBackground(s_c);
  screens::kClock.draw(s_app, s_c);
  s_c.pushSprite(0, 0);
}

void face(uint32_t now) {
  const bool hint = now - s_touched < HINT_MS;
  if (!s_drawn || hint != s_hint || s_now.minute != s_shown.minute || s_now.hour != s_shown.hour || s_now.day != s_shown.day) {
    s_drawn = true;
    s_hint = hint;
    s_shown = s_now;
    const uint32_t t = millis();
    clockface::still(s_still, s_ground, s_now, s_good, hint);
    Serial.printf("clock: drawn in %lu ms\n", (unsigned long)(millis() - t));
  }
  s_still.pushSprite(&s_c, 0, 0);
  if (s_good) clockface::moving(s_c, s_now, s_now.second + std::min(0.99f, (now - s_second) / 1000.0f));
  s_c.pushSprite(0, 0);
}

void step() {
  static uint32_t looked = 0, drawn = 0, read = 0;
  const uint32_t now = millis();
  M5.update();
  bool changed = false;
  if (now - looked >= 300) {
    looked = now;
    changed = s_plug.step(onCable());
    if (changed) Serial.printf("clock: %s\n", s_plug.in ? "on the cable" : "on the battery");
  }
  const bool waking = idle::watch(s_plug.in, changed) && !s_plug.in;  // on the cable it is light enough: a touch means what it means
  light();
  if (idle::over()) idle::off();
  horo::tickVibration(now);

  InputState in;
  if (!waking) in = horo::hands(now);
  in.now = now;
  switch (Serial.available() ? Serial.read() : 0) {
    case 'n': in.btnBClick = true; break;
    case 'b': in.btnAClick = true; break;
    case 'o': idle::g_watch.skip(); break;
    case 'm': app::go(app::MENU);
    case '?':
      Serial.printf("clock: %04d-%02d-%02d %02d:%02d:%02d good=%d setting=%d cable=%d usb=%d mV dim=%d light=%d heap=%u stack=%u\n", s_now.year, s_now.month,
                    s_now.day, s_now.hour, s_now.minute, s_now.second, s_good, s_setting, s_plug.in, M5.Power.getVBUSVoltage(), idle::g_watch.dim,
                    M5.Display.getBrightness(), (unsigned)ESP.getFreeHeap(), (unsigned)uxTaskGetStackHighWaterMark(nullptr));
      break;
    default: break;
  }
  if (s_setting) { setting(in); delay(5); return; }
  if (in.hasTouch || waking) s_touched = now;
  if (in.btnAClick) app::go(app::MENU);
  if (in.btnBClick) return openSetting();
  if (now - read >= 50) { read = now; readTime(now); }
  if (now - drawn >= FRAME_MS) { drawn = now; face(now); }
  delay(5);
}

void task(void*) { for (;;) step(); }

}  // namespace

void clockapp::setup() {
  auto c = M5.config();
  c.serial_baudrate = 115200;
  c.internal_spk = false;
  c.internal_mic = false;
  c.internal_imu = false;
  M5.begin(c);
  Serial.setTxTimeoutMs(5);
  for (M5Canvas* k : { &s_c, &s_still, &s_ground }) {
    k->setColorDepth(16);
    k->setPsram(true);
    if (!k->createSprite(menuface::SIZE, menuface::SIZE)) Serial.println("clock: no memory");
  }
  clockface::ground(s_ground);
  for (int i = 0; i < princessclock::Plug::SURE; ++i) s_plug.step(onCable());
  s_touched = millis();
  readTime(s_touched);
  Serial.println("clock: n set | b back | ? stat | m menu");
  if (xTaskCreatePinnedToCore(task, "clock", 12288, nullptr, 1, nullptr, 1) != pdPASS) Serial.println("clock: no task");
}
