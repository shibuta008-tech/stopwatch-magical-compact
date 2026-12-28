#include "reading.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>

#include "texts_ja.h"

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

// "牡羊座 15°（第10ハウス・逆行）"
std::string positionLabel(const Chart& c, Body b) {
  const BodyPos& p = c.body[b];
  std::string s = fmt("%s %d°", signName(p.sign), static_cast<int>(p.deg));
  std::string extra;
  if (p.house > 0) extra += fmt("第%dハウス", p.house);
  if (p.retro) extra += extra.empty() ? "逆行" : "・逆行";
  if (!extra.empty()) s += "（" + extra + "）";
  return s;
}

std::string altSignNote(const Chart& c, Body b) {
  int alt = c.body[b].altSign;
  if (alt < 0) return "";
  return fmt("\n\n※出生時刻によっては%sの可能性もあります。%sの解説もあわせて読んでみてください。",
             signName(alt), signName(alt));
}

const text::PairText* findPair(Body a, Body b) {
  for (const auto& p : text::kPairTexts) {
    if ((p.a == a && p.b == b) || (p.a == b && p.b == a)) return &p;
  }
  return nullptr;
}

int aspectKind(AspectType t) {
  if (t == CONJUNCTION) return 0;
  if (t == TRINE || t == SEXTILE) return 1;
  return 2;
}

// 天体の重要度（アスペクトの並べ替え用）
int bodyWeight(Body b) {
  static const int w[BODY_COUNT] = {10, 10, 6, 7, 7, 4, 5, 2, 2, 2};
  return w[b];
}

Section sunSection(const Chart& c) {
  Section s{"あなたの本質", ""};
  s.body = "太陽：" + positionLabel(c, SUN) + "\n\n" + text::kSunSign[c.body[SUN].sign];
  if (c.body[SUN].house > 0) s.body += std::string("\n\n") + text::kSunHouse[c.body[SUN].house - 1];
  s.body += altSignNote(c, SUN);
  return s;
}

Section moonSection(const Chart& c) {
  Section s{"心の素顔", ""};
  s.body = "月：" + positionLabel(c, MOON) + "\n\n" + text::kMoonSign[c.body[MOON].sign];
  if (c.body[MOON].house > 0) s.body += std::string("\n\n") + text::kMoonHouse[c.body[MOON].house - 1];
  s.body += altSignNote(c, MOON);
  return s;
}

Section ascSection(const Chart& c) {
  Section s{"第一印象", ""};
  s.body = fmt("アセンダント：%s %d°\nMC：%s %d°\n\n", signName(c.ascSign),
               static_cast<int>(std::fmod(c.houses.asc, 30.0)), signName(c.mcSign),
               static_cast<int>(std::fmod(c.houses.mc, 30.0)));
  s.body += text::kAscSign[c.ascSign];
  return s;
}

void appendPlanet(std::string* out, const Chart& c, Body b, const char* role,
                  const char* const* texts) {
  if (!out->empty()) *out += "\n\n";
  *out += fmt("■%s（%s）\n", bodyName(b), role);
  *out += positionLabel(c, b) + "\n";
  *out += texts[c.body[b].sign];
  if (c.body[b].altSign >= 0) *out += fmt("（%sの場合もあります）", signName(c.body[b].altSign));
}

Section personalSection(const Chart& c) {
  Section s{"知性・愛・行動", ""};
  appendPlanet(&s.body, c, MERCURY, "知性", text::kMercurySign);
  appendPlanet(&s.body, c, VENUS, "愛と美", text::kVenusSign);
  appendPlanet(&s.body, c, MARS, "行動力", text::kMarsSign);
  return s;
}

Section socialSection(const Chart& c) {
  Section s{"幸運と試練", ""};
  appendPlanet(&s.body, c, JUPITER, "幸運", text::kJupiterSign);
  appendPlanet(&s.body, c, SATURN, "試練と成熟", text::kSaturnSign);
  return s;
}

Section generationSection(const Chart& c) {
  Section s{"世代の星", "天王星・海王星・冥王星はゆっくり動くため、同じ世代の人と共通するテーマを表します。"};
  appendPlanet(&s.body, c, URANUS, "変革", text::kUranusSign);
  appendPlanet(&s.body, c, NEPTUNE, "夢", text::kNeptuneSign);
  appendPlanet(&s.body, c, PLUTO, "再生", text::kPlutoSign);
  return s;
}

