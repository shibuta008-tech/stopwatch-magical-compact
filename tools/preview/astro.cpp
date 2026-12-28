// The astrology's screens, with made-up people
#include "../../src/astro/screens.h"

#include <functional>
#include <string>

void astroPictures(M5Canvas& c, const std::function<void(const std::string&)>& save) {
  static App a;
  const auto show = [&](const screens::Screen& s, const std::string& name, const std::function<void()>& change = nullptr) {
    a.screenChanged = false;
    s.enter(a, c);
    if (change) change();
    ui::drawBackground(c);
    s.draw(a, c);
    save("astro_" + name);
  };
  const auto next = [&](const screens::Screen& s, int n) { InputState in; in.btnBClick = true; for (int i = 0; i < n; ++i) s.update(a, in); };
  const auto tap = [&](const screens::Screen& s, int x, int y) {
    InputState in;
    in.hasTouch = in.touch.clicked = true;
    in.touch.x = in.touch.base_x = x;
    in.touch.y = in.touch.base_y = y;
    s.update(a, in);
  };
  show(screens::kHome, "welcome");
  show(screens::kInput, "name");
  show(screens::kInput, "year", [&] { next(screens::kInput, 1); });
  show(screens::kInput, "place", [&] { next(screens::kInput, 7); });
  show(screens::kInput, "confirm", [&] { next(screens::kInput, 8); });
  a.profiles[0] = { true, 1, 1990, 11, 12, 14, 30, true, 12 };
  a.profiles[1] = { true, 2, 1988, 11, 3, 7, 45, true, 26 };
  a.profiles[2] = { true, 14, 2001, 7, 21, 12, 0, false, 0 };
  horo::selectProfile(a, 0);
  horo::setClock({ 2026, 12, 28, 12, 0 });
  show(screens::kHome, "home");
  show(screens::kReading, "reading");
  show(screens::kReading, "reading2", [&] { next(screens::kReading, 2); });
  show(screens::kChart, "chart");
  show(screens::kChart, "list", [&] { tap(screens::kChart, 233, 233); });
  a.chartOverlay = true;
  show(screens::kChart, "chart_today");
  a.chartOverlay = false;
  show(screens::kTransit, "today");
  show(screens::kMatch, "match_pick");
  show(screens::kMatch, "match", [&] { tap(screens::kMatch, 233, 150); });
  show(screens::kMembers, "members");
  show(screens::kMembers, "member", [&] { tap(screens::kMembers, 233, 140); });
  show(screens::kMembers, "delete", [&] { tap(screens::kMembers, 233, 140); tap(screens::kMembers, 160, 380); });
  show(screens::kClock, "clock");
}
