// 台本の対戦: 元の JS が出した「同じ種・同じ Action の列」を C++ に与え、1 手ごとの状態が一致するか。
#include "Game.h"
#include "golden_common.h"
#include <charconv>
#include <cstring>
using namespace kd;

static std::string num(double v) {
  if (v == 0) return "0";
  char buf[64];
  auto r = std::to_chars(buf, buf + sizeof(buf), v);
  return std::string(buf, r.ptr);
}
static const char* chestType(ChestType t) { return t == ChestType::Normal ? "normal" : (t == ChestType::Trap ? "trap" : "mimic"); }
static std::string itemName(int item) { return item == DROP_GOLD ? "gold" : (item == DROP_EXP ? "exp" : ITEMS[item].id); }

static std::string snap(const Game& g) {
  const char* scr[] = {"title", "town", "dungeon", "gameover", "clear"};
  std::vector<std::string> t;
  const Save& S = g.save;
  t.push_back(scr[(int)g.screen]);
  t.push_back(num(S.hp)); t.push_back(num(S.mp)); t.push_back(num(S.gold)); t.push_back(num(S.xp)); t.push_back(num(S.lv)); t.push_back(num(S.maxFloor));
  for (int i = 0; i < 3; i++) t.push_back(S.equip[i] >= 0 ? ITEMS[S.equip[i]].id : "-");
  {
    std::string inv;
    for (size_t i = 0; i < S.inv.size(); i++) { if (i) inv += ","; inv += std::string(ITEMS[S.inv[i].item].id) + ":" + std::to_string(S.inv[i].n); }
    t.push_back(inv.empty() ? "-" : inv);
  }
  if (g.screen == Screen::Dungeon) {
    const DungeonState& D = g.dun; const Player& p = D.player;
    t.push_back(num(D.floor)); t.push_back(num(D.turn)); t.push_back(num(p.tx)); t.push_back(num(p.ty)); t.push_back(num(p.dirIdx));
    t.push_back(num(p.hp)); t.push_back(num(p.mp));
    t.push_back(num(p.skillCd[0]) + "," + num(p.skillCd[1]) + "," + num(p.skillCd[2]));
    t.push_back(num(p.guardT)); t.push_back(num(p.dashBonusT)); t.push_back(num(p.flyT)); t.push_back(num(p.flySkillCd)); t.push_back(p.charging ? "1" : "0");
    if (p.hasSummon) {
      const SummonUnit& s = p.summon;
      t.push_back(std::string(SUMMONS[s.idx].id) + "," + num(s.stage) + "," + num(s.tx) + "," + num(s.ty) + "," + num(s.hp) + "," + num(s.hpMax) + "," + num(s.atkBuffT) + "," + num(s.actT));
    } else t.push_back("-");
    std::string es = "E"; bool first = true;
    for (auto& e : D.enemies) {
      if (e.dead) continue;
      { if (!first) es += ";"; } first = false;
      es += std::string(e.id) + "," + num(e.tx) + "," + num(e.ty) + "," + num(e.hp) + "," + num(e.freezeT) + "," + num(e.fireCd) + "," + num(e.dirIdx) + "," +
            (e.mini ? (e.mbFight ? "fight" : "idle") : "-") + "," + (e.hasAtkCd ? num(e.atkCd) : "n") + "," + (e.chargeWarn.active ? "1" : "0");
    }
    t.push_back(es);
    std::string ds = "D"; first = true;
    for (auto& d : D.drops) { if (d.got) continue; { if (!first) ds += ";"; } first = false; ds += num(d.tx) + "," + num(d.ty) + "," + itemName(d.item) + "," + num(d.amount) + "," + num(d.n); }
    t.push_back(ds);
    std::string cs = "C"; first = true;
    for (auto& c : D.chests) { { if (!first) cs += ";"; } first = false; cs += num(c.tx) + "," + num(c.ty) + "," + (c.open ? "1" : "0") + "," + chestType(c.type); }
    t.push_back(cs);
    std::string bs = "B"; first = true;
    for (auto& b : D.ebullets) { { if (!first) bs += ";"; } first = false; bs += num(b.tx) + "," + num(b.ty) + "," + num(b.dx) + "," + num(b.dy) + "," + num(b.dmg); }
    t.push_back(bs);
    std::string ps = "P"; first = true;
    for (auto& b : D.pbullets) { { if (!first) ps += ";"; } first = false; ps += num(b.tx) + "," + num(b.ty) + "," + num(b.dx) + "," + num(b.dy) + "," + ITEMS[b.weapon].id + "," + num(b.dist) + "," + num(b.boom); }
    t.push_back(ps);
    std::string ts = "T"; first = true;
    for (auto& b : D.traps) { { if (!first) ts += ";"; } first = false; ts += num(b.tx) + "," + num(b.ty) + "," + (b.kind == TrapKind::Spike ? "spike" : "teleport") + "," + (b.armed ? "1" : "0"); }
    t.push_back(ts);
    t.push_back(D.bossDead ? "1" : "0"); t.push_back(D.secretOpen ? "1" : "0"); t.push_back(D.trapDoorLocked ? "1" : "0");
    t.push_back(g.choice == ChoiceKind::Stairs ? "1" : "0"); t.push_back(g.choice == ChoiceKind::Gate ? "1" : "0");
    t.push_back(D.bgm);
    long h = 0;
    for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) h = (h * 31 + g.map.grid[y][x] + 7) % 1000003;
    t.push_back("M" + std::to_string(h));
  }
  std::string out;
  for (size_t i = 0; i < t.size(); i++) { if (i) out += " "; out += t[i]; }
  return out;
}

