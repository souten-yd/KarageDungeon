// ゲームの中身: 元の web/index.html のロジック（戦闘・敵 AI・スキル・フロア・町・死亡/クリア）の移植。
// 元の関数名を残してある（enterFloor / attackAction / useSkill / enemyAct ...）。
// 元の「時間でしか起きないこと」は 1 つの Action で最後まで進め、順番を Event の列で表す。
#include "Game.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace kd {

// ---------------------------------------------------------------- 乱数・基本
double Rng::next() {
  a += 0x6D2B79F5u;
  uint32_t t = (a ^ (a >> 15)) * (1u | a);
  t = (t + ((t ^ (t >> 7)) * (61u | t))) ^ t;
  return (double)(t ^ (t >> 14)) / 4294967296.0;
}
uint32_t mapSeed(int floor, int32_t seed) { return (uint32_t)((uint64_t)((int64_t)seed * 7349 + (int64_t)floor * 104729)); }
uint32_t floorRngSeed(int floor, int32_t runSeed) { return (uint32_t)((int32_t)runSeed ^ (int32_t)(uint32_t)((uint64_t)floor * 2654435761ULL)); }
double Save::masteryOf(int w) const { for (auto& m : mastery) if (m.first == w) return m.second; return 0; }
int Save::summonStage(int i) const { for (auto& m : summons) if (m.first == i) return m.second; return 0; }
void MapState::clearGrid() { for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) grid[y][x] = T_WALL; }
bool MapState::isWalkable(int x, int y) const {
  if (x < 0 || y < 0 || x >= MW || y >= MH) return false;
  uint8_t t = grid[y][x];
  return t == T_FLOOR || t == T_POISON || t == T_PIT;
}

namespace {
inline int ifl(double v) { return (int)std::floor(v); }
inline int sgn(int v) { return v > 0 ? 1 : (v < 0 ? -1 : 0); }
inline double pxOf(int t) { return (t + 0.5) * TILE; }
inline int cheb(int ax, int ay, int bx, int by) { return std::max(std::abs(ax - bx), std::abs(ay - by)); }
const ItemDef& IT(int i) { return ITEMS[i]; }
int slotOfCat(ItemCat c) { return c == ItemCat::Weapon ? 0 : (c == ItemCat::Armor ? 1 : 2); }
bool isMbBgm(const std::string& n) { return n.compare(0, 7, "bgm_mb_") == 0; }
const char* const QUICK_ID[3] = {"p_hp_s", "p_hp_l", "p_mp"};
}  // namespace

// ---------------------------------------------------------------- Impl
struct Game::Impl {
  Game& G;
  Save& S;
  DungeonState& D;
  MapState& M;
  Rng rng;                    // 戦闘の乱数（Math.random 相当）
  std::vector<Event> ev;
  bool pendingEnemy = false;  // プレイヤーの行動後、敵の行動がまだ済んでいない（ゲート選択で止まった時）
  bool summonPending = false;
  bool gateDone = false;      // _gateDone
  int nextUid = 1;
  int stepFlip = 0;

  explicit Impl(Game& g) : G(g), S(g.save), D(g.dun), M(g.map) {}

  // ---- 出来事の発行 ----
  Event& E(Ev t) { ev.emplace_back(); ev.back().type = t; return ev.back(); }
  void sfx(const char* n, float rate = 1.0f) { Event& e = E(Ev::Sfx); e.s = n; e.x = rate; }
  void voice(const std::string& n) { Event& e = E(Ev::Voice); e.s = n; }
  void bgm(const std::string& n, bool loop = true) { Event& e = E(Ev::Bgm); e.s = n; e.a = loop ? 1 : 0; }
  void bgmStop() { E(Ev::BgmStop); }
  void toast(const std::string& s) { Event& e = E(Ev::Toast); e.s = s; }
  void flt(double px, double py, const std::string& txt, uint32_t col, int size) {
    Event& e = E(Ev::Float); e.s = txt; e.x = (float)(px / TILE); e.y = (float)(py / TILE); e.col = col; e.a = size;
  }
  void fx(FxKind k, int tx, int ty, int d = 0, int e2 = 0, uint32_t col = 0) {
    Event& e = E(Ev::Fx); e.a = (int)k; e.b = tx; e.c = ty; e.d = d; e.e = e2; e.col = col;
  }
  void beam(int tx, int ty, double x1px, double y1px, int w, uint32_t col) {
    Event& e = E(Ev::Fx); e.a = (int)FxKind::Beam; e.b = tx; e.c = ty; e.x = (float)(x1px / TILE); e.y = (float)(y1px / TILE); e.d = w; e.col = col;
  }
  void shake(int n) { Event& e = E(Ev::Shake); e.a = n; }
  void screenFlash(float sec) { Event& e = E(Ev::ScreenFlash); e.x = sec; }
  void saveNow() { E(Ev::Save); }
  void bump() { E(Ev::Bump); }

  double R() { return rng.next(); }
  int rI(int n) { return (int)(R() * n); }

  // ---- 派生ステータス ----
  Derived dS() const { return G.derived(); }

  // ---- マップ判定 ----
  bool isFloor(int x, int y) const { return M.isFloor(x, y); }
  bool isWalkable(int x, int y) const { return M.isWalkable(x, y); }
  bool isPit(int x, int y) const { return x >= 0 && y >= 0 && x < MW && y < MH && M.grid[y][x] == T_PIT; }
  int flyLevel() {
    if (G.screen != Screen::Dungeon && !(D.floor > 0)) return 0;
    Player& p = D.player;
    int f = dS().flight;
    if (p.flyT > 0) return 2;
    return f;
  }
  bool isFlying() { return flyLevel() >= 1; }
  bool canCrossWater() { return flyLevel() >= 2; }
  bool pWalk(int x, int y) { return isWalkable(x, y) || (M.isWater(x, y) && canCrossWater()); }

  Enemy* enemyAt(int tx, int ty) {
    for (auto& e : D.enemies) if (!e.dead && e.tx == tx && e.ty == ty) return &e;
    return nullptr;
  }
  Enemy* enemyByUid(int uid) { for (auto& e : D.enemies) if (e.uid == uid) return &e; return nullptr; }
  bool canDiag(int ax, int ay, int bx, int by) { return isFloor(ax, ay) && isFloor(bx, by); }

  // ---- アイテム ----
  void addItem(int item, int n = 1) {
    bool found = false;
    for (auto& i : S.inv) if (i.item == item) { i.n += n; found = true; break; }
    if (!found) { InvEntry e; e.item = item; e.n = n; S.inv.push_back(e); }
    if (item >= 0) toast(std::string(IT(item).name) + " を入手");
  }
  void addItemEquip(const ChestItem& it) {
    int slot = slotOfCat(it.cat);
    int old = S.equip[slot];
    if (old >= 0) { InvEntry e; e.item = old; e.n = 1; S.inv.push_back(e); }
    S.equip[slot] = it.item;
    toast(std::string("装備: ") + IT(it.item).name);
    Event& e = E(Ev::Equipped); e.a = slot; e.b = it.item;
  }
  static int slotOfItem(int item) {
    if (item >= WEAPON_BEGIN && item < WEAPON_END) return 0;
    if (item >= ARMOR_BEGIN && item < ARMOR_END) return 1;
    if (item >= RING_BEGIN && item < RING_END) return 2;
    return -1;
  }
  bool equipFromBag(int invIdx) {
    if (invIdx < 0 || invIdx >= (int)S.inv.size()) return false;
    int item = S.inv[invIdx].item;
    int slot = slotOfItem(item);
    if (slot < 0) return false;
    int old = S.equip[slot];
    S.inv.erase(S.inv.begin() + invIdx);
    if (old >= 0) { InvEntry e; e.item = old; e.n = 1; S.inv.push_back(e); }
    S.equip[slot] = item;
    toast(std::string("装備: ") + IT(item).name);
    Event& e = E(Ev::Equipped); e.a = slot; e.b = item;
    return true;
  }
  ChestItem pickChestItem(int floor, Rng& r) {
    int tier = std::min(6, 1 + floor / 18);
    std::vector<int> w, a;
    for (int i = WEAPON_BEGIN; i < WEAPON_END; i++) if (IT(i).tier <= tier) w.push_back(i);
    for (int i = ARMOR_BEGIN; i < ARMOR_END; i++) if (IT(i).tier <= tier) a.push_back(i);
    double x = r.next();
    ChestItem c;
    if (x < 0.45) { c.cat = ItemCat::Weapon; c.item = w[ifl(r.next() * w.size())]; return c; }
    if (x < 0.75) { c.cat = ItemCat::Armor; c.item = a[ifl(r.next() * a.size())]; return c; }
    if (x < 0.90) { c.cat = ItemCat::Ring; c.item = RING_BEGIN + ifl(r.next() * (RING_END - RING_BEGIN)); return c; }
    c.cat = ItemCat::Weapon;
    c.item = std::min(WEAPON_END - WEAPON_BEGIN - 1, ifl(r.next() * (tier + 1)));
    return c;
  }

  // ---- 経験値 ----
  void healSync() {
    if (G.fixHealSync && G.screen == Screen::Dungeon) { D.player.hp = S.hp; D.player.mp = S.mp; }
  }
  void gainXp(int n) {
    S.xp += n;
    int lv = S.lv; bool changed = false;
    while (S.xp >= Game::xpNeed(lv)) {
      S.xp -= Game::xpNeed(lv); lv++; changed = true;
      const Stats& g = JOBS[S.job].grow;
      S.stats.hp += g.hp; S.stats.mp += g.mp; S.stats.atk += g.atk; S.stats.mag += g.mag; S.stats.def += g.def; S.stats.spd += g.spd;
    }
    if (changed) {
      S.lv = lv;
      Derived d = dS();
      S.hp = std::min(d.hpMax, S.hp + d.hpMax * 0.4);
      healSync();
      sfx("sfx_levelup");
      toast("レベルアップ! Lv." + std::to_string(lv));
      Event& e = E(Ev::LevelUp); e.a = lv;
    }
  }

  // ---- 敵の生成 ----
  Enemy spawnEnemy(int defIdx, int tx, int ty, int floor) {
    const EnemyDef& b = ENEMIES[defIdx];
    double scale = 1 + (floor - 1) * 0.045;
    double lvBonus = 1 + std::max(0, S.lv - 1) * 0.03;
    int hp = ifl(b.hp * scale * lvBonus);
    Enemy e;
    e.uid = nextUid++; e.defIdx = defIdx; e.id = b.id; e.name = b.name; e.tx = tx; e.ty = ty; e.r = b.r;
    e.hp = hp; e.hpMax = hp;
    e.atk = ifl(b.atk * (1 + (floor - 1) * 0.03));
    e.def = ifl(b.def * (1 + (floor - 1) * 0.02));
    e.spd = b.spd; e.xp = ifl(b.xp * (1 + (floor - 1) * 0.02));
    e.gold0 = b.gold0; e.gold1 = b.gold1; e.kind = b.kind; e.theme = b.theme; e.col = b.col; e.dirIdx = 4;
    e.fireCd = 2 + ifl(R() * 2);
    e.animT = R() * 6;
    e.flying = b.kind == EnemyKind::Flying; e.size = b.size;
    return e;
  }
  Enemy spawnMiniBoss(int floor, int tx, int ty) {
    const MiniBossDef& d = MBOSSES[floor / 10 - 1];
    double lvBonus = 1 + std::max(0, S.lv - 1) * 0.03;
    int hp = ifl(d.hp * lvBonus);
    Enemy e;
    e.uid = nextUid++; e.defIdx = -1; e.id = d.id; e.name = d.name; e.tx = tx; e.ty = ty; e.r = d.r;
    e.hp = hp; e.hpMax = hp; e.atk = ifl(d.atk * lvBonus); e.def = ifl(d.def * lvBonus);
    e.spd = d.spd; e.xp = ifl(d.xp * lvBonus); e.gold0 = d.gold0; e.gold1 = d.gold1;
    e.kind = EnemyKind::Boss; e.theme = std::min(9, (floor - 1) / 10); e.col = d.col; e.dirIdx = 4; e.fireCd = 2;
    e.animT = R() * 6; e.flying = false; e.size = 192;
    e.mini = true; e.mbFloor = floor; e.mbFight = false; e.atkCd = 2; e.hasAtkCd = true;
    return e;
  }
  Drop makeDrop(int tx, int ty, int floor, Rng& r) {
    double t = r.next();
    int id;
    if (t < 0.34) id = itemIndex("p_hp_s");
    else if (t < 0.50) id = itemIndex("p_mp");
    else if (t < 0.64) id = DROP_GOLD;
    else if (t < 0.80) id = DROP_EXP;
    else if (t < 0.90) id = itemIndex("s_mat");
    else if (t < 0.96) id = itemIndex("p_hp_l");
    else id = DROP_GOLD;
    Drop d; d.tx = tx; d.ty = ty; d.item = id; d.n = 1; d.amount = 0;
    if (id == DROP_GOLD) d.amount = 5 + ifl(r.next() * (8 + floor * 0.8));
    if (id == DROP_EXP) d.amount = 10 + ifl(r.next() * 15 + floor * 0.5);
    if (id == itemIndex("p_hp_s")) d.n = 1 + ifl(r.next() * 2);
    d.bob = r.next() * 6;
    return d;
  }
  static std::string themeBgmNameFor(int floor, Impl& I) {
    if (floor >= 100) return "bgm_boss";
    int t = std::min(9, (floor - 1) / 10);
    int v = I.rI(3);
    std::string s = "bgm_dun_0";
    s += (char)('0' + t); s += '_'; s += (char)('a' + v);
    return s;
  }
  std::string mbBgmName(int floor) {
    int b = floor / 10;
    if (b < 1 || b > 9) return std::string();
    return std::string("bgm_mb_0") + (char)('0' + b);
  }

