// 画面向けの問い合わせ（core/Query.h）が、実際の Action の動きと矛盾しないことを確かめる。
#include "Game.h"
#include "Query.h"
#include "golden_common.h"
#include <algorithm>
using namespace kd;

static bool contains(const std::vector<Pt>& v, int x, int y) { for (auto& p : v) if (p.x == x && p.y == y) return true; return false; }

// 1 階を作り、広い部屋の中央へプレイヤーを置く。敵・罠・宝箱・落とし物は消す。
static void prep(Game& g, int job, int seed, int floor) {
  g.init(seed, (uint32_t)seed * 7 + 1);
  g.step(Action::newGame(job));
  g.debugEnterFloor(floor);
  g.dun.traps.clear(); g.dun.chests.clear(); g.dun.drops.clear(); g.dun.enemies.clear();
  Player& p = g.dun.player;
  for (auto& r : g.map.rooms) {
    if ((r.cx == g.map.entry.x && r.cy == g.map.entry.y) || (r.cx == g.map.exit.x && r.cy == g.map.exit.y)) continue;
    if (g.map.gate.has && g.map.gate.x == r.cx && g.map.gate.y == r.cy) continue;
    if (g.map.savept.has && g.map.savept.x == r.cx && g.map.savept.y == r.cy) continue;
    if (r.w >= 5 && r.h >= 5) { p.tx = r.cx; p.ty = r.cy; break; }
  }
  g.save.hp = p.hp = 1e9; g.save.mp = p.mp = 1e6; g.save.stats.hp = 1e9;
}
static Enemy makeEnemy(const Game& g, int x, int y) {
  Enemy e; e.uid = 9999; e.defIdx = enemyIndex("slime"); e.id = "slime"; e.name = "slime"; e.tx = x; e.ty = y; e.r = 13;
  e.hp = e.hpMax = 1000000; e.atk = 1; e.def = 0; e.kind = EnemyKind::Chase; e.freezeT = 99; e.xp = 0; e.gold0 = e.gold1 = 0; (void)g;
  return e;
}
// 敵を (x,y) に 1 体だけ置き、行動 act を実行して（弾が飛ぶ分も待って）当たったかを返す
template <class F>
static bool hitAt(Game& g, int x, int y, int dir, F act) {
  Player& p = g.dun.player;
  g.dun.enemies.clear(); g.dun.enemies.push_back(makeEnemy(g, x, y));
  g.dun.pbullets.clear(); g.dun.ebullets.clear(); p.charging = false; p.dirIdx = dir; p.hp = g.save.hp = 1e9; p.mp = g.save.mp = 1e6;
  for (int i = 0; i < 3; i++) p.skillCd[i] = 0;
  act(g);
  for (int i = 0; i < 12 && g.screen == Screen::Dungeon; i++) g.step(Action::wait());
  for (auto& e : g.dun.enemies) if (e.uid == 9999) return e.hp < e.hpMax;
  return true;  // 倒れて消えた
}

static void testAttackTiles() {
  int trials = 0;
  for (int seed : {3, 8}) {
    for (int w = -1; w < WEAPON_END; w++) {
      Game g; prep(g, 0, seed, 1);
      g.save.equip[0] = w;
      Player& p = g.dun.player;
      int px = p.tx, py = p.ty;
      for (int dir = 0; dir < 8; dir++) {
        p.tx = px; p.ty = py; p.dirIdx = dir;
        g.dun.enemies.clear();
        Aim aim = attackTiles(g, dir);
        for (int y = py - 8; y <= py + 8; y++) for (int x = px - 8; x <= px + 8; x++) {
          if (!g.map.isFloor(x, y) || (x == px && y == py)) continue;
          p.tx = px; p.ty = py;
          bool want = contains(aim.tiles, x, y);
          bool got = hitAt(g, x, y, dir, [&](Game& gg) { gg.step(Action::attack()); if (aim.chargeOnly) gg.step(Action::attack()); });
          trials++;
          CHECK_MSG(got == want, "seed " + std::to_string(seed) + " weapon " + std::to_string(w) + " dir " + std::to_string(dir) + " tile " + std::to_string(x) + "," + std::to_string(y) + (want ? " (言ったのに当たらない)" : " (言っていないのに当たる)"));
        }
      }
    }
  }
  std::printf("attackTiles trials: %d\n", trials);
}

