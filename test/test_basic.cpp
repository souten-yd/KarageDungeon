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
    for (int f = 1; f <= 100; f += 3) s.floorsVisited[f] = true; s.maxFloor = 88; s.eyeOpen = true; s.cleared = true;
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
    g.step(Action::sell(0)); // p_hp_s 3個: 60*0.5*3 = 90（元の挙動）
    CHECK_EQ(g.save.gold, gold0 - 250 + 90, "sell");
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
  return finish("test_basic");
}
