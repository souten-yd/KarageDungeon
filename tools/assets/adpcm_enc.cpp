// KDA1 の符号化・復号の道具（src/pure/Adpcm.h と同じ実装。Python の adpcm.py と bit 単位で一致することを test/run.sh が確かめる）。
//   adpcm_enc enc <in.raw(s16le mono)> <out.kda> <rate> <loopStartBlock> [pad]   （pad: 0 で最後のブロックまで埋める＝効果音。総サンプル数は本当の数）
//   adpcm_enc dec <in.kda> <out.raw>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>
#include "../../src/pure/Adpcm.h"
#include "../../src/pure/Formats.h"

static std::vector<uint8_t> slurp(const char *p) {
  std::vector<uint8_t> v;
  FILE *f = fopen(p, "rb");
  if (!f) return v;
  uint8_t buf[65536];
  size_t n;
  while ((n = fread(buf, 1, sizeof buf, f)) > 0) v.insert(v.end(), buf, buf + n);
  fclose(f);
  return v;
}
static void w32(std::vector<uint8_t> &o, uint32_t v) { for (int i = 0; i < 4; i++) o.push_back((v >> (8 * i)) & 255); }
static void w16(std::vector<uint8_t> &o, uint32_t v) { o.push_back(v & 255); o.push_back((v >> 8) & 255); }

int main(int argc, char **argv) {
  if (argc >= 6 && !strcmp(argv[1], "enc")) {
    auto raw = slurp(argv[2]);
    uint32_t rate = (uint32_t)atoi(argv[4]), loopStart = (uint32_t)atoi(argv[5]);
    size_t samples = raw.size() / 2;
    const size_t real = samples;
    bool pad = argc >= 7 && !strcmp(argv[6], "pad");
    if (pad && samples % 505) { raw.resize((samples + 505 - samples % 505) * 2, 0); samples = raw.size() / 2; }
    uint32_t blocks = (uint32_t)(samples / kd::adpcm::kSamplesPerBlock);   // 端数（505 未満）は捨てる（pad なら端数は無い）
    if (!blocks) { fprintf(stderr, "短すぎる\n"); return 2; }
    if (loopStart >= blocks) loopStart = 0;
    std::vector<uint8_t> out;
    out.insert(out.end(), {'K', 'D', 'A', '1'});
    w32(out, rate); w32(out, blocks); w16(out, 256); w16(out, 505); w32(out, loopStart); w32(out, blocks);
    w32(out, pad ? (uint32_t)real : blocks * 505); w32(out, 0);
    int index = 0;
    std::vector<int16_t> in(505);
    for (uint32_t b = 0; b < blocks; b++) {
      for (int i = 0; i < 505; i++) { const uint8_t *p = &raw[(size_t)(b * 505 + i) * 2]; in[i] = (int16_t)(p[0] | (p[1] << 8)); }
      uint8_t blk[256];
      kd::adpcm::encodeBlock(in.data(), blk, index);
      out.insert(out.end(), blk, blk + 256);
    }
    FILE *f = fopen(argv[3], "wb");
    if (!f) return 3;
    fwrite(out.data(), 1, out.size(), f);
    fclose(f);
    return 0;
  }
  if (argc >= 4 && !strcmp(argv[1], "dec")) {
    auto kda = slurp(argv[2]);
    kd::KdaInfo info;
    if (!kd::parseKda(kda.data(), kda.size(), kda.size(), info)) { fprintf(stderr, "KDA1 でない\n"); return 2; }
    FILE *f = fopen(argv[3], "wb");
    if (!f) return 3;
    int16_t pcm[505];
    for (uint32_t b = 0; b < info.blockCount; b++) {
      kd::adpcm::decodeBlock(&kda[kd::kKdaHeader + (size_t)b * 256], pcm);
      for (int i = 0; i < 505; i++) { fputc(pcm[i] & 255, f); fputc((pcm[i] >> 8) & 255, f); }
    }
    fclose(f);
    return 0;
  }
  fprintf(stderr, "usage: enc in.raw out.kda rate loopStart | dec in.kda out.raw\n");
  return 1;
}