static void testSkillTiles() {
  int trials = 0;
  struct S { int job, i; };
  for (S s : {S{0, 0}, S{0, 2}, S{1, 0}, S{1, 2}, S{2, 0}, S{2, 1}, S{2, 2}, S{4, 0}, S{4, 2}, S{3, 2}}) {
    Game g; prep(g, s.job, 5, 1);
    g.save.equip[0] = -1;
    Player& p = g.dun.player;
    if (s.job == 3) { p.hasSummon = true; p.summon.idx = 0; p.summon.stage = 1; p.summon.tx = p.tx; p.summon.ty = p.ty; p.summon.hp = p.summon.hpMax = 100; p.summon.atk = 8; p.summon.ai = SummonAi::Wall; }
    int px = p.tx, py = p.ty;
    for (int dir = 0; dir < 8; dir++) {
      Aim aim = skillTiles(g, s.i, dir);
      for (int y = py - 4; y <= py + 4; y++) for (int x = px - 7; x <= px + 7; x++) {
        if (!g.map.isFloor(x, y) || (x == px && y == py)) continue;
        p.tx = px; p.ty = py;
        bool want = contains(aim.tiles, x, y);
        bool got = hitAt(g, x, y, dir, [&](Game& gg) { gg.step(Action::skill(s.i)); });
        trials++;
        CHECK_MSG(got == want, "job " + std::to_string(s.job) + " skill " + std::to_string(s.i) + " dir " + std::to_string(dir) + " tile " + std::to_string(x) + "," + std::to_string(y));
      }
    }
  }
  // 突進: 言った最後のマスまで動く
  for (int dir = 0; dir < 8; dir++) {
    Game g; prep(g, 0, 5, 1); Player& p = g.dun.player; int px = p.tx, py = p.ty;
    Aim aim = skillTiles(g, 1, dir);
    p.dirIdx = dir; g.step(Action::skill(1));
    int ex = px, ey = py; if (!aim.tiles.empty()) { ex = aim.tiles.back().x; ey = aim.tiles.back().y; }
    CHECK_MSG(p.tx == ex && p.ty == ey, "dash dir " + std::to_string(dir) + " from " + std::to_string(px) + "," + std::to_string(py) + " now " + std::to_string(p.tx) + "," + std::to_string(p.ty) + " want " + std::to_string(ex) + "," + std::to_string(ey) + " n=" + std::to_string(aim.tiles.size()));
  }
  // 突進（fixOriginalBugs）: 一直線の廊下で 1・2・3 マス先を順に調べる。元の挙動は 1・3・6 マス先
  for (int fix = 0; fix <= 1; fix++) for (int block = 0; block < 3; block++) {
    Game g; prep(g, 0, 5, 1); g.fixOriginalBugs = fix != 0; Player& p = g.dun.player;
    g.map.clearGrid();
    for (int x = 3; x <= 30; x++) g.map.grid[10][x] = T_FLOOR;
    p.tx = 10; p.ty = 10; p.dirIdx = 0; g.dun.enemies.clear();
    if (block == 1) g.map.grid[10][12] = T_WALL;                       // 2 マス先が壁
    if (block == 2) g.dun.enemies.push_back(makeEnemy(g, 12, 10));      // 2 マス先に敵
    Aim aim = skillTiles(g, 1, 0);
    int want = fix ? (block ? 11 : 13) : 16;   // 元の挙動は壁・敵を飛び越して 16
    CHECK_MSG(!aim.tiles.empty() && aim.tiles.back().x == want, "dash corridor tiles fix=" + std::to_string(fix) + " block=" + std::to_string(block));
    g.step(Action::skill(1));
    CHECK_MSG(p.tx == want && p.ty == 10, "dash corridor move fix=" + std::to_string(fix) + " block=" + std::to_string(block) + " x=" + std::to_string(p.tx));
  }
  for (int dir = 0; dir < 8; dir++) {
    Game g; prep(g, 0, 5, 1); g.fixOriginalBugs = false; Player& p = g.dun.player; int px = p.tx, py = p.ty;
    Aim aim = skillTiles(g, 1, dir);
    p.dirIdx = dir; g.step(Action::skill(1));
    CHECK(p.tx == (aim.tiles.empty() ? px : aim.tiles.back().x) && p.ty == (aim.tiles.empty() ? py : aim.tiles.back().y));
  }
  std::printf("skillTiles trials: %d\n", trials);
}

