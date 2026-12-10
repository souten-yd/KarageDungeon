#include "Query.h"
#include <algorithm>
#include <cstdlib>

namespace kd {
namespace {
inline int cheb(int ax, int ay, int bx, int by) { return std::max(std::abs(ax - bx), std::abs(ay - by)); }
int flyLevel(const Game& g) {
  if (g.screen != Screen::Dungeon) return 0;
  if (g.dun.player.flyT > 0) return 2;
  return g.derived().flight;
}
bool pWalk(const Game& g, int x, int y) { return g.map.isWalkable(x, y) || (g.map.isWater(x, y) && flyLevel(g) >= 2); }
bool diagBlocked(const Game& g, int dir) {
  const Player& p = g.dun.player;
  const int* v = DIRS[dir];
  return v[0] != 0 && v[1] != 0 && !(pWalk(g, p.tx + v[0], p.ty) && pWalk(g, p.tx, p.ty + v[1]));
}
const Enemy* mbIdleAt(const Game& g, int x, int y) {
  const Enemy* e = g.enemyAt(x, y);
  return (e && e->mini && !e->mbFight) ? e : nullptr;
}
void add(std::vector<Pt>& v, int x, int y) { if (x >= 0 && y >= 0 && x < MW && y < MH) v.push_back({x, y}); }
void area(std::vector<Pt>& v, int cx, int cy, int r) { for (int y = cy - r; y <= cy + r; y++) for (int x = cx - r; x <= cx + r; x++) add(v, x, y); }
// 直線: 壁の手前まで（range=0 は無制限）。stopAtEnemy なら最初の敵のマスで止まる（その敵のマスは含む）
void line(const Game& g, std::vector<Pt>& v, int dir, int range, bool stopAtEnemy) {
  const Player& p = g.dun.player;
  const int* d = DIRS[dir];
  for (int k = 1; range == 0 || k <= range; k++) {
    int x = p.tx + d[0] * k, y = p.ty + d[1] * k;
    if (!g.map.isFloor(x, y)) break;
    v.push_back({x, y});
    if (stopAtEnemy && g.enemyAt(x, y)) break;
  }
}
}  // namespace

Neighbor neighbor(const Game& g, int dir) {
  Neighbor n;
  const Player& p = g.dun.player;
  n.tx = p.tx + DIRS[dir][0]; n.ty = p.ty + DIRS[dir][1];
  n.inMap = n.tx >= 0 && n.ty >= 0 && n.tx < MW && n.ty < MH;
  if (!n.inMap) return n;
  n.tile = g.map.grid[n.ty][n.tx];
  n.walkable = pWalk(g, n.tx, n.ty);
  n.enemy = g.enemyAt(n.tx, n.ty);
  if (n.enemy) { n.hpRatio = n.enemy->hpMax > 0 ? (double)n.enemy->hp / n.enemy->hpMax : 0; n.mbIdle = n.enemy->mini && !n.enemy->mbFight; }
  n.diagBlocked = diagBlocked(g, dir);
  return n;
}

MoveOutcome moveOutcome(const Game& g, int dir) {
  MoveOutcome o;
  const Player& p = g.dun.player;
  const int* v = DIRS[dir];
  int nx = p.tx + v[0], ny = p.ty + v[1];
  bool diag = v[0] != 0 && v[1] != 0;
  if (diag && !(pWalk(g, p.tx + v[0], p.ty) && pWalk(g, p.tx, p.ty + v[1]))) {
    if (pWalk(g, nx, p.ty) && !g.enemyAt(nx, p.ty)) ny = p.ty;
    else if (pWalk(g, p.tx, ny) && !g.enemyAt(p.tx, ny)) nx = p.tx;
    else { o.kind = MoveKind::Wall; o.tx = nx; o.ty = ny; return o; }
  }
  o.tx = nx; o.ty = ny;
  if (g.map.hasSecret && !g.dun.secretOpen && nx == g.map.secretWall.x && ny == g.map.secretWall.y && g.map.grid[ny][nx] == T_WALL) { o.kind = MoveKind::SecretWall; return o; }
  const Enemy* e = g.enemyAt(nx, ny);
  if (!pWalk(g, nx, ny)) { o.kind = MoveKind::Wall; return o; }
  if (e) { o.kind = MoveKind::Enemy; o.enemy = e; return o; }
  o.kind = MoveKind::Walk;
  return o;
}

Aim attackTiles(const Game& g, int dir) {
  Aim a;
  const Player& p = g.dun.player;
  if (diagBlocked(g, dir)) { a.blocked = true; return a; }
  const int* v = DIRS[dir];
  if (mbIdleAt(g, p.tx + v[0], p.ty + v[1])) { a.talk = true; a.tiles.push_back({p.tx + v[0], p.ty + v[1]}); return a; }
  int wi = g.save.equip[0];
  const ItemDef* w = wi >= 0 ? &ITEMS[wi] : nullptr;
  WKind k = w ? w->wkind : WKind::None;
  switch (k) {
    case WKind::None: case WKind::Melee: add(a.tiles, p.tx + v[0], p.ty + v[1]); break;
    case WKind::Wide: { int ds[3] = {(dir + 7) % 8, dir, (dir + 1) % 8}; for (int d : ds) add(a.tiles, p.tx + DIRS[d][0], p.ty + DIRS[d][1]); break; }
    case WKind::Pierce: line(g, a.tiles, dir, w->range, false); break;
    case WKind::Shot: line(g, a.tiles, dir, 0, true); break;
    case WKind::Multi: { int ds[3] = {(dir + 7) % 8, dir, (dir + 1) % 8}; for (int d : ds) line(g, a.tiles, d, 0, true); break; }
    case WKind::Bomb: {
      int landK = 1;
      for (int kk = 1; kk <= w->range; kk++) { if (!g.map.isFloor(p.tx + v[0] * kk, p.ty + v[1] * kk)) break; landK = kk; }
      int cx = p.tx, cy = p.ty;
      for (int dist = 1; dist <= landK; dist++) {
        int nx = cx + v[0], ny = cy + v[1];
        if (!g.map.isFloor(nx, ny)) break;
        cx = nx; cy = ny;
      }
      area(a.tiles, cx, cy, w->boom ? w->boom : 1);
      break;
    }
    case WKind::Flash: area(a.tiles, p.tx, p.ty, w->range); break;
    case WKind::Charge:
      a.chargeOnly = !p.charging;
      if (w->thunder) area(a.tiles, p.tx, p.ty, w->boom);
      else line(g, a.tiles, dir, w->range, false);
      break;
  }
  return a;
}

Aim skillTiles(const Game& g, int i, int dir) {
  Aim a;
  const Player& p = g.dun.player;
  const int* v = DIRS[dir];
  int job = g.save.job;
  if (job == 0) {
    if (i == 0) add(a.tiles, p.tx + v[0], p.ty + v[1]);
    else if (i == 1) {
      // fixOriginalBugs: 1・2・3 マス先を順に調べ、途中の壁・敵で止まる。着地するのは最後のマス（tiles.back()）
      // 元の JS（fix 無し）は動いた先を起点に次の k を足すため、1・3・6 マス先へ順に着地する
      int cx = p.tx, cy = p.ty;
      for (int k = 1; k <= 3; k++) {
        int x = (g.fixOriginalBugs ? p.tx : cx) + v[0] * k, y = (g.fixOriginalBugs ? p.ty : cy) + v[1] * k;
        if (!g.map.isFloor(x, y) || g.enemyAt(x, y)) break;
        cx = x; cy = y; a.tiles.push_back({x, y});
      }
    } else area(a.tiles, p.tx, p.ty, 2);
  } else if (job == 1) {
    if (i == 0) area(a.tiles, p.tx, p.ty, 1);
    else if (i == 2) area(a.tiles, p.tx, p.ty, 2);
  } else if (job == 2) {
    if (i == 0) line(g, a.tiles, dir, 6, true);
    else if (i == 1) area(a.tiles, p.tx, p.ty, 1);
    else area(a.tiles, p.tx, p.ty, 3);
  } else if (job == 3) {
    if (i == 2) area(a.tiles, p.tx, p.ty, 2);
  } else if (job == 4) {
    if (i == 0) area(a.tiles, p.tx, p.ty, 1);
    else if (i == 2) area(a.tiles, p.tx, p.ty, 2);
  }
  return a;
}

Context context(const Game& g) {
  Context c;
  if (g.screen != Screen::Dungeon) return c;
  const Player& p = g.dun.player;
  const MapState& m = g.map;
  c.onUpstairs = m.upstairs.has && p.tx == m.upstairs.x && p.ty == m.upstairs.y;
  c.onDownstairs = p.tx == m.exit.x && p.ty == m.exit.y;
  if (c.onDownstairs) c.stairsBlocked = g.dun.floor >= 100 ? !g.dun.bossDead : (g.dun.floor % 10 == 0 && g.miniBossAlive());
  c.canTalk = mbIdleAt(g, p.tx + DIRS[p.dirIdx][0], p.ty + DIRS[p.dirIdx][1]) != nullptr;
  c.onGate = m.gate.has && p.tx == m.gate.x && p.ty == m.gate.y;
  if (c.onGate) c.gateBlocked = !g.save.miniBossDefeated[g.dun.floor];
  c.onSavePoint = m.savept.has && p.tx == m.savept.x && p.ty == m.savept.y;
  c.flightCooldown = p.flySkillCd;
  c.flightReady = g.save.job == 2 && p.flySkillCd <= 0 && p.mp >= 22;
  if (c.canTalk) c.primary = ContextKind::Talk;
  else if (c.onUpstairs) c.primary = ContextKind::GoUp;
  else if (c.onDownstairs) c.primary = ContextKind::DownStairs;
  else if (c.onGate) c.primary = ContextKind::Gate;
  else if (c.onSavePoint) c.primary = ContextKind::SavePoint;
  return c;
}

uint32_t walkStopBefore(const Game& g, int dir) {
  uint32_t r = STOP_NONE;
  MoveOutcome o = moveOutcome(g, dir);
  if (o.kind == MoveKind::Wall || o.kind == MoveKind::Enemy) return STOP_DEADEND;
  if (o.kind == MoveKind::SecretWall) return STOP_SPOT;
  const MapState& m = g.map;
  int x = o.tx, y = o.ty;
  if ((x == m.exit.x && y == m.exit.y) || (m.upstairs.has && x == m.upstairs.x && y == m.upstairs.y)) r |= STOP_STAIRS;
  if ((m.gate.has && x == m.gate.x && y == m.gate.y) || (m.savept.has && x == m.savept.x && y == m.savept.y)) r |= STOP_SPOT;
  for (auto& c : g.dun.chests) if (!c.open && c.tx == x && c.ty == y) r |= STOP_CHEST;
  for (auto& d : g.dun.drops) if (!d.got && d.tx == x && d.ty == y) r |= STOP_DROP;
  for (auto& t : g.dun.traps) if (t.armed && t.tx == x && t.ty == y) r |= STOP_TRAP;
  uint8_t t = m.grid[y][x];
  if ((t == T_POISON || t == T_PIT) && flyLevel(g) < 1) r |= STOP_HAZARD;
  return r;
}

std::vector<int> visibleEnemies(const Game& g, int visionRadius) {
  std::vector<int> out;
  if (g.screen != Screen::Dungeon) return out;
  const Player& p = g.dun.player;
  for (auto& e : g.dun.enemies) if (!e.dead && cheb(e.tx, e.ty, p.tx, p.ty) <= visionRadius) out.push_back(e.uid);
  return out;
}

uint32_t walkStopAfter(const Game& g, const std::vector<Event>& events, int visionRadius, const std::vector<int>& seenBefore) {
  uint32_t r = STOP_NONE;
  for (auto& e : events) {
    switch (e.type) {
      case Ev::DamagePlayer: r |= STOP_DAMAGED; break;
      case Ev::DropPicked: r |= STOP_DROP; break;
      case Ev::ChestOpened: r |= STOP_CHEST; break;
      case Ev::FloorEntered: case Ev::Screen: case Ev::Choice: r |= STOP_CHANGED; break;
      default: break;
    }
  }
  if (g.screen != Screen::Dungeon) return r | STOP_CHANGED;
  const Player& p = g.dun.player;
  const MapState& m = g.map;
  if ((p.tx == m.exit.x && p.ty == m.exit.y) || (m.upstairs.has && p.tx == m.upstairs.x && p.ty == m.upstairs.y)) r |= STOP_STAIRS;
  if ((m.gate.has && p.tx == m.gate.x && p.ty == m.gate.y) || (m.savept.has && p.tx == m.savept.x && p.ty == m.savept.y)) r |= STOP_SPOT;
  for (int uid : visibleEnemies(g, visionRadius)) if (std::find(seenBefore.begin(), seenBefore.end(), uid) == seenBefore.end()) { r |= STOP_ENEMY; break; }
  return r;
}

}  // namespace kd
