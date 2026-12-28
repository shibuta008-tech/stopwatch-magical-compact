// ホロスコープ円: 星座帯・ハウス・天体・アスペクト線。タップで天体一覧に切り替え
//   ♥: 今日の星（トランジット）を内側に重ねる／外す
#include <algorithm>
#include <cmath>

#include "astro_math.h"
#include "screens.h"

namespace screens {

using namespace ui;
using namespace astro;

namespace {

constexpr int kROuter = 228;   // 星座帯の外側
constexpr int kRSign = 192;    // 星座帯の内側
constexpr int kRPlanet = 164;  // 天体の文字
constexpr int kRInner = 128;   // ハウス番号の内側の円
constexpr int kRAspect = 122;  // アスペクト線の端
constexpr int kRTransit = 96;  // 今日の星の文字

bool gListMode = false;
TextView gList;
double gRotation = 0;  // 画面左（9時方向）に来る黄経
double gLabelAngle[BODY_COUNT];
double gTransitLabelAngle[BODY_COUNT];
LovyanGFX* gGfx = nullptr;

// 黄経 → 画面上の角度（数学的な角度。反時計回りが正）
double screenAngle(double lon) { return 180.0 + (lon - gRotation); }

void polar(double lon, int r, int* x, int* y) {
  double a = screenAngle(lon) * kDeg2Rad;
  *x = kCX + static_cast<int>(std::lround(r * std::cos(a)));
  *y = kCY - static_cast<int>(std::lround(r * std::sin(a)));
}

// 重なる天体の文字を左右に押し広げる
void layoutLabels(const BodyPos* body, double minSep, double* out) {
  int order[BODY_COUNT];
  for (int i = 0; i < BODY_COUNT; ++i) {
    order[i] = i;
    out[i] = body[i].lon;
  }
  std::sort(order, order + BODY_COUNT,
            [&](int x, int y) { return body[x].lon < body[y].lon; });
  for (int iter = 0; iter < 400; ++iter) {
    bool changed = false;
    for (int k = 0; k < BODY_COUNT; ++k) {
      int i = order[k];
      int j = order[(k + 1) % BODY_COUNT];
      double gap = norm360(out[j] - out[i]);
      if (gap > 180.0 && norm360(body[j].lon - body[i].lon) < 180.0) gap -= 360.0;  // 押し合って追い越した
      if (gap < minSep) {
        double push = (minSep - gap) / 2.0 + 0.01;
        out[i] = norm360(out[i] - push);
        out[j] = norm360(out[j] + push);
        changed = true;
      }
    }
    if (!changed) break;
  }
}

std::string listText(const App& a) {
  const Chart& c = a.chart;
  std::string s;
  char buf[96];
  for (int b = 0; b < BODY_COUNT; ++b) {
    const BodyPos& p = c.body[b];
    snprintf(buf, sizeof buf, "%s %s %2d°%s", bodyName(static_cast<Body>(b)), signName(p.sign),
             static_cast<int>(p.deg), p.retro ? " 逆行" : "");
    s += buf;
    if (p.house > 0) {
      snprintf(buf, sizeof buf, "（%dハウス）", p.house);
      s += buf;
    }
    s += "\n";
  }
  if (c.hasHouses) {
    snprintf(buf, sizeof buf, "ASC %s %d°\nMC %s %d°\n", signName(c.ascSign),
             static_cast<int>(std::fmod(c.houses.asc, 30.0)), signName(c.mcSign),
             static_cast<int>(std::fmod(c.houses.mc, 30.0)));
    s += buf;
    if (!c.houses.placidus) s += "※高緯度のためポルフィリー法\n";
  } else {
    s += "※出生時刻不明のため、正午の位置で表示しています\n";
  }
  if (a.chartOverlay && a.transitValid) {
    snprintf(buf, sizeof buf, "\n◆今日の星（%d/%d）\n", a.transit.month, a.transit.day);
    s += buf;
    for (int b = 0; b < BODY_COUNT; ++b) {
      const BodyPos& p = a.transit.body[b];
      snprintf(buf, sizeof buf, "%s %s %2d°%s（%dハウス）\n", bodyName(static_cast<Body>(b)),
               signName(p.sign), static_cast<int>(p.deg), p.retro ? " 逆行" : "", p.house);
      s += buf;
    }
    if (a.transit.solarHouses) s += "※ハウスは太陽星座を第1とするソーラーハウス\n";
  }
  return s;
}

void refresh(App& a) {
  layoutLabels(a.chart.body, 11.0, gLabelAngle);
  if (a.transitValid) layoutLabels(a.transit.body, 14.0, gTransitLabelAngle);
  gList.setText(*gGfx, listText(a));
}

void enter(App& a, LovyanGFX& g) {
  gGfx = &g;
  gListMode = false;
  gRotation = a.chart.hasHouses ? a.chart.houses.asc : 0.0;
  // 時計合わせから戻ってきた場合などは今日の星を用意し直す
  if (a.chartOverlay && !horo::ensureTodayTransit(a)) a.chartOverlay = false;
  gList.setArea(chordLeft(110, 30), 110, chordRight(110, 30) - chordLeft(110, 30), 270);
  refresh(a);
}

void update(App& a, const InputState& in) {
  if (in.btnAClick) {
    horo::vibrate(15, 120);
    if (gListMode) gListMode = false;
    else a.go(ScreenId::Home);
    return;
  }
  if (in.btnBClick) {
    horo::vibrate(25);
    if (a.chartOverlay) {
      a.chartOverlay = false;
    } else {
      LocalTime now;
      if (!horo::readClock(&now)) {
        a.chartOverlay = true;  // 時計合わせの後に重ねて表示
        a.afterClock = ScreenId::Chart;
        a.go(ScreenId::Clock);
        return;
      }
      if (!a.transitValid || a.transit.day != now.day || a.transit.month != now.month ||
          a.transit.year != now.year) {
        showBusy(*gGfx, "星の動きを計算中…");
      }
      horo::ensureTodayTransit(a);
      a.chartOverlay = true;
    }
    refresh(a);
    gList.scrollToTop();
    return;
  }
  if (gListMode) {
    gList.update(in);
    if (in.hasTouch && in.touch.wasClicked() && !gList.dragging()) gListMode = false;
  } else if (in.hasTouch && in.touch.wasClicked()) {
    horo::vibrate(25);
    gListMode = true;
    gList.scrollToTop();
  }
}

void drawWheel(const App& a, LovyanGFX& g) {
  const Chart& c = a.chart;
  bool overlay = a.chartOverlay && a.transitValid;
  // 星座帯（fillArc の角度は 3時方向から時計回り）
  for (int s = 0; s < 12; ++s) {
    double a0 = norm360(-screenAngle(s * 30.0 + 30.0));
    g.fillArc(kCX, kCY, kROuter, kRSign, static_cast<float>(a0), static_cast<float>(a0 + 30.0),
              kElementColor[elementOf(s)]);
    int x, y;
    polar(s * 30.0, kROuter, &x, &y);
    int x2, y2;
    polar(s * 30.0, kRSign, &x2, &y2);
    g.drawLine(x, y, x2, y2, kBg);
    polar(s * 30.0 + 15.0, (kROuter + kRSign) / 2, &x, &y);
    g.setFont(fontSmall());
    g.setTextColor(kText);
    g.setTextDatum(textdatum_t::middle_center);
    g.drawString(signKanji(s), x, y);
  }
  g.drawCircle(kCX, kCY, kRSign, kDim);
  g.drawCircle(kCX, kCY, kRInner, kFaint);

  // ハウス
  if (c.hasHouses) {
    for (int h = 0; h < 12; ++h) {
      bool angle = (h % 3) == 0;  // ASC・IC・DSC・MC
      int x0, y0, x1, y1;
      polar(c.houses.cusp[h], angle ? 40 : kRInner, &x0, &y0);
      polar(c.houses.cusp[h], kRSign, &x1, &y1);
      g.drawLine(x0, y0, x1, y1, angle ? kGold : kFaint);
      double next = c.houses.cusp[(h + 1) % 12];
      double mid = c.houses.cusp[h] + norm360(next - c.houses.cusp[h]) / 2.0;
      if (overlay) continue;  // 今日の星と重なるのでハウス番号は省略
      int tx, ty;
      polar(mid, kRInner - 14, &tx, &ty);
      g.setFont(&fonts::Font0);
      g.setTextColor(kDim);
      g.drawNumber(h + 1, tx, ty);
    }
    g.setFont(fontSmall());
    g.setTextColor(kGold);
    g.setTextDatum(textdatum_t::middle_left);
    g.drawString("ASC", 22, kCY - 14);
    g.setTextDatum(textdatum_t::middle_center);
  }

  // アスペクト線（合は線を引かない。今日の星を重ねるときは省略）
  for (int i = 0; i < (overlay ? 0 : c.aspectCount); ++i) {
    const Aspect& asp = c.aspects[i];
    if (asp.type == CONJUNCTION) continue;
    int x0, y0, x1, y1;
    polar(c.body[asp.a].lon, kRAspect, &x0, &y0);
    polar(c.body[asp.b].lon, kRAspect, &x1, &y1);
    bool soft = asp.type == TRINE || asp.type == SEXTILE;
    g.drawLine(x0, y0, x1, y1, soft ? kHarmony : kTension);
  }

  // 天体: 正確な位置に点、文字は重ならない位置に
  for (int b = 0; b < BODY_COUNT; ++b) {
    int px, py, lx, ly;
    polar(c.body[b].lon, kRSign - 2, &px, &py);
    g.fillCircle(px, py, 3, kText);
    polar(gLabelAngle[b], kRPlanet, &lx, &ly);
    int ex, ey;
    polar(c.body[b].lon, kRSign - 6, &ex, &ey);
    polar(gLabelAngle[b], kRPlanet + 14, &px, &py);
    g.drawLine(ex, ey, px, py, kFaint);
    g.setFont(fontBody());
    g.setTextColor(c.body[b].retro ? kTension : (b <= MOON ? kGold : kText));
    g.drawString(bodyKanji(static_cast<Body>(b)), lx, ly);
  }

  // 今日の星: 内側の円の上に点、その内側に文字（青系）
  if (overlay) {
    const TransitChart& t = a.transit;
    for (int b = 0; b < BODY_COUNT; ++b) {
      int px, py, lx, ly, ex, ey;
      polar(t.body[b].lon, kRInner, &px, &py);
      g.fillCircle(px, py, 3, kToday);
      polar(t.body[b].lon, kRInner - 4, &ex, &ey);
      polar(gTransitLabelAngle[b], kRTransit + 13, &lx, &ly);
      g.drawLine(ex, ey, lx, ly, kFaint);
      polar(gTransitLabelAngle[b], kRTransit, &lx, &ly);
      g.setFont(fontSmall());
      g.setTextColor(t.body[b].retro ? kTension : kToday);
      g.drawString(bodyKanji(static_cast<Body>(b)), lx, ly);
    }
    char buf[24];
    snprintf(buf, sizeof buf, "%d/%d", t.month, t.day);
    g.setFont(fontSmall());
    g.setTextColor(kToday);
    g.drawString("今日の星", kCX, kCY - 12);
    g.setTextColor(kDim);
    g.drawString(buf, kCX, kCY + 14);
  }
  g.setTextDatum(textdatum_t::top_left);
}

void draw(App& a, LovyanGFX& g) {
  if (gListMode) {
    drawCentered(g, "天体の位置", 70, kGold, fontTitle());
    gList.draw(g);
    drawCentered(g, "タップで円に戻る", 410, kFaint, fontSmall());
    return;
  }
  drawWheel(a, g);
}

}  // namespace

const Screen kChart{enter, update, draw};

}  // namespace screens
