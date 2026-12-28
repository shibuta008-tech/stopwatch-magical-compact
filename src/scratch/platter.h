// The motor as the record: M5Stack's Unit Roller485 Lite at the Grove port. Its disc turns with the music, and turning,
// holding or pushing it by hand scratches. Taken with its tuning, nearly word for word, from the full scratch firmware
// (backup/scratch-full-20261226, there from the CoreS3 one). All of it runs in the control task.
// Only a motor at the address it is sold with (0x64) is used. One at 0x65 belongs to the CoreS3's B deck: nothing is ever sent to it.
#pragma once
#include <M5Unified.h>
#include <Preferences.h>

#include <algorithm>

namespace platter {

static constexpr uint8_t  ROLLER_ADDR = 0x64;
static constexpr float    MAX_SPEED = 8.0f;        // スクラッチ時の最大速度（等速比）
static constexpr float    TT_SEC_PER_REV = 1.8f;   // 33⅓rpm
static float ttTargetRpm() { return 60.0f / TT_SEC_PER_REV; }

static volatile bool g_playing = false;     // set by the app; the motor stops it when it runs away
static volatile bool g_rollerOk = false;    // a motor is there
static bool g_ttHand = false, g_ttRecentHand = false, g_log = false;
static uint16_t g_rollerMa = 100;           // the most current = how heavy it feels
static float g_rollerK = 0.8f;              // 回転数の補正係数（実測で学習して保存）

static constexpr uint32_t ROLLER_I2C_HZ   = 400000;
static constexpr int      ROLLER_DIR      = 1;      // 盤の回る向きと音の向きが逆なら -1 にする
static constexpr uint16_t DEF_ROLLER_MA   = 100;    // モーターの最大電流（=手で止めるときの重さ）。CoreS3 と同じ
static constexpr uint16_t MIN_ROLLER_MA   = 50;     // 40mA では盤が回り出さない。50〜60mA は少し揺れが増える（CoreS3 で実測）
static constexpr uint16_t MAX_ROLLER_MA   = 1000;
static constexpr uint32_t ROLLER_PROBE_MS = 1000;   // 未接続のとき探し直す間隔
static constexpr uint32_t ROLLER_BRAKE_MS = 600;    // 停止後この時間ブレーキをかけてから脱力（手で自由に回せる）
static constexpr int32_t  ROLLER_MAX_STEP = 9000;   // 1回の読み取りでこれ以上（90°）動いたら読み違いとみなす
// 回し始めはこの時間で目標速度まで上げる。いきなり目標を指示すると、盤が 47ms で 350% まで跳ねて
// 83ms で 11% まで戻る暴れ方をした（実測）。音もこの時間で同じように立ち上げ、盤の暴れは無視する
static uint32_t ROLLER_RAMP_MS = 250;           // ターンテーブル調整の「立ち上げ」が毎周期入る（"ramp <ms>" でも変えられる）
static constexpr uint32_t TT_START_GRACE_MS = 200;  // 立ち上げの後、さらにこの時間は手の判定をしない
static constexpr uint32_t TT_STOP_GRACE_MS  = 150;  // 停止ブレーキ解除（脱力）直後のコギング戻りを無視する時間
// Roller の盤は軽く、速度差があると最大電流で一気に加速して 50ms で 280〜370% まで跳ねる（電流上限 60〜300mA、
// PID・モード再設定・出力入れ直しのどれでも変わらず。実測）。手で押さえて離した時がまさにこれで、音が跳ねた。
// 0 から少しずつ指示を上げた時（回し始めの立ち上げ）は跳ねないので、指示は常に
//   ・盤の実際の速さ ＋ 目標の ROLLER_LEAD まで
//   ・上げる速さは ROLLER_RAMP_MS で目標に届く傾きまで
// に抑える。定速で回っている時は効かない。押さえている間はモーターがほとんど押し返さない（スリップマットに近い感触）
static float              ROLLER_LEAD     = 0.1f;     // ターンテーブル調整の「モーター先行」が毎周期入る（"lead <%>" でも）
static constexpr float    ROLLER_HAND_MIN_RPM      = 6.0f;  // 手が触れている間の指示の下限（これより下だと止まった状態から回り出せない）
static constexpr float    ROLLER_HAND_CAP_FALL_SEC = 0.3f;  // 上限が目標ぶん下がるのにかかる最短時間（手で止めた時に効くまで）
static constexpr uint32_t ROLLER_MEAS_WIN_US = 60000; // 実際の速さを測る幅
static float              ROLLER_TRIM_FAST_TC  = 0.3f;  // 回転数の素早い補正の時定数（秒、0=なし）。計測コマンド "trimtc <ms>"
static constexpr float    ROLLER_TRIM_FAST_MAX = 0.6f;  // 補正で指示を増減できる幅（±60%）
// ---- 盤の速さ → 音の速さ（spinme_motor_c3 で実機調整した方式を移植。値は公称速度に対する割合）
// 実測: Roller の盤は軽く、モーターのコギングで約10Hz・26Hz の速度リップルがあり（80ms 幅で ±9%）、
// 手を離した直後は盤が 0.5〜1.4 倍で揺れながら戻る。速さだけで手と見分けると、スクラッチ中にも誤判定してずれが溜まり、
// 戻りの揺れも音に出た。spinme の方式は記録データの再現で、離した後の行き過ぎ 6.4%→0.3%、ずれ最大 0.18→0.11 秒
//   速さ  : 窓内の全点に直線を当てはめた傾き（端点差より遅れ・ノイズが小さい）→ 1€ フィルタ
//   ロック: 手を離した後は「盤の速さが指令速度を下から横切った瞬間」に等速へ固定（上がる途中は盤どおり、行き過ぎは鳴らさない）。
//           固定直後 TT_GUARD_MS は解除の判定を緩める（揺り戻しで外れないように）。静かに回り続けている時もロック
//   ずれ  : 送った速さと盤の実際の動きの差を積算し、ロック中は ±0.3%（聞こえない）、スクラッチ中は手の速さの 3% まで紛れさせて返す
static constexpr float    TT_OE_MIN_CUTOFF = 1.5f;   // 1€: 止まっている時の平滑（小さいほど滑らか）
static constexpr float    TT_OE_BETA       = 0.05f * 57.29578f; // 1€: 動かした時の追従（spinme の dps 基準の値を rad/s に換算）
static constexpr float    TT_OE_DCUTOFF    = 1.0f;
static constexpr float    TT_UNLOCK        = 0.15f;  // ロック中、これだけ外れた状態が
static constexpr uint32_t TT_UNLOCK_HOLD_MS = 60;    //   これだけ続いたら解除
static constexpr float    TT_UNLOCK_FAST   = 0.40f;  // これを超えたら即解除（明確な手の操作）
// 固定した直後のガード時間（ターンテーブル調整の「ガード時間」）は、下へ「ガード中 下の谷」を超えた時だけ即解除する
// （ゆっくり外れる判定はしない）。Roller の盤は軽く、手を離した直後に 0.5〜1.6 倍で揺れる（実際の手の記録）。
// spinme の ±40% 即解除ではこの揺れで外れて音が揺れた。手を戻すスクラッチは逆回転なので 100% 以上ずれて、すぐ外れる
// 固定直後の上の山: 引いて離すと盤は 0→2〜3.4 倍→等速 と揺れ、速さは遅れて出るので、固定した時はまだ加速中で、
// 直後の山（1.7 倍を超えるのは 19〜58ms。CoreS3 + Roller の記録、離した 13 回すべて）で TT_UNLOCK_GUARD を超えて外れ、
// 音が盤に付いて行って一瞬高く聞こえた。上に「山」を超えた状態が「山の時間」続いた時だけ外す（どちらも
// ターンテーブル調整の「追従 ⇄ 安定」で決まる。TtFeel）。
// この StopWatch の記録: 離しただけの 13 回の山は 1.46〜1.90 倍。前後のスクラッチで前へ押す手は 2〜4 倍まで行き、
// ロックから 71〜86ms 後に外れる（＝ロック直後の前押しは最初の約 60ms 等速のまま）。100ms では 114〜155ms 後、
// 2.0 倍・20ms では 30〜57ms 後だった
// 離した直後の揺り戻し: 引いて離すと Roller の盤は 0→2〜3.4 倍→0.1〜0.5 倍→等速 と約 0.1 秒で揺れる（実測、20回中15回）。
// 谷で音のロックが外れて付いて行き「離した瞬間に一瞬ブレーキ」に聞こえた。山（TT_RING_PEAK 超え）の後
// TT_RING_WIN_MS 以内の谷は、モーターの電流が揺れ戻しのもの（TtCurrent::ringBack）なら TT_RING_HOLD_MS 続くまで
// 手と見なさない。手でつかむとモーターが踏ん張るかブレーキをかけるので電流で分かる（CoreS3 と同じ）
static constexpr float    TT_RING_PEAK     = 1.70f;
static constexpr uint32_t TT_RING_WIN_MS   = 150;
static constexpr uint32_t TT_RING_HOLD_MS  = 70;
static constexpr uint32_t TT_RECOVER_MS    = 2000;   // 固定してからこの間は、揺れの間に溜まったずれを
static constexpr float    TT_DRIFT_RECOVER = 0.005f; //   この速さ（±0.5%、平滑化付き）まで使って返す
static constexpr float    TT_ARM           = 0.8f;   // 指令速度のこの割合を下回ったら下からの「戻り待ち」
static constexpr float    TT_ARM_HIGH      = 1.25f;  // 指令速度のこの割合を上回ったら上からの「戻り待ち」（前押し離し対策）
static constexpr float    TT_CAPTURE       = 0.05f;  // 指令速度 ±これ以内に
static constexpr uint32_t TT_CAPTURE_MS    = 40;     //   これだけ居たらロック
static constexpr uint32_t TT_QUIET_MS      = 600;    // 静かに回っている判定の窓
static constexpr float    TT_QUIET_BAND    = 0.125f; //   窓内の最大-最小
static constexpr float    TT_QUIET_TREND   = 0.03f;  //   窓の前半と後半の平均の差
static constexpr float    TT_SNAP_TOL      = 0.05f;  // 静かなロックの値が指令速度にこれだけ近ければ指令速度に合わせる
// Roller は手を離した後、目標より 20〜35% 速く数秒回り続けることがある（内部の速度制御に誤差が溜まる。実測 135%）。
// これを手の操作と見てロックを外したり、その速さでロックしたりすると「離した後に再生速度が上がる」ので、
// モーターが回っている時は、速い方向は TtFeel::unlockUp を超えるまで手と見なさず、静かに回っていれば
// TtFeel::snapTol の範囲なら指令速度に合わせる（どちらも「追従 ⇄ 安定」で決まる）
static constexpr uint32_t TT_TRIM_AFTER_LOCK_MS = 300; // ロックしてからこの後はモーターの回転数補正を再開（速すぎる回転を早く戻す）
static constexpr float    TT_LOCK_TC       = 2.0f;   // 指令速度以外でロックした時のゆっくり追従（秒）
static constexpr float    TT_DRIFT_K       = 0.5f;   // ずれを返す強さ（ロック中、1/秒）
static constexpr float    TT_DRIFT_K_LIVE  = 8.0f;   // ずれを返す強さ（スクラッチ中、1/秒）
static constexpr float    TT_DRIFT_LOCK    = 0.003f; // ロック中に返す速さの上限
static constexpr float    TT_DRIFT_LIVE    = 0.40f;  // スクラッチ中（逆回転・高速前押し）の超過速度に対する返済上限の割合
static constexpr float    TT_DRIFT_MIN     = 0.1f;   // ロック中これより遅い時は返さない
static constexpr float    TT_DRIFT_MIN_LIVE = 0.05f; // スクラッチ中これより遅い時（止めている・押さえている）は返さない
static constexpr float    TT_FILTER_LAG_SEC = 0.025f; // 最小二乗窓＋1€の群遅延（逆方向・高速ストローク中の停止行き過ぎ防止）
static constexpr uint32_t TT_HAND_HOLD_MS  = 500;    // ロックが外れてからこの間はモーターの回転数補正を休む

// ---- ターンテーブル調整（CoreS3 の tt_tune.h と同じ中身。設定「ターンテーブル調整」・シリアル "tune"）
// 手を離した後、音を等速に固定する（ロック）タイミングと、Roller を速さまで戻す指示を決める値。設定と一緒に保存。
// 「追従 ⇄ 安定」(0 = 手にすぐ付いて行く、10 = 離した後の盤の揺れを隠す) が手と揺れの見分けの全部を決め、
// 残りの 5 つは細かい所。Arduino が自動で差し込む関数宣言より前に置くので、関数は構造体の中に書く
enum : uint8_t { TTP_FEEL, TTP_GUARD_MS, TTP_GUARD_DOWN, TTP_LSQ_WIN, TTP_LEAD, TTP_RAMP, TTP_N };
struct TtParam {
  const char* ja; const char* en;
  float def, lo, hi, step;
  uint8_t dec;       // 表示の小数桁
  const char* unit;  // "x" / "ms"
};
static constexpr TtParam TT_PARAMS[TTP_N] = {
  { "追従 ⇄ 安定",     "Follow <> steady", 5.0f,   0.0f,   10.0f,  1.0f,  0, "" },    // 0=手にすぐ付く 10=揺れを隠す
  { "ガード時間",       "Guard time",       400.0f, 0.0f,   1000.0f, 10.0f, 0, "ms" },  // ロックした直後に緩める時間
  { "ガード中 下の谷",  "Guard: dip below", 0.70f,  0.30f,  1.50f,  0.05f, 2, "x" },   // ガード中、これより下に外れたら即解除
  { "速さの窓",         "Speed window",     50.0f,  15.0f,  100.0f, 5.0f,  0, "ms" },  // 盤の速さを求める窓（短い=遅れが小さく揺れが大きい）
  { "モーター先行",     "Motor lead",       0.10f,  0.0f,   0.50f,  0.01f, 2, "x" },   // 手が触れている間、盤の速さ＋これまでしか指示しない
  { "立ち上げ",         "Ramp",             250.0f, 50.0f,  800.0f, 10.0f, 0, "ms" },  // 指示が 0 から目標まで上がる最短時間
};
// 「追従 ⇄ 安定」で決まる値。0 から 10 まで直線で動く（CoreS3 + Roller の記録から。tt_tune.h に詳しい）
struct TtFeel {
  float guardUp;           // ロック直後、上へこれを超えた山が ...
  uint32_t guardUpHoldMs;  //   ... これだけ続いたら手が前へ押している（短いのは離した後の揺れ）
  float unlockUp;          // ガードの後、速い方向はこれまでモーターの揺れと見なす
  float pushMa;            // ロック中、モーター電流がこれより下（手が先へ押すとブレーキをかける）が ...
  uint32_t pushMs;         //   ... これだけ続いたら手
  float snapTol;           // モーターが回っていて静かなら、指令速度にこれだけ近ければ指令速度でロック
};
static constexpr TtFeel TT_FEEL_FOLLOW = { 0.25f, 0, 0.15f, -25.0f, 6, 0.05f };
static constexpr TtFeel TT_FEEL_STEADY = { 1.50f, 100, 0.60f, -150.0f, 90, 0.35f };
struct TtTune {
  float v[TTP_N];  // 丸めずに持つ（小さく回した分も溜まる）。使うのは value() の丸めた値
  static float clampParam(int i, float x) { const TtParam& p = TT_PARAMS[i]; return x < p.lo ? p.lo : (x > p.hi ? p.hi : x); }
  void defaults() { for (int i = 0; i < TTP_N; ++i) v[i] = TT_PARAMS[i].def; }
  void sanitize() { for (int i = 0; i < TTP_N; ++i) if (!(v[i] >= TT_PARAMS[i].lo && v[i] <= TT_PARAMS[i].hi)) v[i] = TT_PARAMS[i].def; }
  float value(int i) const {
    const TtParam& p = TT_PARAMS[i];
    return clampParam(i, (float)(long)((clampParam(i, v[i]) - p.lo) / p.step + 0.5f) * p.step + p.lo);
  }
  TtFeel feel() const {
    const float f = value(TTP_FEEL);
    const float k = f < 0 ? 0.0f : (f > 10 ? 1.0f : f / 10.0f);
    auto mix = [k](float a, float b) { return a + (b - a) * k; };
    const TtFeel& a = TT_FEEL_FOLLOW; const TtFeel& b = TT_FEEL_STEADY;
    return { mix(a.guardUp, b.guardUp), (uint32_t)(mix((float)a.guardUpHoldMs, (float)b.guardUpHoldMs) + 0.5f),
             mix(a.unlockUp, b.unlockUp), mix(a.pushMa, b.pushMa), (uint32_t)(mix((float)a.pushMs, (float)b.pushMs) + 0.5f),
             mix(a.snapTol, b.snapTol) };
  }
};
static TtTune g_ttTune = [] { TtTune t; t.defaults(); return t; }();

// モーター電流（Roller の読み出し）で手と盤の揺れを見分ける（CoreS3 + Roller の記録、2026-12）:
//   引いて離す: モーターが盤を引き上げ、揺れの間ずっと電流は正（+12 以上）
//   モーターより速く前へ押す: モーターがブレーキをかけ、等速を越えて 12〜40ms で -50〜-180mA
//   モーターより遅く手で送る: モーターが上限近くまで踏ん張る（+150〜+200mA）
struct TtCurrent {
  static constexpr float STRAIN_MA = 150.0f;   // 引き留められている: これより上が ...
  static constexpr uint32_t STRAIN_MS = 60;    //   ... ガードの外でこれだけ続き、
  static constexpr float STRAIN_SLOW = 0.05f;  //   盤がロックよりこれだけ遅い
  static constexpr float BRAKE_MA = -40.0f;    // ロック直後、これより下でブレーキ中の谷はモーター自身のもの（手ではない）
  static constexpr float BRAKE_STOP_X = 0.05f; //   盤が止まるか逆に回るまでは保つ
  static constexpr float RING_STRAIN_MA = 60.0f;
  static constexpr float RING_REV_X = -0.80f;
  bool pushOn = false, strainOn = false;
  uint32_t pushSince = 0, strainSince = 0;
  void reset() { pushOn = strainOn = false; }
  // ロック中・モーターが回っている時。aheadX = (盤 - ロックの速さ) / 公称。"push" / "strain" / nullptr
  const char* update(uint32_t now, float ma, float aheadX, bool inGuard, float pushMa, uint32_t pushMs) {
    if (aheadX > 0 && ma < pushMa) {
      if (!pushOn) { pushOn = true; pushSince = now; }
      if (now - pushSince >= pushMs) return "push";
    } else pushOn = false;
    if (!inGuard && aheadX < -STRAIN_SLOW && ma > STRAIN_MA) {
      if (!strainOn) { strainOn = true; strainSince = now; }
      if (now - strainSince >= STRAIN_MS) return "strain";
    } else strainOn = false;
    return nullptr;
  }
  // 前へ押して離すと Roller の速度制御がブレーキをかけ、盤を 1.35 倍から 30ms で 0.19 倍まで落とす: 保つ
  static bool brakeDip(float ma, float liveX) { return ma < BRAKE_MA && liveX >= BRAKE_STOP_X; }
  // 引いて離した後の揺れ戻し（20〜60ms、電流は -10〜+30mA）。手で引くとモーターが踏ん張るかブレーキをかける。
  // 電流の上限（モーターの重さ）が低いと踏ん張りもそれ以上は読めないので、線はその 3/4 まで
  static bool ringBack(float ma, float liveX, float limitMa) {
    const float strain = limitMa * 0.75f < RING_STRAIN_MA ? limitMa * 0.75f : RING_STRAIN_MA;
    return ma >= BRAKE_MA && ma < strain && liveX > RING_REV_X;
  }
};

// 盤の角度ごとの速さのムラ（コギング: 1 回転に 12 回、0.11〜0.16 倍。モーターによっては 14 回も）を、
// ロック中で触っていない時に覚えて、ロックの判定に使う速さから差し引く（音そのものは外れている間は盤どおり）。
// CoreS3 + Roller で、ムラの標準偏差 0.15 → 0.03、一番下 0.61 → 0.83〜0.86 倍。Roller の起動し直しで覚え直す
struct TtRipple {
  static constexpr int BINS = 120;          // 3°
  static constexpr int32_t TURN = 36000;    // 位置の単位（0.01°）で 1 回転
  static constexpr float W_MAX = 6.0f;      // 1 区画は直近の約 6 回分（2〜3 回転）の平均
  static constexpr float LEARN_MAX = 0.5f;  // ロックの速さからこれ以上離れていたらムラではない
  float r[BINS], w[BINS];
  TtRipple() { clear(); }
  void clear() { for (int i = 0; i < BINS; ++i) r[i] = w[i] = 0; }
  static void bins(int32_t pos, int& b0, int& b1, float& f) {
    int32_t a = pos % TURN;
    if (a < 0) a += TURN;
    const float p = (float)a * BINS / TURN;
    b0 = (int)p;
    if (b0 >= BINS) b0 = BINS - 1;
    f = p - (float)b0;
    b1 = (b0 + 1) % BINS;
  }
  float at(int32_t pos) const { int b0, b1; float f; bins(pos, b0, b1, f); return r[b0] * (1.0f - f) + r[b1] * f; }
  bool learn(int32_t pos, float x) {
    if (!(fabsf(x) < LEARN_MAX)) return false;
    int b0, b1; float f;
    bins(pos, b0, b1, f);
    const int b[2] = { b0, b1 };
    const float wt[2] = { 1.0f - f, f };
    for (int i = 0; i < 2; ++i) {
      if (wt[i] <= 0) continue;
      w[b[i]] = w[b[i]] + wt[i] > W_MAX ? W_MAX : w[b[i]] + wt[i];
      r[b[i]] += wt[i] / w[b[i]] * (x - r[b[i]]);
    }
    return true;
  }
  int filled(float minW = 1.0f) const { int n = 0; for (int i = 0; i < BINS; ++i) n += w[i] >= minW; return n; }
};
static TtRipple g_ttRipple;
static uint32_t g_ttRippleGen = 0;     // 覚えた時の Roller の世代（起動し直したら覚え直す）
static float    g_ttRippleX = 0;       // 今差し引いている分（等速 = 1）

// ※関数の引数に使うので、Arduino が自動で差し込む関数宣言より前（ファイル先頭側）に置く
struct TtState {
  uint32_t us = 0;
  double   real = 0;          // 盤の累積角度（rad）
  double   virt = 0;          // 音の位置（送った速さの積分、rad）
  double   baseRad = 0;       // 実再生ヘッド（g_head）の基準角度（rad）
  uint32_t headSeq = 0;       // 頭出し・音源切替の世代番号
  // 速さの推定（最小二乗）
  static constexpr int HIST = 32;
  uint32_t histUs[HIST] = {};
  double   histPos[HIST] = {};
  int      histN = 0, histHead = 0;
  // 1€ フィルタ
  bool     oeInit = false;
  float    xHat = 0, dxHat = 0;
  // 静かな判定用の履歴
  static constexpr int QN = 160;   // 約5ms × 160 ≒ 0.8 秒
  uint32_t qMs[QN] = {};
  float    qV[QN] = {};
  int      qN = 0, qHead = 0;
  // ロック
  bool     locked = false;
  float    lockW = 0;
  float    stopW = 0;         // 停止直前の再生角速度（停止時の滑らかな減速開始値）
  uint32_t guardUntil = 0, overSince = 0, capSince = 0, capAt = 0;
  uint32_t peakAt = 0, ringSince = 0; // 揺り戻しの山を最後に超えた時刻・谷が続いている開始時刻
  uint32_t upSince = 0;               // 固定直後、上の山が「山」を超え始めた時刻
  TtCurrent byCurrent;                // モーター電流による手の判定
  bool     recovering = false, recoveringHigh = false, wasStarting = false, wasStopping = false;
  // ずれ（送った速さの積分 − 盤の実際の角度、rad）
  double   drift = 0;
  float    corrLock = 0;      // ロック中の返済角速度（盤の揺れで音がよれないよう平滑化）
  uint32_t handAt = 0;
  float    lastCmd = 0;       // 前回の指令速度（再生速度を変えた時にロックを追従させる）
};
enum : uint8_t {
  RREG_OUTPUT = 0x00, RREG_MODE = 0x01, RREG_RESET_STALL = 0x0B, RREG_ERROR = 0x0D, RREG_STALL_PROTECT = 0x0F,
  RREG_SPEED = 0x40, RREG_SPEED_MAX_CURRENT = 0x50, RREG_SPEED_READBACK = 0x60, RREG_POS_READBACK = 0x90,
  RREG_CURRENT_READBACK = 0xC0,
};
static constexpr uint8_t  ROLLER_MODE_SPEED = 1;

// ---------------------------------------------------------------- ターンテーブル（Unit Roller485 Lite）
// Grove(PORT.A: SDA=G10 / SCL=G11) の I2C で、STM32 側の FOC 制御に速度と電流上限を渡し、磁気エンコーダーの角度を読む。
// controlTask からだけ呼ぶ（I2C は M5.Ex_I2C、内蔵デバイスの In_I2C とは別ポート）
static bool rollerWrite(uint8_t reg, const void* data, size_t len) {
  return M5.Ex_I2C.writeRegister(ROLLER_ADDR, reg, (const uint8_t*)data, len, ROLLER_I2C_HZ);
}
static bool rollerWrite8(uint8_t reg, uint8_t v) { return rollerWrite(reg, &v, 1); }
static bool rollerWrite32(uint8_t reg, int32_t v) { return rollerWrite(reg, &v, 4); } // レジスタはリトルエンディアン
static bool rollerRead(uint8_t reg, void* out, size_t len) {
  return M5.Ex_I2C.readRegister(ROLLER_ADDR, reg, (uint8_t*)out, len, ROLLER_I2C_HZ);
}

struct RollerState {
  bool     ok = false;       // 見つかって初期化済み
  bool     havePos = false;
  int32_t  lastPos = 0;      // 前回の角度（0.01°、多回転の累積値）
  uint32_t lastPosUs = 0;    // 前回の角度を採択した時刻（micros）
  int      glitch = 0;       // 連続して読み違いを弾いた回数
  bool     out = false;      // モーター出力 ON
  bool     run = false;      // 回転を指示中（false で ON ならブレーキ中）
  uint32_t probeAt = 0, brakeAt = 0, checkAt = 0, logAt = 0;
  int32_t  speedCmd = 0, maCmd = -1;
  float    brakeFromRpm = 0;  // 停止開始時の実回転数（急ブレーキによる逆回転跳ね返りを防ぐ減速用）
  int      fails = 0;
  uint32_t runSince = 0, winAt = 0;
  uint32_t startAt = 0;      // 停止から回し始めた時刻（立ち上げ用）
  int32_t  winMoved = 0;     // 回転数補正用: 窓の間の角度の変化
  static constexpr int HIST = 32;           // 実際の速さを測るための履歴（約5.7ms × 32）
  uint32_t histUs[HIST] = {};
  int32_t  histPos[HIST] = {};
  int      histN = 0, histHead = 0;
  float    measRpm = 0;      // 実際の回転数（音の進む向き = 正）
  float    currentMa = 0;    // モーターの電流（mA、回している間だけ読む。手の判定に使う）
};
// 回転数の補正（係数 g_rollerK）。Roller の速度制御は指示より約1割速く回る（実測 42.9rpm 指示で 47.5rpm）ので、
// 実際の角度の進みを測って指示値を少しずつ直す（盤の速さ = 音の速さなので、ずれると音程がずれる）
// ※Roller の速度制御は反応が数秒単位で遅く、強く直すと行き過ぎて k が下限に張り付いた。
//   なので 1 秒窓で誤差の 1 割ずつ、手で触った直後（数秒は Roller 内部の積分が残って速く回る）は直さない
static constexpr uint32_t ROLLER_TRIM_WIN_MS   = 1000;  // この窓ごとに実速度を測る
static constexpr uint32_t ROLLER_TRIM_SETTLE_MS = 3000; // 回り始め・手で触った後、補正を始めるまで
static constexpr float    ROLLER_TRIM_GAIN     = 0.1f;  // 1回の補正で誤差のどれだけを直すか
static constexpr float    ROLLER_TRIM_BAND     = 0.08f; // 実速度がこれ以上ずれていたら補正しない（触った・立ち上がり中）
static RollerState roller;
static uint32_t g_rollerGen = 0;   // 見つけ直すたびに増える（角度ごとのムラを覚え直す）

static void rollerLost(const char* why) {
  roller.ok = false; roller.havePos = false; roller.out = false; roller.run = false;
  g_rollerOk = false;
  Serial.printf("roller: %s\n", why);
}

static bool rollerInit() {
  if (!M5.Ex_I2C.isEnabled()) { Serial.println("roller: Ex_I2C なし"); return false; }
  static bool begun = false;
  if (!begun) begun = M5.Ex_I2C.begin();
  if (!M5.Ex_I2C.scanID(ROLLER_ADDR, ROLLER_I2C_HZ)) return false;
  bool ok = rollerWrite8(RREG_OUTPUT, 0)                       // 脱力した状態から始める
         && rollerWrite8(RREG_MODE, ROLLER_MODE_SPEED)
         && rollerWrite8(RREG_STALL_PROTECT, 0)                // 手で押さえても止まり続けないよう過負荷停止は切る（電流上限で守る）
         && rollerWrite32(RREG_SPEED, 0)
         && rollerWrite32(RREG_SPEED_MAX_CURRENT, (int32_t)g_rollerMa * 100); // 0.01mA 単位
  if (!ok) return false;
  roller = RollerState();
  roller.ok = true;
  ++g_rollerGen;
  roller.maCmd = g_rollerMa;
  g_rollerOk = true;
  Serial.printf("roller: found at 0x%02X (max %umA)\n", ROLLER_ADDR, (unsigned)g_rollerMa);
  return true;
}

// 毎周期呼ぶ。前回からの盤の回転角（ラジアン、音の進む向き=正）を返す。使えない時は 0
static float rollerService(uint32_t now) {
  ROLLER_RAMP_MS = (uint32_t)g_ttTune.value(TTP_RAMP);   // ターンテーブル調整
  ROLLER_LEAD = g_ttTune.value(TTP_LEAD);
  if (!roller.ok) {
    if (now - roller.probeAt < ROLLER_PROBE_MS) return 0;
    roller.probeAt = now;
    static bool powered = false;
    if (!powered) { M5.Power.setExtOutput(true); powered = true; } // Grove の 5V
    if (!rollerInit()) return 0;
  }

  // ---- 角度を読む
  int32_t pos;
  if (!rollerRead(RREG_POS_READBACK, &pos, 4)) {
    if (++roller.fails >= 20) rollerLost("lost (I2C 読み取り失敗が続いた)");
    return 0;
  }
  roller.fails = 0;
  // モーターの電流: 回している間だけ（ターンテーブルが手と盤の揺れを見分けるのに使う）
  if (roller.run) {
    int32_t c;
    if (rollerRead(RREG_CURRENT_READBACK, &c, 4)) roller.currentMa = c * ROLLER_DIR / 100.0f;  // 0.01mA 単位
  } else {
    roller.currentMa = 0;
  }
  const uint32_t posUs = micros();
  int32_t d = 0;
  if (roller.havePos) {
    d = (int32_t)((uint32_t)pos - (uint32_t)roller.lastPos); // 32bit の一周（巻き戻り）も差分なら正しい
    // 周期が伸びた時は許容幅も広げる（最大 180°）。単発の読み違いでは lastPos を更新せず基準角度を保つ
    const uint32_t dtUs = posUs - roller.lastPosUs;
    const int32_t maxStep = std::min<int32_t>(18000, std::max<int32_t>(ROLLER_MAX_STEP, (int32_t)(dtUs * 3 / 2)));
    if (d > maxStep || d < -maxStep) {
      d = 0;
      if (++roller.glitch < 5) return 0;
    }
  }
  roller.glitch = 0;
  roller.lastPos = pos;
  roller.lastPosUs = posUs;
  roller.havePos = true;

  // 実際の回転数（ROLLER_MEAS_WIN_US 前の角度との差）
  {
    const uint32_t us = micros();
    roller.histUs[roller.histHead] = us; roller.histPos[roller.histHead] = pos;
    roller.histHead = (roller.histHead + 1) % RollerState::HIST;
    if (roller.histN < RollerState::HIST) ++roller.histN;
    for (int k = 1; k < roller.histN; ++k) {
      const int idx = (roller.histHead - 1 - k + RollerState::HIST) % RollerState::HIST;
      const uint32_t age = us - roller.histUs[idx];
      if (age >= ROLLER_MEAS_WIN_US || k == roller.histN - 1) {
        if (age > 0) roller.measRpm = (int32_t)((uint32_t)pos - (uint32_t)roller.histPos[idx]) * ROLLER_DIR
                                      / 36000.0f * 60.0e6f / age;
        break;
      }
    }
  }

  // ---- モーター: 再生中だけ回す。33⅓rpm × 再生速度（1回転 = 1.8 秒分の音なので音は再生速度どおり）
  const bool want = g_playing;
  const float targetRpm = ttTargetRpm();
  if (want && !roller.run) roller.startAt = now;
  const float ramp = ROLLER_RAMP_MS ? std::min(1.0f, (float)(now - roller.startAt) / ROLLER_RAMP_MS) : 1.0f;
  float cmdRpm = targetRpm * g_rollerK * ramp;
  // 盤の実際の速さより大きく先行させず、指示を急に上げない（手を離した後の暴れ防止）。盤が目標近くで回っていれば効かない
  {
    static uint32_t lastUs = 0;
    static float lastCmd = 0;
    const uint32_t us = micros();
    const float dt = std::min(0.05f, (us - lastUs) / 1e6f);
    lastUs = us;
    if (!roller.run) lastCmd = 0;
    const float full = targetRpm * g_rollerK;
    // 回転数の素早い補正: 手で動かしていない間、盤の実際の速さが目標からずれていたら指示を増減して戻す。
    // スクラッチで逆に回されると Roller 内部に誤差が溜まり、手を離した後 135% で回り続けて十数秒かけて戻った（実測）。
    // ※指示を盤の速さに合わせて誤差を溜めない方式は、盤が速くなる→指示も上がる正帰還で ±1500% まで暴走したので不可
    static float trim = 0;
    if (!roller.run) trim = 0;
    else if (ROLLER_TRIM_FAST_TC > 0 && !g_ttHand && !g_ttRecentHand && now - roller.startAt >= ROLLER_RAMP_MS + 300) {
      // 大きく遅い間（手を離して加速中）は積まない。積むと加速し終えた後に行き過ぎる
      const float e = (targetRpm - roller.measRpm) / targetRpm;
      if (fabsf(e) < 0.4f)
        trim = std::min(ROLLER_TRIM_FAST_MAX, std::max(-ROLLER_TRIM_FAST_MAX, trim + e * dt / ROLLER_TRIM_FAST_TC));
    }
    // 安全装置: 手で回せる速さを大きく超えて回り続けたら（制御の暴走）モーターを止める
    static uint32_t overSince = 0;
    if (fabsf(roller.measRpm) < targetRpm * 8.0f) overSince = 0;
    else if (!overSince) overSince = now;
    else if (now - overSince >= 300) {
      g_playing = false;
      overSince = 0;
      Serial.printf("roller: runaway %.0frpm -> stop\n", roller.measRpm);
    }
    cmdRpm *= 1.0f + trim;
    // 盤の実際の速さに合わせて指示を抑えるのは、手で動かしている間だけ（手を離した瞬間に大きな速度差を与えないため）。
    // 定速中にも効かせると、盤が少し遅れる→指示が下がる→さらに遅れる、の正帰還で盤が 16% まで落ち込んだ（実測）
    // 回し始めには効かせない（効かせると盤が遅れる→指示が下がる→さらに遅れる、で回し始めに -13〜25% まで落ち込んだ。実測）
    // 抑える上限は「盤の速さのピーク（0.3 秒で目標ぶん下がるまでに制限）＋ ROLLER_LEAD」、最低 6rpm。
    // 以前の「盤の速さ × k ＋ LEAD」は、盤自体の ±30% の回転ムラで谷が来るたびに指示が下がる→さらに遅れる、の正帰還で、
    // 手を離した後に半分くらいの速さで同期と解除を繰り返し、100mA では 2.7rpm 付近で止まった（CoreS3 で実測。4rpm 以上なら回る）
    static float peakRpm = 0;
    peakRpm = roller.run ? std::max(std::max(0.0f, roller.measRpm), peakRpm - full * dt / ROLLER_HAND_CAP_FALL_SEC) : 0.0f;
    if (g_ttHand) cmdRpm = std::min(cmdRpm, std::max(ROLLER_HAND_MIN_RPM, peakRpm + full * ROLLER_LEAD));
    if (ROLLER_RAMP_MS) cmdRpm = std::min(cmdRpm, std::max(0.0f, lastCmd) + full * dt * 1000.0f / ROLLER_RAMP_MS);
    cmdRpm = std::max(0.0f, cmdRpm);
    lastCmd = cmdRpm;
  }
  const int32_t speed = (int32_t)lroundf(cmdRpm * 100.0f) * ROLLER_DIR; // 0.01rpm
  const int32_t ma = g_rollerMa;
  if (ma != roller.maCmd && rollerWrite32(RREG_SPEED_MAX_CURRENT, ma * 100)) roller.maCmd = ma;

  // 回転数の補正: 回っている間、窓ごとに実速度を測り、手で触っていなさそうな時だけ係数を直す
  roller.winMoved += d;
  if (now - roller.winAt >= ROLLER_TRIM_WIN_MS) {
    if (roller.run && now - roller.runSince >= ROLLER_TRIM_SETTLE_MS && roller.winAt) {
      const float measured = roller.winMoved * ROLLER_DIR / 36000.0f * 60000.0f / (now - roller.winAt); // rpm
      const float ratio = measured / targetRpm;
      if (fabsf(ratio - 1.0f) < ROLLER_TRIM_BAND)
        g_rollerK = std::min(1.3f, std::max(0.6f, g_rollerK * powf(1.0f / ratio, ROLLER_TRIM_GAIN)));
      else
        roller.runSince = now; // 大きくずれた（手で触った）→ 落ち着くまで補正を休む
    }
    roller.winAt = now;
    roller.winMoved = 0;
  }

  if (want) {
    if (!roller.run) {
      roller.runSince = now;
      rollerWrite8(RREG_RESET_STALL, 1); // 前回押さえ込んだ時の保護が残っていても回り出せるよう、毎回解除してから
    }
    if (!roller.run || abs(speed - roller.speedCmd) >= 5) {
      if (rollerWrite32(RREG_SPEED, speed)) roller.speedCmd = speed;
      if (!roller.out && rollerWrite8(RREG_OUTPUT, 1)) roller.out = true;
      roller.run = true;
    }
  } else if (roller.run) {
    // いきなり速度0を指示すると Roller の速度 PID が最大逆電流で急制動して逆方向へ跳ね返るため、
    // 現在の回転数から ROLLER_RAMP_MS かけて滑らかに 0 へ減速させる
    roller.brakeFromRpm = std::max(0.0f, std::min(roller.speedCmd * ROLLER_DIR / 100.0f, roller.measRpm * g_rollerK));
    roller.run = false;
    roller.brakeAt = now;
  } else if (roller.out) {
    const uint32_t sinceBrake = now - roller.brakeAt;
    if (roller.brakeAt && sinceBrake < ROLLER_BRAKE_MS) {
      const float brakeRamp = ROLLER_RAMP_MS ? std::max(0.0f, 1.0f - (float)sinceBrake / ROLLER_RAMP_MS) : 0.0f;
      const int32_t brakeSpeed = (int32_t)lroundf(roller.brakeFromRpm * brakeRamp * 100.0f) * ROLLER_DIR;
      if (brakeSpeed == 0 ? (roller.speedCmd != 0) : (abs(brakeSpeed - roller.speedCmd) >= 5)) {
        if (rollerWrite32(RREG_SPEED, brakeSpeed)) roller.speedCmd = brakeSpeed;
      }
    } else {
      if (roller.speedCmd != 0 && rollerWrite32(RREG_SPEED, 0)) roller.speedCmd = 0;
      if (rollerWrite8(RREG_OUTPUT, 0)) roller.out = false; // 止まったら脱力して手で自由に回せるように
    }
  }

  // 学習した回転数の補正を保存する。フラッシュ書き込み中は再生が一瞬止まるので、盤が2秒止まって無音の時だけ
  static float savedK = -1;
  static uint32_t stillSince = 0;
  if (savedK < 0) savedK = g_rollerK;
  if (roller.run || d != 0) stillSince = now;
  else if (now - stillSince >= 2000 && fabsf(g_rollerK - savedK) > 0.005f) {
    Preferences prefs;
    prefs.begin("scratch", false);
    prefs.putFloat("rollerK", g_rollerK);
    prefs.end();
    savedK = g_rollerK;
    Serial.printf("roller: saved k=%.3f\n", g_rollerK);
  }

  // ---- 時々: エラーの確認
  if (now - roller.checkAt >= 200) {
    roller.checkAt = now;
    uint8_t err = 0;
    if (rollerRead(RREG_ERROR, &err, 1) && err) {
      Serial.printf("roller: error code %u → reset\n", (unsigned)err);
      rollerWrite8(RREG_RESET_STALL, 1);
      roller.run = false; roller.out = false; // 次の周期で出力を入れ直す
    }
  }
  return d * ROLLER_DIR * (2.0f * (float)M_PI / 36000.0f);
}

static float oeAlpha(float cutoff, float dt) { const float r = 2.0f * (float)M_PI * cutoff * dt; return r / (r + 1.0f); }

// 盤の今の角速度（rad/s）: 窓内の全点に直線を当てはめた傾き → 1€
static float ttLiveSpeed(TtState& s, uint32_t us, float dt) {
  s.histUs[s.histHead] = us; s.histPos[s.histHead] = s.real;
  s.histHead = (s.histHead + 1) % TtState::HIST;
  if (s.histN < TtState::HIST) ++s.histN;
  const uint32_t lsqWinUs = (uint32_t)(g_ttTune.value(TTP_LSQ_WIN) * 1000.0f);  // ターンテーブル調整の「速さの窓」
  float sx = 0, sy = 0; int n = 0;
  float xs[TtState::HIST], ys[TtState::HIST];
  for (int k = 0; k < s.histN; ++k) {
    const int idx = (s.histHead - 1 - k + TtState::HIST) % TtState::HIST;
    const uint32_t age = us - s.histUs[idx];
    if (age > lsqWinUs) break;
    xs[n] = -(float)age / 1e6f;
    ys[n] = (float)(s.histPos[idx] - s.real);
    sx += xs[n]; sy += ys[n]; ++n;
  }
  float lsq = 0;
  if (n >= 3) {
    const float mx = sx / n, my = sy / n;
    float num = 0, den = 0;
    for (int k = 0; k < n; ++k) { num += (xs[k] - mx) * (ys[k] - my); den += (xs[k] - mx) * (xs[k] - mx); }
    if (den > 0) lsq = num / den;
  }
  if (!s.oeInit) { s.oeInit = true; s.xHat = lsq; s.dxHat = 0; return lsq; }
  const float dx = (lsq - s.xHat) / dt;
  s.dxHat += oeAlpha(TT_OE_DCUTOFF, dt) * (dx - s.dxHat);
  const float cutoff = TT_OE_MIN_CUTOFF + TT_OE_BETA * fabsf(s.dxHat);
  s.xHat += oeAlpha(cutoff, dt) * (lsq - s.xHat);
  return s.xHat;
}

// 1周期ぶん進めて、音を進める角速度（rad/s）を返す（CoreS3 の turntable.cpp と同じ判定）
static float ttUpdate(TtState& s, uint32_t now, uint32_t us, float dt, float platter, float wN) {
  float live = ttLiveSpeed(s, us, dt);
  g_ttRippleX = 0;
  const uint32_t guardMs = (uint32_t)g_ttTune.value(TTP_GUARD_MS);
  const float unlockGuard = g_ttTune.value(TTP_GUARD_DOWN);
  const TtFeel fe = g_ttTune.feel();
  const float cmd = roller.run ? wN : 0.0f;   // あるべき速さ（止めている時は 0）
  // 指令速度でロックしている時に再生速度を変えたら、すぐ新しい速さに合わせる（ゆっくり寄せると 2 秒かけて変わる）
  if (s.locked && s.lockW == s.lastCmd) s.lockW = cmd;
  s.lastCmd = cmd;
  if (g_rollerGen != g_ttRippleGen) { g_ttRipple.clear(); g_ttRippleGen = g_rollerGen; }  // 別の Roller かもしれない

  // 回し始め: 音もモーターと同じ傾きで立ち上げ、立ち上がったら指令速度でロック（盤の暴れは無視）
  const uint32_t sinceStart = now - roller.startAt;
  const bool starting = roller.run && sinceStart < ROLLER_RAMP_MS + TT_START_GRACE_MS;
  if (starting) {
    s.locked = true; s.lockW = cmd; s.recovering = false; s.recoveringHigh = false; s.overSince = 0; s.capSince = 0;
    s.guardUntil = now + guardMs;
   
    s.virt = s.real;      // 立ち上げ中の盤とのずれは返さない（返すと音が数秒高いままになった）
    s.drift = 0; s.corrLock = 0;
    s.wasStarting = true; s.wasStopping = false;
    const float ramp = ROLLER_RAMP_MS ? std::min(1.0f, (float)sinceStart / ROLLER_RAMP_MS) : 1.0f;
    s.stopW = cmd * ramp;
    return s.stopW;
  }
  if (s.wasStarting) { s.wasStarting = false; s.virt = s.real; s.drift = 0; s.corrLock = 0; }

  // 止めるとき: モーターの制動揺れ・逆方向への跳ね返り・脱力時のコギング戻りで音がぎこちなく止まるのを防ぐため、
  // ソフトウェアで ROLLER_RAMP_MS かけて滑らかに 0 へ減速させ、ブレーキ完了〜脱力直後まで盤の微動を無視する
  const uint32_t sinceStop = now - roller.brakeAt;
  bool stopping = !roller.run && roller.brakeAt && sinceStop < ROLLER_BRAKE_MS + TT_STOP_GRACE_MS;
  if (stopping && sinceStop >= ROLLER_RAMP_MS && fabsf(live) > TT_UNLOCK_FAST * wN) {
    // 減速完了後に手で明確に回されたら即座にブレーキ・停止マスクを解除してスクラッチへ移行する
    roller.brakeAt = 0;
    stopping = false;
  }
  if (stopping) {
    s.locked = true; s.lockW = 0; s.recovering = false; s.recoveringHigh = false; s.overSince = 0; s.capSince = 0;
    s.virt = s.real;      // 停止中のモーター制動による盤とのずれは返さない
    s.drift = 0; s.corrLock = 0;
    s.wasStopping = true;
    const float ramp = ROLLER_RAMP_MS ? std::max(0.0f, 1.0f - (float)sinceStop / ROLLER_RAMP_MS) : 0.0f;
    if (ramp == 0.0f) { s.xHat = 0; s.dxHat = 0; } // ブレーキ後半・脱力時の微動がフィルタに残らないようにする
    return s.stopW * ramp;
  }
  if (s.wasStopping) {
    s.wasStopping = false; s.virt = s.real; s.drift = 0; s.corrLock = 0;
    if (roller.brakeAt) {
      roller.brakeAt = 0;
      s.xHat = 0; s.dxHat = 0; s.histN = 0;
      live = 0; platter = 0;
    }
  }

  // 盤の角度ごとのムラ（TtRipple）は、ロックの判定に使う速さからだけ引く（外れている間の音は盤そのものに付いて行く）
  const int32_t pos = roller.lastPos;
  g_ttRippleX = cmd != 0 ? g_ttRipple.at(pos) : 0.0f;
  const float liveC = live - g_ttRippleX * wN;
  // 静かな判定用の履歴
  s.qMs[s.qHead] = now; s.qV[s.qHead] = liveC;
  s.qHead = (s.qHead + 1) % TtState::QN;
  if (s.qN < TtState::QN) ++s.qN;

  s.drift = s.virt - s.real;
  if (live > TT_RING_PEAK * wN) s.peakAt = now;

  if (!roller.run) {
    // モーター停止中はコギングや復帰の揺れが無いので、盤が止まっている時だけ 0 に固定し、動いたら即座に追従する
    if (fabsf(live) < 0.01f * wN && platter == 0) { s.locked = true; s.lockW = 0; }
    else { s.locked = false; s.overSince = 0; }
  } else if (s.locked) {
    if (s.lockW != cmd) s.lockW += (dt / (TT_LOCK_TC + dt)) * (liveC - s.lockW);
    float dev = fabsf(liveC - s.lockW) / wN;
    // モーターが回っている時の速い方向のずれは、unlockUp を超えた分だけを見る（モーターの行き過ぎは手ではない）
    const bool up = cmd != 0 && liveC > s.lockW;
    if (up && dev <= fe.unlockUp) dev = 0;
    const bool inGuard = (int32_t)(s.guardUntil - now) > 0;
    // 前へ押した後にモーターが盤を引き戻すブレーキは手ではない: 止まるまでその谷を保つ（TtCurrent）
    const float ma = roller.currentMa;
    const bool brakeDip = cmd != 0 && TtCurrent::brakeDip(ma, live / wN);
    // 引いて離した後の揺れ戻し（20〜60ms、止まるか少し逆まで）: 保つ
    const bool ringDip = inGuard && cmd != 0 && !brakeDip && liveC < s.lockW && dev > unlockGuard &&
                         now - s.peakAt < TT_RING_WIN_MS && TtCurrent::ringBack(ma, live / wN, (float)g_rollerMa);
    const char* why = nullptr;
    if (ringDip) {
      if (!s.ringSince) s.ringSince = now;
      if (now - s.ringSince >= TT_RING_HOLD_MS) why = "ringhold";
    } else {
      s.ringSince = 0;
      if (inGuard && up) {
        // ロック直後、軽い盤は離した後 2〜3.4 倍まで約 50ms 跳ねる: 山は guardUpHoldMs 続いた時だけ外す（手の前押しは長い）
        if (dev > fe.guardUp) {
          if (!s.upSince) s.upSince = now;
          if (now - s.upSince >= fe.guardUpHoldMs) why = "guardup";
        } else s.upSince = 0;
      } else if (inGuard) {
        s.upSince = 0;
        if (dev > unlockGuard && !brakeDip) why = "guard";
      } else if (dev > TT_UNLOCK_FAST) why = "fast";
      else if (dev > TT_UNLOCK) {
        if (!s.overSince) s.overSince = now;
        if (now - s.overSince >= TT_UNLOCK_HOLD_MS) why = "hold";
      } else s.overSince = 0;
    }
    // モーター電流: 手が前へ押すとモーターがブレーキをかけ（ガードの山より遅い押しも）、ゆっくり送ると踏ん張る
    if (!why && cmd != 0) why = s.byCurrent.update(now, ma, (liveC - s.lockW) / wN, inGuard, fe.pushMa, fe.pushMs);
    if (why) {
      s.locked = false; s.overSince = 0; s.ringSince = 0; s.upSince = 0; s.byCurrent.reset();
      if (cmd != 0 && g_log)
        Serial.printf("tt: unlock %s live=%.2f lock=%.2f %lums after lock\n", why, live / wN, s.lockW / wN, (unsigned long)(now - s.capAt));
    }
  } else {
    const bool reachedUp   = cmd >= 0 ? liveC >= cmd : liveC <= cmd;
    const bool reachedDown = cmd >= 0 ? liveC <= cmd : liveC >= cmd;
    // 戻り待ちの付け替えは、交差の判定の後で。離した後の揺り戻しは 1 周期（約6ms）で 1.31→0.79 倍のように
    // 0.8〜1.25 倍の帯を飛び越えるので、先に付け替えると「上から戻った」交差を見逃し、音が谷まで付いて行った
    const bool crossed = cmd != 0 && ((s.recovering && reachedUp) || (s.recoveringHigh && reachedDown));
    if (!crossed) {
      if (fabsf(liveC) < fabsf(cmd) * TT_ARM) {
        s.recovering = true; s.recoveringHigh = false;
      } else if (cmd >= 0 ? (liveC > cmd * TT_ARM_HIGH) : (liveC < cmd * TT_ARM_HIGH)) {
        s.recoveringHigh = true; s.recovering = false;
      }
    }
    if (fabsf(liveC - cmd) < TT_CAPTURE * wN) { if (!s.capSince) s.capSince = now; }
    else s.capSince = 0;
    // 静かに回り続けているか（窓の最大-最小が小さく、傾いていない）
    bool quiet = false;
    float mean = 0;
    {
      float vmin = 1e9f, vmax = -1e9f, sOld = 0, sNew = 0; int n = 0, nOld = 0, nNew = 0;
      uint32_t oldest = now;
      for (int k = 0; k < s.qN; ++k) {
        const int idx = (s.qHead - 1 - k + TtState::QN) % TtState::QN;
        if (now - s.qMs[idx] > TT_QUIET_MS) break;
        oldest = s.qMs[idx]; ++n;
      }
      if (n > 4 && now - oldest >= TT_QUIET_MS * 9 / 10) {
        for (int k = 0; k < n; ++k) {
          const int idx = (s.qHead - 1 - k + TtState::QN) % TtState::QN;
          const float v = s.qV[idx];
          vmin = std::min(vmin, v); vmax = std::max(vmax, v); mean += v;
          if (k < n / 2) { sNew += v; ++nNew; } else { sOld += v; ++nOld; }
        }
        mean /= n;
        quiet = (vmax - vmin) < TT_QUIET_BAND * wN && fabsf(sNew / nNew - sOld / nOld) < TT_QUIET_TREND * wN;
      }
    }
    if (crossed) {
      s.locked = true; s.recovering = false; s.recoveringHigh = false; s.capSince = 0;
      s.lockW = cmd; s.guardUntil = now + guardMs; s.capAt = now; s.corrLock = 0;
      s.upSince = 0; s.byCurrent.reset();
    } else if (cmd != 0 && s.capSince && now - s.capSince >= TT_CAPTURE_MS) {
      s.locked = true; s.recovering = false; s.recoveringHigh = false; s.capSince = 0;
      s.lockW = cmd; s.guardUntil = now + guardMs; s.capAt = now; s.corrLock = 0;
      s.upSince = 0; s.byCurrent.reset();
    } else if (quiet && (cmd == 0 || fabsf(mean - cmd) < fe.snapTol * wN)) {
      // モーターが回っているのに指令速度から大きく離れて静か（盤を押さえて止めている・一定の速さで引きずっている）は
      // 手なのでロックしない。ロックすると手を離したと見なしてモーターが全力で押し始め、離した瞬間に盤が 2.3 倍まで
      // 跳ねた（実測）。ロックしなくても音は盤どおり（≒止まったまま）で変わらない
      s.locked = true; s.recovering = false; s.recoveringHigh = false; s.lockW = mean; s.capAt = now; s.corrLock = 0;
      s.upSince = 0; s.byCurrent.reset();
      if (fabsf(mean - cmd) < (cmd != 0 ? fe.snapTol : TT_SNAP_TOL) * wN) s.lockW = cmd;
    }
  }

  // ムラを覚えるのは、指令速度でロックして回っていて、回し始め・ロック・手から十分たち、踏ん張っていない時だけ
  if (s.locked && cmd != 0 && s.lockW == cmd && now - roller.startAt >= TT_RECOVER_MS &&
      now - s.capAt >= TT_RECOVER_MS && now - s.handAt >= TT_HAND_HOLD_MS && roller.currentMa < TtCurrent::STRAIN_MA)
    g_ttRipple.learn(pos, (live - cmd) / wN);

  float w = s.locked ? s.lockW : live;
  // ずれの返済:
  //   ・指を離して 0→等速へ立ち上がる区間（0 ≦ live ≦ 1.4x）ではロック中と同じ微小幅（0.3%）に抑え、
  //     立ち上がり中のピッチ歪みやロック瞬間の速度段差（よれ）を無くす。
  //   ・明確な手のスクラッチ領域（逆回転・高速前押し・モーター停止中）でのみ素早くずれを返す。
  if (!s.locked) {
    s.corrLock = 0;
    if (fabsf(w) >= TT_DRIFT_MIN_LIVE * wN) {
      const float driftEff = (float)s.drift + TT_FILTER_LAG_SEC * live;
      float scratchW = 0;
      if (!roller.run) scratchW = fabsf(live);
      else if (live < -0.05f * wN) scratchW = -live - 0.05f * wN;
      else if (live > (1.0f + fe.unlockUp) * wN) scratchW = live - (1.0f + fe.unlockUp) * wN;
      const float lim = TT_DRIFT_LOCK * wN + scratchW * TT_DRIFT_LIVE;
      const float corr = -TT_DRIFT_K_LIVE * driftEff;
      w += std::min(lim, std::max(-lim, corr));
    }
  } else if (fabsf(w) >= TT_DRIFT_MIN * wN) {
    const uint32_t sinceLock = now - s.capAt;
    // ロック直後のガード期間中は盤が 0.5〜1.6 倍で揺れており drift も振動するため返済を止め、落ち着いてから滑らかに返す
    float rawCorr = 0;
    if (sinceLock >= guardMs) {
      const float lim = (sinceLock < TT_RECOVER_MS ? TT_DRIFT_RECOVER : TT_DRIFT_LOCK) * wN;
      const float c = (float)(-TT_DRIFT_K * s.drift);
      rawCorr = std::min(lim, std::max(-lim, c));
    }
    s.corrLock += (dt / (0.25f + dt)) * (rawCorr - s.corrLock);
    w += s.corrLock;
  } else {
    s.corrLock = 0;
  }
  const float maxW = MAX_SPEED * wN;
  const float outW = std::min(maxW, std::max(-maxW, w));
  if (roller.run) s.stopW = std::max(0.0f, std::min(wN, outW));
  return outW;
}

static TtState tt;
static bool g_fresh = true;

// The settings of the full version, if this device has them
static void load() {
  Preferences p;
  p.begin("scratch", true);
  g_rollerMa = std::min(MAX_ROLLER_MA, std::max(MIN_ROLLER_MA, p.getUShort("rollerMa", DEF_ROLLER_MA)));
  g_rollerK = std::min(1.3f, std::max(0.6f, p.getFloat("rollerK", 0.8f)));
  if (p.getBytesLength("ttTune") == sizeof(g_ttTune.v)) p.getBytes("ttTune", g_ttTune.v, sizeof(g_ttTune.v));
  g_ttTune.sanitize();
  p.end();
}

// Every few milliseconds. True while there is a motor: speed is then how fast the sound goes (1 = as recorded).
// finger: the screen is touched, the disc's own movement does not count
static bool run(bool finger, float& speed) {
  const uint32_t now = millis();
  const float moved = rollerService(now);
  speed = 0;
  if (!g_rollerOk || !roller.havePos) { g_fresh = true; g_ttHand = g_ttRecentHand = false; return false; }
  const uint32_t us = micros();
  if (g_fresh) { tt = TtState(); tt.us = us; g_fresh = false; }
  const float dt = std::max(1e-4f, std::min(0.05f, (us - tt.us) / 1e6f));
  tt.us = us;
  tt.real += moved;
  if (finger) tt.virt = tt.real;
  const float wN = 2.0f * (float)M_PI / TT_SEC_PER_REV;
  const float w = ttUpdate(tt, now, us, dt, moved, wN);
  tt.virt += w * dt;
  if (!tt.locked && roller.run) tt.handAt = now;
  g_ttHand = !tt.locked && roller.run;
  g_ttRecentHand = now - tt.handAt < TT_HAND_HOLD_MS && roller.run && !(tt.locked && now - tt.capAt >= TT_TRIM_AFTER_LOCK_MS);
  speed = w / wN;
  if (g_log && now - roller.logAt >= 1000) {
    roller.logAt = now;
    Serial.printf("motor: told %.1f, turns %.1f rpm, sound %.2fx, %s, %.0f/%u mA, k %.3f, drift %+.1f ms\n", roller.speedCmd * ROLLER_DIR / 100.0f,
                  roller.measRpm, speed, tt.locked ? "steady" : "by hand", roller.currentMa, (unsigned)g_rollerMa, g_rollerK,
                  tt.drift / (2 * M_PI) * TT_SEC_PER_REV * 1000);
  }
  return true;
}

// At once, and free to turn by hand: before a recording, and before the app ends
static void stop() {
  g_playing = false;
  g_fresh = true;
  g_ttHand = g_ttRecentHand = false;
  if (!g_rollerOk) return;
  bool ok = false;
  for (int i = 0; i < 5 && !ok; ++i) ok = rollerWrite32(RREG_SPEED, 0) && rollerWrite8(RREG_OUTPUT, 0);
  Serial.println(ok ? "motor: off" : "motor: did not take the stop");
  roller.run = roller.out = false;
  roller.brakeAt = 0;
  roller.speedCmd = 0;
  roller.havePos = false;
}

}  // namespace platter
