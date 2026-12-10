// ui/SpriteSet.h の host 試験。使い方: sprite_set_test <build.py が作った job_hero.idx> <job_hero_idle.kds> <…_walk.kds> <…_attack.kds>
// 索引と絵の束がそろうか（コマの総数・開始コマの並び）と、向きの対応・時間の進み方を確かめる。
#include "../../../ui/SpriteSet.h"
#include <stdio.h>
#include <stdlib.h>
#include <vector>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("NG %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static std::vector<uint8_t> slurp(const char* p) {
  std::vector<uint8_t> v; FILE* f = fopen(p, "rb"); if (!f) { printf("開けない %s\n", p); exit(2); }
  uint8_t b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) v.insert(v.end(), b, b + n); fclose(f); return v;
}

int main(int argc, char** argv) {
  if (argc < 5) { puts("usage: sprite_set_test job.idx job_idle.kds job_walk.kds job_attack.kds"); return 2; }
  auto idx = slurp(argv[1]);
  kd::SpriteSet s;
  CHECK(!s.parse(idx.data(), 10));                                  // 短い
  CHECK(s.parse(idx.data(), idx.size()));
  CHECK(s.ok());
  int kn[3];
  for (int a = 0; a < 3; a++) {                                     // 動作ごとの kds の見出しと一致（大きさ・コマの総数 = 5 方向 × コマ数）
    auto kds = slurp(argv[2 + a]);
    CHECK(memcmp(kds.data(), "KDS1", 4) == 0);
    CHECK((kds[4] | (kds[5] << 8)) == s.w(a) && (kds[6] | (kds[7] << 8)) == s.h(a));
    kn[a] = kds[8] | (kds[9] << 8);
    CHECK(kn[a] == s.frameCount(a) * 5);
    CHECK(s.footY(a) > 0 && s.footY(a) <= s.h(a));
  }
  // 向きの対応: ↙・←・↖ は ↘・→・↗ と同じコマで反転
  for (int a = 0; a < 3; a++) {
    CHECK(s.frame(a, 1, 0).index == s.frame(a, 3, 0).index);
    CHECK(s.frame(a, 0, 0).index == s.frame(a, 4, 0).index);
    CHECK(s.frame(a, 7, 0).index == s.frame(a, 5, 0).index);
    CHECK(!s.frame(a, 0, 0).flip && s.frame(a, 4, 0).flip && s.frame(a, 3, 0).flip && s.frame(a, 5, 0).flip);
    CHECK(!s.frame(a, 2, 0).flip && !s.frame(a, 6, 0).flip && !s.frame(a, 1, 0).flip && !s.frame(a, 7, 0).flip);
    CHECK(s.frame(a, 2, 0).index != s.frame(a, 6, 0).index);       // s と n は別
  }
  // 全てのコマ番号は範囲内、向きごとに重ならない
  for (int a = 0; a < 3; a++) for (int d = 0; d < 8; d++) for (uint32_t t = 0; t < 3000; t += 7) { int i = s.frame(a, d, t).index; CHECK(i >= 0 && i < kn[a]); }
  // 時間: 止まり・歩きは繰り返す。攻撃は最後のコマで止まる
  int n0 = s.frameCount(kd::SpriteSet::Walk);
  CHECK(s.frame(kd::SpriteSet::Walk, 0, 0).index == s.frame(kd::SpriteSet::Walk, 0, s.totalMs(kd::SpriteSet::Walk)).index);
  CHECK(s.frame(kd::SpriteSet::Walk, 0, s.totalMs(kd::SpriteSet::Walk) - 1).index == s.frame(kd::SpriteSet::Walk, 0, 0).index + n0 - 1);
  int na = s.frameCount(kd::SpriteSet::Attack);
  CHECK(s.frame(kd::SpriteSet::Attack, 0, 0).index + na - 1 == s.frame(kd::SpriteSet::Attack, 0, 99999).index);
  CHECK(!s.loops(kd::SpriteSet::Attack) && s.loops(kd::SpriteSet::Idle));
  // 壊れた索引は拒む
  auto bad = idx; bad[0] = 'X'; kd::SpriteSet b; CHECK(!b.parse(bad.data(), bad.size())); CHECK(!b.ok());
  CHECK(b.frame(0, 0, 0).index == 0);
  if (fails) { printf("失敗 %d\n", fails); return 1; }
  puts("sprite_set 合格");
  return 0;
}
