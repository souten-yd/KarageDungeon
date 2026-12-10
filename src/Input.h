// 入力の読み取り。画面側が使える「生の出来事」の列にする（解釈・ボタンの割り当て・ジェスチャは画面の担当）。
//   タッチ: TouchDown / TouchMove / TouchUp（座標は launcher::touchFix 済みの画面の座標。論理画面への変換は画面側: board::kOriginX/Y を引く）。
//   キー（StopWatch の A・B）: KeyDown / KeyUp / KeyShort（短押し。離したとき）/ KeyLong（長押し。保持が閾値を超えた瞬間に 1 回）。key = 0:A 1:B。
//   PowerClick: 電源キーの 1 クリック（CoreS3 はリセット＝ランチャーへ戻る。StopWatch は拾える）。
// CoreS3 の M5.BtnA/B/C は画面の下の領域のタッチを写した物なので読まない（kHasKeys が false）。下の帯のボタンは画面側がタッチで作る。
#pragma once
#include <Arduino.h>
#include <M5Unified.h>
#include "Board.h"
#include "../shim/launcher_touch.h"

namespace kdev {

enum class Ev : uint8_t { TouchDown, TouchMove, TouchUp, KeyDown, KeyUp, KeyShort, KeyLong, PowerClick };

struct RawEvent {
  Ev type;
  uint8_t key;     // キーの出来事のとき 0:A 1:B
  int16_t x, y;    // タッチの出来事のとき
  uint32_t t;      // millis()
};

class Input {
 public:
  static constexpr uint32_t kHoldMs = 500;
  void begin() {
    if (board::kHasKeys) { M5.BtnA.setHoldThresh(kHoldMs); M5.BtnB.setHoldThresh(kHoldMs); }
  }
  // loop() ごとに M5.update() の後で呼ぶ
  void poll() {
    const uint32_t now = millis();
    if (M5.Touch.isEnabled() && M5.Touch.getCount() > 0) {
      auto d = M5.Touch.getDetail(0);
      int x = d.x, y = d.y;
      launcher::touchFix(x, y);
      if (d.wasPressed()) { push({Ev::TouchDown, 0, (int16_t)x, (int16_t)y, now}); down_ = true; lx_ = x; ly_ = y; }
      else if (d.isPressed() && down_) {
        if (abs(x - lx_) >= 2 || abs(y - ly_) >= 2) { push({Ev::TouchMove, 0, (int16_t)x, (int16_t)y, now}); lx_ = x; ly_ = y; }
      }
      if (d.wasReleased() && down_) { push({Ev::TouchUp, 0, (int16_t)lx_, (int16_t)ly_, now}); down_ = false; }
    } else if (down_) {   // 指が離れて点が消えた
      push({Ev::TouchUp, 0, (int16_t)lx_, (int16_t)ly_, now});
      down_ = false;
    }
    if (board::kHasKeys) {
      key(0, M5.BtnA, now);
      key(1, M5.BtnB, now);
    }
    if (M5.BtnPWR.wasClicked()) push({Ev::PowerClick, 0, 0, 0, now});
  }
  bool pop(RawEvent &e) {
    if (head_ == tail_) return false;
    e = q_[tail_];
    tail_ = (tail_ + 1) % kQ;
    return true;
  }
  void clear() { head_ = tail_ = 0; }
  uint32_t dropped = 0;   // 画面が読まずに溢れた数（診断）

  // 傾き（加速度 [g]。軸の補正は setup() の M5.Imu.setAxisOrder（StopWatch だけ。app-guide 2.1）で済んでいる）。取れなければ false
  bool tilt(float &sx, float &sy, float &sz) {
    if (!M5.Imu.isEnabled()) return false;
    M5.Imu.update();
    auto d = M5.Imu.getImuData();
    sx = d.accel.x; sy = d.accel.y; sz = d.accel.z;
    return true;
  }

 private:
  static constexpr int kQ = 32;
  void push(const RawEvent &e) {
    int n = (head_ + 1) % kQ;
    if (n == tail_) { dropped++; return; }
    q_[head_] = e;
    head_ = n;
  }
  void key(uint8_t k, m5::Button_Class &b, uint32_t now) {
    if (b.wasPressed()) push({Ev::KeyDown, k, 0, 0, now});
    if (b.wasHold()) { push({Ev::KeyLong, k, 0, 0, now}); held_[k] = true; }
    if (b.wasReleased()) {
      push({Ev::KeyUp, k, 0, 0, now});
      if (!held_[k]) push({Ev::KeyShort, k, 0, 0, now});
      held_[k] = false;
    }
  }
  RawEvent q_[kQ];
  int head_ = 0, tail_ = 0;
  bool down_ = false, held_[2] = {false, false};
  int lx_ = 0, ly_ = 0;
};

}  // namespace kdev
