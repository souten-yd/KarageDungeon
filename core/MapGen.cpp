// マップ生成（元の genMap / genAttempt / placeHazards / carveCorridor / validateMap / fallbackMap の移植）
// 乱数の呼ぶ順番を元の JS と完全に同じにしてある（同じ種で同じマップになる）。
#include "Game.h"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>

namespace kd {
namespace {

struct Grid { uint8_t g[MH][MW]; };
const int D4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};

inline int fl(double v) { return (int)v; }  // 非負の値の Math.floor

bool isFloorOf(const Grid& g, int x, int y) { return x >= 0 && y >= 0 && x < MW && y < MH && g.g[y][x] == T_FLOOR; }

bool gridReachable(const Grid& g, Pt from, Pt to) {
  static thread_local std::vector<uint8_t> seen;
  seen.assign(MW * MH, 0);
  std::vector<Pt> q;
  q.reserve(MW * MH);
  q.push_back(from);
  seen[from.y * MW + from.x] = 1;
  size_t head = 0;
  while (head < q.size()) {
    Pt c = q[head++];
    if (c.x == to.x && c.y == to.y) return true;
    for (auto& d : D4) {
      int nx = c.x + d[0], ny = c.y + d[1];
      if (nx < 0 || ny < 0 || nx >= MW || ny >= MH) continue;
      int k = ny * MW + nx;
      if (seen[k] || g.g[ny][nx] != T_FLOOR) continue;
      seen[k] = 1;
      q.push_back({nx, ny});
    }
  }
  return false;
}

void carveCorridor(Grid& g, const Room& a, const Room& b, Rng& rng) {
  bool horizFirst = rng.next() < 0.5;
  int x0 = a.cx, y0 = a.cy, x1 = b.cx, y1 = b.cy;
  auto carve = [&](int x, int y) { if (x > 0 && y > 0 && x < MW - 1 && y < MH - 1) g.g[y][x] = T_FLOOR; };
  if (horizFirst) {
    for (int x = std::min(x0, x1); x <= std::max(x0, x1); x++) carve(x, y0);
    for (int y = std::min(y0, y1); y <= std::max(y0, y1); y++) carve(x1, y);
  } else {
    for (int y = std::min(y0, y1); y <= std::max(y0, y1); y++) carve(x0, y);
    for (int x = std::min(x0, x1); x <= std::max(x0, x1); x++) carve(x, y1);
  }
}

struct Attempt {
  Grid grid;
  std::vector<Room> rooms;
  Pt entry, exit;
  OptPt gate, savept;
  bool hasTrap = false; Room trapRoom; OptPt trapDoor, trapSwitch;
  bool hasSecret = false; SecretWall secret;
};

bool genAttempt(Attempt& out, int floor, Rng& rng) {
  Grid& grid = out.grid;
  std::memset(grid.g, T_WALL, sizeof(grid.g));
  std::vector<Room>& rooms = out.rooms;
  rooms.clear();
  int NR = std::min(28, 16 + floor / 7);
  int guard = 0;
  while ((int)rooms.size() < NR && guard < 1200) {
    guard++;
    int rw = 3 + fl(rng.next() * 7);
    int rh = 3 + fl(rng.next() * 7);
    int rx = 1 + fl(rng.next() * (MW - rw - 2));
    int ry = 1 + fl(rng.next() * (MH - rh - 2));
    bool ok = true;
    for (auto& r : rooms) {
      if (rx < r.x + r.w + 1 && rx + rw + 1 > r.x && ry < r.y + r.h + 1 && ry + rh + 1 > r.y) { ok = false; break; }
    }
    if (!ok) continue;
    Room nr; nr.x = rx; nr.y = ry; nr.w = rw; nr.h = rh; nr.cx = rx + rw / 2; nr.cy = ry + rh / 2;
    rooms.push_back(nr);
    for (int y = ry; y < ry + rh; y++) for (int x = rx; x < rx + rw; x++) grid.g[y][x] = T_FLOOR;
  }
  if (rooms.size() < 5) return false;
  // MST (Prim)
  std::vector<int> connected{0};
  std::vector<int> rest;
  for (int i = 1; i < (int)rooms.size(); i++) rest.push_back(i);
  while (!rest.empty()) {
    int bi = 0, bj = 0, bd = 1000000000;
    for (int ci : connected) for (int ri : rest) {
      int d = std::abs(rooms[ci].cx - rooms[ri].cx) + std::abs(rooms[ci].cy - rooms[ri].cy);
      if (d < bd) { bd = d; bi = ci; bj = ri; }
    }
    carveCorridor(grid, rooms[bi], rooms[bj], rng);
    connected.push_back(bj);
    rest.erase(std::find(rest.begin(), rest.end(), bj));
  }
  int loops = std::max(1, fl(rooms.size() * 0.15));
  for (int i = 0; i < loops; i++) {
    int ai = fl(rng.next() * rooms.size());
    int bi = fl(rng.next() * rooms.size());
    if (ai != bi) carveCorridor(grid, rooms[ai], rooms[bi], rng);
  }
  const int entryI = 0;
  const Room entry = rooms[entryI];
  int farI = 0, fd = -1;
  for (int i = 0; i < (int)rooms.size(); i++) {
    int d = std::abs(rooms[i].cx - entry.cx) + std::abs(rooms[i].cy - entry.cy);
    if (d > fd) { fd = d; farI = i; }
  }
  const Room far = rooms[farI];
  OptPt gate, savept;
  if (floor % 10 == 0) {
    std::vector<Pt> cells;
    for (int y = far.y; y < far.y + far.h; y++) for (int x = far.x; x < far.x + far.w; x++) cells.push_back({x, y});
    if (cells.size() >= 4) {
      if (floor < 100) gate = {true, cells[0].x, cells[0].y};
      savept = {true, cells[1].x, cells[1].y};
    } else {
      if (floor < 100) gate = {true, far.cx, far.cy};
      savept = {true, far.cx + 1, far.cy};
    }
  }
  auto reserved = [&](int x, int y) {
    return (entry.x == x && entry.y == y) || (far.cx == x && far.cy == y) ||
           (gate.has && gate.x == x && gate.y == y) || (savept.has && savept.x == x && savept.y == y);
  };
  OptPt trapDoor, trapSwitch;
  bool hasTrap = false; Room trapRoom;
  if (floor >= 5) {
    std::vector<int> cands;
    for (int i = 0; i < (int)rooms.size(); i++) if (i != entryI && i != farI && rooms[i].w >= 4 && rooms[i].h >= 4) cands.push_back(i);
    for (int ti = 0; ti < (int)cands.size() && !(trapDoor.has && trapSwitch.has); ti++) {
      const Room r = rooms[cands[fl(rng.next() * cands.size())]];
      struct Door { int x, y, ix, iy; };
      std::vector<Door> doors;
      for (int y = r.y; y < r.y + r.h; y++) for (int x = r.x; x < r.x + r.w; x++) {
        for (auto& d : {std::array<int, 2>{1, 0}, std::array<int, 2>{-1, 0}, std::array<int, 2>{0, 1}, std::array<int, 2>{0, -1}}) {
          int nx = x + d[0], ny = y + d[1];
          bool inRoom = (nx >= r.x && nx < r.x + r.w && ny >= r.y && ny < r.y + r.h);
          if (!inRoom && isFloorOf(grid, nx, ny) && !reserved(nx, ny)) doors.push_back({nx, ny, x, y});
        }
      }
      if (doors.empty()) continue;
      Door door = doors[fl(rng.next() * doors.size())];
      int swx = door.ix, swy = door.iy;
      if (reserved(swx, swy)) continue;
      trapDoor = {true, door.x, door.y};
      trapSwitch = {true, swx, swy};
      trapRoom = r; hasTrap = true;
    }
  }
  bool hasSecret = false; SecretWall secret;
  if (rng.next() < 0.5) {
    for (int att = 0; att < 120 && !hasSecret; att++) {
      int wx = 1 + fl(rng.next() * (MW - 2));
      int wy = 1 + fl(rng.next() * (MH - 2));
      if (grid.g[wy][wx] != T_WALL) continue;
      int outs[4][2]; int no = 0;
      for (auto& d : D4) if (isFloorOf(grid, wx + d[0], wy + d[1])) { outs[no][0] = d[0]; outs[no][1] = d[1]; no++; }
      if (no != 1) continue;
      int ox = wx - outs[0][0], oy = wy - outs[0][1];
      if (ox < 1 || oy < 1 || ox >= MW - 1 || oy >= MH - 1) continue;
      if (grid.g[oy][ox] != T_WALL) continue;
      if (reserved(wx, wy) || reserved(ox, oy)) continue;
      secret = {wx, wy, ox, oy}; hasSecret = true;
    }
  }
  out.entry = {entry.cx, entry.cy};
  out.exit = {far.cx, far.cy};
  out.gate = gate; out.savept = savept;
  out.hasTrap = hasTrap; out.trapRoom = trapRoom; out.trapDoor = trapDoor; out.trapSwitch = trapSwitch;
  out.hasSecret = hasSecret; out.secret = secret;
  return true;
}

bool validateMap(const Attempt& a) {
  Grid tmp = a.grid;
  // gridReachable は Pt 同士の到達判定。entry から exit/gate/savept へ
  if (!gridReachable(tmp, a.entry, a.exit)) return false;
  if (a.gate.has && !gridReachable(tmp, a.entry, {a.gate.x, a.gate.y})) return false;
  if (a.savept.has && !gridReachable(tmp, a.entry, {a.savept.x, a.savept.y})) return false;
  return true;
}

}  // namespace

