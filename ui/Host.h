// 画面（ui/）が機器に頼むこと。機器（src/main.cpp）と host の模擬（tools/sim）がそれぞれ実装する。
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <vector>
#include "Canvas.h"

namespace kdui {

struct Board {
  int w = 320, h = 240;
  bool round = false;   // 丸い画面（StopWatch）
  bool keys = false;    // 物理キー A・B
  int tile = 24;        // 1 マスの px
};
inline Board boardCoreS3() { return Board{320, 240, false, false, 24}; }
inline Board boardStopWatch() { return Board{466, 466, true, true, 32}; }

struct Settings {
  uint8_t bgm = 6, sfx = 6;   // 0..10
  bool mute = false;
  bool aimAssist = false;     // 狙いの助け（初めは切）
  bool leftHand = false;      // CoreS3: ボタンの列を左へ
  uint8_t keyB = 0;           // StopWatch の B（押す）: 0 技1 / 1 技2 / 2 薬 / 3 待機
};

// 入力の生の出来事（src/Input.h の RawEvent と同じ意味。座標は画面の座標）
enum class InType : uint8_t { TouchDown, TouchMove, TouchUp, KeyShort, KeyLong };
struct In { InType type; uint8_t key; int16_t x, y; uint32_t t; };

class Host {
 public:
  virtual ~Host() {}
  virtual Image image(const char* name) = 0;                       // "hero"・"tile_wall"…（無ければ ok() が false）
  // 画面いっぱいの背景（"bg_title" など）を展開した RGB565 の枠。無ければ null。swapped = バイト順が逆（LGFX_Sprite の枠）
  virtual const uint16_t* background(const char* name, bool& swapped) = 0;
  // 絵と同じ置き場の小さなファイル（"job_hero.idx" など）。返す pointer はずっと有効。無ければ false
  virtual bool blob(const char* name, const uint8_t*& data, size_t& size) = 0;
  virtual void push(int x, int y, int w, int h, const uint16_t* px) = 0;   // 帯を画面へ送る
  virtual void sfx(const char* name) = 0;                          // core の名前のまま（"sfx_hit"）
  virtual void voice(const char* name) = 0;
  virtual void bgm(const char* name) = 0;                          // "bgm_town"
  virtual void bgmStop() = 0;
  virtual void saveGame(const std::vector<uint8_t>& data) = 0;
  virtual void applySettings(const Settings& s) = 0;               // 音量へ反映して保存
  // 場面の前の合図（既定は何もしない）。声などを、遊びを止めずに取っておくため
  virtual void floorEntered(int floor) { (void)floor; }              // 階に入った（FloorEntered）
  virtual void jobKnown(int job) { (void)job; }                      // ジョブが決まった・続きから読んだ（Screen の出来事のとき）
  virtual void quit() = 0;                                         // ランチャーへ戻る（戻らない）
};

}  // namespace kdui
