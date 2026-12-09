// KDS2（パレット＋連なり RLE の絵）の復号。純粋な C++17。形は docs/ASSETS.md。復号した物は KDS1 と同じ形（見出し 12 バイト＋ RGB565 リトルエンディアン）。
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace kd {

// 見出し: "KDS2" u16 幅 u16 高さ u16 コマ数 u16 色数(0..256) / u16 × 色数のパレット（RGB565）/ 連なり:
//   0xxxxxxx → x+1 画素の「そのまま」。続く x+1 バイトがパレットの番号
//   10xxxxxx → 透明が x+1 画素（0xF81F）
//   11xxxxxx → 同じ色が x+3 画素。続く 1 バイトがパレットの番号
inline bool isKds2(const uint8_t *d, size_t n) { return n >= 12 && memcmp(d, "KDS2", 4) == 0; }

// 復号後の大きさ（KDS1 のバイト数）。壊れた見出しは 0
inline size_t kds2DecodedSize(const uint8_t *d, size_t n) {
  if (!isKds2(d, n)) return 0;
  size_t w = d[4] | (d[5] << 8), h = d[6] | (d[7] << 8), f = d[8] | (d[9] << 8);
  if (!w || !h || !f) return 0;
  return 12 + w * h * f * 2;
}

// out へ KDS1 を書く（outCap は kds2DecodedSize 以上）。壊れていれば false（範囲外へは書かない）
inline bool kds2Decode(const uint8_t *d, size_t n, uint8_t *out, size_t outCap) {
  size_t need = kds2DecodedSize(d, n);
  if (!need || outCap < need) return false;
  size_t nc = d[10] | (d[11] << 8);
  if (nc > 256 || n < 12 + nc * 2) return false;
  uint16_t pal[256];
  for (size_t i = 0; i < nc; i++) pal[i] = (uint16_t)(d[12 + i * 2] | (d[13 + i * 2] << 8));
  memcpy(out, "KDS1", 4);
  memcpy(out + 4, d + 4, 6);
  out[10] = out[11] = 0;
  size_t total = (need - 12) / 2, o = 0;
  uint16_t *px = (uint16_t *)(void *)(out + 12);   // 12 バイト＋ 2 バイト境界。リトルエンディアンの機械（ESP32・x86・ARM）で
  const uint8_t *p = d + 12 + nc * 2, *end = d + n;
  while (o < total) {
    if (p >= end) return false;
    uint8_t c = *p++;
    if (c < 0x80) {
      size_t len = (size_t)c + 1;
      if ((size_t)(end - p) < len || o + len > total) return false;
      for (size_t i = 0; i < len; i++) { if (p[i] >= nc) return false; px[o + i] = pal[p[i]]; }
      p += len; o += len;
    } else if (c < 0xC0) {
      size_t len = (size_t)(c & 63) + 1;
      if (o + len > total) return false;
      for (size_t i = 0; i < len; i++) px[o + i] = 0xF81F;
      o += len;
    } else {
      size_t len = (size_t)(c & 63) + 3;
      if (p >= end || *p >= nc || o + len > total) return false;
      uint16_t v = pal[*p++];
      for (size_t i = 0; i < len; i++) px[o + i] = v;
      o += len;
    }
  }
  return p == end;
}

}  // namespace kd
