// セーブの直列化（NVS に置く。2KB 以下・先頭 1 byte が版）
#include "Game.h"
#include <cstring>

namespace kd {
namespace {
struct W {
  std::vector<uint8_t> b;
  void u8(uint32_t v) { b.push_back((uint8_t)v); }
  void var(uint32_t v) { while (v >= 0x80) { b.push_back((uint8_t)(v | 0x80)); v >>= 7; } b.push_back((uint8_t)v); }
  void f64(double d) { uint8_t t[8]; std::memcpy(t, &d, 8); for (int i = 0; i < 8; i++) b.push_back(t[i]); }
};
struct Rd {
  const uint8_t* p; size_t n, i = 0; bool ok = true;
  Rd(const uint8_t* d, size_t len) : p(d), n(len) {}
  uint32_t u8() { if (i >= n) { ok = false; return 0; } return p[i++]; }
  uint32_t var() { uint32_t v = 0; int sh = 0; for (;;) { uint32_t c = u8(); if (!ok) return 0; v |= (c & 0x7F) << sh; if (!(c & 0x80)) break; sh += 7; if (sh > 28) { ok = false; return 0; } } return v; }
  double f64() { if (i + 8 > n) { ok = false; return 0; } double d; std::memcpy(&d, p + i, 8); i += 8; return d; }
};
uint16_t checksum(const uint8_t* d, size_t n) { uint32_t a = 1, b = 0; for (size_t i = 0; i < n; i++) { a = (a + d[i]) % 65521; b = (b + a) % 65521; } return (uint16_t)((b << 8) ^ a ^ (b >> 8)); }
}  // namespace

std::vector<uint8_t> serialize(const Save& in) {
  Save s = in;
  // 袋が極端に大きいときだけ、同じ物をまとめて 2KB に収める
  if (s.inv.size() > 300) {
    std::vector<InvEntry> m;
    for (auto& e : s.inv) { bool f = false; for (auto& x : m) if (x.item == e.item) { x.n += e.n; f = true; break; } if (!f) m.push_back(e); }
    s.inv = m;
  }
  W w;
  w.u8(SAVE_VERSION);
  w.u8(s.job); w.var(s.lv); w.var(s.xp); w.var(s.gold);
  w.f64(s.hp); w.f64(s.mp);
  w.f64(s.stats.hp); w.f64(s.stats.mp); w.f64(s.stats.atk); w.f64(s.stats.mag); w.f64(s.stats.def); w.f64(s.stats.spd);
  for (int i = 0; i < 3; i++) w.u8((uint32_t)(s.equip[i] + 1));
  w.var((uint32_t)s.inv.size());
  for (auto& e : s.inv) { w.u8((uint32_t)e.item); w.var((uint32_t)e.n); }
  w.var((uint32_t)s.mastery.size());
  for (auto& m : s.mastery) { w.u8((uint32_t)m.first); w.f64(m.second); }
  w.f64(s.magicXp);
  w.var((uint32_t)s.summons.size());
  for (auto& m : s.summons) { w.u8((uint32_t)m.first); w.u8((uint32_t)m.second); }
  w.u8((s.bossDown ? 1 : 0) | (s.cleared ? 2 : 0) | (s.eyeOpen ? 4 : 0) | (s.resBgmPending ? 8 : 0));
  w.u8((uint32_t)s.maxFloor);
  for (int i = 0; i < 13; i++) { uint8_t v = 0; for (int k = 0; k < 8; k++) { int f = i * 8 + k; if (f <= 100 && s.floorsVisited[f]) v |= (uint8_t)(1 << k); } w.u8(v); }
  w.var((uint32_t)s.teleQueue.size());
  for (auto& t : s.teleQueue) { w.u8((uint32_t)t.floor); w.u8((uint32_t)t.enemy); }
  uint32_t mb = 0;
  for (int f = 10; f <= 90; f += 10) if (s.miniBossDefeated[f]) mb |= 1u << (f / 10 - 1);
  w.u8(mb & 0xFF); w.u8(mb >> 8);
  w.u8((uint32_t)(s.carrySummon + 1));
  uint16_t c = checksum(w.b.data(), w.b.size());
  w.u8(c & 0xFF); w.u8(c >> 8);
  return w.b;
}

bool deserialize(const uint8_t* data, size_t len, Save& out) {
  if (len < 4 || len > (size_t)SAVE_MAX_BYTES) return false;
  uint16_t c = checksum(data, len - 2);
  if (data[len - 2] != (c & 0xFF) || data[len - 1] != (c >> 8)) return false;
  Rd r(data, len - 2);
  uint32_t ver = r.u8();
  if (ver != 1 && ver != (uint32_t)SAVE_VERSION) return false;
  Save s;
  uint32_t job = r.u8();
  if (job >= (uint32_t)JOB_COUNT) return false;
  s.job = (int)job; s.lv = (int)r.var(); s.xp = (int)r.var(); s.gold = (int)r.var();
  s.hp = r.f64(); s.mp = r.f64();
  s.stats.hp = r.f64(); s.stats.mp = r.f64(); s.stats.atk = r.f64(); s.stats.mag = r.f64(); s.stats.def = r.f64(); s.stats.spd = r.f64();
  for (int i = 0; i < 3; i++) { int v = (int)r.u8() - 1; if (v >= ITEM_COUNT) return false; s.equip[i] = v; }
  uint32_t n = r.var();
  if (n > 2000) return false;
  for (uint32_t i = 0; i < n; i++) { InvEntry e; e.item = (int)r.u8(); e.n = (int)r.var(); if (e.item >= ITEM_COUNT) return false; s.inv.push_back(e); }
  n = r.var();
  if (n > 100) return false;
  for (uint32_t i = 0; i < n; i++) { int it = (int)r.u8(); double v = r.f64(); if (it >= ITEM_COUNT) return false; s.mastery.push_back({it, v}); }
  s.magicXp = r.f64();
  n = r.var();
  if (n > 5) return false;
  for (uint32_t i = 0; i < n; i++) { int idx = (int)r.u8(), st = (int)r.u8(); if (idx >= 5 || st < 1 || st > 10) return false; s.summons.push_back({idx, st}); }
  uint32_t fl = r.u8();
  s.bossDown = fl & 1; s.cleared = fl & 2; s.eyeOpen = fl & 4; s.resBgmPending = fl & 8;
  s.maxFloor = (int)r.u8();
  for (int i = 0; i < 13; i++) { uint32_t v = r.u8(); for (int k = 0; k < 8; k++) { int f = i * 8 + k; if (f <= 100) s.floorsVisited[f] = (v >> k) & 1; } }
  n = r.var();
  if (n > 500) return false;
  for (uint32_t i = 0; i < n; i++) { TeleEntry t; t.floor = (int)r.u8(); t.enemy = (int)r.u8(); if (t.floor > 100 || t.enemy >= ENEMY_COUNT) return false; s.teleQueue.push_back(t); }
  uint32_t mb = r.u8(); mb |= r.u8() << 8;
  for (int f = 10; f <= 90; f += 10) s.miniBossDefeated[f] = (mb >> (f / 10 - 1)) & 1;
  if (ver >= 2) { int c = (int)r.u8() - 1; if (c >= 5) return false; s.carrySummon = c; }
  if (!r.ok || r.i != len - 2) return false;
  if (s.lv < 1 || s.maxFloor < 1 || s.maxFloor > 100) return false;
  out = s;
  return true;
}

}  // namespace kd