Section aspectSection(const Chart& c) {
  Section s{"星の対話", ""};
  std::vector<const Aspect*> list;
  for (int i = 0; i < c.aspectCount; ++i) {
    const Aspect& a = c.aspects[i];
    // 世代の星どうしの角度は全員共通なので除外
    if (bodyWeight(a.a) <= 2 && bodyWeight(a.b) <= 2) continue;
    list.push_back(&a);
  }
  auto score = [](const Aspect* a) {
    double s = bodyWeight(a->a) + bodyWeight(a->b) - a->orb;
    if (findPair(a->a, a->b)) s += 3;
    return s;
  };
  std::sort(list.begin(), list.end(),
            [&](const Aspect* x, const Aspect* y) { return score(x) > score(y); });
  if (list.size() > 5) list.resize(5);

  if (list.empty()) {
    s.body = "目立ったアスペクトは少なめです。それぞれの星が独立して働き、場面ごとに違う顔を見せる多面的な人です。";
    return s;
  }
  for (const Aspect* a : list) {
    if (!s.body.empty()) s.body += "\n\n";
    s.body += fmt("■%s と %s：%s（誤差 %.1f°）\n", bodyName(a->a), bodyName(a->b),
                  aspectName(a->type), a->orb);
    int kind = aspectKind(a->type);
    if (const auto* p = findPair(a->a, a->b)) {
      s.body += p->text[kind];
    } else {
      static const char* const kTheme[BODY_COUNT] = {"意志", "感情", "知性", "愛",   "行動力",
                                                     "幸運", "責任", "変革", "夢",   "再生"};
      s.body += fmt("%s（%s）と%s（%s）", bodyName(a->a), kTheme[a->a], bodyName(a->b),
                    kTheme[a->b]) +
                text::kAspectGeneric[kind];
    }
  }
  return s;
}

int maxIndex(const int* v, int n) {
  int best = 0;
  for (int i = 1; i < n; ++i)
    if (v[i] > v[best]) best = i;
  return best;
}

int minIndex(const int* v, int n) {
  int best = 0;
  for (int i = 1; i < n; ++i)
    if (v[i] < v[best]) best = i;
  return best;
}

Section balanceSection(const Chart& c) {
  Section s{"エレメント", ""};
  int e[4], m[3];
  elementScores(c, e);
  modalityScores(c, m);
  for (int i = 0; i < 4; ++i) {
    s.body += fmt("%s ", elementName(i));
    for (int k = 0; k < e[i]; ++k) s.body += "■";
    s.body += fmt(" %d\n", e[i]);
  }
  s.body += fmt("活動 %d／不動 %d／柔軟 %d\n\n", m[0], m[1], m[2]);
  s.body += text::kElementStrong[maxIndex(e, 4)];
  s.body += "\n\n";
  s.body += text::kModalityStrong[maxIndex(m, 3)];
  return s;
}

Section adviceSection(const Chart& c) {
  Section s{"アドバイス", ""};
  int e[4];
  elementScores(c, e);
  s.body = std::string("◆あなたへのメッセージ\n") + text::kSunAdvice[c.body[SUN].sign];
  int weak = minIndex(e, 4);
  if (e[weak] < e[maxIndex(e, 4)]) {
    s.body += std::string("\n\n◆バランスのヒント\n") + text::kElementWeak[weak];
  }
  s.body += std::string("\n\n◆心のセルフケア\n") + text::kMoonCare[c.body[MOON].sign];
  return s;
}

}  // namespace

void elementScores(const Chart& c, int out[4]) {
  static const int w[BODY_COUNT] = {3, 3, 2, 2, 2, 1, 1, 0, 0, 0};
  for (int i = 0; i < 4; ++i) out[i] = 0;
  for (int b = 0; b < BODY_COUNT; ++b) out[elementOf(c.body[b].sign)] += w[b];
  if (c.hasHouses) out[elementOf(c.ascSign)] += 2;
}

void modalityScores(const Chart& c, int out[3]) {
  static const int w[BODY_COUNT] = {3, 3, 2, 2, 2, 1, 1, 0, 0, 0};
  for (int i = 0; i < 3; ++i) out[i] = 0;
  for (int b = 0; b < BODY_COUNT; ++b) out[modalityOf(c.body[b].sign)] += w[b];
  if (c.hasHouses) out[modalityOf(c.ascSign)] += 2;
}

std::vector<Section> buildReading(const Chart& c) {
  std::vector<Section> out;
  out.push_back(sunSection(c));
  out.push_back(moonSection(c));
  if (c.hasHouses) out.push_back(ascSection(c));
  out.push_back(personalSection(c));
  out.push_back(socialSection(c));
  out.push_back(generationSection(c));
  out.push_back(aspectSection(c));
  out.push_back(balanceSection(c));
  out.push_back(adviceSection(c));
  return out;
}

std::string summaryLine(const Chart& c) {
  std::string s = fmt("太陽 %s／月 %s", signName(c.body[SUN].sign), signName(c.body[MOON].sign));
  if (c.body[MOON].altSign >= 0) s += fmt("か%s", signName(c.body[MOON].altSign));
  if (c.hasHouses) s += fmt("／ASC %s", signName(c.ascSign));
  return s;
}

}  // namespace reading
