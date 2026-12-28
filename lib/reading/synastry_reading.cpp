#include "synastry_reading.h"

#include <vector>

#include "texts_synastry_ja.h"

namespace reading {

using namespace astro;

namespace {

enum Page { P_OVERALL, P_HEART, P_ATTRACTION, P_TALK, P_GROWTH, PAGE_COUNT };

int kindOf(AspectType t) {
  if (t == CONJUNCTION) return 0;
  if (t == TRINE || t == SEXTILE) return 1;
  return 2;
}

bool involves(const SynAspect& s, int p) { return s.a == p || s.b == p; }

// 1件のアスペクトを載せるページ（重なるときは上から順に優先）
Page pageOf(const SynAspect& s) {
  if (involves(s, SATURN)) return P_GROWTH;
  if (involves(s, MOON)) return P_HEART;
  if (involves(s, VENUS) || involves(s, MARS) || involves(s, NP_ASC)) return P_ATTRACTION;
  if (involves(s, MERCURY) || involves(s, JUPITER)) return P_TALK;
  return P_OVERALL;  // 太陽同士
}

const text::SynPairText* findPair(int a, int b) {
  for (const auto& p : text::kSynPairTexts) {
    if ((p.a == a && p.b == b) || (p.a == b && p.b == a)) return &p;
  }
  return nullptr;
}

struct Names {
  const std::string& a;
  const std::string& b;
};

std::string header(const SynAspect& s, const Names& n) {
  return "■" + n.a + "の" + natalPointName(s.a) + " × " + n.b + "の" + natalPointName(s.b) + "（" +
         aspectName(s.type) + "）\n";
}

std::string aspectText(const SynAspect& s, const Names& n) {
  int kind = kindOf(s.type);
  std::string out = header(s, n);
  if (const text::SynPairText* p = findPair(s.a, s.b)) return out + p->text[kind];
  out += std::string("テーマ：") + text::kSynArea[s.a];
  if (s.b != s.a) out += std::string(" × ") + text::kSynArea[s.b];
  return out + "\n" + text::kSynGeneric[kind];
}

// そのページに載せるアスペクト（重要度順、最大 max 件）
std::vector<const SynAspect*> pick(const SynastryChart& sc, Page page, size_t max) {
  std::vector<const SynAspect*> v;
  for (int i = 0; i < sc.count && v.size() < max; ++i) {
    if (pageOf(sc.aspects[i]) == page) v.push_back(&sc.aspects[i]);
  }
  return v;
}

void appendAspects(std::string* body, const std::vector<const SynAspect*>& list, const Names& n) {
  for (const SynAspect* s : list) {
    if (!body->empty()) *body += "\n\n";
    *body += aspectText(*s, n);
  }
}

void appendNote(std::string* body, const char* note) {
  if (!body->empty()) *body += "\n\n";
  *body += note;
}

std::string moonSignLabel(const Chart& c) {
  std::string s = signName(c.body[MOON].sign);
  if (c.body[MOON].altSign >= 0) s += std::string("または") + signName(c.body[MOON].altSign);
  return s;
}

Section overallSection(const Chart& A, const Chart& B, const SynastryChart& sc, const Names& n) {
  Section s{"ふたりの相性", ""};
  int sunA = A.body[SUN].sign, sunB = B.body[SUN].sign;
  s.body = "相性度 " + starsLabel(sc.stars) + "\n" + text::kStarComment[sc.stars - 2];
  s.body += "\n\n■太陽星座\n" + n.a + "：" + signName(sunA) + "（" + elementName(elementOf(sunA)) +
            "）\n" + n.b + "：" + signName(sunB) + "（" + elementName(elementOf(sunB)) + "）\n";
  s.body += text::kSunElementPair[elementPairIndex(elementOf(sunA), elementOf(sunB))];
  appendAspects(&s.body, pick(sc, P_OVERALL, 2), n);
  return s;
}

Section heartSection(const Chart& A, const Chart& B, const SynastryChart& sc, const Names& n) {
  Section s{"心の通い方", ""};
  int moonA = A.body[MOON].sign, moonB = B.body[MOON].sign;
  s.body = "■月星座\n" + n.a + "：" + moonSignLabel(A) + "\n" + n.b + "：" + moonSignLabel(B) + "\n";
  s.body += text::kMoonElementPair[elementPairIndex(elementOf(moonA), elementOf(moonB))];
  if (A.body[MOON].altSign >= 0 || B.body[MOON].altSign >= 0) {
    s.body += std::string("\n") + text::kMoonSignUnsure;
  }
  auto list = pick(sc, P_HEART, 3);
  appendAspects(&s.body, list, n);
  bool unknown = !A.input.timeKnown || !B.input.timeKnown;
  if (unknown) appendNote(&s.body, text::kMoonAspectUnknown);
  else if (list.empty()) appendNote(&s.body, text::kQuietHeart);
  return s;
}

Section attractionSection(const Chart& A, const Chart& B, const SynastryChart& sc, const Names& n,
                          bool romantic) {
  Section s{"惹かれ合う力", ""};
  auto list = pick(sc, P_ATTRACTION, 3);
  if (list.empty()) s.body = text::kQuietAttraction;
  appendAspects(&s.body, list, n);
  if (romantic) {
    const SynAspect* vm = nullptr;
    for (int i = 0; i < sc.count && !vm; ++i) {
      const SynAspect& x = sc.aspects[i];
      if ((x.a == VENUS && x.b == MARS) || (x.a == MARS && x.b == VENUS)) vm = &x;
    }
    appendNote(&s.body, "◆恋人・夫婦として");
    s.body += "\n";
    s.body += vm ? text::kRomanceVenusMars[kindOf(vm->type)] : text::kRomanceGeneral;
  }
  if (!A.hasHouses || !B.hasHouses) appendNote(&s.body, text::kAscUnknown);
  return s;
}

Section talkSection(const SynastryChart& sc, const Names& n) {
  Section s{"会話と価値観", ""};
  auto list = pick(sc, P_TALK, 3);
  if (list.empty()) s.body = text::kQuietTalk;
  appendAspects(&s.body, list, n);
  return s;
}

Section growthSection(const SynastryChart& sc, const Names& n) {
  Section s{"試練と成長", ""};
  auto list = pick(sc, P_GROWTH, 3);
  appendAspects(&s.body, list, n);

  // ほかのページで紹介した緊張の角度を、見出しだけまとめて振り返る
  std::string others;
  int shown = 0;
  for (int i = 0; i < sc.count && shown < 3; ++i) {
    const SynAspect& x = sc.aspects[i];
    if (kindOf(x.type) != 2 || pageOf(x) == P_GROWTH) continue;
    others += "\n・" + n.a + "の" + natalPointName(x.a) + " × " + n.b + "の" + natalPointName(x.b) +
              "（" + aspectName(x.type) + "）";
    ++shown;
  }
  if (shown > 0) {
    appendNote(&s.body, "◆ほかに摩擦が起きやすい組み合わせ");
    s.body += others;
    s.body += "\n違いがはっきり出る分、話し合うほど理解が深まる場所でもあります。";
  }
  if (s.body.empty()) s.body = text::kQuietGrowth;
  return s;
}

Section adviceSection(const Chart& A, const Chart& B, const SynastryChart& sc) {
  Section s{"アドバイス", ""};
  int harmony = 0, tension = 0;
  bool saturn = false;
  for (int i = 0; i < sc.count; ++i) {
    const SynAspect& x = sc.aspects[i];
    int k = kindOf(x.type);
    if (k == 1) ++harmony;
    if (k == 2) ++tension;
    if (involves(x, SATURN)) saturn = true;
  }
  if (sc.count <= 3) s.body = text::kAdviceFew;
  else if (harmony * 2 > tension * 3) s.body = text::kAdviceHarmony;
  else if (tension * 2 > harmony * 3) s.body = text::kAdviceTension;
  else s.body = text::kAdviceBalanced;

  int rel = elementRelation(elementOf(A.body[SUN].sign), elementOf(B.body[SUN].sign));
  appendNote(&s.body, text::kAdviceElement[rel]);
  if (saturn) appendNote(&s.body, text::kAdviceSaturn);
  return s;
}

}  // namespace

std::string starsLabel(int stars) {
  std::string s;
  for (int i = 0; i < 5; ++i) s += i < stars ? "★" : "☆";
  return s;
}

std::vector<Section> buildSynastryReading(const Chart& A, const std::string& nameA, const Chart& B,
                                          const std::string& nameB, const SynastryChart& syn,
                                          bool romantic) {
  Names n{nameA, nameB};
  return {overallSection(A, B, syn, n), heartSection(A, B, syn, n),
          attractionSection(A, B, syn, n, romantic), talkSection(syn, n), growthSection(syn, n),
          adviceSection(A, B, syn)};
}

}  // namespace reading
