// 召喚獣の動きの修正（fixOriginalBugs）と、連れて行く召喚獣・保存の版 2
#include "Game.h"
#include "golden_common.h"
using namespace kd;

static uint16_t checksum(const uint8_t* d, size_t n) { uint32_t a = 1, b = 0; for (size_t i = 0; i < n; i++) { a = (a + d[i]) % 65521; b = (b + a) % 65521; } return (uint16_t)((b << 8) ^ a ^ (b >> 8)); }

static Enemy mk(int x, int y, EnemyKind k = EnemyKind::Chase) {
  Enemy e; e.uid = 9000 + x; e.defIdx = enemyIndex("slime"); e.id = "slime"; e.name = "slime"; e.tx = x; e.ty = y; e.r = 13;
  e.hp = e.hpMax = 1000000; e.atk = 5; e.def = 0; e.kind = k; e.freezeT = 99; e.xp = 0;
  return e;
}
// 一直線の廊下（y=10, x=3..30）。主人公 (10,10)・召喚獣 sidx を (11,10)
static void corridor(Game& g, bool fix, int job, int sidx) {
  g.init(5, 5); g.fixOriginalBugs = fix; g.step(Action::newGame(job)); g.debugEnterFloor(1);
  g.map.clearGrid();
  for (int x = 3; x <= 30; x++) g.map.grid[10][x] = T_FLOOR;
  g.dun.traps.clear(); g.dun.chests.clear(); g.dun.drops.clear(); g.dun.enemies.clear();
  Player& p = g.dun.player; p.tx = 10; p.ty = 10; p.hp = g.save.hp = 1e9; g.save.stats.hp = 1e9;
  p.hasSummon = true; SummonUnit& s = p.summon; s = SummonUnit();
  s.idx = sidx; s.stage = 1; s.tx = 11; s.ty = 10; s.hp = s.hpMax = 40; s.atk = 8; s.ai = SUMMONS[sidx].ai;
  g.save.summons.clear(); g.save.summons.push_back({sidx, 1});
  g.map.entry = {3, 10}; g.map.upstairs = {true, 3, 10};
}
static bool has(const std::vector<Event>& ev, Ev t) { for (auto& e : ev) if (e.type == t) return true; return false; }

int main() {
  for (int fix = 0; fix <= 1; fix++) {
    std::string f = fix ? "fix " : "orig ";
    // 1. 雷鳥: 2 マス動く・1 歩目で隣に着いたら攻撃
    { Game g; corridor(g, fix, 3, 3); g.dun.enemies.push_back(mk(14, 10)); g.step(Action::wait());
      CHECK_EQ(g.dun.player.summon.tx, fix ? 13 : 12, f + "dash 2 steps");
      CHECK_EQ(g.dun.enemies[0].hp, g.dun.enemies[0].hpMax, f + "dash no attack after step 2"); }
    { Game g; corridor(g, fix, 3, 3); g.dun.enemies.push_back(mk(13, 10)); auto ev = g.step(Action::wait());
      CHECK_EQ(g.dun.player.summon.tx, 12, f + "dash adjacent");
      CHECK_EQ(g.dun.enemies[0].hp < g.dun.enemies[0].hpMax, fix != 0, f + "dash attacks after step 1");
      CHECK_EQ(has(ev, Ev::SummonAttacked), fix != 0, f + "event attacked"); }
    // 2. 鉄亀: 叩いた敵を 1 マス押し戻す
    { Game g; corridor(g, fix, 3, 2); g.dun.enemies.push_back(mk(12, 10)); auto ev = g.step(Action::wait());
      CHECK_EQ(g.dun.enemies[0].tx, fix ? 13 : 12, f + "push back");
      CHECK_EQ(has(ev, Ev::EnemyMoved), fix != 0, f + "push event"); }
    { Game g; corridor(g, fix, 3, 2); g.map.grid[10][13] = T_WALL; g.dun.enemies.push_back(mk(12, 10)); g.step(Action::wait());
      CHECK_EQ(g.dun.enemies[0].tx, 12, f + "no push into wall"); }
    { Game g; corridor(g, fix, 3, 2); g.dun.enemies.push_back(mk(12, 10, EnemyKind::Boss)); g.step(Action::wait());
      CHECK_EQ(g.dun.enemies[0].tx, 12, f + "boss not pushed"); }
    // 3. 敵は主人公がとなりにいなければ召喚獣を殴る
    { Game g; corridor(g, fix, 3, 2); Enemy e = mk(12, 10); e.freezeT = 0; g.dun.enemies.push_back(e);
      double ph = g.dun.player.hp; auto ev = g.step(Action::wait());
      CHECK_EQ(g.dun.player.summon.hp < 40, fix != 0, f + "summon hit");
      CHECK_EQ(has(ev, Ev::SummonHit), fix != 0, f + "hit event"); CHECK(g.dun.player.hp >= ph - 1e-9 || !fix); }
    { Game g; corridor(g, fix, 3, 2); Enemy e = mk(11, 9); e.freezeT = 0; g.dun.enemies.push_back(e);
      double ph = g.dun.player.hp; g.step(Action::wait());
      CHECK(g.dun.player.hp < ph); CHECK_EQ(g.dun.player.summon.hp, 40.0, f + "player first"); }
    { Game g; corridor(g, fix, 3, 2); g.dun.player.summon.hp = 1; Enemy e = mk(12, 10); e.freezeT = 0; e.atk = 50; g.dun.enemies.push_back(e);
      auto ev = g.step(Action::wait());
      CHECK_EQ(g.dun.player.hasSummon, !fix, f + "summon dies"); CHECK_EQ(has(ev, Ev::SummonGone), fix != 0, f + "gone event"); }
    // 4. 連れて行く召喚獣
    { Game g; g.init(7, 7); g.fixOriginalBugs = fix; g.step(Action::newGame(3));
      g.save.summons.clear(); g.save.summons.push_back({0, 1}); g.save.summons.push_back({3, 4});
      g.step(Action::pickSummon(1)); CHECK_EQ(g.save.carrySummon, -1, f + "not owned ignored");
      g.step(Action::pickSummon(3)); CHECK_EQ(g.save.carrySummon, 3, f + "picked");
      g.step(Action::enterDungeon()); g.dun.player.mp = 1000;
      g.step(Action::skill(0));
      CHECK(g.dun.player.hasSummon);
      CHECK_EQ(g.dun.player.summon.idx, fix ? 3 : 0, f + "summoned");
      CHECK_EQ(g.dun.player.summon.stage, fix ? 4 : 1, f + "stage"); }
  }
  // 保存: 版 2 の往復・版 1 の読み込み・2KB
  {
    Save s; s.carrySummon = 3; s.summons.push_back({3, 2}); s.lv = 5;
    auto b2 = serialize(s);
    CHECK(b2[0] == 2 && b2.size() <= 2048);
    Save t; CHECK(deserialize(b2, t)); CHECK_EQ(t.carrySummon, 3, "v2 carry");
    // 版 1 を作る（carry の 1 byte を除き、版を 1 にして検査値を付け直す）
    std::vector<uint8_t> b1(b2.begin(), b2.end() - 3);
    b1[0] = 1;
    uint16_t c = checksum(b1.data(), b1.size()); b1.push_back(c & 0xFF); b1.push_back(c >> 8);
    Save u; u.carrySummon = 4; CHECK(deserialize(b1, u)); CHECK_EQ(u.carrySummon, -1, "v1 migrates"); CHECK(u.lv == 5 && u.summons.size() == 1);
    CHECK(serialize(u)[0] == 2);
  }
  return finish("test_summon");
}
