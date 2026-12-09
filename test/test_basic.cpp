// 基本: xpNeed・店の一覧（元の JS と一致）・セーブの往復と 2KB・町の売買・死亡/クリアの流れ
#include "Game.h"
#include "golden_common.h"
#include <cstring>
using namespace kd;

int main(int argc, char** argv) {
  auto recs = readRecs(argc > 1 ? argv[1] : "basic.txt");
  for (auto& l : recs[0].lines) {
    if (l.first == "xp") { auto v = ints(l.second); CHECK_EQ(Game::xpNeed((int)v[0]), (int)v[1], "xpNeed"); }
    else if (l.first == "shop") {
      std::istringstream is(l.second); int maxF; std::string id, list; is >> maxF >> id >> list;
      Game g; g.init(1, 1); g.step(Action::newGame(0)); g.save.maxFloor = maxF;
      int si = -1; for (int i = 0; i < 9; i++) if (id == TOWN_SHOPS[i].id) si = i;
      auto sl = g.shopList(si);
      std::string mine;
      for (size_t i = 0; i < sl.size(); i++) {
        if (i) mine += ",";
        if (sl[i].kind == ShopEntry::Item) mine += ITEMS[sl[i].ref].id;
        else if (sl[i].kind == ShopEntry::Summon) mine += SUMMONS[sl[i].ref].id;
        else mine += "eye_glasses";
      }
      CHECK_MSG(mine == list, "shop " + id + " " + std::to_string(maxF) + " " + mine + " vs " + list);
    }
  }
  // セーブの往復
  {
    Game g; g.init(5, 5); g.step(Action::newGame(3));
    Save& s = g.save;
    s.lv = 37; s.xp = 123; s.gold = 99999; s.hp = 123.456; s.stats.spd = 4.800000000000001;
    for (int i = 0; i < ITEM_COUNT; i++) { InvEntry e; e.item = i; e.n = 1 + i; s.inv.push_back(e); }
    s.mastery.push_back({3, 1.7}); s.summons.push_back({2, 7}); s.summons.push_back({0, 3});
    s.teleQueue.push_back({15, 4}); s.miniBossDefeated[30] = true; s.miniBossDefeated[90] = true;
    for (int f = 1; f <= 100; f += 3) s.floorsVisited[f] = true;
    s.maxFloor = 88; s.eyeOpen = true; s.cleared = true;
    s.equip[0] = 4; s.equip[2] = 36;
    auto bytes = serialize(s);
    CHECK(bytes.size() <= 2048); CHECK(bytes[0] == SAVE_VERSION);
    Save t;
    CHECK(deserialize(bytes, t));
    CHECK(serialize(t) == bytes);
    CHECK(t.lv == 37 && t.hp == 123.456 && t.stats.spd == 4.800000000000001 && t.summons.size() == 2 && t.summons[0].first == 2 && t.miniBossDefeated[90] && !t.miniBossDefeated[10]);
    CHECK(t.floorsVisited[4] && !t.floorsVisited[5] && t.maxFloor == 88 && t.equip[2] == 36 && t.equip[1] == -1);
    bytes[5] ^= 1; CHECK(!deserialize(bytes, t));
    Save big; for (int i = 0; i < 2000; i++) { InvEntry e; e.item = i % 20; e.n = 1; big.inv.push_back(e); }
    CHECK(serialize(big).size() <= 2048);
  }
  // 町の売買・宿屋
  {
    Game g; g.init(9, 9); g.step(Action::newGame(0));
    int ws = 0; for (int i = 0; i < 9; i++) if (!std::strcmp(TOWN_SHOPS[i].id, "weapon")) ws = i;
    int gold0 = g.save.gold;
    g.step(Action::buy(ws, 0));   // 鋼の剣 150G
    CHECK_EQ(g.save.gold, gold0 - 150, "buy sword");
    CHECK_EQ(g.save.equip[0], itemIndex("w_sword"), "equipped");
    g.step(Action::buy(ws, 1));   // 大剣 420G は金不足
    CHECK_EQ(g.save.gold, gold0 - 150, "poor");
    g.save.hp = 1;
    g.step(Action::inn());
    CHECK_EQ(g.save.gold, gold0 - 250, "inn");
    CHECK_EQ(g.save.hp, 120.0, "inn heal");
    int n0 = (int)g.save.inv.size(); (void)n0;
    g.step(Action::sell(0)); // 1 個売れば 1 個分（元の版は 3 個分の 90G だった）
    CHECK_EQ(g.save.gold, gold0 - 250 + 30, "sell");
  }
  // 死亡 -> 町へ
  {
    Game g; g.init(3, 3); g.step(Action::newGame(0)); g.step(Action::enterDungeon());
    CHECK(g.screen == Screen::Dungeon);
    g.dun.player.hp = 1; g.save.hp = 1;
    {
      Player& p = g.dun.player; Enemy& e = g.dun.enemies[0];
      for (int d = 0; d < 8; d++) if (g.map.isFloor(p.tx + DIRS[d][0], p.ty + DIRS[d][1])) { e.tx = p.tx + DIRS[d][0]; e.ty = p.ty + DIRS[d][1]; break; }
      e.kind = EnemyKind::Chase; e.atk = 50; e.freezeT = 0;
      g.step(Action::attack());
    }
    CHECK(g.screen == Screen::GameOver);
    CHECK_EQ(g.save.gold, 0, "lost gold");
    g.step(Action::back());
    CHECK(g.screen == Screen::Town);
    CHECK(g.save.resBgmPending);
  }

  // ---- 元の不具合の修正（fixOriginalBugs）----
  auto setup = [](Game& g, int job, bool fix) {
    g.init(11, 22); g.fixOriginalBugs = fix; g.step(Action::newGame(job)); g.step(Action::enterDungeon());
    Player& p = g.dun.player;
    g.save.mp = p.mp = 500; g.save.hp = p.hp = 100000; g.save.stats.hp = 100000;
    // 敵をすべて遠ざけ、1 体だけ隣に置く（攻撃力 100・追いかける）
    for (auto& e : g.dun.enemies) { e.tx = 0; e.ty = 0; e.freezeT = 99; }
    Enemy& e = g.dun.enemies[0];
    for (int d = 0; d < 8; d += 2) if (g.map.isFloor(p.tx + DIRS[d][0], p.ty + DIRS[d][1])) { e.tx = p.tx + DIRS[d][0]; e.ty = p.ty + DIRS[d][1]; p.dirIdx = d; break; }
    e.kind = EnemyKind::Chase; e.atk = 100; e.freezeT = 0; e.hp = e.hpMax = 100000;
  };
  for (int fix = 0; fix <= 1; fix++) {
    // ① 神聖の盾: 次の敵ターンのダメージを 75% カット
    { Game g; setup(g, 1, fix); double hp0 = g.dun.player.hp; g.step(Action::skill(1)); double lost = hp0 - g.dun.player.hp;
      Game h; setup(h, 1, fix); double hp1 = h.dun.player.hp; h.step(Action::attack()); double lost2 = hp1 - h.dun.player.hp;
      if (fix) CHECK_MSG(lost < lost2 * 0.5, "guard works"); else CHECK_MSG(lost == lost2, "guard original no effect"); }
    // ② 無双乱舞: 2 ターン 2 マス移動
    { Game g; setup(g, 4, fix); g.step(Action::skill(1)); CHECK_EQ(g.dun.player.dashBonusT, fix ? 2 : 1, "dash turns"); }
    // ③ 売却: 1 個売れば 1 個分の価格
    { Game g; g.init(1, 1); g.fixOriginalBugs = fix; g.step(Action::newGame(0)); int gold0 = g.save.gold; g.step(Action::sell(0));
      CHECK_EQ(g.save.gold - gold0, fix ? 30 : 90, "sell price"); CHECK_EQ(g.save.inv[0].n, 2, "sell n"); }
    // ④ 獣の鱗
    { Game g; g.init(1, 1); g.fixOriginalBugs = fix; g.step(Action::newGame(0));
      InvEntry e; e.item = itemIndex("s_mat"); e.n = 1; g.save.inv.push_back(e); int idx = (int)g.save.inv.size() - 1;
      auto ev = g.step(Action::bagUse(idx)); bool toasted = false;
      for (auto& x : ev) if (x.type == Ev::Toast && x.s.find("使えない") != std::string::npos) toasted = true;
      CHECK_EQ((int)g.save.inv.size(), fix ? idx + 1 : idx, "scale kept"); CHECK_EQ(toasted, fix != 0, "scale toast"); }
    // ⑤ 閃光弾: 当たったときは外れ音・外れの弧を出さない
    { Game g; setup(g, 0, fix); g.save.equip[0] = itemIndex("w_flash");
      auto ev = g.step(Action::attack()); int swing = 0, arcHit = -1;
      for (auto& x : ev) { if (x.type == Ev::Sfx && x.s == "sfx_swing") swing++; if (x.type == Ev::Fx && x.a == (int)FxKind::Arc) arcHit = x.e; }
      CHECK_EQ(swing, fix ? 0 : 1, "flash swing"); CHECK_EQ(arcHit, fix ? 1 : 0, "flash arc"); }
  }
  return finish("test_basic");
}