static void testMove() {
  int steps = 0;
  for (int floor : {1, 16}) for (int seed : {2, 4, 9}) {
    Game g; g.init(seed, 100 + seed); g.step(Action::newGame(0)); g.debugEnterFloor(floor);
    g.save.hp = g.dun.player.hp = 1e9; g.save.stats.hp = 1e9;
    Rng r((uint32_t)seed * 31);
    for (int i = 0; i < 300 && g.screen == Screen::Dungeon; i++) {
      if (g.choice == ChoiceKind::Stairs) { g.step(Action::stairsStay()); continue; }
      if (g.choice == ChoiceKind::Gate) { g.step(Action::gateCancel()); continue; }
      int dir = (int)(r.next() * 8);
      Neighbor nb = neighbor(g, dir);
      CHECK(nb.enemy == g.enemyAt(nb.tx, nb.ty));
      CHECK(attackTiles(g, dir).blocked == nb.diagBlocked);
      MoveOutcome o = moveOutcome(g, dir);
      uint32_t before = walkStopBefore(g, dir);
      if (o.kind == MoveKind::Wall || o.kind == MoveKind::Enemy) CHECK((before & STOP_DEADEND) != 0);
      int fl = g.dun.floor; int ox = g.dun.player.tx, oy = g.dun.player.ty;
      auto ev = g.step(Action::move(dir));
      steps++;
      bool teleported = g.dun.floor != fl;
      if (teleported || g.screen != Screen::Dungeon) continue;
      std::string tag = "floor " + std::to_string(floor) + " seed " + std::to_string(seed) + " step " + std::to_string(i);
      if (o.kind == MoveKind::Walk) CHECK_MSG(g.dun.player.tx == o.tx && g.dun.player.ty == o.ty, tag + " walk");
      else CHECK_MSG(g.dun.player.tx == ox && g.dun.player.ty == oy, tag + " blocked");
      if (o.kind == MoveKind::SecretWall) CHECK_MSG(g.dun.secretOpen, tag + " secret");
      bool bump = false; for (auto& e : ev) if (e.type == Ev::Bump) bump = true;
      CHECK_MSG(bump == (o.kind == MoveKind::Wall || o.kind == MoveKind::Enemy), tag + " bump");
    }
  }
  std::printf("move steps: %d\n", steps);
}