void genMap(MapState& m, int floor, int32_t seed) {
  Rng rng(mapSeed(floor, seed));
  Attempt a;
  for (int att = 0; att < 10; att++) {
    if (genAttempt(a, floor, rng) && validateMap(a)) {
      std::memcpy(m.grid, a.grid.g, sizeof(m.grid));
      m.rooms = a.rooms; m.entry = a.entry; m.exit = a.exit;
      m.upstairs = {true, a.entry.x, a.entry.y};
      m.gate = (floor % 10 == 0 && floor < 100) ? a.gate : OptPt();
      m.savept = (floor % 10 == 0) ? a.savept : OptPt();
      m.hasTrapRoom = a.hasTrap; m.trapRoom = a.trapRoom; m.trapDoor = a.trapDoor; m.trapSwitch = a.trapSwitch;
      m.hasSecret = a.hasSecret; m.secretWall = a.secret;
      m.floor = floor; m.seed = seed; m.theme = themeIndex(floor);
      return;
    }
  }
  // fallbackMap
  m.clearGrid();
  for (int x = 2; x < MW - 2; x++) { m.grid[14][x] = T_FLOOR; m.grid[15][x] = T_FLOOR; }
  m.rooms.clear();
  Room r1; r1.x = 2; r1.y = 13; r1.w = 5; r1.h = 3; r1.cx = 4; r1.cy = 14;
  Room r2; r2.x = MW - 7; r2.y = 13; r2.w = 5; r2.h = 3; r2.cx = MW - 5; r2.cy = 14;
  m.rooms.push_back(r1); m.rooms.push_back(r2);
  m.entry = {4, 14}; m.exit = {MW - 5, 14};
  m.upstairs = {true, 4, 14};
  m.gate = (floor % 10 == 0 && floor < 100) ? OptPt{true, m.exit.x - 1, m.exit.y} : OptPt();
  m.savept = (floor % 10 == 0) ? OptPt{true, m.exit.x + 1, m.exit.y} : OptPt();
  m.hasTrapRoom = false; m.trapDoor = OptPt(); m.trapSwitch = OptPt(); m.hasSecret = false;
  m.floor = floor; m.seed = seed; m.theme = themeIndex(floor);
}