int main(int argc, char** argv) {
  auto recs = readRecs(argc > 1 ? argv[1] : "replay.txt");
  long totalSteps = 0;
  for (auto& r : recs) {
    auto scn = ints(r.get("scn"));
    std::string scnLine = r.get("scn");
    std::istringstream is(scnLine);
    long long v[12]; double magicXp, mastery;
    for (int i = 0; i < 12; i++) is >> v[i];
    is >> magicXp >> mastery;
    int job = (int)v[0]; int32_t runSeed = (int32_t)v[1]; uint32_t playSeed = (uint32_t)v[2]; int floor = (int)v[3], lv = (int)v[4];
    int wI = (int)v[5], aI = (int)v[6], rI = (int)v[7], gold = (int)v[8], sumIdx = (int)v[9], sumStage = (int)v[10];
    int mbMask = (int)v[11];
    std::string tag = "replay " + r.head;
    static const char* WEAPON_IDS[] = {"w_sword","w_blade","w_axe","w_spear","w_bow","w_orb","w_staff","w_scythe","w_fang","w_holy","w_lancespear","w_pistol",
      "w_flash","w_grenade","w_lance","w_revolver","w_spiritbow","w_laser","w_wave","w_rocket","w_blackhole","w_thunderhammer","w_ratfang",
      "w_boneflute","w_forgehammer","w_flamefang","w_mirefang","w_frostblade","w_shadowblade","w_fallwing","w_praystaff"};
    static const char* ARMOR_IDS[] = {"a_leather","a_mail","a_boots","a_plate","a_wind","a_wing","a_shieldmail","a_ancient","a_pegasus","a_crown"};
    static const char* RING_IDS[] = {"r_atk","r_mag","r_def","r_spd"};

    Game g;
    g.fixHealSync = false; g.fixOriginalBugs = false;   // 元の JS と同じ挙動で比べる
    g.init(runSeed, playSeed);
    g.step(Action::newGame(job));
    {
      Save& s = g.save;
      const JobDef& j = JOBS[job];
      s.lv = lv; s.stats = j.base;
      for (int k = 1; k < lv; k++) { s.stats.hp += j.grow.hp; s.stats.mp += j.grow.mp; s.stats.atk += j.grow.atk; s.stats.mag += j.grow.mag; s.stats.def += j.grow.def; s.stats.spd += j.grow.spd; }
      s.equip[0] = wI >= 0 ? itemIndex(WEAPON_IDS[wI]) : -1;
      s.equip[1] = aI >= 0 ? itemIndex(ARMOR_IDS[aI]) : -1;
      s.equip[2] = rI >= 0 ? itemIndex(RING_IDS[rI]) : -1;
      s.gold = gold;
      s.inv.clear();
      s.inv.push_back({itemIndex("p_hp_s"), 3}); s.inv.push_back({itemIndex("p_mp"), 2}); s.inv.push_back({itemIndex("p_hp_l"), 2});
      s.summons.clear(); s.summons.push_back({sumIdx, sumStage});
      s.magicXp = magicXp;
      s.mastery.clear(); if (wI >= 0) s.mastery.push_back({s.equip[0], mastery});
      for (int f = 10; f < 100; f += 10) s.miniBossDefeated[f] = (mbMask >> (f / 10 - 1)) & 1;
      Derived d = g.derived(); s.hp = d.hpMax; s.mp = d.mpMax;
    }
    g.debugEnterFloor(floor);
    // 最初の状態
    std::vector<std::pair<std::string, std::string>> L = r.lines;
    size_t i = 0;
    int stepNo = 0;
    for (; i < L.size(); i++) {
      if (L[i].first == "snap0") { CHECK_MSG(snap(g) == L[i].second, tag + " snap0\n  C++: " + snap(g) + "\n  JS : " + L[i].second); i++; break; }
    }
    for (; i + 1 < L.size(); i++) {
      if (L[i].first != "act") continue;
      std::istringstream as(L[i].second);
      std::string kind; int a, dir;
      as >> kind >> a >> dir;
      const std::string expect = L[i + 1].first == "snap" ? L[i + 1].second : "";
      if (kind != "stairs" && kind != "gatecancel" && kind != "gate" && g.dun.player.dirIdx != dir && g.choice == ChoiceKind::None) g.step(Action::face(dir));
      if (kind == "move") g.step(Action::move(a));
      else if (kind == "attack") g.step(Action::attack());
      else if (kind == "skill") g.step(Action::skill(a));
      else if (kind == "wait") g.step(Action::wait());
      else if (kind == "quick") g.step(Action::quick(a));
      else if (kind == "flight") g.step(Action::flight());
      else if (kind == "face") g.step(Action::face(a));
      else if (kind == "bag") g.step(Action::bagUse(a));
      else if (kind == "stairs") g.step(a == 0 ? Action::stairsDescend() : Action::stairsStay());
      else if (kind == "gatecancel") g.step(Action::gateCancel());
      else if (kind == "gate") g.step(Action::gateSelect(a));
      stepNo++; totalSteps++;
      std::string mine = snap(g);
      CHECK_MSG(mine == expect, tag + " step " + std::to_string(stepNo) + " (" + kind + " " + std::to_string(a) + ")\n  C++: " + mine + "\n  JS : " + expect);
      if (mine != expect) break;  // 1 本につき最初のずれだけ報告
      i++;
    }
  }
  std::printf("replay: %zu scenarios, %ld steps\n", recs.size(), totalSteps);
  return finish("test_replay");
}
