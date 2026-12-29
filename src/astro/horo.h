#pragma once
// 占星術: アプリ全体の状態（保存データ・計算結果・画面遷移）。元は「星読み」（~/Downloads/horoscope）

#include <M5GFX.h>

#include <string>
#include <vector>

#include "chart.h"
#include "reading.h"
#include "synastry.h"
#include "transit.h"

constexpr int kMaxProfiles = 4;

// 呼び名の候補（0 は「1人目」のような番号）
constexpr const char* kNicknames[] = {"",     "わたし", "パートナー", "恋人",   "夫",   "妻",
                                      "父",   "母",     "息子",       "娘",     "子ども", "兄",
                                      "姉",   "弟",     "妹",         "祖父",   "祖母", "友だち",
                                      "同僚"};
constexpr int kNicknameCount = sizeof(kNicknames) / sizeof(kNicknames[0]);

struct Profile {
  bool valid = false;
  int nickname = 0;  // kNicknames の番号
  int year = 1990, month = 1, day = 1;
  int hour = 12, minute = 0;
  bool timeKnown = true;
  int pref = 12;  // 東京都
};

// 日本時間の日時
struct LocalTime {
  int year = 2026, month = 1, day = 1;
  int hour = 12, minute = 0;
};

// 指の動き（M5Unified の touch_detail_t から写す。Mac でも画面を描けるように、ここでは M5Unified を使わない）
struct Touch {
  int x = 0, y = 0, prev_y = 0, base_x = 0, base_y = 0;
  bool pressed = false, began = false, dragging = false, flicking = false, clicked = false, flicked = false;
  bool isPressed() const { return pressed; }
  bool wasPressed() const { return began; }
  bool isDragging() const { return dragging; }
  bool isFlicking() const { return flicking; }
  bool wasClicked() const { return clicked; }
  bool wasFlicked() const { return flicked; }
  int deltaY() const { return y - prev_y; }
  int distanceX() const { return x - base_x; }
  int distanceY() const { return y - base_y; }
};

// 1フレーム分の入力
struct InputState {
  Touch touch;
  bool hasTouch = false;
  bool btnAClick = false;   // 黄（★）: 戻る
  bool btnBClick = false;   // 青（♥）: 次へ・決定
  bool btnAHold = false;
  bool btnBHold = false;
  uint32_t now = 0;
};

// Menu: メニューへ戻る
enum class ScreenId { Menu, Home, Input, Chart, Reading, Transit, Clock, Members, Match };

struct App {
  Profile profiles[kMaxProfiles];
  int current = -1;                       // 表示中の人（profiles の番号）。未登録なら -1
  int editSlot = 0;                       // 入力画面で編集する枠
  ScreenId afterInput = ScreenId::Home;   // 入力画面で「戻る」を押したときの行き先

  bool hasCurrent() const { return current >= 0 && profiles[current].valid; }
  const Profile& profile() const { return profiles[current < 0 ? 0 : current]; }
  int profileCount() const {
    int n = 0;
    for (const auto& p : profiles) n += p.valid ? 1 : 0;
    return n;
  }

  astro::Chart chart{};
  std::vector<reading::Section> sections;
  // トランジット（transitValid のときのみ有効）
  astro::TransitChart transit{};
  std::vector<reading::Section> transitSections;
  bool transitValid = false;
  bool chartOverlay = false;              // ホロスコープ画面に今日の星を重ねる
  ScreenId afterClock = ScreenId::Home;   // 時計合わせの後に戻る画面
  // 相性（synastryValid のときのみ有効）。相手は partner 番目の人
  int partner = -1;
  astro::Chart partnerChart{};
  astro::SynastryChart synastry{};
  std::vector<reading::Section> synastrySections;
  std::string synastryTitle;              // "わたし × パートナー"
  bool synastryValid = false;

  ScreenId screen = ScreenId::Home;
  ScreenId pending = ScreenId::Home;
  bool screenChanged = true;

  void go(ScreenId s) {
    pending = s;
    screenChanged = true;
  }
};

namespace horo {

// 登録した人（最大4人）の読み書き。旧バージョンの1人分のデータは1人目に移す
void loadProfiles(App& a);
void saveProfile(App& a, int slot);
void deleteProfile(App& a, int slot);

// 表示する人を切り替えて出生図を計算し直す（slot が未登録なら何もしない）
void selectProfile(App& a, int slot);
// 次（dir=+1）／前（dir=-1）の登録済みの人に切り替える
void selectNextProfile(App& a, int dir);

// 現在の人の出生図と鑑定文を計算して App に格納
void computeAll(App& a);

// 登録した人の出生図を計算する
astro::Chart chartFor(const Profile& p);

// 今の人と partnerSlot 番目の人の相性と鑑定文を計算して App に格納
void computeSynastry(App& a, int partnerSlot);

// 画面用スプライトをすぐ表示する
void present(LovyanGFX& g);

// 振動（ノンブロッキング）。tick() を毎フレーム呼ぶ
void vibrate(uint16_t ms, uint8_t level = 160);
void tickVibration(uint32_t now);

// タッチとボタンの今の状態（M5.update() のあとに呼ぶ）
InputState hands(uint32_t now);

// 本体の時計（RTC）。未設定・異常値なら false
bool readClock(LocalTime* t);
void setClock(const LocalTime& t);

// 指定日のトランジットと鑑定文を計算して App に格納（出生図が必要）
void computeTransit(App& a, int year, int month, int day);
// 今日のトランジットを用意する。時計が未設定なら false（時計合わせが必要）
bool ensureTodayTransit(App& a);

std::string profileName(const Profile& p, int slot);  // "わたし" / "2人目"
std::string birthDateLabel(const Profile& p);   // "1990年5月12日"
std::string birthTimeLabel(const Profile& p);   // "14時30分" / "時刻不明"

}  // namespace horo
