// IMA-ADPCM（KDA1 の中身）。純粋な C++17。Arduino・M5 に依らない（host 試験・素材の符号化の道具・本体で共有）。
// 1 ブロック = 256 バイト = 4 バイトの見出し（int16 予測値・u8 index・u8 0）+ 252 バイトの 4bit（下位が先）= 505 サンプル。
// 見出しの予測値は先頭サンプルそのもの。ブロックは単独で復号できる（途中から読める）。index は前のブロックの終わりから続ける。
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace kd {
namespace adpcm {

constexpr int kBlockBytes = 256;
constexpr int kSamplesPerBlock = (kBlockBytes - 4) * 2 + 1;   // 505

inline const int16_t *stepTable() {
  static const int16_t t[89] = {
      7,     8,     9,     10,    11,    12,    13,    14,    16,    17,    19,    21,    23,    25,    28,    31,    34,    37,
      41,    45,    50,    55,    60,    66,    73,    80,    88,    97,    107,   118,   130,   143,   157,   173,   190,   209,
      230,   253,   279,   307,   337,   371,   408,   449,   494,   544,   598,   658,   724,   796,   876,   963,   1060,  1166,
      1282,  1411,  1552,  1707,  1878,  2066,  2272,  2499,  2749,  3024,  3327,  3660,  4026,  4428,  4871,  5358,  5894,  6484,
      7132,  7845,  8630,  9493,  10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
  return t;
}
inline int indexAdjust(int code) {
  static const int8_t t[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
  return t[code & 7];
}
inline int clampIdx(int i) { return i < 0 ? 0 : (i > 88 ? 88 : i); }
inline int clamp16(int v) { return v < -32768 ? -32768 : (v > 32767 ? 32767 : v); }

// 1 ブロックを復号。out は 505 サンプル。見出しが壊れていれば index を 0..88 に丸めるだけ（落ちない）
inline void decodeBlock(const uint8_t *blk, int16_t *out) {
  int pred = (int16_t)(uint16_t)(blk[0] | (blk[1] << 8));
  int idx = clampIdx(blk[2]);
  out[0] = (int16_t)pred;
  const int16_t *steps = stepTable();
  int n = 1;
  for (int i = 4; i < kBlockBytes; i++) {
    for (int h = 0; h < 2; h++) {
      int code = h == 0 ? (blk[i] & 15) : (blk[i] >> 4);
      int step = steps[idx];
      int vp = step >> 3;
      if (code & 4) vp += step;
      if (code & 2) vp += step >> 1;
      if (code & 1) vp += step >> 2;
      pred = clamp16((code & 8) ? pred - vp : pred + vp);
      idx = clampIdx(idx + indexAdjust(code));
      out[n++] = (int16_t)pred;
    }
  }
}

// 1 ブロックを符号化。in は 505 サンプル。index は呼び出し側が持ち回す（次のブロックへ続ける）
inline void encodeBlock(const int16_t *in, uint8_t *blk, int &index) {
  int pred = in[0];
  int idx = clampIdx(index);
  blk[0] = (uint8_t)(pred & 255);
  blk[1] = (uint8_t)((pred >> 8) & 255);
  blk[2] = (uint8_t)idx;
  blk[3] = 0;
  const int16_t *steps = stepTable();
  for (int i = 0; i < kBlockBytes - 4; i++) {
    uint8_t byte = 0;
    for (int h = 0; h < 2; h++) {
      int sample = in[1 + i * 2 + h];
      int step = steps[idx];
      int diff = sample - pred, sign = 0;
      if (diff < 0) { sign = 8; diff = -diff; }
      int code = 0, vp = step >> 3;
      if (diff >= step) { code |= 4; diff -= step; vp += step; }
      step >>= 1;
      if (diff >= step) { code |= 2; diff -= step; vp += step; }
      step >>= 1;
      if (diff >= step) { code |= 1; vp += step; }
      pred = clamp16(sign ? pred - vp : pred + vp);
      code |= sign;
      idx = clampIdx(idx + indexAdjust(code));
      byte |= (uint8_t)(code << (h * 4));
    }
    blk[4 + i] = byte;
  }
  index = idx;
}

}  // namespace adpcm
}  // namespace kd
