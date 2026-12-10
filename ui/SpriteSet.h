// キャラの絵の束の索引（job_<job>.idx）を読む。純粋な C++17（Arduino に依らない・host で試験できる）。形は docs/ASSETS.md 1 章。
// 絵は動作ごとの KDS1（job_<job>_idle|walk|attack.kds。縦並び）。ここは「今どのコマか・左右反転か」だけを答える。
// frame().index はその動作の kds の中のコマ番号。大きさと足もとは動作ごと（w(anim)・h(anim)・footY(anim)）。
//   SpriteSet ss; ss.parse(idxBytes, idxSize);
//   auto f = ss.frame(SpriteSet::Walk, dirIdx, t_ms);   // f.index = その動作の kds のコマ番号、f.flip = 左右反転して描く
//   描く位置: 足もと（コマの上端から ss.footY(anim) の行・x は中央）をマスの下端の中央へ合わせる
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

namespace kd {

class SpriteSet {
 public:
  enum Anim { Idle = 0, Walk = 1, Attack = 2, AnimCount = 3 };
  struct Frame { int index = 0; bool flip = false; };

  int w(int anim) const { return w_[anim]; }          // その動作の 1 コマの大きさ（kds の見出しと同じ）
  int h(int anim) const { return h_[anim]; }
  int footY(int anim) const { return foot_[anim]; }   // コマの上端から足もと（止まりの足の裏）の行。攻撃で踏み込むとこの下へはみ出る
  bool ok() const { return ok_; }

  bool parse(const uint8_t* d, size_t n) {
    ok_ = false;
    if (n < kHead + 3 * kRec + 3 * 5 * 2 || memcmp(d, "KDX1", 4) != 0) return false;
    if (d[4] != 3 || d[5] != 5) return false;
    const uint8_t* r = d + kHead;
    for (int a = 0; a < 3; a++, r += kRec) {
      count_[a] = r[0]; loop_[a] = r[1] != 0;
      w_[a] = rd16(r + 18); h_[a] = rd16(r + 20); foot_[a] = rd16(r + 22);
      if (count_[a] < 1 || count_[a] > 8 || w_[a] <= 0 || h_[a] <= 0) return false;
      total_[a] = 0;
      for (int i = 0; i < 8; i++) { ms_[a][i] = rd16(r + 2 + i * 2); if (i < count_[a]) total_[a] += ms_[a][i]; }
      if (total_[a] == 0) return false;
    }
    for (int i = 0; i < 15; i++) start_[i / 5][i % 5] = rd16(r + i * 2);
    ok_ = true;
    return true;
  }

  int frameCount(int anim) const { return count_[anim]; }
  int totalMs(int anim) const { return total_[anim]; }
  bool loops(int anim) const { return loop_[anim]; }

  // dir8 = core の dirIdx（Game.h の DIRS: 0=→ 1=↘ 2=↓ 3=↙ 4=← 5=↖ 6=↑ 7=↗）。t_ms = その動作を始めてからの時間。
  // 描く向きの対応（絵は s,se,e,ne,n の 5 方向だけ。↙・←・↖ は ↘・→・↗ の左右反転）はここ 1 か所。
  Frame frame(int anim, int dir8, uint32_t t_ms) const {
    static const uint8_t kStored[8] = {2, 1, 0, 1, 2, 3, 4, 3};   // 0:→=e 1:↘=se 2:↓=s 3:↙=se 4:←=e 5:↖=ne 6:↑=n 7:↗=ne
    static const bool kFlip[8] = {false, false, false, true, true, true, false, false};
    Frame f;
    if (!ok_ || anim < 0 || anim >= AnimCount) return f;
    int d = dir8 & 7;
    uint32_t t = t_ms;
    if (loop_[anim]) t %= (uint32_t)total_[anim];
    else if (t >= (uint32_t)total_[anim]) t = total_[anim] - 1;      // 最後のコマで止まる
    int k = 0;
    while (k < count_[anim] - 1 && t >= (uint32_t)ms_[anim][k]) { t -= ms_[anim][k]; k++; }
    f.index = start_[anim][kStored[d]] + k;
    f.flip = kFlip[d];
    return f;
  }

 private:
  static constexpr size_t kHead = 8, kRec = 24;
  static int rd16(const uint8_t* p) { return p[0] | (p[1] << 8); }
  bool ok_ = false;
  int w_[3] = {}, h_[3] = {}, foot_[3] = {};
  int count_[3] = {1, 1, 1};
  bool loop_[3] = {true, true, false};
  int total_[3] = {1, 1, 1};
  int ms_[3][8] = {};
  int start_[3][5] = {};
};

}  // namespace kd
