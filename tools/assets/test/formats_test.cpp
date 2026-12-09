// 見出しの読み取り・CRC32 の host 試験
#include <stdio.h>
#include <string.h>
#include <vector>
#include "../../../src/pure/Formats.h"
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("失敗: %s (%d)\n", #c, __LINE__); fails++; } } while (0)
int main() {
  CHECK(kd::crc32("123456789", 9) == 0xCBF43926u);   // zlib.crc32 と同じ
  uint32_t part = kd::crc32Update(kd::crc32("1234", 4), "56789", 5);
  CHECK(part == 0xCBF43926u);
  uint8_t kds[12 + 2 * 3 * 1 * 2] = {'K', 'D', 'S', '1', 2, 0, 3, 0, 1, 0, 0, 0};
  kd::KdsInfo ki;
  CHECK(kd::parseKds(kds, sizeof kds, ki) && ki.w == 2 && ki.h == 3 && ki.frames == 1);
  CHECK(!kd::parseKds(kds, sizeof kds - 1, ki));
  uint8_t kda[32 + 256 * 2] = {'K', 'D', 'A', '1', 0x80, 0x3E, 0, 0, 2, 0, 0, 0, 0, 1, 0xF9, 1, 1, 0, 0, 0, 2, 0, 0, 0, 0xF2, 3, 0, 0};
  kd::KdaInfo ka;
  CHECK(kd::parseKda(kda, sizeof kda, sizeof kda, ka) && ka.sampleRate == 16000 && ka.blockCount == 2 && ka.loopStart == 1);
  CHECK(!kd::parseKda(kda, sizeof kda, sizeof kda - 1, ka));
  uint8_t wav[44 + 4] = {'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 1, 0, 0x80, 0x3E, 0, 0, 0, 0x7D, 0, 0, 2, 0, 16, 0, 'd', 'a', 't', 'a', 4, 0, 0, 0};
  kd::WavInfo wi;
  CHECK(kd::parseWav(wav, sizeof wav, wi) && wi.bytes == 4 && wi.sampleRate == 16000);
  CHECK(!kd::parseWav(wav, sizeof wav - 1, wi));
  printf(fails ? "formats 不合格\n" : "formats 合格\n");
  return fails ? 1 : 0;
}
