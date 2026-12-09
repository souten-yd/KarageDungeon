// 素材の見出し（KDS1・KDA1・WAV）の読み取りと CRC32。純粋な C++17。形は docs/ASSETS.md。
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace kd {

inline uint32_t rd16(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8); }
inline uint32_t rd32(const uint8_t *p) { return rd16(p) | (rd16(p + 2) << 16); }

inline uint32_t crc32Update(uint32_t crc, const void *data, size_t n) {   // crc は 0 から始めて持ち回す（zlib.crc32 と同じ）
  static uint32_t table[256];
  static bool init = false;
  if (!init) {
    for (uint32_t i = 0; i < 256; i++) {
      uint32_t c = i;
      for (int k = 0; k < 8; k++) c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
      table[i] = c;
    }
    init = true;
  }
  crc = ~crc;
  const uint8_t *p = (const uint8_t *)data;
  while (n--) crc = table[(crc ^ *p++) & 255] ^ (crc >> 8);
  return ~crc;
}
inline uint32_t crc32(const void *data, size_t n) { return crc32Update(0, data, n); }

// ---- KDS1: "KDS1" u16 幅 u16 高さ u16 コマ数 u16 0 の 12 バイト + RGB565 リトルエンディアン（コマを縦に並べる。透明は 0xF81F）
constexpr uint16_t kKdsKey = 0xF81F;
constexpr size_t kKdsHeader = 12;
struct KdsInfo { int w = 0, h = 0, frames = 0; const uint8_t *pixels = nullptr; };
inline bool parseKds(const uint8_t *d, size_t n, KdsInfo &o) {
  if (n < kKdsHeader || memcmp(d, "KDS1", 4) != 0) return false;
  int w = (int)rd16(d + 4), h = (int)rd16(d + 6), f = (int)rd16(d + 8);
  if (w <= 0 || h <= 0 || f <= 0) return false;
  if ((uint64_t)w * h * f * 2 + kKdsHeader != n) return false;
  o.w = w; o.h = h; o.frames = f; o.pixels = d + kKdsHeader;
  return true;
}

// ---- KDA1: 32 バイトの見出し + 256 バイトのブロック × blockCount
constexpr size_t kKdaHeader = 32;
struct KdaInfo {
  uint32_t sampleRate = 0, blockCount = 0, blockBytes = 0, samplesPerBlock = 0, loopStart = 0, loopEnd = 0, totalSamples = 0;
};
inline bool parseKda(const uint8_t *d, size_t n, uint64_t fileSize, KdaInfo &o) {
  if (n < kKdaHeader || memcmp(d, "KDA1", 4) != 0) return false;
  o.sampleRate = rd32(d + 4);
  o.blockCount = rd32(d + 8);
  o.blockBytes = rd16(d + 12);
  o.samplesPerBlock = rd16(d + 14);
  o.loopStart = rd32(d + 16);
  o.loopEnd = rd32(d + 20);
  o.totalSamples = rd32(d + 24);
  if (o.blockBytes != 256 || o.samplesPerBlock != 505 || o.blockCount == 0) return false;
  if (o.loopStart >= o.loopEnd || o.loopEnd > o.blockCount) return false;
  if (kKdaHeader + (uint64_t)o.blockCount * o.blockBytes != fileSize) return false;
  return true;
}

// ---- WAV（16kHz・モノラル・16bit PCM の標準の 44 バイト見出しだけを受ける）
struct WavInfo { uint32_t sampleRate = 0, offset = 0, bytes = 0; };
inline bool parseWav(const uint8_t *d, size_t n, WavInfo &o) {
  if (n < 44 || memcmp(d, "RIFF", 4) != 0 || memcmp(d + 8, "WAVEfmt ", 8) != 0) return false;
  if (rd32(d + 16) != 16 || rd16(d + 20) != 1 || rd16(d + 22) != 1 || rd16(d + 34) != 16) return false;
  if (memcmp(d + 36, "data", 4) != 0) return false;
  uint32_t b = rd32(d + 40);
  if (44 + (uint64_t)b > n) return false;
  o.sampleRate = rd32(d + 24); o.offset = 44; o.bytes = b & ~1u;
  return true;
}

}  // namespace kd