static void testContext() {
  { Game g; prep(g, 0, 3, 1); Player& p = g.dun.player;
    p.tx = g.map.exit.x; p.ty = g.map.exit.y;
    Context c = context(g); CHECK(c.onDownstairs && c.primary == ContextKind::DownStairs && !c.stairsBlocked);
    g.step(Action::wait()); CHECK(g.choice == ChoiceKind::Stairs);   // 「降り階段で待機」で板が出る
    g.step(Action::stairsStay());
    p.tx = g.map.entry.x; p.ty = g.map.entry.y;
    c = context(g); CHECK(c.onUpstairs && c.primary == ContextKind::GoUp);
    g.step(Action::wait()); CHECK(g.screen == Screen::Town); }
  { Game g; prep(g, 2, 3, 1); Context c = context(g); CHECK(c.flightReady);
    g.step(Action::flight()); CHECK(g.dun.player.flyT > 0); c = context(g); CHECK(!c.flightReady && c.flightCooldown > 0);
    Game h; prep(h, 0, 3, 1); CHECK(!context(h).flightReady); }
  { // 中ボス（10F）: 話す・ゲート・階段の封鎖
    Game g; g.init(5, 5); g.step(Action::newGame(0)); g.debugEnterFloor(10);
    const Enemy* mb = nullptr; for (auto& e : g.dun.enemies) if (e.mini) mb = &e;
    CHECK(mb != nullptr);
    if (mb) {
      Player& p = g.dun.player; int dx = 0, dy = 0, dir = -1;
      for (int d = 0; d < 8 && dir < 0; d += 2) if (g.map.isFloor(mb->tx - DIRS[d][0], mb->ty - DIRS[d][1])) { dir = d; dx = DIRS[d][0]; dy = DIRS[d][1]; }
      CHECK(dir >= 0);
      if (dir >= 0) {
        p.tx = mb->tx - dx; p.ty = mb->ty - dy; p.dirIdx = dir;
        for (auto& e : g.dun.enemies) if (!e.mini) e.freezeT = 99;
        Context c = context(g); CHECK(c.canTalk && c.primary == ContextKind::Talk);
        Aim a = attackTiles(g, dir); CHECK(a.talk && a.tiles.size() == 1);
        auto ev = g.step(Action::attack()); bool spoke = false; for (auto& e : ev) if (e.type == Ev::Speech) spoke = true;
        CHECK(spoke); CHECK(!context(g).canTalk);
      }
      p.tx = g.map.exit.x; p.ty = g.map.exit.y; CHECK(context(g).stairsBlocked);
      if (g.map.gate.has) { p.tx = g.map.gate.x; p.ty = g.map.gate.y; Context c = context(g); CHECK(c.onGate && c.gateBlocked && c.primary == ContextKind::Gate); }
      if (g.map.savept.has) { p.tx = g.map.savept.x; p.ty = g.map.savept.y; CHECK(context(g).primary == ContextKind::SavePoint); }
    }
  }
}

static void testWalkStop() {
  Game g; prep(g, 0, 6, 1); Player& p = g.dun.player;
  int x = p.tx, y = p.ty;
  CHECK(walkStopBefore(g, 0) == STOP_NONE);
  Chest c; c.tx = x + 1; c.ty = y; g.dun.chests.push_back(c);
  CHECK(walkStopBefore(g, 0) == STOP_CHEST);
  g.dun.chests.clear();
  Trap t; t.tx = x + 1; t.ty = y; g.dun.traps.push_back(t);
  CHECK(walkStopBefore(g, 0) == STOP_TRAP);
  g.dun.traps.clear();
  Drop d; d.tx = x + 1; d.ty = y; d.item = DROP_GOLD; d.amount = 5; g.dun.drops.push_back(d);
  CHECK(walkStopBefore(g, 0) == STOP_DROP);
  g.dun.drops.clear();
  g.map.grid[y][x + 1] = T_POISON; CHECK(walkStopBefore(g, 0) == STOP_HAZARD);
  g.map.grid[y][x + 1] = T_PIT; CHECK(walkStopBefore(g, 0) == STOP_HAZARD);
  g.map.grid[y][x + 1] = T_FLOOR;
  // 歩いた後: 落とし物を拾う・新しく見えた敵
  Drop d2; d2.tx = x + 1; d2.ty = y; d2.item = DROP_GOLD; d2.amount = 5; g.dun.drops.push_back(d2);
  auto before = visibleEnemies(g, 6);
  CHECK(before.empty());
  g.dun.enemies.push_back(makeEnemy(g, x + 7, y)); g.dun.enemies.back().uid = 4242;
  auto ev = g.step(Action::move(0));
  uint32_t r = walkStopAfter(g, ev, 6, before);
  CHECK((r & STOP_DROP) != 0 && (r & STOP_ENEMY) != 0);
  CHECK(walkStopAfter(g, std::vector<Event>(), 6, visibleEnemies(g, 6)) == STOP_NONE);
  Event dmg; dmg.type = Ev::DamagePlayer;
  CHECK((walkStopAfter(g, std::vector<Event>{dmg}, 6, visibleEnemies(g, 6)) & STOP_DAMAGED) != 0);
}

int main() {
  testAttackTiles();
  testSkillTiles();
  testMove();
  testContext();
  testWalkStop();
  return finish("test_query");
}
