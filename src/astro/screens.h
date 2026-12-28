#pragma once
// 各画面: enter（画面に入ったとき）/ update（入力処理）/ draw（描画）

#include "ui_common.h"

namespace screens {

struct Screen {
  void (*enter)(App&, LovyanGFX&);
  void (*update)(App&, const InputState&);
  void (*draw)(App&, LovyanGFX&);
};

extern const Screen kHome;
extern const Screen kInput;
extern const Screen kChart;
extern const Screen kReading;
extern const Screen kTransit;
extern const Screen kClock;
extern const Screen kMembers;
extern const Screen kMatch;

}  // namespace screens
