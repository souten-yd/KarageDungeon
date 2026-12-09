// ui/KdFont.h の字形を M5GFX のフォント（lgfx::BDFfont）として使うための薄い包み。M5.Display.setFont(&kdfont::gfx16) のように使う。
// 画面（ui/Canvas.h）は KdFont.h の Face を直に読むので、これを使うのは M5GFX で直に字を描く所（起動の読み込み中の表示など）だけ。
#pragma once
#include "KdFont.h"
#if __has_include(<M5GFX.h>)
#include <M5GFX.h>
#else
#include <lgfx/v1/lgfx_fonts.hpp>
#endif
namespace kdfont {
static const lgfx::BDFfont gfx12(kBits12, kIndex, sizeof(kIndex) / sizeof(kIndex[0]), 12, 6, 12, 10, 12);
static const lgfx::BDFfont gfx16(kBits16, kIndex, sizeof(kIndex) / sizeof(kIndex[0]), 16, 8, 16, 14, 16);
static const lgfx::BDFfont gfx24(kBits24, kIndex, sizeof(kIndex) / sizeof(kIndex[0]), 24, 12, 24, 21, 24);
}  // namespace kdfont