void placeHazards(MapState& m, int floor, Rng& rng) {
  auto& grid = m.grid;
  int thIdx = themeIndex(floor);
  auto reservedOf = [&](int x, int y) {
    return (m.entry.x == x && m.entry.y == y) || (m.exit.x == x && m.exit.y == y) ||
           (m.gate.has && m.gate.x == x && m.gate.y == y) || (m.savept.has && m.savept.x == x && m.savept.y == y) ||
           (m.trapDoor.has && m.trapDoor.x == x && m.trapDoor.y == y) ||
           (m.trapSwitch.has && m.trapSwitch.x == x && m.trapSwitch.y == y) ||
           (m.hasSecret && ((m.secretWall.x == x && m.secretWall.y == y) || (m.secretWall.ox == x && m.secretWall.oy == y)));
  };
  auto reach = [&]() {
    Grid g; std::memcpy(g.g, grid, sizeof(grid));
    return gridReachable(g, m.entry, m.exit);
  };
  auto freeCell = [&](int minD, Pt& out) {
    for (int i = 0; i < 200; i++) {
      int x = 1 + fl(rng.next() * (MW - 2));
      int y = 1 + fl(rng.next() * (MH - 2));
      if (grid[y][x] != T_FLOOR) continue;
      int d = std::abs(x - m.entry.x) + std::abs(y - m.entry.y);
      if (d < minD) continue;
      if (reservedOf(x, y)) continue;
      out = {x, y};
      return true;
    }
    return false;
  };
  auto pondNearWater = [&](int x, int y) {
    for (auto& d2 : D4) {
      int wx = x + d2[0], wy = y + d2[1];
      if (wx >= 0 && wy >= 0 && wx < MW && wy < MH && grid[wy][wx] == T_WATER) return true;
    }
    return false;
  };
  int nPond = 1 + (rng.next() < 0.5 ? 1 : 0);
  for (int pi = 0; pi < nPond; pi++) {
    Pt c; bool have = false;
    for (int t = 0; t < 30; t++) {
      Pt cc;
      if (!freeCell(6, cc)) break;
      if (!pondNearWater(cc.x, cc.y)) { c = cc; have = true; break; }
    }
    if (!have) continue;
    std::vector<Pt> pool{c};
    grid[c.y][c.x] = T_WATER;
    int psize = 4 + fl(rng.next() * 5);
    int pg = 0;
    while ((int)pool.size() < psize && pg < 60) {
      pg++;
      Pt b = pool[fl(rng.next() * pool.size())];
      const int* dd = D4[fl(rng.next() * 4)];
      int nx = b.x + dd[0], ny = b.y + dd[1];
      if (nx < 1 || ny < 1 || nx >= MW - 1 || ny >= MH - 1) continue;
      if (grid[ny][nx] != T_FLOOR) continue;
      if (reservedOf(nx, ny)) continue;
      bool merge = false;
      for (auto& d2 : D4) {
        int wx = nx + d2[0], wy = ny + d2[1];
        if (grid[wy][wx] == T_WATER) {
          bool inPool = false;
          for (auto& q : pool) if (q.x == wx && q.y == wy) { inPool = true; break; }
          if (!inPool) { merge = true; break; }
        }
      }
      if (merge) continue;
      grid[ny][nx] = T_WATER;
      pool.push_back({nx, ny});
    }
    if (!reach()) for (auto& q : pool) grid[q.y][q.x] = T_FLOOR;
  }
  int nPoison = floor < 10 ? 0 : std::min(20, 2 + floor / 7) * (thIdx == 4 ? 2 : 1);
  for (int i = 0; i < nPoison; i++) {
    Pt c;
    if (!freeCell(4, c)) continue;
    grid[c.y][c.x] = T_POISON;
    int size = 2 + fl(rng.next() * 6);
    int guard = 0;
    while (size > 0 && guard < 50) {
      guard++;
      const int* dd = D4[fl(rng.next() * 4)];
      int nx = c.x + dd[0], ny = c.y + dd[1];
      if (nx < 1 || ny < 1 || nx >= MW - 1 || ny >= MH - 1) continue;
      if (grid[ny][nx] != T_FLOOR) continue;
      if (reservedOf(nx, ny)) continue;
      grid[ny][nx] = T_POISON;
      c = {nx, ny};
      size--;
    }
  }
  int nPit = floor < 16 ? 0 : 1 + (floor - 10) / 15;
  for (int i = 0; i < nPit; i++) {
    Pt c;
    if (freeCell(4, c)) grid[c.y][c.x] = T_PIT;
  }
  std::vector<Room> big;
  for (auto& r : m.rooms) if (r.w >= 5 && r.h >= 5) big.push_back(r);
  for (auto& r : big) {
    int n = 1 + fl(rng.next() * 2);
    for (int i = 0; i < n; i++) {
      for (int t = 0; t < 30; t++) {
        int x = r.x + 1 + fl(rng.next() * (r.w - 2));
        int y = r.y + 1 + fl(rng.next() * (r.h - 2));
        if (grid[y][x] != T_FLOOR) continue;
        if (std::abs(x - r.cx) <= 1 && std::abs(y - r.cy) <= 1) continue;
        int d = std::abs(x - m.entry.x) + std::abs(y - m.entry.y);
        if (d < 5 || reservedOf(x, y)) continue;
        grid[y][x] = T_PILLAR;
        if (!reach()) grid[y][x] = T_FLOOR;
        break;
      }
    }
  }
}

}  // namespace kd
