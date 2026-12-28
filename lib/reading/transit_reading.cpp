#include "transit_reading.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>

#include "astro_time.h"
#include "texts_transit_ja.h"

namespace reading {

using namespace astro;

namespace {

std::string fmt(const char* f, ...) __attribute__((format(printf, 1, 2)));
std::string fmt(const char* f, ...) {
  char buf[256];
  va_list ap;
  va_start(ap, f);
  vsnprintf(buf, sizeof buf, f, ap);
  va_end(ap);
  return buf;
}

int kindOf(AspectType t) {
  if (t == CONJUNCTION) return 0;
  if (t == TRINE || t == SEXTILE) return 1;
  return 2;
}

// 追い風になる角度か（調和の角度、または太陽・水星・金星・木星の合）
bool isSupportive(const TransitAspect& a) {
  int kind = kindOf(a.type);
  if (kind == 1) return true;
  if (kind == 2) return false;
  return a.transit == SUN || a.transit == MERCURY || a.transit == VENUS || a.transit == JUPITER;
}

int natalWeight(int p) {
  static const int w[NATAL_POINT_COUNT] = {10, 9, 6, 7, 7, 5, 5, 9, 8};
  return w[p];
}

int transitWeight(Body b) {
  static const int w[BODY_COUNT] = {4, 0, 3, 4, 5, 6, 6, 5, 5, 5};
  return w[b];
}

double score(const TransitAspect& a) {
  return transitWeight(a.transit) + natalWeight(a.natal) - a.orb * 2.0;
}

std::vector<const TransitAspect*> pick(const TransitChart& tc, bool slow, size_t max) {
  std::vector<const TransitAspect*> v;
  for (int i = 0; i < tc.aspectCount; ++i) {
    if (isSlowBody(tc.aspects[i].transit) == slow) v.push_back(&tc.aspects[i]);
  }
  std::sort(v.begin(), v.end(),
            [](const TransitAspect* x, const TransitAspect* y) { return score(*x) > score(*y); });
  if (v.size() > max) v.resize(max);
  return v;
}

std::string monthDay(double jd) {
  int y, m, d;
  japanLocalFromJulianDay(jd, &y, &m, &d);
  return fmt("%d月%d日", m, d);
}

std::string yearMonth(double jd) {
  int y, m, d;
  japanLocalFromJulianDay(jd, &y, &m, &d);
  return fmt("%d年%d月", y, m);
}

std::string positionLine(const TransitChart& tc, Body b) {
  const BodyPos& p = tc.body[b];
  return fmt("%s：%s %d°（第%dハウス%s）", bodyName(b), signName(p.sign), static_cast<int>(p.deg),
             p.house, p.retro ? "・逆行" : "");
}

std::string aspectHeader(const TransitAspect& a) {
  return fmt("■%s → 出生の%s：%s\n", bodyName(a.transit), natalPointName(a.natal),
             aspectName(a.type));
}

std::string aspectBody(const TransitAspect& a) {
  int kind = kindOf(a.type);
  return std::string("テーマ：") + text::kNatalArea[a.natal] + "\n" +
         text::kTransitTheme[a.transit][kind];
}

const char* solarNote() {
  return "\n\n※出生時刻が分からないため、太陽星座を第1ハウスとするソーラーハウスで読んでいます。";
}

Section todaySection(const TransitChart& tc) {
  Section s{"今日の星", ""};
  const BodyPos& moon = tc.body[MOON];
  s.body = transitDateLabel(tc) + "\n\n";
  s.body += "■" + positionLine(tc, MOON) + "\n";
  s.body += text::kTransitMoonSign[moon.sign];
  s.body += "\n";
  s.body += text::kTransitMoonHouse[moon.house - 1];
  s.body += "\n\n■" + positionLine(tc, SUN) + "\n" + text::kTransitSunHouse[tc.body[SUN].house - 1];
  if (tc.body[MERCURY].retro) s.body += std::string("\n\n■水星逆行中\n") + text::kMercuryRetro;

  std::string retro;
  for (int b = VENUS; b < BODY_COUNT; ++b) {
    if (!tc.body[b].retro) continue;
    if (!retro.empty()) retro += "・";
    retro += bodyName(static_cast<Body>(b));
  }
  if (!retro.empty()) s.body += "\n\n※ほかに逆行中の天体：" + retro;
  if (tc.solarHouses) s.body += solarNote();
  return s;
}

Section fastSection(const TransitChart& tc) {
  Section s{"短期の流れ", ""};
  auto list = pick(tc, false, 4);
  if (list.empty()) {
    s.body = text::kNoFastTransit;
    return s;
  }
  for (const TransitAspect* a : list) {
    if (!s.body.empty()) s.body += "\n\n";
    s.body += aspectHeader(*a);
    s.body += "期間：" + monthDay(a->startJD) + (a->startOpen ? "以前" : "") + "〜" +
              monthDay(a->endJD) + (a->endOpen ? "以降" : "");
    s.body += "（ピーク " + monthDay(a->peakJD) + "）\n";
    s.body += aspectBody(*a);
  }
  return s;
}

Section slowSection(const TransitChart& tc) {
  Section s{"長期のテーマ", ""};
  auto list = pick(tc, true, 5);
  if (list.empty()) {
    s.body = text::kNoSlowTransit;
    return s;
  }
  bool retroNote = false;
  for (const TransitAspect* a : list) {
    if (!s.body.empty()) s.body += "\n\n";
    s.body += aspectHeader(*a);
    s.body += "期間：" + (a->startOpen ? yearMonth(a->startJD) + "以前" : yearMonth(a->startJD)) +
              "〜" + (a->endOpen ? yearMonth(a->endJD) + "以降" : yearMonth(a->endJD));
    s.body += "（ピーク " + yearMonth(a->peakJD) + "頃）\n";
    s.body += aspectBody(*a);
    if (tc.body[a->transit].retro) retroNote = true;
  }
  if (retroNote) {
    s.body += "\n\n※逆行中の天体は、いったん離れてから再び同じ角度に戻ってくることがあります。";
  }
  return s;
}

Section yearSection(const TransitChart& tc) {
  Section s{"1年のテーマ", ""};
  const BodyPos& j = tc.body[JUPITER];
  const BodyPos& sa = tc.body[SATURN];
  s.body = "■" + positionLine(tc, JUPITER) + "\n" + text::kJupiterHouse[j.house - 1];
  s.body += "\n\n■" + positionLine(tc, SATURN) + "\n" + text::kSaturnHouse[sa.house - 1];
  if (tc.solarHouses) s.body += solarNote();
  return s;
}

Section adviceSection(const TransitChart& tc) {
  Section s{"アドバイス", ""};
  const TransitAspect* good = nullptr;
  const TransitAspect* hard = nullptr;
  for (int i = 0; i < tc.aspectCount; ++i) {
    const TransitAspect& a = tc.aspects[i];
    const TransitAspect*& slot = isSupportive(a) ? good : hard;
    if (!slot || score(a) > score(*slot)) slot = &a;
  }
  if (good) {
    s.body += fmt("◆追い風を生かすには（%s）\n", bodyName(good->transit));
    s.body += text::kTransitAdvice[good->transit][kindOf(good->type)];
  }
  if (hard) {
    if (!s.body.empty()) s.body += "\n\n";
    s.body += fmt("◆試練との向き合い方（%s）\n", bodyName(hard->transit));
    s.body += text::kTransitAdvice[hard->transit][kindOf(hard->type)];
  }
  if (!s.body.empty()) s.body += "\n\n";
  s.body += std::string("◆今日のひと言\n") + text::kTransitMoonTip[tc.body[MOON].sign];
  return s;
}

}  // namespace

std::string transitDateLabel(const TransitChart& tc) {
  return fmt("%d年%d月%d日", tc.year, tc.month, tc.day);
}

std::vector<Section> buildTransitReading(const Chart&, const TransitChart& tc) {
  return {todaySection(tc), fastSection(tc), slowSection(tc), yearSection(tc), adviceSection(tc)};
}

}  // namespace reading