  // ---- フロアへ入る ----
  void enterFloor(int floor, bool fromGate) {
    genMap(M, floor, G.runSeed);
    Rng frng(floorRngSeed(floor, G.runSeed));
    const ThemeDef& theme = themeOf(floor);
    std::vector<Enemy> enemies;
    std::vector<Drop> drops;
    bool isBossFloor = floor == 100;
    placeHazards(M, floor, frng);
    std::vector<Pt> cells;
    for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) if (isFloor(x, y)) cells.push_back({x, y});
    std::vector<uint8_t> occ(MW * MH, 0);
    auto occupy = [&](int x, int y) { occ[y * MW + x] = 1; };
    occupy(M.entry.x, M.entry.y); occupy(M.exit.x, M.exit.y);
    if (M.gate.has) occupy(M.gate.x, M.gate.y);
    if (M.savept.has) occupy(M.savept.x, M.savept.y);
    if (M.trapDoor.has) occupy(M.trapDoor.x, M.trapDoor.y);
    if (M.trapSwitch.has) occupy(M.trapSwitch.x, M.trapSwitch.y);
    if (M.hasSecret) { occupy(M.secretWall.x, M.secretWall.y); occupy(M.secretWall.ox, M.secretWall.oy); }
    auto cellPick = [&]() -> Pt { return cells[ifl(frng.next() * cells.size())]; };
    std::vector<Trap> traps;
    int nSpike = 2 + floor / 8;
    auto spikeCount = [&]() { int n = 0; for (auto& t : traps) if (t.kind == TrapKind::Spike) n++; return n; };
    for (int i = 0; i < nSpike * 3 && spikeCount() < nSpike; i++) {
      Pt c = cellPick();
      int d = std::abs(c.x - M.entry.x) + std::abs(c.y - M.entry.y);
      if (d < 4 || occ[c.y * MW + c.x]) continue;
      occupy(c.x, c.y);
      Trap t; t.tx = c.x; t.ty = c.y; t.kind = TrapKind::Spike; traps.push_back(t);
    }
    if (floor >= 5 && frng.next() < 0.7) {
      for (int i = 0; i < 400; i++) {
        Pt c = cellPick();
        int d = std::abs(c.x - M.entry.x) + std::abs(c.y - M.entry.y);
        if (d < 6 || occ[c.y * MW + c.x]) continue;
        occupy(c.x, c.y);
        Trap t; t.tx = c.x; t.ty = c.y; t.kind = TrapKind::Teleport; traps.push_back(t);
        break;
      }
    }
    std::vector<Chest> chests;
    int nCh = 2 + ifl(frng.next() * 2);
    for (int i = 0; i < nCh; i++) {
      Pt c = cellPick();
      int d = std::abs(c.x - M.entry.x) + std::abs(c.y - M.entry.y);
      if (d < 5 || occ[c.y * MW + c.x]) continue;
      occupy(c.x, c.y);
      double cr = frng.next();
      ChestType type = ChestType::Normal;
      if (cr < 0.01) type = ChestType::Mimic;
      else if (cr < 0.11) type = ChestType::Trap;
      Chest ch; ch.tx = c.x; ch.ty = c.y; ch.item = pickChestItem(floor, frng); ch.type = type;
      chests.push_back(ch);
    }
    if (M.hasTrapRoom && M.trapDoor.has) {
      const Room& r = M.trapRoom;
      std::vector<Pt> corners;
      Pt cs[4] = {{r.x, r.y}, {r.x + r.w - 1, r.y}, {r.x, r.y + r.h - 1}, {r.x + r.w - 1, r.y + r.h - 1}};
      for (auto& c : cs) if (isFloor(c.x, c.y) && !occ[c.y * MW + c.x]) corners.push_back(c);
      std::stable_sort(corners.begin(), corners.end(), [&](const Pt& a, const Pt& b) {
        int da = std::abs(a.x - M.trapDoor.x) + std::abs(a.y - M.trapDoor.y);
        int db = std::abs(b.x - M.trapDoor.x) + std::abs(b.y - M.trapDoor.y);
        return da > db;
      });
      for (int i = 0; i < std::min(2, (int)corners.size()); i++) {
        Pt c = corners[i];
        occupy(c.x, c.y);
        Chest ch; ch.tx = c.x; ch.ty = c.y; ch.item = pickChestItem(std::min(100, floor + 10), frng); ch.type = ChestType::Normal; ch.rich = true;
        chests.push_back(ch);
      }
      if (!corners.empty()) {
        Pt c = corners[0];
        Drop d; d.tx = c.x; d.ty = c.y; d.item = DROP_GOLD; d.n = 1; d.amount = 80 + ifl(frng.next() * 120) + floor * 5;
        drops.push_back(d);
      }
    }
    bool hasSecretLoot = false; std::vector<Drop> sDrops; Chest sChest;
    if (M.hasSecret) {
      const SecretWall& sw = M.secretWall;
      struct L { int item; int n; int amount; };
      int goldAmt = 100 + ifl(frng.next() * 100);
      L loots[3] = {{itemIndex("p_hp_l"), 1, 0}, {itemIndex("p_mp"), 2, 0}, {DROP_GOLD, 1, goldAmt}};
      for (int i = 0; i < 3; i++) {
        Pt cell = (i == 0) ? Pt{sw.ox, sw.oy} : Pt{sw.x, sw.y};
        Drop d; d.tx = cell.x; d.ty = cell.y; d.item = loots[i].item; d.n = loots[i].n; d.amount = loots[i].amount; d.bob = frng.next() * 6;
        sDrops.push_back(d);
      }
      Pt chCell = (frng.next() < 0.5) ? Pt{sw.ox, sw.oy} : Pt{sw.x, sw.y};
      sChest.tx = chCell.x; sChest.ty = chCell.y; sChest.item = pickChestItem(std::min(100, floor + 10), frng); sChest.type = ChestType::Normal; sChest.rich = true;
      hasSecretLoot = true;
    }
    int eCount = isBossFloor ? 6 : std::min(40, 10 + ifl(floor * 0.3));
    int placed = 0, tries = 0;
    while (placed < eCount && tries < 800) {
      tries++;
      Pt c = cellPick();
      int d = std::abs(c.x - M.entry.x) + std::abs(c.y - M.entry.y);
      if (d < 6 || occ[c.y * MW + c.x]) continue;
      occupy(c.x, c.y);
      int id = theme.enemies[ifl(frng.next() * theme.enemyCount)];
      enemies.push_back(spawnEnemy(id, c.x, c.y, floor));
      placed++;
    }
    auto findNear = [&](Pt& out) {
      for (int dy = -1; dy <= 1; dy++) {
        for (int dx = -1; dx <= 1; dx++) {
          int bx = M.exit.x + dx, by = M.exit.y + dy;
          if (isFloor(bx, by) && !occ[by * MW + bx]) { out = {bx, by}; return true; }
        }
      }
      return false;
    };
    if (isBossFloor) {
      Pt bt;
      if (!findNear(bt)) bt = M.entry;
      enemies.push_back(spawnEnemy(enemyIndex("boss_karaage"), bt.x, bt.y, floor));
    }
    if (floor % 10 == 0 && floor < 100 && !S.miniBossDefeated[floor]) {
      Pt mbt;
      if (!findNear(mbt)) mbt = M.entry;
      occupy(mbt.x, mbt.y);
      enemies.push_back(spawnMiniBoss(floor, mbt.x, mbt.y));
    }
    if (!S.teleQueue.empty()) {
      std::vector<TeleEntry> here, rest;
      for (auto& q : S.teleQueue) (q.floor == floor ? here : rest).push_back(q);
      if (!here.empty()) {
        S.teleQueue = rest;
        saveNow();
        toast("転移の紋から" + std::to_string(here.size()) + "体の敵が現れた!");
      }
      for (auto& q : here) {
        for (int t = 0; t < 200; t++) {
          Pt c = cellPick();
          int d = std::abs(c.x - M.entry.x) + std::abs(c.y - M.entry.y);
          if (d < 3 || occ[c.y * MW + c.x]) continue;
          occupy(c.x, c.y);
          enemies.push_back(spawnEnemy(q.enemy, c.x, c.y, floor));
          break;
        }
      }
    }
    int dCount = 12 + ifl(frng.next() * 8);
    for (int i = 0; i < dCount; i++) {
      Pt c = cellPick();
      int d = std::abs(c.x - M.entry.x) + std::abs(c.y - M.entry.y);
      if (d < 3) continue;
      drops.push_back(makeDrop(c.x, c.y, floor, frng));
    }
    D = DungeonState();
    D.floor = floor; D.theme = themeIndex(floor);
    D.enemies = enemies; D.drops = drops; D.chests = chests; D.traps = traps;
    D.hasSecretLoot = hasSecretLoot; D.secretDrops = sDrops; D.secretChest = sChest;
    makePlayer(M.entry.x, M.entry.y);
    pendingEnemy = false; summonPending = false; gateDone = false; stepFlip = 0;
    collectDrops();
    S.floorsVisited[floor] = true;
    if (floor > S.maxFloor) S.maxFloor = floor;
    if (floor % 10 == 0) toast(std::to_string(floor) + "F: セーブポイントとワープゲート");
    if (S.resBgmPending) { S.resBgmPending = false; D.bgm = "bgm_res"; }
    else D.bgm = themeBgmNameFor(floor, *this);
    { Event& e = E(Ev::FloorEntered); e.a = floor; e.b = fromGate ? 0 : 1; }
    bgm(D.bgm);
    if (!fromGate) sfx("sfx_stairs");
    toast(std::to_string(floor) + "F " + theme.name + " (ターン制)" + (floor > 1 ? " 待機=上へ" : ""));
    if (floor == 100) voice("voice_boss_in");
    for (auto& en : D.enemies) { Event& e = E(Ev::EnemySpawned); e.a = en.uid; e.b = en.defIdx; e.c = en.tx; e.d = en.ty; }
  }
  void makePlayer(int tx, int ty) {
    Player p; p.tx = tx; p.ty = ty; p.hp = S.hp; p.mp = S.mp; p.dirIdx = 0; p.faceX = 1;
    D.player = p;
  }

  // ---- 足元の収集 ----
  void collectDrops() {
    Player& p = D.player;
    for (size_t i = 0; i < D.drops.size(); i++) {
      Drop& dr = D.drops[i];
      if (dr.got || dr.tx != p.tx || dr.ty != p.ty) continue;
      dr.got = true;
      { Event& e = E(Ev::DropPicked); e.a = dr.item; e.b = dr.tx; e.c = dr.ty; e.d = dr.n; e.e = dr.amount; }
      if (dr.item == DROP_GOLD) {
        S.gold += dr.amount;
        sfx("sfx_pickup", 1.1f);
        flt(pxOf(p.tx), pxOf(p.ty) - 16, "+" + std::to_string(dr.amount) + "G", 0xFFD24A, 13);
      } else if (dr.item == DROP_EXP) {
        gainXp(dr.amount);
        sfx("sfx_pickup", 1.2f);
        flt(pxOf(p.tx), pxOf(p.ty) - 16, "+" + std::to_string(dr.amount) + "EXP", 0x7EC8FF, 13);
      } else {
        addItem(dr.item, dr.n);
        int tier = IT(dr.item).tier ? std::min(6, IT(dr.item).tier) : 1;
        sfx((std::string("sfx_pick_t") + std::to_string(tier)).c_str());
      }
    }
  }

  // ---- ダメージ計算 ----
  int calcMeleeDmg(double atk, double def) {
    return std::max(1, ifl(atk * (0.85 + R() * 0.3) - def * 0.5));
  }
  int weaponDmg(const ItemDef& w, const Derived& d, const Enemy& e, double mult = 1) {
    if (mult == 0) mult = 1;
    if (w.mag > w.atk) return std::max(1, ifl(d.mag * mult * 0.9 - e.def * 0.4));
    int m = calcMeleeDmg(d.atk, e.def);
    return std::max(1, ifl(m * mult));
  }

  void damageEnemy(Enemy& e, int dmg) {
    if (e.dead) return;
    if (e.mini && !e.mbFight) {
      mbTalk(e);
      flt(pxOf(e.tx), pxOf(e.ty) - e.r - 10, "挑発!", 0xFFD24A, 14);
      return;
    }
    e.hp -= dmg;
    { Event& v = E(Ev::DamageEnemy); v.a = e.uid; v.b = dmg; v.c = e.tx; v.d = e.ty; }
    flt(pxOf(e.tx), pxOf(e.ty) - e.r - 6, "-" + std::to_string(dmg), 0xFFD24A, 14);
    fx(FxKind::Hit, e.tx, e.ty);
    if (e.hp <= 0) killEnemy(e);
  }
  void killEnemy(Enemy& e) {
    e.dead = true;
    sfx("sfx_ehit", 0.9f);
    fx(FxKind::Death, e.tx, e.ty, 0, 0, e.col);
    { Event& v = E(Ev::EnemyDied); v.a = e.uid; v.c = e.tx; v.d = e.ty; }
    int g = e.gold0 + ifl(R() * (e.gold1 - e.gold0 + 1));
    pushDrop(e.tx, e.ty, DROP_GOLD, 1, g);
    pushDrop(e.tx, e.ty, DROP_EXP, 1, e.xp);
    if (R() < 0.12) pushDrop(e.tx, e.ty, itemIndex("p_hp_s"), 1, 0);
    if (e.defIdx >= 0 && ENEMIES[e.defIdx].mimic) {
      ChestItem item = pickChestItem(std::min(100, D.floor + 15), rng);
      addItemEquip(item);
      toast(std::string("ミミックを倒した! ") + IT(item.item).name + " を得た!");
      pushDrop(e.tx, e.ty, DROP_GOLD, 1, 100 + D.floor * 6);
    }
    if (e.mini) mbDefeated(e);
    gainXp(ifl(e.xp * 0.5));
    checkTrapRoomUnlock();
    if (std::strcmp(e.id, "boss_karaage") == 0) {
      D.bossDead = true; S.bossDown = true;
      sfx("sfx_boss"); voice("voice_boss_die"); shake(14);
    }
  }
  void pushDrop(int tx, int ty, int item, int n, int amount) {
    Drop d; d.tx = tx; d.ty = ty; d.item = item; d.n = n; d.amount = amount;
    D.drops.push_back(d);
    Event& e = E(Ev::DropSpawned); e.a = item; e.b = tx; e.c = ty;
  }

  void damagePlayer(double dmg) {
    Player& p = D.player;
    if (G.screen != Screen::Dungeon) return;
    if (p.guardT > 0) {
      dmg = std::max(1, ifl(dmg * 0.25));
      sfx("sfx_guard");
      fx(FxKind::Guard, p.tx, p.ty);
    }
    Derived d = dS();
    int real = std::max(1, ifl(dmg - d.def * 0.6));
    p.hp -= real;
    S.hp = p.hp;
    shake(6);
    sfx("sfx_ehit", 1.1f);
    flt(pxOf(p.tx), pxOf(p.ty) - 20, "-" + std::to_string(real), 0xFF5A5A, 16);
    fx(FxKind::Hit, p.tx, p.ty);
    { Event& v = E(Ev::DamagePlayer); v.a = real; }
    if (p.hp <= 0) { p.hp = 0; S.hp = 0; onDeath(); }
  }
  void onDeath() {
    bgmStop();
    sfx("sfx_death");
    S.gold = 0;
    S.equip[0] = S.equip[1] = S.equip[2] = -1;
    S.inv.clear();
    Derived d = dS();
    S.hp = d.hpMax; S.mp = d.mpMax;
    S.resBgmPending = true;
    saveNow();
    G.screen = Screen::GameOver;
    G.gameoverReason = "全ての装備・金・アイテムを失った…(レベルと解放した階は保持。HPは全回復)";
    { Event& e = E(Ev::Screen); e.a = (int)Screen::GameOver; }
    { Event& e = E(Ev::Gameover); e.s = G.gameoverReason; }
    voice("voice_grandma_die");
  }

  // ---- 中ボス ----
  void mbTalk(Enemy& e) {
    e.mbFight = true;
    D.miniBossFight = true;
    const MiniBossDef& def = MBOSSES[e.mbFloor / 10 - 1];
    { Event& v = E(Ev::Speech); v.s = def.open; v.s2 = def.name; v.x = 4.2f; }
    if (std::string(e.id) != "mb_nyx") voice(std::string("voice_mbv_open_") + e.id);   // ニクスは無言（声を作らない）
    sfx("sfx_boss");
    shake(10);
    screenFlash(0.18f);
    fx(FxKind::Burst, e.tx, e.ty, 26, 0, def.gender == 'm' ? 0xFF8A3A : 0xB8A0FF);
    D.warnings.erase(std::remove_if(D.warnings.begin(), D.warnings.end(), [&](const Warning& w) { return w.enemyUid == e.uid; }), D.warnings.end());
    std::string mbn = mbBgmName(D.floor);
    if (!mbn.empty() && D.bgm != mbn) { D.bgm = mbn; bgm(mbn); }
    toast(std::string(def.name) + " の出現!! (中ボス)");
  }
  void mbDefeated(Enemy& e) {
    const MiniBossDef& def = MBOSSES[e.mbFloor / 10 - 1];
    int floor = D.floor;
    S.miniBossDefeated[floor] = true;
    saveNow();
    D.miniBossFight = false;
    pushDrop(e.tx, e.ty, def.weaponItem, 1, 0);
    toast(std::string("専用武器「") + IT(def.weaponItem).name + "」を入手可能!");
    gateDone = false;
    if (isMbBgm(D.bgm) || D.bgm == "bgm_boss") { D.bgm = themeBgmNameFor(floor, *this); bgm(D.bgm); }
    shake(12);
    screenFlash(0.25f);
    sfx("sfx_boss", 0.9f);
    bool m = def.gender == 'm';
    const char* line;
    int pick = 0;
    if (floor == 90) line = def.die;
    else { int k = m ? 4 : 5; pick = rI(3); line = MBV_LINES[k][pick]; }
    { Event& v = E(Ev::Speech); v.s = line; v.s2 = def.name; v.x = 4.2f; }
    // 声の名は tools/voice/lines.json の key（台詞の束は 1 から数える）。ニクスは無言
    if (std::string(e.id) != "mb_nyx")
      voice(floor == 90 ? std::string("voice_mbv_die_") + e.id : std::string("voice_mbv_") + (m ? "m_" : "f_") + "die_" + std::to_string(pick + 1));
    toast(std::to_string(floor) + "F の中ボスを討伐! 階段とワープゲートが解放された。");
  }
  void mbStageCheck(Enemy& e) {
    double ratio = (double)e.hp / (double)e.hpMax;
    bool m = MBOSSES[e.mbFloor / 10 - 1].gender == 'm';
    if (!e.saidMid && ratio < 0.66) {
      e.saidMid = true;
      int pick = rI(3);
      const char* line = MBV_LINES[m ? 0 : 1][pick];
      { Event& v = E(Ev::Speech); v.s = line; v.s2 = e.name; v.x = 3.2f; }
      if (std::string(e.id) != "mb_nyx") voice(std::string("voice_mbv_") + (m ? "m_" : "f_") + "mid_" + std::to_string(pick + 1));
    }
    if (!e.saidLow && ratio < 0.33) {
      e.saidLow = true;
      int pick = rI(3);
      const char* line = MBV_LINES[m ? 2 : 3][pick];
      { Event& v = E(Ev::Speech); v.s = line; v.s2 = e.name; v.x = 3.2f; }
      if (std::string(e.id) != "mb_nyx") voice(std::string("voice_mbv_") + (m ? "m_" : "f_") + "low_" + std::to_string(pick + 1));
    }
  }

  // ---- ターンの終わり ----
  bool anyAlive() { return false; }
  void endPlayerTurn(bool isWait = false) {
    Player& p = D.player;
    D.turn++;
    p.mp = std::min(dS().mpMax, p.mp + 2);
    S.mp = p.mp;
    for (int i = 0; i < 3; i++) if (p.skillCd[i] > 0) p.skillCd[i]--;
    if (p.guardT > 0) p.guardT--;
    if (p.dashBonusT > 0) p.dashBonusT--;
    if (p.flySkillCd > 0) p.flySkillCd--;
    if (p.flyT > 0) { p.flyT--; if (p.flyT == 0) toast("飛翔の力が切れた…"); }
    if (p.hasSummon && p.summon.atkBuffT > 0) p.summon.atkBuffT--;
    pendingEnemy = true;
    if (G.screen == Screen::Dungeon) stepOnPoison();
    if (isWait && G.screen == Screen::Dungeon && M.upstairs.has && p.tx == M.upstairs.x && p.ty == M.upstairs.y) {
      goUpstairs();
      return;
    }
  }

  // ---- 敵フェーズ ----
  void runEnemyPhase() {
    pendingEnemy = false;
    if (G.screen != Screen::Dungeon) return;
    std::vector<int> q;
    for (auto& e : D.enemies) if (!e.dead) q.push_back(e.uid);
    for (int uid : q) {
      Enemy* e = enemyByUid(uid);
      if (e && !e->dead) enemyAct(*e);
      if (G.screen != Screen::Dungeon) break;
    }
    moveEbullets();
    movePbullets();
    D.enemies.erase(std::remove_if(D.enemies.begin(), D.enemies.end(), [](const Enemy& e) { return e.dead; }), D.enemies.end());
    D.drops.erase(std::remove_if(D.drops.begin(), D.drops.end(), [](const Drop& d) { return d.got; }), D.drops.end());
    {
      std::vector<Warning> keep;
      for (auto& w : D.warnings) {
        Enemy* e = enemyByUid(w.enemyUid);
        if (!w.enemyUid || (e && !e->dead && e->chargeWarn.active)) keep.push_back(w);
      }
      D.warnings = keep;
    }
    summonPending = true;
    if (G.screen == Screen::Dungeon) checkStairsDescend();
    // 次のプレイヤーターンの頭で召喚獣が動く（元の updateDungeon）
    if (G.screen == Screen::Dungeon && summonPending) {
      summonPending = false;
      if (D.player.hasSummon) summonAct();
    }
  }

  void checkStairsDescend() {
    Player& p = D.player;
    if (p.tx == M.exit.x && p.ty == M.exit.y) {
      if (D.floor >= 100) { if (D.bossDead) doClear(); return; }
      if (D.floor % 10 == 0 && miniBossAlive()) {
        const Enemy* mb = nullptr;
        for (auto& e : D.enemies) if (e.mini && !e.dead) { mb = &e; break; }
        toast(std::string("階段は") + mb->name + "が塞いでいる…!");
        return;
      }
      openStairsChoice();
    }
  }
  bool miniBossAlive() const { for (auto& e : D.enemies) if (e.mini && !e.dead) return true; return false; }
  void openStairsChoice() {
    if (G.choice == ChoiceKind::Stairs) return;
    G.choice = ChoiceKind::Stairs;
    G.stairsFrom = D.floor;
    sfx("sfx_stairs", 0.8f);
    Event& e = E(Ev::Choice); e.a = (int)ChoiceKind::Stairs; e.b = D.floor;
  }
  void doClear() {
    G.screen = Screen::Clear;
    bgmStop();
    bgm("bgm_clear");
    voice("voice_clear");
    sfx("sfx_victory");
    S.cleared = true;
    if (S.equip[0] < 0 || !IT(S.equip[0]).legend) S.equip[0] = itemIndex("w_holy");
    if (S.equip[1] < 0 || !IT(S.equip[1]).legend) S.equip[1] = itemIndex("a_crown");
    saveNow();
    { Event& e = E(Ev::Screen); e.a = (int)Screen::Clear; }
    E(Ev::Cleared);
  }
  void nextFloor() {
    int nf = D.floor + 1;
    if (nf > 100) { G.screen = Screen::Clear; Event& e = E(Ev::Screen); e.a = (int)Screen::Clear; return; }
    enterFloor(nf, false);
  }
  void goUpstairs() {
    int f = D.floor;
    pendingEnemy = false;
    if (f <= 1) {
      G.screen = Screen::Town;
      bgm("bgm_town");
      sfx("sfx_stairs");
      toast("地上へ戻った。");
      { Event& e = E(Ev::Screen); e.a = (int)Screen::Town; }
      return;
    }
    enterFloor(f - 1, false);
    placeAtTopOfStairs();
    toast(std::to_string(f) + "F → " + std::to_string(f - 1) + "F (上り階段) 降り階段がある");
  }
  void placeAtTopOfStairs() {
    Player& p = D.player;
    int ex = M.exit.x, ey = M.exit.y;
    const int order[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    for (auto& d : order) {
      int x = ex + d[0], y = ey + d[1];
      if (!isFloor(x, y)) continue;
      if (enemyAt(x, y)) continue;
      if (M.gate.has && M.gate.x == x && M.gate.y == y) continue;
      if (M.savept.has && M.savept.x == x && M.savept.y == y) continue;
      bool blocked = false;
      for (auto& c : D.chests) if (!c.open && c.tx == x && c.ty == y) blocked = true;
      for (auto& t : D.traps) if (t.tx == x && t.ty == y) blocked = true;
      if (blocked) continue;
      if (x == p.tx && y == p.ty) return;
      { Event& e = E(Ev::PlayerMoved); e.b = p.tx; e.c = p.ty; e.d = x; e.e = y; }
      p.tx = x; p.ty = y;
      collectDrops();
      return;
    }
  }

  // ---- 移動 ----
  void setDir(int di) {
    D.player.dirIdx = di;
    if (DIRS[di][0] != 0) D.player.faceX = DIRS[di][0];
  }
  void cancelChargeMove() {
    Player& p = D.player;
    if (p.charging && !dS().chargeMove) { p.charging = false; toast("溜めが切れた"); }
  }
  void cancelChargeAlways() {
    Player& p = D.player;
    if (p.charging) { p.charging = false; toast("溜めが切れた"); }
  }
  void actMove(int di) {
    cancelChargeMove();
    setDir(di);
    tryMovePlayer(di);
  }
  void movedTo(int nx, int ny) {
    Player& p = D.player;
    Event& e = E(Ev::PlayerMoved); e.b = p.tx; e.c = p.ty; e.d = nx; e.e = ny;
    p.tx = nx; p.ty = ny;
  }
  void tryMovePlayer(int di) {
    Player& p = D.player;
    const int* v = DIRS[di];
    int nx = p.tx + v[0], ny = p.ty + v[1];
    bool diag = v[0] != 0 && v[1] != 0;
    if (diag && !(pWalk(p.tx + v[0], p.ty) && pWalk(p.tx, p.ty + v[1]))) {
      if (pWalk(nx, p.ty) && !enemyAt(nx, p.ty)) ny = p.ty;
      else if (pWalk(p.tx, ny) && !enemyAt(p.tx, ny)) nx = p.tx;
      else { setDir(di); bump(); return; }
    }
    if (M.hasSecret && !D.secretOpen && nx == M.secretWall.x && ny == M.secretWall.y && M.grid[ny][nx] == T_WALL) {
      openSecretRoom();
      setDir(di);
      return;
    }
    Enemy* e = enemyAt(nx, ny);
    if (!pWalk(nx, ny)) { setDir(di); bump(); return; }
    if (e) { setDir(di); bump(); return; }
    movedTo(nx, ny);
    setDir(di);
    stepFlip ^= 1;
    sfx(stepFlip ? "sfx_step2" : "sfx_step1", 0.9f);
    if (M.trapSwitch.has && !D.trapDoorLocked && p.tx == M.trapSwitch.x && p.ty == M.trapSwitch.y) lockTrapRoom();
    if (p.dashBonusT > 0) {
      int nx2 = p.tx + v[0], ny2 = p.ty + v[1];
      if (pWalk(nx2, ny2) && !enemyAt(nx2, ny2) && !(p.tx == nx2 && p.ty == ny2)) movedTo(nx2, ny2);
    }
    collectDrops();
    int hz = stepOnHazard();
    if (hz == 2) return;
    if (hz == 1) { endPlayerTurn(); return; }
    if (M.trapSwitch.has && D.trapDoorLocked) checkTrapRoomUnlock();
    if (p.tx == M.exit.x && p.ty == M.exit.y) {
      if (D.floor >= 100) {
        if (D.bossDead) { doClear(); return; }
        toast("先に魔王を倒せ!");
        endPlayerTurn();
        return;
      }
      endPlayerTurn();
      return;
    }
    for (size_t ci = 0; ci < D.chests.size(); ci++) {
      Chest& c = D.chests[ci];
      if (!c.open && c.tx == p.tx && c.ty == p.ty) {
        c.open = true;
        { Event& ce = E(Ev::ChestOpened); ce.a = (int)c.type; ce.b = c.tx; ce.c = c.ty; }
        if (c.type == ChestType::Mimic) {
          int sx = p.tx, sy = p.ty;
          const int around[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
          for (auto& d : around) {
            int nx2 = p.tx + d[0], ny2 = p.ty + d[1];
            if (isFloor(nx2, ny2) && !enemyAt(nx2, ny2)) { sx = nx2; sy = ny2; break; }
          }
          Enemy m = spawnEnemy(enemyIndex("mimic"), sx, sy, D.floor);
          D.enemies.push_back(m);
          { Event& se = E(Ev::EnemySpawned); se.a = m.uid; se.b = m.defIdx; se.c = sx; se.d = sy; }
          toast("宝箱が開いた——ミミックだ!!");
          sfx("sfx_boss", 1.0f);
          shake(8);
          endPlayerTurn();
          return;
        }
        if (c.type == ChestType::Trap) {
          int cx = c.tx, cy = c.ty;
          damagePlayer(8 + D.floor);
          toast("罠箱だった! 小判が散らばった…");
          sfx("sfx_ehit", 1.0f);
          shake(6);
          fx(FxKind::TileFlash, cx, cy, 0, 0, 0xFFD250);
          pushDrop(cx, cy, DROP_GOLD, 1, 20 + ifl(R() * 30));
          endPlayerTurn();
          return;
        }
        sfx("sfx_pickup", 0.9f);
        toast(std::string("宝箱: ") + IT(c.item.item).name + " を獲得!");
        ChestItem ci2 = c.item;
        addItemEquip(ci2);
        saveNow();
        endPlayerTurn();
        return;
      }
    }
    freeTileInteract();
    endPlayerTurn();
  }
  void freeTileInteract() {
    Player& p = D.player;
    if (M.savept.has && p.tx == M.savept.x && p.ty == M.savept.y) {
      saveNow();
      sfx("sfx_stairs");
      toast("セーブした。この階から再挑戦できる");
    }
    if (M.gate.has && p.tx == M.gate.x && p.ty == M.gate.y && G.choice != ChoiceKind::Gate && !gateDone) {
      if (!S.miniBossDefeated[D.floor]) {
        const Enemy* mb = nullptr;
        for (auto& e : D.enemies) if (e.mini && !e.dead) { mb = &e; break; }
        toast(std::string(mb ? mb->name : "中ボス") + " がワープゲートを塞いでいる…! 先に倒して。");
        bump();
      } else {
        gateDone = true;
        openGateMenu(false, true);
      }
    }
  }
  void openGateMenu(bool fromTown, bool withTown) {
    G.gate.fromTown = fromTown; G.gate.withTown = withTown; G.gate.floors = G.gateFloors();
    G.choice = ChoiceKind::Gate;
    sfx("sfx_warp");
    Event& e = E(Ev::Choice); e.a = (int)ChoiceKind::Gate;
  }

  // ---- ハザード・トラップ ----
  void tileFlashEv(int tx, int ty, uint32_t col) { fx(FxKind::TileFlash, tx, ty, 0, 0, col); }
  void tileChanged(int x, int y, int t) { Event& e = E(Ev::TileChanged); e.b = x; e.c = y; e.d = t; }
  int stepOnHazard() {
    Player& p = D.player;
    uint8_t t = M.grid[p.ty][p.tx];
    if (t == T_PIT) {
      if (isFlying()) return 0;
      Derived a = dS();
      int dmg = ifl(a.hpMax * 0.2) + D.floor;
      if (a.pitReduction) dmg = ifl(dmg * 0.5);
      M.grid[p.ty][p.tx] = T_FLOOR;
      D.pitScar.push_back({p.tx, p.ty});
      tileChanged(p.tx, p.ty, T_FLOOR);
      damagePlayer(dmg);
      flt(pxOf(p.tx), pxOf(p.ty) - 24, "穴に落ちた!", 0xC8A060, 14);
      shake(8);
      tileFlashEv(p.tx, p.ty, 0x462D14);
      sfx("sfx_ehit", 1.0f);
      return 1;
    }
    for (auto& tr : D.traps) {
      if (!tr.armed || tr.tx != p.tx || tr.ty != p.ty) continue;
      tr.armed = false;
      if (tr.kind == TrapKind::Spike) {
        if (isFlying()) continue;
        damagePlayer(ifl(12 + D.floor * 1.2));
        flt(pxOf(p.tx), pxOf(p.ty) - 24, "尖刺トラップ!", 0xFF8A5A, 14);
        shake(6);
        tileFlashEv(tr.tx, tr.ty, 0xFF6E32);
        sfx("sfx_ehit", 1.0f);
        return 1;
      } else {
        toast("転移の紋が光った…!");
        { Event& e = E(Ev::ScreenTele); e.x = 0.6f; }
        shake(6);
        sfx("sfx_boss", 0.7f);
        int target = std::min(100, D.floor + 1 + rI(5));
        enterFloor(target, false);
        checkTrapRoomUnlock();
        return 2;
      }
    }
    return 0;
  }
  void enemyStepHazard(Enemy& e) {
    if (e.dead) return;
    if (G.screen != Screen::Dungeon) return;
    if (M.grid[e.ty][e.tx] == T_PIT) {
      M.grid[e.ty][e.tx] = T_FLOOR;
      D.pitScar.push_back({e.tx, e.ty});
      tileChanged(e.tx, e.ty, T_FLOOR);
      int dmg = ifl(e.hpMax * 0.2) + D.floor;
      flt(pxOf(e.tx), pxOf(e.ty) - e.r - 6, "穴に落ちた!", 0xC8A060, 12);
      tileFlashEv(e.tx, e.ty, 0x462D14);
      sfx("sfx_ehit", 0.8f);
      damageEnemy(e, dmg);
      return;
    }
    for (auto& tr : D.traps) {
      if (!tr.armed || tr.tx != e.tx || tr.ty != e.ty) continue;
      tr.armed = false;
      if (tr.kind == TrapKind::Spike) {
        int dmg = std::max(1, ifl(12 + D.floor * 1.2) - e.def);
        flt(pxOf(e.tx), pxOf(e.ty) - e.r - 6, "尖刺トラップ!", 0xFF8A5A, 12);
        tileFlashEv(tr.tx, tr.ty, 0xFF6E32);
        sfx("sfx_ehit", 0.8f);
        damageEnemy(e, dmg);
      } else {
        int target = std::min(100, D.floor + 1 + rI(5));
        TeleEntry q; q.floor = target; q.enemy = e.defIdx;
        S.teleQueue.push_back(q);
        e.dead = true;
        { Event& v = E(Ev::EnemyDied); v.a = e.uid; v.c = e.tx; v.d = e.ty; v.b = 1; }
        toast(std::string(e.name) + "は転移の紋に吸い込まれて消えた…");
        tileFlashEv(tr.tx, tr.ty, 0xAA5AFF);
        { Event& v = E(Ev::ScreenTele); v.x = 0.6f; }
        sfx("sfx_warp", 0.8f);
        saveNow();
      }
      return;
    }
  }
  void stepOnPoison() {
    Player& p = D.player;
    if (G.screen != Screen::Dungeon) return;
    if (isFlying()) return;
    if (M.grid[p.ty][p.tx] != T_POISON) return;
    Derived a = dS();
    int dmg = ifl(2 + D.floor / 3.0);
    if (a.poisonReduction) { dmg = ifl(dmg * (1 - a.poisonReduction)); fx(FxKind::Guard, p.tx, p.ty); }
    damagePlayer(dmg);
    flt(pxOf(p.tx), pxOf(p.ty) - 24, "毒ガス!", 0x7EC850, 13);
  }
  void useFlightSkill() {
    Player& p = D.player;
    if (G.screen != Screen::Dungeon) return;
    if (S.job != 2) { toast("羽ばたく風は賢者の専用スキル"); return; }
    if (p.flySkillCd > 0) { toast("羽ばたく風は調整中(あと" + std::to_string(p.flySkillCd) + "ターン)"); return; }
    if (p.mp < 22) { toast("MPが足りない(22必要)"); return; }
    p.mp -= 22; S.mp = p.mp;
    p.flyT = 12; p.flySkillCd = 16;
    toast("羽ばたく風! (12ターン: 水面を渡れ・毒/穴無効)");
    sfx("sfx_fly");
    flt(pxOf(p.tx), pxOf(p.ty) - 24, "羽ばたく風!", 0xBFE8FF, 15);
  }
  void openSecretRoom() {
    const SecretWall sw = M.secretWall;
    M.grid[sw.y][sw.x] = T_FLOOR;
    M.grid[sw.oy][sw.ox] = T_FLOOR;
    D.secretOpen = true;
    tileChanged(sw.x, sw.y, T_FLOOR); tileChanged(sw.ox, sw.oy, T_FLOOR);
    shake(7);
    sfx("sfx_stairs");
    toast("壁が崩れた! 隠し部屋を発見した!");
    tileFlashEv(sw.x, sw.y, 0xFFF0B4);
    tileFlashEv(sw.ox, sw.oy, 0xFFF0B4);
    if (D.hasSecretLoot) {
      for (auto& l : D.secretDrops) { D.drops.push_back(l); Event& e = E(Ev::DropSpawned); e.a = l.item; e.b = l.tx; e.c = l.ty; }
      D.chests.push_back(D.secretChest);
      D.hasSecretLoot = false;
    }
    endPlayerTurn();
  }
  void lockTrapRoom() {
    if (!M.trapDoor.has || D.trapDoorLocked) return;
    D.trapDoorLocked = true;
    M.grid[M.trapDoor.y][M.trapDoor.x] = T_LOCKDOOR;
    tileChanged(M.trapDoor.x, M.trapDoor.y, T_LOCKDOOR);
    shake(12);
    sfx("sfx_boss", 1.1f);
    toast("ドォン!! トラップが発動した!");
    tileFlashEv(M.trapDoor.x, M.trapDoor.y, 0x7850C8);
    const Room r = M.trapRoom;
    int n = 5 + rI(4);
    const ThemeDef& th = THEMES[D.theme];
    int placed = 0, tries = 0;
    while (placed < n && tries < 200) {
      tries++;
      int x = r.x + rI(r.w);
      int y = r.y + rI(r.h);
      if (!isFloor(x, y)) continue;
      if (enemyAt(x, y)) continue;
      if (D.player.tx == x && D.player.ty == y) continue;
      int id = th.enemies[rI(th.enemyCount)];
      Enemy e = spawnEnemy(id, x, y, D.floor);
      e.trapRoomEnemy = true;
      D.enemies.push_back(e);
      D.trapEnemies++;
      placed++;
      Event& se = E(Ev::EnemySpawned); se.a = e.uid; se.b = e.defIdx; se.c = x; se.d = y;
    }
    toast("敵が " + std::to_string(placed) + " 体出現した! 全滅するか部屋を出て脱出!");
  }
  bool pInsideTrapRoom() {
    const Room& r = M.trapRoom; const Player& p = D.player;
    if (!M.hasTrapRoom) return false;
    return p.tx >= r.x && p.tx < r.x + r.w && p.ty >= r.y && p.ty < r.y + r.h;
  }
  void checkTrapRoomUnlock() {
    if (!M.trapDoor.has || !D.trapDoorLocked) return;
    if (!M.hasTrapRoom) return;
    bool alive = false;
    for (auto& e : D.enemies) if (!e.dead && e.trapRoomEnemy) { alive = true; break; }
    bool inRoom = pInsideTrapRoom();
    if (!alive || !inRoom) {
      D.trapDoorLocked = false;
      if (M.grid[M.trapDoor.y][M.trapDoor.x] == T_LOCKDOOR) M.grid[M.trapDoor.y][M.trapDoor.x] = T_FLOOR;
      tileChanged(M.trapDoor.x, M.trapDoor.y, M.grid[M.trapDoor.y][M.trapDoor.x]);
      toast("トラップ部屋のドアが開いた!");
      sfx("sfx_stairs", 0.9f);
    }
  }

  // ---- 敵の AI ----
  int dirTo(int x0, int y0, int x1, int y1) {
    int dx = x1 - x0, dy = y1 - y0;
    int best = 0, bd = 1000000000;
    for (int i = 0; i < 8; i++) {
      int d = std::abs(DIRS[i][0] - dx) + std::abs(DIRS[i][1] - dy);
      if (d < bd) { bd = d; best = i; }
    }
    return best;
  }
  bool hasLOS(int x0, int y0, int x1, int y1) {
    int x = x0, y = y0;
    while (x != x1 || y != y1) {
      int sx = sgn(x1 - x), sy = sgn(y1 - y);
      if (sx != 0 && sy != 0) { if (!isFloor(x + sx, y) || !isFloor(x, y + sy)) return false; }
      else if (sx != 0) { if (!isFloor(x + sx, y)) return false; }
      else { if (!isFloor(x, y + sy)) return false; }
      x += sx; y += sy;
    }
    return true;
  }
  // 敵・召喚獣共通の 1 歩。敵なら e != nullptr（ハザードも踏む）。召喚獣は tx,ty,dirIdx を直接渡す。
  bool stepTowardGeneric(int& etx, int& ety, int& edir, bool flying, bool mini, int tx, int ty) {
    int cands[8] = {0, 1, 2, 3, 4, 5, 6, 7};
    int key[8];
    for (int i = 0; i < 8; i++) key[i] = std::abs(DIRS[i][0] - (tx - etx)) + std::abs(DIRS[i][1] - (ty - ety));
    std::stable_sort(cands, cands + 8, [&](int a, int b) { return key[a] < key[b]; });
    for (int ci = 0; ci < 8; ci++) {
      int di = cands[ci];
      const int* v = DIRS[di];
      int nx = etx + v[0], ny = ety + v[1];
      if (nx == etx && ny == ety) continue;
      if (!isFloor(nx, ny) && !isPit(nx, ny)) continue;
      if (D.player.tx == nx && D.player.ty == ny) continue;
      if (mini && nx == M.exit.x && ny == M.exit.y) continue;
      if (enemyAt(nx, ny)) continue;
      bool diag = v[0] != 0 && v[1] != 0;
      if (diag && !flying && !canDiag(etx + v[0], ety, etx, ety + v[1])) continue;
      etx = nx; ety = ny; edir = di;
      return true;
    }
    return false;
  }
  void stepToward(Enemy& e, int tx, int ty, bool /*allowDiagCorner*/) {
    int fx0 = e.tx, fy0 = e.ty;
    if (stepTowardGeneric(e.tx, e.ty, e.dirIdx, e.flying, e.mini, tx, ty)) {
      Event& ev2 = E(Ev::EnemyMoved); ev2.a = e.uid; ev2.b = fx0; ev2.c = fy0; ev2.d = e.tx; ev2.e = e.ty;
      enemyStepHazard(e);
    }
  }
  void meleeEnemy(Enemy& e, double mult) {
    damagePlayer(e.atk * mult);
    fx(FxKind::Hit, D.player.tx, D.player.ty);
  }
  void executeCharge(Enemy& e) {
    Player& p = D.player;
    ChargeWarn w = e.chargeWarn;
    e.chargeWarn = ChargeWarn();
    D.warnings.erase(std::remove_if(D.warnings.begin(), D.warnings.end(), [&](const Warning& q) { return q.enemyUid == e.uid; }), D.warnings.end());
    bool hit = false;
    int fx0 = e.tx, fy0 = e.ty;
    for (auto& c : w.path) {
      if (!isFloor(c.x, c.y) && M.grid[c.y][c.x] != T_PIT) break;
      if (enemyAt(c.x, c.y) && !(p.tx == c.x && p.ty == c.y)) break;
      if (p.tx == c.x && p.ty == c.y) { hit = true; break; }
      e.tx = c.x; e.ty = c.y;
    }
    if (e.tx != fx0 || e.ty != fy0) { Event& v = E(Ev::EnemyMoved); v.a = e.uid; v.b = fx0; v.c = fy0; v.d = e.tx; v.e = e.ty; }
    enemyStepHazard(e);
    if (hit) { meleeEnemy(e, 1.4); shake(8); }
    else sfx("sfx_swing", 0.8f);
  }
  void enemyAct(Enemy& e) {
    Player& p = D.player;
    if (e.dead) return;
    if (e.freezeT > 0) {
      e.freezeT--;
      flt(pxOf(e.tx), pxOf(e.ty) - e.r - 6, "凍結", 0xBFE8FF, 12);
      { Event& v = E(Ev::EnemyFrozen); v.a = e.uid; }
      return;
    }
    int dist = cheb(e.tx, e.ty, p.tx, p.ty);
    e.dirIdx = dirTo(e.tx, e.ty, p.tx, p.ty);
    if (e.mini) {
      if (!e.mbFight) return;
      mbStageCheck(e);
      if (G.fixOriginalBugs && p.hasSummon && dist > 1 && !e.chargeWarn.active && cheb(e.tx, e.ty, p.summon.tx, p.summon.ty) <= 1) { hitSummon(e, 1.2); return; }
      bossAct(e, dist);
      return;
    }
    if (e.kind == EnemyKind::Boss) {
      if (G.fixOriginalBugs && p.hasSummon && dist > 1 && !e.chargeWarn.active && cheb(e.tx, e.ty, p.summon.tx, p.summon.ty) <= 1) { hitSummon(e, 1.2); return; }
      bossAct(e, dist); return;
    }
    if (e.chargeWarn.active) { executeCharge(e); return; }
    if (G.fixOriginalBugs && p.hasSummon && dist > 1 && e.kind != EnemyKind::Shoot && cheb(e.tx, e.ty, p.summon.tx, p.summon.ty) <= 1) {
      hitSummon(e, e.kind == EnemyKind::Flying ? 1.1 : 1);
      return;
    }
    if (e.kind == EnemyKind::Chase) {
      if (dist <= 1) { meleeEnemy(e, 1); return; }
      stepToward(e, p.tx, p.ty, false);
    } else if (e.kind == EnemyKind::Flying) {
      if (dist <= 1) { meleeEnemy(e, 1.1); return; }
      if (dist <= 3) { if (R() < 0.4) stepToward(e, p.tx - 1, p.ty - 1, true); }
      else stepToward(e, p.tx, p.ty, true);
    } else if (e.kind == EnemyKind::Shoot) {
      e.fireCd--;
      if (e.fireCd <= 0 && dist <= 7 && dist >= 2 && hasLOS(e.tx, e.ty, p.tx, p.ty)) {
        e.fireCd = 3;
        const int* v = DIRS[e.dirIdx];
        EBullet b; b.tx = e.tx + v[0]; b.ty = e.ty + v[1]; b.dx = v[0]; b.dy = v[1]; b.dmg = e.atk; b.col = e.col;
        D.ebullets.push_back(b);
        { Event& be = E(Ev::BulletSpawned); be.a = 0; be.b = b.tx; be.c = b.ty; be.d = b.dx; be.e = b.dy; be.col = b.col; }
        sfx("sfx_skill", 1.3f);
        return;
      }
      if (dist < 3) stepToward(e, p.tx - 1, p.ty - 1, false);
      else if (dist > 6) stepToward(e, p.tx, p.ty, false);
      else if (R() < 0.5) stepToward(e, p.tx, p.ty, false);
    } else if (e.kind == EnemyKind::Charge) {
      if (dist <= 1) { meleeEnemy(e, 1); return; }
      if (dist <= 6 && R() < 0.45) {
        const int* v = DIRS[e.dirIdx];
        std::vector<Pt> path;
        for (int k = 1; k <= 4; k++) {
          int nx = e.tx + v[0] * k, ny = e.ty + v[1] * k;
          if (!isFloor(nx, ny) && !isPit(nx, ny)) break;
          path.push_back({nx, ny});
          if (nx == p.tx && ny == p.ty) break;
        }
        if (!path.empty()) {
          e.chargeWarn.active = true; e.chargeWarn.dx = v[0]; e.chargeWarn.dy = v[1]; e.chargeWarn.path = path;
          Warning w; w.enemyUid = e.uid; w.tx = e.tx; w.ty = e.ty; w.path = path; w.col = 0xFF9A2E;
          D.warnings.push_back(w);
          { Event& v2 = E(Ev::ChargeWarn); v2.a = e.uid; }
          sfx("sfx_boss", 1.1f);
          return;
        }
      }
      stepToward(e, p.tx, p.ty, false);
    }
  }
  void bossAct(Enemy& e, int dist) {
    Player& p = D.player;
    int phase = e.hp > e.hpMax * 0.5 ? 1 : 2;
    if (!e.hasAtkCd) { e.atkCd = 2; e.hasAtkCd = true; } else e.atkCd = e.atkCd - 1;
    if (e.chargeWarn.active) { executeCharge(e); return; }
    if (dist <= 1) { meleeEnemy(e, 1.2); return; }
    if (e.atkCd <= 0) {
      double pat = R();
      if (pat < 0.45) {
        e.atkCd = phase == 2 ? 2 : 3;
        for (int a = 0; a < 8; a++) {
          const int* v = DIRS[a];
          int nx = e.tx + v[0], ny = e.ty + v[1];
          if (isFloor(nx, ny) && !enemyAt(nx, ny)) {
            EBullet b; b.tx = nx; b.ty = ny; b.dx = v[0]; b.dy = v[1]; b.dmg = ifl(e.atk * 0.7); b.col = 0xFF9A2E;
            D.ebullets.push_back(b);
            Event& be = E(Ev::BulletSpawned); be.a = 0; be.b = nx; be.c = ny; be.d = v[0]; be.e = v[1]; be.col = b.col;
          }
        }
        sfx("sfx_boss");
      } else if (pat < 0.75) {
        e.atkCd = phase == 2 ? 2 : 3;
        const int* v = DIRS[e.dirIdx];
        std::vector<Pt> path;
        for (int k = 1; k <= 5; k++) {
          int nx = e.tx + v[0] * k, ny = e.ty + v[1] * k;
          if (!isFloor(nx, ny)) break;
          if (e.mini && nx == M.exit.x && ny == M.exit.y) break;
          path.push_back({nx, ny});
          if (nx == p.tx && ny == p.ty) break;
        }
        if (!path.empty()) {
          e.chargeWarn.active = true; e.chargeWarn.dx = v[0]; e.chargeWarn.dy = v[1]; e.chargeWarn.path = path;
          Warning w; w.enemyUid = e.uid; w.tx = e.tx; w.ty = e.ty; w.path = path; w.col = 0xFF5A5A;
          D.warnings.push_back(w);
          Event& v2 = E(Ev::ChargeWarn); v2.a = e.uid;
          sfx("sfx_boss", 0.8f);
        } else stepToward(e, p.tx, p.ty, false);
      } else {
        e.atkCd = phase == 2 ? 3 : 4;
        if (cheb(e.tx, e.ty, p.tx, p.ty) <= 2) damagePlayer(ifl(e.atk * 0.8));
        shake(8);
        sfx("sfx_boss", 1.2f);
        fx(FxKind::Holy, e.tx, e.ty, 1);
      }
    } else {
      stepToward(e, p.tx, p.ty, false);
    }
  }
  void moveEbullets() {
    Player& p = D.player;
    std::vector<EBullet> next;
    std::vector<EBullet> cur = D.ebullets;
    for (auto& b : cur) {
      int nx = b.tx + b.dx, ny = b.ty + b.dy;
      if (!isFloor(nx, ny)) { Event& v = E(Ev::BulletGone); v.a = 0; v.b = b.tx; v.c = b.ty; v.d = 0; continue; }
      if (p.tx == nx && p.ty == ny) {
        { Event& v = E(Ev::BulletGone); v.a = 0; v.b = nx; v.c = ny; v.d = 1; }
        damagePlayer(b.dmg);
        continue;
      }
      if (p.hasSummon && p.summon.tx == nx && p.summon.ty == ny) {
        p.summon.hp -= b.dmg;
        { Event& v = E(Ev::BulletGone); v.a = 0; v.b = nx; v.c = ny; v.d = 1; }
        continue;
      }
      if (enemyAt(nx, ny)) { Event& v = E(Ev::BulletGone); v.a = 0; v.b = nx; v.c = ny; v.d = 2; continue; }
      { Event& v = E(Ev::BulletMoved); v.a = 0; v.b = b.tx; v.c = b.ty; v.d = nx; v.e = ny; }
      b.tx = nx; b.ty = ny;
      next.push_back(b);
    }
    D.ebullets = next;
  }
  void bombExplosion(const PBullet& b) {
    int R_ = b.boom ? b.boom : 1;
    const ItemDef& w = IT(b.weapon);
    for (size_t i = 0; i < D.enemies.size(); i++) {
      Enemy& e = D.enemies[i];
      if (e.dead) continue;
      if (cheb(e.tx, e.ty, b.tx, b.ty) <= R_) {
        int dm = weaponDmg(w, dS(), e, b.mult ? b.mult : 1);
        damageEnemy(e, dm);
      }
    }
    if (b.pull) {
      for (auto& e : D.enemies) {
        if (e.dead) continue;
        int dc = cheb(e.tx, e.ty, b.tx, b.ty);
        if (dc <= R_ + 1 && dc > 0) {
          int di = dirTo(e.tx, e.ty, b.tx, b.ty);
          const int* v = DIRS[di];
          int nx = e.tx + v[0], ny = e.ty + v[1];
          if (isFloor(nx, ny) && !enemyAt(nx, ny) && !(D.player.tx == nx && D.player.ty == ny)) {
            Event& m = E(Ev::EnemyMoved); m.a = e.uid; m.b = e.tx; m.c = e.ty; m.d = nx; m.e = ny;
            e.tx = nx; e.ty = ny;
          }
        }
      }
    }
    shake(b.pull ? 12 : 9);
    sfx("sfx_ehit", 1.2f);
    fx(FxKind::Bomb, b.tx, b.ty, R_, b.pull ? 1 : 0, b.pull ? 0xC33BD4 : 0xFF9A4A);
    tileFlashEv(b.tx, b.ty, b.pull ? 0xA03CDC : 0xFF963C);
  }
  void movePbullets() {
    std::vector<PBullet> next;
    std::vector<PBullet> cur = D.pbullets;
    for (auto& b : cur) {
      int nx = b.tx + b.dx, ny = b.ty + b.dy;
      if (b.boom) {
        b.dist = b.dist + 1;
        if (!isFloor(nx, ny)) { { Event& v = E(Ev::BulletGone); v.a = 1; v.b = b.tx; v.c = b.ty; v.d = 3; } bombExplosion(b); continue; }
        { Event& v = E(Ev::BulletMoved); v.a = 1; v.b = b.tx; v.c = b.ty; v.d = nx; v.e = ny; }
        b.tx = nx; b.ty = ny;
        if (b.dist >= b.maxDist) { { Event& v = E(Ev::BulletGone); v.a = 1; v.b = nx; v.c = ny; v.d = 3; } bombExplosion(b); continue; }
        next.push_back(b);
        continue;
      }
      if (!isFloor(nx, ny)) { Event& v = E(Ev::BulletGone); v.a = 1; v.b = b.tx; v.c = b.ty; v.d = 0; continue; }
      Enemy* e = enemyAt(nx, ny);
      if (e) {
        { Event& v = E(Ev::BulletGone); v.a = 1; v.b = nx; v.c = ny; v.d = 1; }
        int dm = weaponDmg(IT(b.weapon), dS(), *e, b.mult ? b.mult : 1);
        damageEnemy(*e, dm);
        continue;
      }
      { Event& v = E(Ev::BulletMoved); v.a = 1; v.b = b.tx; v.c = b.ty; v.d = nx; v.e = ny; }
      b.tx = nx; b.ty = ny;
      next.push_back(b);
    }
    D.pbullets = next;
  }

  // ---- 召喚獣 ----
  void summonAct() {
    Player& p = D.player;
    SummonUnit& s = p.summon;
    s.animT++;
    if (cheb(s.tx, s.ty, p.tx, p.ty) > 2) {
      summonStep(s, p.tx, p.ty);
      if (G.fixOriginalBugs && s.ai == SummonAi::Dash) summonStep(s, p.tx, p.ty);  // 雷鳥は 2 マス動ける
      return;
    }
    Enemy* target = nullptr; int bd = 1000000000;
    for (auto& e : D.enemies) {
      if (e.dead) continue;
      if (e.mini && !e.mbFight) continue;
      int d = cheb(s.tx, s.ty, e.tx, e.ty);
      if (s.ai == SummonAi::Stalk) { if (e.hp > e.hpMax * 0.5 && d < bd) { bd = d; target = &e; } }
      else if (d < bd) { bd = d; target = &e; }
    }
    double atkPower = s.atk * (s.atkBuffT > 0 ? 1.5 : 1);
    if (target) {
      s.dirIdx = dirTo(s.tx, s.ty, target->tx, target->ty);
      if (s.ai == SummonAi::Melee || s.ai == SummonAi::Dash) {
        if (bd > 1) {
          summonStep(s, target->tx, target->ty);
          bd = cheb(s.tx, s.ty, target->tx, target->ty);
          if (G.fixOriginalBugs && s.ai == SummonAi::Dash) {
            // 雷鳥: 1 歩目で隣に着いたらその番のうちに攻撃、まだ遠ければ 2 歩目まで動く
            if (bd <= 1) summonStrike(s, *target, std::max(1, ifl(atkPower - target->def * 0.3)), 1.2f);
            else summonStep(s, target->tx, target->ty);
          }
        } else summonStrike(s, *target, std::max(1, ifl(atkPower - target->def * 0.3)), 1.2f);
      } else if (s.ai == SummonAi::Shoot) {
        if (bd <= 5 && hasLOS(s.tx, s.ty, target->tx, target->ty)) {
          summonAttacked(s, *target);
          damageEnemy(*target, std::max(1, ifl(atkPower - target->def * 0.3)));
          fx(FxKind::Fireball, target->tx, target->ty);
          sfx("sfx_hit", 1.1f);
        } else summonStep(s, target->tx, target->ty);
      } else if (s.ai == SummonAi::Wall) {
        if (bd <= 1) {
          summonAttacked(s, *target);
          damageEnemy(*target, std::max(1, ifl(atkPower * 0.8 - target->def * 0.3))); fx(FxKind::Guard, s.tx, s.ty);
          if (G.fixOriginalBugs) pushBack(s, *target);
        }
      } else if (s.ai == SummonAi::Stalk) {
        if (bd <= 1) { summonStrike(s, *target, std::max(1, ifl(atkPower * 1.3 - target->def * 0.3)), 1.1f); }
        else summonStep(s, target->tx, target->ty);
      }
    }
    for (auto& b : D.ebullets) if (b.tx == s.tx && b.ty == s.ty) s.hp -= b.dmg;
    if (s.hp <= 0) { summonDie(); return; }
    s.actT++;
    if (s.actT >= 20 && s.stage < 10) {
      s.actT = 0;
      s.stage++;
      setSummonStage(s.idx, s.stage);
      s.hpMax = 40 * SUM_STAGE_HP[s.stage - 1];
      s.hp = s.hpMax;
      s.atk = 8 * SUM_STAGE_ATK[s.stage - 1];
      toast(std::string(SUMMONS[s.idx].name) + " が段階" + std::to_string(s.stage) + "に進化した!");
      fx(FxKind::Summon, s.tx, s.ty, 0, 0, SUMMONS[s.idx].col);
      sfx("sfx_levelup", 0.9f);
    }
  }
  void summonDie() {
    SummonUnit& s = D.player.summon;
    toast(std::string(SUMMONS[s.idx].name) + " が倒れた…");
    { Event& v = E(Ev::SummonGone); v.b = s.tx; v.c = s.ty; }
    fx(FxKind::Death, s.tx, s.ty, 0, 0, SUMMONS[s.idx].col);
    D.player.hasSummon = false;
  }
  void summonAttacked(SummonUnit& s, Enemy& t) {
    Event& v = E(Ev::SummonAttacked); v.a = t.uid; v.b = s.tx; v.c = s.ty; v.d = t.tx; v.e = t.ty;
  }
  void summonStrike(SummonUnit& s, Enemy& t, int dmg, float rate) {
    summonAttacked(s, t);
    damageEnemy(t, dmg);
    sfx("sfx_hit", rate);
  }
  // 鉄亀: 叩いた敵を召喚獣から遠ざかる向きに 1 マス押し戻す（空いた床だけ・中ボスとボスは押さない）
  void pushBack(SummonUnit& s, Enemy& t) {
    if (t.dead || t.mini || t.kind == EnemyKind::Boss) return;
    int dx = sgn(t.tx - s.tx), dy = sgn(t.ty - s.ty);
    int nx = t.tx + dx, ny = t.ty + dy;
    if (!isFloor(nx, ny) || enemyAt(nx, ny) || (D.player.tx == nx && D.player.ty == ny) || (s.tx == nx && s.ty == ny)) return;
    { Event& v = E(Ev::EnemyMoved); v.a = t.uid; v.b = t.tx; v.c = t.ty; v.d = nx; v.e = ny; }
    t.tx = nx; t.ty = ny;
    enemyStepHazard(t);
  }
  // 敵が召喚獣を殴る（fixOriginalBugs）
  void hitSummon(Enemy& e, double mult) {
    Player& p = D.player;
    SummonUnit& s = p.summon;
    e.dirIdx = dirTo(e.tx, e.ty, s.tx, s.ty);
    int dmg = std::max(1, ifl(e.atk * mult));
    s.hp -= dmg;
    { Event& v = E(Ev::SummonHit); v.a = dmg; v.b = s.tx; v.c = s.ty; }
    flt(pxOf(s.tx), pxOf(s.ty) - 16, "-" + std::to_string(dmg), 0xFF9A5A, 14);
    fx(FxKind::Hit, s.tx, s.ty);
    sfx("sfx_ehit", 1.0f);
    if (s.hp <= 0) summonDie();
  }
  void setSummonStage(int idx, int st) {
    for (auto& m : S.summons) if (m.first == idx) { m.second = st; return; }
    S.summons.push_back({idx, st});
  }
  // 召喚獣の移動（元は stepToward を共用。召喚獣はハザードの発火が元の版では壊れた動きになるため、穴だけ踏める・他は無視）
  void summonStep(SummonUnit& s, int tx, int ty) {
    int fx0 = s.tx, fy0 = s.ty;
    if (!stepTowardGeneric(s.tx, s.ty, s.dirIdx, false, false, tx, ty)) return;
    { Event& v = E(Ev::SummonMoved); v.a = s.dirIdx; v.b = fx0; v.c = fy0; v.d = s.tx; v.e = s.ty; }
    if (M.grid[s.ty][s.tx] == T_PIT) {
      M.grid[s.ty][s.tx] = T_FLOOR;
      D.pitScar.push_back({s.tx, s.ty});
      tileChanged(s.tx, s.ty, T_FLOOR);
      s.hp -= ifl(s.hpMax * 0.2) + D.floor;
    }
    for (auto& tr : D.traps) {
      if (!tr.armed || tr.tx != s.tx || tr.ty != s.ty) continue;
      tr.armed = false;
      if (tr.kind == TrapKind::Spike) s.hp -= std::max(1, ifl(12 + D.floor * 1.2));
      break;
    }
  }

  // ---- 攻撃 ----
  void attackAction() {
    Player& p = D.player;
    Derived d = dS();
    {
      const int* dv = DIRS[p.dirIdx];
      if (dv[0] != 0 && dv[1] != 0 && !(pWalk(p.tx + dv[0], p.ty) && pWalk(p.tx, p.ty + dv[1]))) { bump(); return; }
    }
    int wi = S.equip[0];
    const ItemDef* w = wi >= 0 ? &IT(wi) : nullptr;
    if (S.job == 0 && w) {
      bool f = false;
      for (auto& m : S.mastery) if (m.first == wi) { m.second = m.second + 0.1; f = true; break; }
      if (!f) S.mastery.push_back({wi, 0 + 0.1});
    }
    {
      const int* v = DIRS[p.dirIdx];
      Enemy* t = enemyAt(p.tx + v[0], p.ty + v[1]);
      if (t && t->mini && !t->mbFight) {
        p.charging = false;
        mbTalk(*t);
        endPlayerTurn();
        return;
      }
    }
    if (w && w->wkind == WKind::Charge) {
      if (!p.charging) {
        p.charging = true;
        flt(pxOf(p.tx), pxOf(p.ty) - 26, "溜め…", 0xFFD24A, 15);
        sfx("sfx_charge");
        fx(FxKind::Charge, p.tx, p.ty);
        endPlayerTurn();
        return;
      }
      p.charging = false;
      sfx("sfx_atk_charge", 1.15f);
      if (w->thunder) {
        bool hitAny = false;
        for (size_t i = 0; i < D.enemies.size(); i++) {
          Enemy& e = D.enemies[i];
          if (e.dead) continue;
          if (cheb(e.tx, e.ty, p.tx, p.ty) <= w->boom) {
            int dm = weaponDmg(*w, d, e);
            damageEnemy(e, dm);
            e.freezeT = std::max(e.freezeT, 1);
            fx(FxKind::Lightning, e.tx, e.ty);
            hitAny = true;
          }
        }
        shake(14);
        sfx(hitAny ? "sfx_hit" : "sfx_swing", 1.1f);
        flt(pxOf(p.tx), pxOf(p.ty) - 30, "雷鳴!!", 0xFFE24A, 16);
      } else {
        const int* v = DIRS[p.dirIdx];
        bool hitAny = false;
        for (int k = 1; k <= w->range; k++) {
          int nx = p.tx + v[0] * k, ny = p.ty + v[1] * k;
          if (!isFloor(nx, ny)) break;
          Enemy* e = enemyAt(nx, ny);
          if (e) { int dm = weaponDmg(*w, d, *e); damageEnemy(*e, dm); hitAny = true; }
        }
        int mk = std::min(w->range, 8);
        beam(p.tx, p.ty, (p.tx + v[0] * mk + 0.5) * TILE, (p.ty + v[1] * mk + 0.5) * TILE, 10, 0x8AE8FF);
        shake(12);
        sfx(hitAny ? "sfx_hit" : "sfx_swing", 1.1f);
        flt(pxOf(p.tx), pxOf(p.ty) - 30, "波動砲!!", 0x8AE8FF, 16);
      }
      endPlayerTurn();
      return;
    }
    if (w) {
      switch (w->wkind) {
        case WKind::Melee: sfx("sfx_atk_melee"); break;
        case WKind::Wide: sfx("sfx_atk_wide"); break;
        case WKind::Pierce: sfx("sfx_atk_pierce"); break;
        case WKind::Shot: sfx("sfx_atk_shot"); break;
        case WKind::Multi: sfx("sfx_atk_multi"); break;
        case WKind::Bomb: sfx("sfx_atk_bomb"); break;
        case WKind::Flash: sfx("sfx_atk_flash"); break;
        default: break;
      }
    } else sfx("sfx_atk_melee", 0.9f);
    bool hitAny = false, flashHit = false;
    if (!w || w->wkind == WKind::None) {
      const int* v = DIRS[p.dirIdx];
      Enemy* e = enemyAt(p.tx + v[0], p.ty + v[1]);
      if (e) { int dm = calcMeleeDmg(d.atk, e->def); damageEnemy(*e, dm); hitAny = true; }
    } else if (w->wkind == WKind::Melee) {
      const int* v = DIRS[p.dirIdx];
      Enemy* e = enemyAt(p.tx + v[0], p.ty + v[1]);
      if (e) {
        int dm = weaponDmg(*w, d, *e);
        damageEnemy(*e, dm);
        if (w->stagger != 0 && R() < w->stagger) {
          e->freezeT = 1;
          flt(pxOf(e->tx), pxOf(e->ty) - e->r - 8, "怯え", 0xC8D8FF, 12);
          shake(4);
        }
        if (w->followup != 0 && R() < w->followup) {
          int dm2 = std::max(1, ifl(weaponDmg(*w, d, *e) * 0.5));
          damageEnemy(*e, dm2);
          flt(pxOf(e->tx), pxOf(e->ty) - e->r - 16, "追撃!", 0xFFD24A, 13);
        }
        hitAny = true;
      }
    } else if (w->wkind == WKind::Wide) {
      int dirs[3] = {(p.dirIdx + 7) % 8, p.dirIdx, (p.dirIdx + 1) % 8};
      for (int di : dirs) {
        const int* v = DIRS[di];
        Enemy* e = enemyAt(p.tx + v[0], p.ty + v[1]);
        if (e) { int dm = weaponDmg(*w, d, *e); damageEnemy(*e, dm); hitAny = true; }
      }
    } else if (w->wkind == WKind::Pierce) {
      const int* v = DIRS[p.dirIdx];
      int lastK = 1;
      for (int k = 1; k <= w->range; k++) {
        int nx = p.tx + v[0] * k, ny = p.ty + v[1] * k;
        if (!isFloor(nx, ny)) break;
        lastK = k;
        Enemy* e = enemyAt(nx, ny);
        if (e) { int dm = weaponDmg(*w, d, *e); damageEnemy(*e, dm); hitAny = true; }
      }
      if (w->beam && hitAny) {
        beam(p.tx, p.ty, (p.tx + v[0] * lastK + 0.5) * TILE, (p.ty + v[1] * lastK + 0.5) * TILE, 6, 0xFF5AF0);
        shake(5);
      }
    } else if (w->wkind == WKind::Shot || w->wkind == WKind::Multi) {
      bool multi = w->wkind == WKind::Multi;
      int dirs[3] = {(p.dirIdx + 7) % 8, p.dirIdx, (p.dirIdx + 1) % 8};
      int nd = multi ? 3 : 1;
      int dd1[1] = {p.dirIdx};
      for (int di_i = 0; di_i < nd; di_i++) {
        int di = multi ? dirs[di_i] : dd1[0];
        const int* v = DIRS[di];
        int nx = p.tx + v[0], ny = p.ty + v[1];
        int shots = multi ? 1 : (w->shots ? w->shots : 1);
        for (int s = 0; s < shots; s++) {
          if (isFloor(nx, ny) && !enemyAt(nx, ny)) {
            PBullet b; b.tx = p.tx; b.ty = p.ty; b.dx = v[0]; b.dy = v[1]; b.weapon = wi; b.mult = w->mult ? w->mult : 1;
            b.col = w->mag > w->atk ? 0x8AE8FF : 0xFFD24A; b.boom = 0;
            D.pbullets.push_back(b);
            { Event& be = E(Ev::BulletSpawned); be.a = 1; be.b = p.tx; be.c = p.ty; be.d = v[0]; be.e = v[1]; be.col = b.col; }
            hitAny = true;
          } else {
            Enemy* e = enemyAt(nx, ny);
            if (e) { int dm = weaponDmg(*w, d, *e, w->mult ? w->mult : 1); damageEnemy(*e, dm); hitAny = true; }
          }
        }
      }
      sfx("sfx_hit", 0.8f);
      fx(FxKind::Muzzle, p.tx, p.ty, p.dirIdx, 0, w->mag > w->atk ? 0x8AE8FF : 0xFFD24A);
    } else if (w->wkind == WKind::Bomb) {
      const int* v = DIRS[p.dirIdx];
      int landK = 1;
      for (int k = 1; k <= w->range; k++) {
        int nx = p.tx + v[0] * k, ny = p.ty + v[1] * k;
        if (!isFloor(nx, ny)) break;
        landK = k;
      }
      PBullet b; b.tx = p.tx; b.ty = p.ty; b.dx = v[0]; b.dy = v[1]; b.weapon = wi; b.mult = w->mult ? w->mult : 1; b.col = 0xFF9A4A;
      b.boom = w->boom; b.pull = w->pull; b.dist = 0; b.maxDist = landK;
      D.pbullets.push_back(b);
      { Event& be = E(Ev::BulletSpawned); be.a = 1; be.b = p.tx; be.c = p.ty; be.d = v[0]; be.e = v[1]; be.col = b.col; }
      hitAny = true;
      sfx("sfx_hit", 0.8f);
      fx(FxKind::Muzzle, p.tx, p.ty, p.dirIdx, 0, 0xFF9A4A);
    } else if (w->wkind == WKind::Flash) {
      bool hit2 = false;  // 元の JS は内側で let hitAny を宣言しており、外側の hitAny は false のまま
      for (size_t i = 0; i < D.enemies.size(); i++) {
        Enemy& e = D.enemies[i];
        if (e.dead) continue;
        if (cheb(e.tx, e.ty, p.tx, p.ty) <= w->range) {
          int dm = weaponDmg(*w, d, e);
          damageEnemy(e, dm);
          e.freezeT = std::max(e.freezeT, w->stun ? w->stun : 2);
          hit2 = true;
        }
      }
      screenFlash(0.25f);
      shake(6);
      sfx(hit2 ? "sfx_hit" : "sfx_swing", 1.0f);
      fx(FxKind::Burst, p.tx, p.ty, 14, 0, 0xFFFBE0);
      flashHit = G.fixOriginalBugs && hit2;
    }
    if (flashHit) hitAny = true;
    if (!hitAny) sfx("sfx_swing");
    fx(FxKind::Arc, p.tx, p.ty, p.dirIdx, hitAny ? 1 : 0);
    endPlayerTurn();
  }

  // ---- スキル ----
  void useSkill(int i) {
    Player& p = D.player;
    const SkillDef& sk = JOBS[S.job].skills[i];
    if (p.charging) { p.charging = false; toast("溜めが切れた"); }
    if (p.skillCd[i] > 0 || p.mp < sk.mp) return;
    p.mp -= sk.mp;
    S.mp = p.mp;
    p.skillCd[i] = sk.cd;
    Derived d = dS();
    auto aoe = [&](int radius, double dmg, double defMul, int freeze, bool setFreeze) {
      bool hitAny = false;
      for (size_t k = 0; k < D.enemies.size(); k++) {
        Enemy& e = D.enemies[k];
        if (e.dead) continue;
        if (cheb(e.tx, e.ty, p.tx, p.ty) <= radius) {
          damageEnemy(e, std::max(1, ifl(dmg - e.def * defMul)));
          if (freeze) e.freezeT = setFreeze ? freeze : std::max(e.freezeT, freeze);
          hitAny = true;
        }
      }
      return hitAny;
    };
    if (S.job == 0) {
      if (i == 0) {
        const int* v = DIRS[p.dirIdx];
        Enemy* e = enemyAt(p.tx + v[0], p.ty + v[1]);
        if (e) {
          damageEnemy(*e, std::max(1, ifl(d.atk * 2.2 - e->def * 0.5)));
          shake(11);
          beam(p.tx, p.ty, pxOf(p.tx) + v[0] * 52, pxOf(p.ty) + v[1] * 52, 9, 0x9FE8FF);
        }
        sfx("sfx_skill");
        fx(FxKind::Arc, p.tx, p.ty, p.dirIdx, 1);
      } else if (i == 1) {
        const int* v = DIRS[p.dirIdx];
        int moved = 0, sx0 = p.tx, sy0 = p.ty;
        const bool fixD = G.fixOriginalBugs;  // 元の JS は動いた先を起点に k を足すため 1・3・6 マス先へ飛んだ
        for (int k = 1; k <= 3; k++) {
          int nx = (fixD ? sx0 : p.tx) + v[0] * k, ny = (fixD ? sy0 : p.ty) + v[1] * k;
          if (!isFloor(nx, ny) || enemyAt(nx, ny)) break;
          p.tx = nx; p.ty = ny; moved = k;
          fx(FxKind::Dash, p.tx, p.ty, k);
        }
        if (moved) {
          { Event& e = E(Ev::PlayerMoved); e.b = sx0; e.c = sy0; e.d = p.tx; e.e = p.ty; }
          flt(pxOf(p.tx), pxOf(p.ty) - 24, "突進!", 0x8AE8FF, 14);
          shake(4);
        }
        sfx("sfx_skill");
      } else {
        voice("voice_hero_ult"); sfx("sfx_skill", 1.05f); shake(16);
        fx(FxKind::Ult, p.tx, p.ty, 0);
        aoe(2, d.atk * 3.5, 0.5, 2, false);
        flt(pxOf(p.tx), pxOf(p.ty) - 30, "天翔り双月斬!!", 0x9FE8FF, 17);
      }
    } else if (S.job == 1) {
      if (i == 0) {
        aoe(1, d.mag * 2.4, 0.4, 0, false);
        shake(8); sfx("sfx_skill"); fx(FxKind::Holy, p.tx, p.ty, 1);
        beam(p.tx, p.ty, pxOf(p.tx), pxOf(p.ty) + 8, 12, 0xFFF8D0);
      } else if (i == 1) {
        p.guardT = G.fixOriginalBugs ? 2 : 1;
        sfx("sfx_guard"); fx(FxKind::Guard, p.tx, p.ty);
        flt(pxOf(p.tx), pxOf(p.ty) - 24, "神聖の盾", 0x8AE8FF, 14);
      } else {
        voice("voice_paladin_ult"); sfx("sfx_skill", 1.05f); shake(14); screenFlash(0.3f);
        fx(FxKind::Ult, p.tx, p.ty, 1);
        aoe(2, d.mag * 3.0, 0.4, 0, false);
        int heal = ifl(d.hpMax * 0.15);
        p.hp = std::min(d.hpMax, p.hp + heal); S.hp = p.hp;
        fx(FxKind::Heal, p.tx, p.ty);
        flt(pxOf(p.tx), pxOf(p.ty) - 30, "神聖裁き・光の審判!!", 0xFFF8D0, 17);
        if (heal > 0) { flt(pxOf(p.tx), pxOf(p.ty) - 6, "+" + std::to_string(heal), 0x5AFF8A, 13); Event& he = E(Ev::HealPlayer); he.a = heal; }
      }
    } else if (S.job == 2) {
      S.magicXp = std::min(10.0, S.magicXp + 0.2);
      if (i == 0) {
        const int* v = DIRS[p.dirIdx];
        Enemy* hitE = nullptr;
        for (int k = 1; k <= 6; k++) {
          int nx = p.tx + v[0] * k, ny = p.ty + v[1] * k;
          if (!isFloor(nx, ny)) break;
          Enemy* e = enemyAt(nx, ny);
          if (e) { hitE = e; break; }
        }
        if (hitE) {
          damageEnemy(*hitE, std::max(1, ifl(d.mag * 1.6 - hitE->def * 0.4)));
          fx(FxKind::Fireball, hitE->tx, hitE->ty);
          shake(4);
          beam(p.tx, p.ty, pxOf(hitE->tx), pxOf(hitE->ty), 5, 0xFF8A2E);
        }
        sfx("sfx_skill");
      } else if (i == 1) {
        bool hitAny = aoe(1, d.mag * 1.5, 0.4, 2, true);
        shake(hitAny ? 5 : 2);
        sfx("sfx_skill"); fx(FxKind::Ice, p.tx, p.ty);
      } else {
        voice("voice_mage_ult"); sfx("sfx_skill", 0.95f); shake(15); screenFlash(0.28f);
        { Event& e = E(Ev::ScreenTele); e.x = 0.55f; }
        fx(FxKind::Ult, p.tx, p.ty, 2);
        aoe(3, d.mag * 4.0, 0.4, 1, false);
        flt(pxOf(p.tx), pxOf(p.ty) - 30, "星霜滅尽!!", 0xCFE8FF, 18);
      }
    } else if (S.job == 3) {
      if (i == 0) {
        if (p.hasSummon) { toast("すでに召喚済み"); p.mp += sk.mp; S.mp = p.mp; return; }
        if (S.summons.empty()) S.summons.push_back({0, 1});
        int sidx = S.summons[0].first, st = S.summons[0].second;
        if (G.fixOriginalBugs && S.carrySummon >= 0 && S.summonStage(S.carrySummon) > 0) { sidx = S.carrySummon; st = S.summonStage(sidx); }
        const SummonDef& sdef = SUMMONS[sidx];
        double hpMul = SUM_STAGE_HP[st - 1], atkMul = SUM_STAGE_ATK[st - 1];
        int sx = p.tx, sy = p.ty;
        for (int k = 0; k < 8 && !isSummonSpot(sx, sy); k++) {
          const int* v = DIRS[k];
          if (isFloor(p.tx + v[0], p.ty + v[1]) && !enemyAt(p.tx + v[0], p.ty + v[1])) { sx = p.tx + v[0]; sy = p.ty + v[1]; }
        }
        SummonUnit su; su.idx = sidx; su.stage = st; su.tx = sx; su.ty = sy; su.dirIdx = p.dirIdx;
        su.hp = 40 * hpMul; su.hpMax = 40 * hpMul; su.atk = 8 * atkMul; su.fireCd = 1; su.animT = 0; su.ai = sdef.ai; su.atkBuffT = 0; su.actT = 0;
        p.summon = su; p.hasSummon = true;
        sfx("sfx_summon");
        toast(std::string(sdef.name) + " を召喚! (段階" + std::to_string(st) + ")");
        { Event& e = E(Ev::SummonSpawned); e.a = sidx; e.b = sx; e.c = sy; e.d = st; }
        fx(FxKind::Summon, sx, sy, 0, 0, sdef.col);
      } else if (i == 1) {
        if (!p.hasSummon) { toast("召喚獣がいない"); p.mp += sk.mp; S.mp = p.mp; return; }
        p.summon.hp = p.summon.hpMax;
        p.summon.atkBuffT = 3;
        sfx("sfx_summon");
        fx(FxKind::Summon, p.summon.tx, p.summon.ty, 0, 0, 0xFFCF6A);
        toast("獣が力を取り戻した!(3ターン強化)");
      } else {
        if (!p.hasSummon) { toast("召喚獣がいない"); p.mp += sk.mp; S.mp = p.mp; return; }
        voice("voice_summoner_ult"); sfx("sfx_skill", 0.95f); shake(12);
        fx(FxKind::Ult, p.tx, p.ty, 3);
        aoe(2, d.mag * 2.5, 0.4, 0, false);
        p.summon.atkBuffT = std::max(p.summon.atkBuffT, 3);
        flt(pxOf(p.tx), pxOf(p.ty) - 30, "百獣総出・獣神降臨!!", 0xFFCF6A, 16);
        flt(pxOf(p.tx), pxOf(p.ty) - 8, "咆哮!!", 0xFF9A4A, 15);
      }
    } else if (S.job == 4) {
      if (i == 0) {
        aoe(1, d.atk * 1.6 + d.mag * 1.2, 0.4, 0, false);
        shake(6);
        sfx("sfx_skill"); fx(FxKind::Arc, p.tx, p.ty, p.dirIdx, 1);
      } else if (i == 1) {
        p.dashBonusT = G.fixOriginalBugs ? 3 : 2;
        sfx("sfx_skill");
        fx(FxKind::Burst, p.tx, p.ty, 12, 0, 0xFF5A5A);
        flt(pxOf(p.tx), pxOf(p.ty) - 24, "無双乱舞!", 0xFF5A5A, 14);
      } else {
        voice("voice_unjob_ult"); sfx("sfx_skill", 1.05f); shake(18);
        { Event& e = E(Ev::ScreenWarp); e.x = 0.6f; }
        screenFlash(0.15f);
        fx(FxKind::Ult, p.tx, p.ty, 4);
        aoe(2, (d.atk + d.mag) * 3.0, 0.3, 0, false);
        flt(pxOf(p.tx), pxOf(p.ty) - 30, "無双・万象崩し!!", 0xFF5A5A, 18);
      }
    }
    endPlayerTurn();
  }
  bool isSummonSpot(int tx, int ty) { return isFloor(tx, ty) && !enemyAt(tx, ty) && !(D.player.tx == tx && D.player.ty == ty); }

  // ---- 薬 ----
  bool quickUse(int item) {
    if (G.screen == Screen::Dungeon && D.player.charging) { D.player.charging = false; toast("溜めが切れた"); }
    int idx = -1;
    for (size_t i = 0; i < S.inv.size(); i++) if (S.inv[i].item == item) { idx = (int)i; break; }
    if (idx < 0 || S.inv[idx].n <= 0) { toast("所持していない"); return false; }
    const ItemDef& def = IT(item);
    if (G.fixOriginalBugs && !def.hp && !def.mpRecover) { toast(std::string(def.name) + " は使えない"); return false; }
    Derived d = dS();
    if (def.hp) {
      if (S.hp >= d.hpMax) { toast("HPは満タン"); return false; }
      S.hp = std::min(d.hpMax, S.hp + def.hp);
    }
    if (def.mpRecover) {
      if (S.mp >= d.mpMax) { toast("MPは満タン"); return false; }
      S.mp = std::min(d.mpMax, S.mp + def.mpRecover);
    }
    S.inv[idx].n--;
    if (S.inv[idx].n <= 0) S.inv.erase(S.inv.begin() + idx);
    sfx("sfx_potion");
    flt(480, 230, std::string("+ ") + def.name, 0x5AFF8A, 16);
    if (def.hp) { Event& e = E(Ev::HealPlayer); e.a = def.hp; }
    healSync();
    return true;
  }

  // ---- 町 ----
  void startRun(int job) {
    Save s;
    const JobDef& j = JOBS[job];
    s.job = job; s.lv = 1; s.xp = 0; s.gold = 300; s.hp = j.base.hp; s.mp = j.base.mp; s.stats = j.base;
    { InvEntry a; a.item = itemIndex("p_hp_s"); a.n = 3; s.inv.push_back(a); InvEntry b; b.item = itemIndex("p_mp"); b.n = 1; s.inv.push_back(b); }
    G.save = s; G.hasSave = true;
    G.screen = Screen::Town;
    saveNow();
    bgm("bgm_town");
    toast("準備はいいか? ダンジョン入口から降りろ");
    Event& e = E(Ev::Screen); e.a = (int)Screen::Town;
  }
  void sellInv(int idx) {
    if (idx < 0 || idx >= (int)S.inv.size()) return;
    InvEntry& it = S.inv[idx];
    const ItemDef& def = IT(it.item);
    int price = std::max(1, ifl((def.price ? def.price : 30) * 0.5 * (G.fixOriginalBugs ? 1 : it.n)));
    S.gold += price;
    it.n--;
    if (it.n <= 0) S.inv.erase(S.inv.begin() + idx);
    saveNow();
    sfx("sfx_shop");
    toast(std::string(def.name) + " を " + std::to_string(price) + "G で売却");
  }
  void buy(int shopIdx, int entryIdx) {
    std::vector<ShopEntry> list = G.shopList(shopIdx);
    if (entryIdx < 0 || entryIdx >= (int)list.size()) return;
    const ShopEntry& se = list[entryIdx];
    if (se.kind == ShopEntry::Summon) {
      const SummonDef& s = SUMMONS[se.ref];
      int st = S.summonStage(se.ref);
      int cost = 300 + st * 400;
      if (S.gold < cost) { toast("金不足(" + std::to_string(cost) + "G必要)"); return; }
      if (st >= 10) { toast("最大段階です"); return; }
      setSummonStage(se.ref, st + 1);
      S.gold -= cost;
      saveNow();
      sfx("sfx_summon");
      toast(std::string(s.name) + " が段階" + std::to_string(st + 1) + "に!");
      return;
    }
    if (se.kind == ShopEntry::Glasses) {
      if (S.eyeOpen) { toast("見透かしメガネの効果はすでに獲得済"); return; }
      if (S.gold < se.price) { toast("金不足"); return; }
      S.gold -= se.price;
      S.eyeOpen = true;
      saveNow();
      sfx("sfx_shop");
      toast("見透かしメガネ: 隠し部屋の壁が見えるようになった!(金光)");
      return;
    }
    const ItemDef& item = IT(se.ref);
    if (S.gold < item.price) { toast("金不足"); return; }
    S.gold -= item.price;
    ChestItem ci; ci.item = se.ref; ci.cat = item.cat;
    addItemEquip(ci);
    saveNow();
    sfx("sfx_shop");
    int tier = item.tier ? std::min(6, item.tier) : 1;
    sfx((std::string("sfx_pick_t") + std::to_string(tier)).c_str(), 1.05f);
    toast(std::string(item.name) + " を購入・装備");
  }
  void inn() {
    if (S.gold < 100) { toast("金不足(100G必要)"); return; }
    S.gold -= 100;
    Derived d = dS();
    S.hp = d.hpMax; S.mp = d.mpMax;
    saveNow();
    sfx("sfx_potion"); voice("voice_shop");
    toast("ぐっすり眠った。全回復&セーブ");
  }

  // ---- Action の振り分け ----
  void doStep(const Action& a) {
    bool inDungeon = G.screen == Screen::Dungeon;
    // ---- 選択が開いている間 ----
    if (G.choice == ChoiceKind::Stairs) {
      if (!inDungeon) { G.choice = ChoiceKind::None; return; }
      if (a.type == ActType::StairsDescend) { G.choice = ChoiceKind::None; sfx("sfx_click"); nextFloor(); }
      else if (a.type == ActType::StairsStay) { G.choice = ChoiceKind::None; sfx("sfx_click"); toast("留まる。降り階段は隣に待っている"); }
      return;
    }
    if (G.choice == ChoiceKind::Gate) {
      if (a.type == ActType::GateSelect) {
        if (a.a == -1) {
          if (!G.gate.withTown) return;
          G.choice = ChoiceKind::None;
          G.screen = Screen::Town; pendingEnemy = false;
          bgm("bgm_town"); toast("地上へ戻った。");
          Event& e = E(Ev::Screen); e.a = (int)Screen::Town;
          return;
        }
        bool ok = false;
        for (int f : G.gate.floors) if (f == a.a) ok = true;
        if (!ok) return;
        G.choice = ChoiceKind::None;
        G.screen = Screen::Dungeon;
        enterFloor(a.a, false);
        { Event& e = E(Ev::Screen); e.a = (int)Screen::Dungeon; }
      } else if (a.type == ActType::GateCancel) {
        G.choice = ChoiceKind::None;
        sfx("sfx_click");
        if (pendingEnemy && G.screen == Screen::Dungeon) runEnemyPhase();
      }
      return;
    }
    switch (a.type) {
      case ActType::None: return;
      case ActType::NewGame:
        if (a.a >= 0 && a.a < JOB_COUNT && (G.screen == Screen::Title || G.screen == Screen::Town || G.screen == Screen::GameOver || G.screen == Screen::Clear)) startRun(a.a);
        return;
      case ActType::Continue:
        if (G.screen == Screen::Title) {
          if (G.hasSave) {
            G.screen = Screen::Town; bgm("bgm_town");
            toast(std::string("ようこそ、") + JOBS[S.job].name + "。準備はいいか?");
            Event& e = E(Ev::Screen); e.a = (int)Screen::Town;
          } else toast("セーブデータなし");
        }
        return;
      case ActType::Continue2:
        if (G.screen == Screen::GameOver || G.screen == Screen::Clear) {
          bool wasOver = G.screen == Screen::GameOver;
          G.screen = Screen::Town;
          bgm("bgm_town");
          if (wasOver) voice("voice_shop");
          Event& e = E(Ev::Screen); e.a = (int)Screen::Town;
        }
        return;
      case ActType::OpenTownGate:
        if (G.screen == Screen::Town) openGateMenu(true, false);
        return;
      case ActType::EnterDungeon:
        if (G.screen == Screen::Town) {
          G.screen = Screen::Dungeon;
          sfx("sfx_click");
          enterFloor(1, false);
          Event& e = E(Ev::Screen); e.a = (int)Screen::Dungeon;
        }
        return;
      case ActType::Buy: if (G.screen == Screen::Town) buy(a.a, a.b); return;
      case ActType::Sell: if (G.screen == Screen::Town) sellInv(a.a); return;
      case ActType::PickSummon:
        if (G.screen == Screen::Town && a.a >= 0 && a.a < 5 && S.summonStage(a.a) > 0) {
          S.carrySummon = a.a; saveNow(); sfx("sfx_click");
          toast(std::string(SUMMONS[a.a].name) + " を連れて行く");
        }
        return;
      case ActType::Inn: if (G.screen == Screen::Town) inn(); return;
      case ActType::BagSell: if (G.screen == Screen::Town || inDungeon) sellInv(a.a); return;
      case ActType::BagUse: {
        if (!(G.screen == Screen::Town || inDungeon)) return;
        if (a.a < 0 || a.a >= (int)S.inv.size()) return;
        int item = S.inv[a.a].item;
        if (slotOfItem(item) >= 0) { equipFromBag(a.a); saveNow(); sfx("sfx_shop"); }
        else if (quickUse(item)) saveNow();
        return;
      }
      case ActType::Quick: {
        if (a.a < 0 || a.a > 2) return;
        if (G.screen == Screen::Town) { quickUse(itemIndex(QUICK_ID[a.a])); return; }
        if (!inDungeon) return;
        cancelChargeAlways();
        if (quickUse(itemIndex(QUICK_ID[a.a]))) endPlayerTurn();
        break;
      }
      case ActType::Move: if (inDungeon && a.a >= 0 && a.a < 8) actMove(a.a); break;
      case ActType::Face: if (inDungeon && a.a >= 0 && a.a < 8) setDir(a.a); return;
      case ActType::Attack: if (inDungeon) attackAction(); break;
      case ActType::Skill:
        if (inDungeon && a.a >= 0 && a.a < 3) { if (D.player.charging) { D.player.charging = false; toast("溜めが切れた"); } useSkill(a.a); }
        break;
      case ActType::Wait:
        if (inDungeon) { cancelChargeAlways(); endPlayerTurn(true); }
        break;
      case ActType::FlightSkill: if (inDungeon) useFlightSkill(); return;
      default: return;
    }
    // ---- プレイヤーの行動の後: 敵のフェーズ ----
    if (pendingEnemy) {
      if (G.screen != Screen::Dungeon) pendingEnemy = false;
      else if (G.choice == ChoiceKind::None) runEnemyPhase();
    }
  }
};

// ---------------------------------------------------------------- Game
Game::Game() : p_(new Impl(*this)) {}
Game::~Game() { delete p_; }
void Game::init(int32_t rs, uint32_t playSeed) {
  runSeed = rs;
  p_->rng = Rng(playSeed);
  p_->nextUid = 1;
}
void Game::loadSave(const Save& s) { save = s; hasSave = true; }
double Game::rnd() { return p_->R(); }
std::vector<Event> Game::debugEnterFloor(int floor) {
  p_->ev.clear();
  screen = Screen::Dungeon;
  p_->enterFloor(floor, false);
  std::vector<Event> out;
  out.swap(p_->ev);
  return out;
}
std::vector<Event> Game::step(const Action& act) {
  p_->ev.clear();
  p_->doStep(act);
  std::vector<Event> out;
  out.swap(p_->ev);
  return out;
}
int Game::xpNeed(int lv) { return (int)std::floor(60 * std::pow((double)lv, 1.35)); }
Derived Game::derived() const {
  const Save& s = save;
  const Stats& base = s.stats;
  Derived r;
  double atk = base.atk, mag = base.mag, def = base.def, spd = base.spd;
  const ItemDef* w = s.equip[0] >= 0 ? &ITEMS[s.equip[0]] : nullptr;
  if (w) { atk += w->atk; mag += w->mag; }
  const ItemDef* a = s.equip[1] >= 0 ? &ITEMS[s.equip[1]] : nullptr;
  if (a) def += a->def;
  const ItemDef* rg = s.equip[2] >= 0 ? &ITEMS[s.equip[2]] : nullptr;
  if (rg) { atk += rg->atk; mag += rg->mag; def += rg->def; spd += rg->spd; }
  if (s.job == 0 && w) { double m = s.masteryOf(s.equip[0]); atk += m * 1.5; mag += m; }
  if (s.job == 2) mag += std::min(10.0, s.magicXp) * 1.2;
  if (s.job == 4) { atk += s.lv * 0.4; mag += s.lv * 0.4; }
  r.atk = atk; r.mag = mag; r.def = def; r.spd = spd; r.hpMax = base.hp; r.mpMax = base.mp;
  r.poisonReduction = a ? a->poisonReduction : 0;
  r.pitReduction = a ? a->pitReduction : 0;
  r.chargeMove = a ? a->chargeMove : 0;
  r.flight = a ? a->flight : 0;
  return r;
}
std::vector<int> Game::gateFloors() const {
  std::vector<int> out;
  for (int f = 10; f < 100; f += 10) if (save.miniBossDefeated[f]) out.push_back(f);
  return out;
}
bool Game::miniBossAlive() const { return p_->miniBossAlive(); }
const Enemy* Game::enemyAt(int tx, int ty) const { return p_->enemyAt(tx, ty); }
bool Game::playerFlying() const { return p_->isFlying(); }
std::vector<ShopEntry> Game::shopList(int shopIdx) const {
  std::vector<ShopEntry> out;
  if (shopIdx < 0 || shopIdx >= 9) return out;
  const char* id = TOWN_SHOPS[shopIdx].id;
  int maxF = save.maxFloor;
  auto addItems = [&](int b, int e, bool skipNoShop) {
    for (int i = b; i < e; i++) {
      const ItemDef& it = ITEMS[i];
      if (skipNoShop && it.noShop) continue;
      if (it.minFloor && maxF < it.minFloor) continue;
      ShopEntry se; se.kind = ShopEntry::Item; se.ref = i; se.price = it.price; out.push_back(se);
    }
  };
  if (!std::strcmp(id, "weapon")) addItems(WEAPON_BEGIN, WEAPON_END, true);
  else if (!std::strcmp(id, "armor")) addItems(ARMOR_BEGIN, ARMOR_END, false);
  else if (!std::strcmp(id, "ring")) addItems(RING_BEGIN, RING_END, false);
  else if (!std::strcmp(id, "summon")) {
    for (int i = 0; i < 5; i++) {
      ShopEntry se; se.kind = ShopEntry::Summon; se.ref = i; se.stage = save.summonStage(i); se.price = 300 + se.stage * 400; out.push_back(se);
    }
  } else if (!std::strcmp(id, "general")) {
    ShopEntry se; se.kind = ShopEntry::Glasses; se.price = 500; se.owned = save.eyeOpen; out.push_back(se);
  }
  return out;
}

}  // namespace kd
