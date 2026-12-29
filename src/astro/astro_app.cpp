// The astrology: the birth charts of up to four people, their day, and how two get on.
// The sums and the texts are in lib/astro and lib/reading, the screens beside this file: all from the user's own app 星読み.
#include <M5Unified.h>

#include "../app.h"
#include "../idle.h"
#include "horo.h"
#include "screens.h"

namespace {

constexpr uint32_t STILL_MS = 2500;  // nothing moves any more so long after the last touch: no need to draw

App s_app;
M5Canvas s_c(&M5.Display);
const screens::Screen* s_screen = nullptr;

const screens::Screen* screenOf(ScreenId id) {
  switch (id) {
    case ScreenId::Input: return &screens::kInput;
    case ScreenId::Chart: return &screens::kChart;
    case ScreenId::Reading: return &screens::kReading;
    case ScreenId::Transit: return &screens::kTransit;
    case ScreenId::Clock: return &screens::kClock;
    case ScreenId::Members: return &screens::kMembers;
    case ScreenId::Match: return &screens::kMatch;
    default: return &screens::kHome;
  }
}

// Serial, for tests from the computer: the buttons, or a tap: t233,267 and the end of the line
void readSerial(InputState& in) {
  if (!Serial.available()) return;
  switch (Serial.read()) {
    case 'n': in.btnBClick = true; break;
    case 'b': in.btnAClick = true; break;
    case 'N': in.btnBHold = true; break;
    case 'B': in.btnAHold = true; break;
    case 't':
      in.touch = Touch{};
      in.touch.x = in.touch.base_x = Serial.parseInt();
      in.touch.y = in.touch.base_y = in.touch.prev_y = Serial.parseInt();
      in.touch.clicked = in.hasTouch = true;
      break;
    case 'o': idle::g_watch.skip(); return;
    case 'm': app::go(app::MENU);
    case '?': break;
    default: return;
  }
  LocalTime t;
  const bool set = horo::readClock(&t);
  Serial.printf("astro: screen=%d people=%d clock=%s %04d-%02d-%02d %02d:%02d heap=%u psram=%u stack=%u hold=%02x\n", (int)s_app.screen, s_app.profileCount(),
                set ? "set" : "unset", t.year, t.month, t.day, t.hour, t.minute, (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getFreePsram(),
                (unsigned)uxTaskGetStackHighWaterMark(nullptr), M5.In_I2C.readRegister8(0x6E, 0x07, 100000));
}

void step() {
  static uint32_t touched = 0;
  M5.update();
  const bool waking = idle::watch();
  idle::light();
  if (idle::over()) idle::off();
  const uint32_t now = millis();
  horo::tickVibration(now);
  InputState in;
  in.now = now;
  if (!waking) in = horo::hands(now);
  readSerial(in);
  if (in.hasTouch || in.btnAClick || in.btnBClick || in.btnAHold || in.btnBHold) touched = now;

  if (s_app.screenChanged) {
    if (s_app.pending == ScreenId::Menu) app::go(app::MENU);
    s_app.screenChanged = false;
    s_app.screen = s_app.pending;
    s_screen = screenOf(s_app.screen);
    s_screen->enter(s_app, s_c);
    touched = now;
  } else {
    s_screen->update(s_app, in);
  }
  if (s_app.screenChanged) return;  // straight to the next screen
  if (now - touched > STILL_MS) { delay(15); return; }
  ui::drawBackground(s_c);
  s_screen->draw(s_app, s_c);
  s_c.pushSprite(0, 0);
  delay(1);
}

void task(void*) { for (;;) step(); }

}  // namespace

void astroapp::setup() {
  auto c = M5.config();
  c.serial_baudrate = 115200;
  c.internal_spk = false;
  c.internal_mic = false;
  c.internal_imu = false;
  M5.begin(c);
  Serial.setTxTimeoutMs(5);
  s_c.setColorDepth(16);
  s_c.setPsram(true);
  if (!s_c.createSprite(ui::kW, ui::kH)) Serial.println("astro: no memory");
  horo::loadProfiles(s_app);
  horo::computeAll(s_app);
  s_app.go(ScreenId::Home);
  Serial.println("astro: n next | b back | N B held | tX,Y tap | m menu");
  // a task of its own: the sums and the texts need more stack than loop() has
  if (xTaskCreatePinnedToCore(task, "astro", 16384, nullptr, 1, nullptr, 1) != pdPASS) Serial.println("astro: no task");
}
