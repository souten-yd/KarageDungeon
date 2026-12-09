// 機種の違いはここだけ（app-guide.md 3.2）。画面・入力・向き・素材の置き場。
#pragma once
#include <stdint.h>

namespace board {
#if defined(APP_BOARD_STOPWATCH)
constexpr const char *kName = "stopwatch";
constexpr bool kRound = true;
constexpr int kW = 466, kH = 466;
constexpr bool kHasKeys = true;    // 物理キー A（黄）・B（青）
constexpr bool kHasSd = false;
// 320x240 の論理画面を中央に置くときの左上（app-guide.md 3.2）
constexpr int kOriginX = 73, kOriginY = 113;
#elif defined(APP_BOARD_CORES3)
constexpr const char *kName = "cores3";
constexpr bool kRound = false;
constexpr int kW = 320, kH = 240;
constexpr bool kHasKeys = false;   // 画面の下の帯を ボタンにする
constexpr bool kHasSd = true;
constexpr int kOriginX = 0, kOriginY = 0;
#else
#error "APP_BOARD_STOPWATCH か APP_BOARD_CORES3 を定義する"
#endif

// 素材の置き場（機種ごとに大きさが違う絵だけ機種の名前の下。音は共通）。docs/ASSETS.md
// 絵: "img/<kName>/<名前>.kds"（Assets::imagePath）。効果音: "sfx/<名前>.kda"。BGM: "bgm/<名前>.kda"

}  // namespace board
