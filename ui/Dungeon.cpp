// ダンジョンの画面: 地図・敵・効果・HUD・ボタン（docs/UI_DESIGN.md 4・5.1・6.1・9 章）。
#include <math.h>
#include <stdio.h>
#include <algorithm>
#include "App.h"
#include "Theme.h"

namespace kdui {

static std::string noExt(const char* n) { std::string s = n; size_t d = s.find('.'); if (d != std::string::npos) s.resize(d); return s; }

const kd::Enemy* App::bossShown() const {
  if (g_.screen != kd::Screen::Dungeon) return nullptr;
  for (auto& e : g_.dun.enemies) if (!e.dead && ((e.mini && e.mbFight) || (!e.mini && e.kind == kd::EnemyKind::Boss))) return &e;
  return nullptr;
}
void App::entPos(int uid, int tx, int ty, float& fx, float& fy, bool* moving) const {
  fx = (float)tx; fy = (float)ty;
  if (moving) *moving = false;
  if (tweens_.empty()) return;
  float p = tweenDur_ ? (float)(now_ - tweenT0_) / (float)tweenDur_ : 1;
  if (p >= 1) return;
  if (p < 0) p = 0;
  for (auto& t : tweens_) if (t.uid == uid) {
    int ax = t.fx, ay = t.fy, bx = t.tx, by = t.ty; float q = p;
    if (t.mid) { if (p < 0.5f) { bx = t.mx; by = t.my; q = p * 2; } else { ax = t.mx; ay = t.my; q = (p - 0.5f) * 2; } }   // 2 歩は途中のマスを通る
    if (abs(bx - ax) > 3 || abs(by - ay) > 3) return;   // 遠くへ飛ぶ移動（転移など）は滑らせない
    fx = ax + (bx - ax) * q; fy = ay + (by - ay) * q;
    if (moving) *moving = true;
    return;
  }
}

void App::drawDungeon() {
  bool busy = over_ != Over::None || !speech_.empty();
  zone(Z_MAP, view_.x, view_.y, view_.w, view_.h, false);
  drawView();
  std::string place = placeName();
  if (b_.round) { drawCap(place.c_str()); drawActionButtons(busy); drawRing(); }
  else { drawHud(264, true, place.c_str()); drawActionButtons(busy); }
  drawBossBar();
  drawToast();
  if (!speech_.empty()) { zone(Z_BLOCK, 0, 0, b_.w, b_.h, false); drawSpeech(); }
}

// ---- CoreS3: 上の帯 ----
void App::drawHud(int w, bool menu, const char* place) {
  int ox = menu ? view_.x : 0;
  if (menu) zone(Z_MENU, ox, 0, w, 30, false);
  if (!c_.live() || c_.cy0 >= 24) return;
  kd::Derived dv = g_.derived(); double hp = hpNow(), mp = mpNow();
  c_.fill(ox, 0, w, 24, HEAD); c_.fill(ox, 23, w, 1, LINE);
  char buf[40];
  c_.text(S, ox + 3, 0, "HP", HPTXT); bar(ox + 18, 2, 84, 9, hp / dv.hpMax, hp / dv.hpMax > 0.3 ? RED : rgb(255, 120, 40), RED_D);
  snprintf(buf, sizeof buf, "%d/%d", (int)ceil(hp), (int)dv.hpMax); c_.text(S, ox + 105, 0, buf, INK);
  c_.text(S, ox + 3, 11, "MP", MPTXT); bar(ox + 18, 13, 84, 9, mp / dv.mpMax, BLUE, BLUE_D);
  snprintf(buf, sizeof buf, "%d/%d", (int)ceil(mp), (int)dv.mpMax); c_.text(S, ox + 105, 11, buf, INK);
  int x = ox + (w <= 264 ? 151 : 180);
  c_.text(S, x, 0, place, GOLD);
  Image gi = img("icon_gold"); c_.image(gi, 0, x, 12);
  snprintf(buf, sizeof buf, "%dG", g_.save.gold); int gw = c_.text(S, x + 14, 11, buf, GOLD);
  snprintf(buf, sizeof buf, "Lv%d", g_.save.lv); c_.text(S, x + 20 + gw, 11, buf, DIM);
  if (menu) for (int k = 0; k < 3; k++) c_.fill(ox + w - 13, 13 + k * 3, 10, 1, DIM);
}

// ---- StopWatch: ふちの輪と上の帽子 ----
void App::drawRing() {
  if (!c_.live()) return;
  int cx = b_.w / 2; kd::Derived dv = g_.derived(); double hf = hpNow() / dv.hpMax, mf = mpNow() / dv.mpMax;
  if (hf < 0) hf = 0;
  if (hf > 1) hf = 1;
  if (mf < 0) mf = 0;
  if (mf > 1) mf = 1;
  // 輪の画素を 1 回だけなめる（角度は 0 = 右・時計回り。HP は 100°→260°、MP は 440°→280° へ伸びる）
  const int r0 = 221, r1 = 233; const float hEnd = 100 + 160 * (float)hf, mStart = 440 - 160 * (float)mf;
  const uint16_t hcol = hf > 0.3 ? RED : rgb(255, 120, 40), base = rgb(10, 9, 8);
  for (int j = c_.cy0; j < c_.cy1; j++) {
    int dy = j - cx; if (dy < -r1 || dy > r1) continue;
    int hw = (int)sqrtf((float)(r1 * r1 - dy * dy)), hi = (dy > -r0 && dy < r0) ? (int)sqrtf((float)(r0 * r0 - dy * dy)) : -1;
    for (int side = 0; side < 2; side++) {
      int xa = side ? cx + (hi < 0 ? 0 : hi + 1) : cx - hw, xb = side ? cx + hw + 1 : cx - (hi < 0 ? 0 : hi);
      if (xa < c_.cx0) xa = c_.cx0;
      if (xb > c_.cx1) xb = c_.cx1;
      for (int i = xa; i < xb; i++) {
        int ddx = i - cx, d2 = ddx * ddx + dy * dy; uint16_t col = base;
        if (d2 >= 222 * 222 && d2 <= 232 * 232) {
          float a = atan2f((float)dy, (float)ddx) * 57.29578f; if (a < 0) a += 360;
          if (a >= 100 && a <= 260) col = a <= hEnd && hf > 0 ? hcol : RED_D;
          else { float a2 = a < 90 ? a + 360 : a; if (a2 >= 280 && a2 <= 440) col = a2 >= mStart && mf > 0 ? BLUE : BLUE_D; }
        }
        *c_.at(i, j) = col;
      }
    }
  }
}
void App::drawCap(const char* place) {
  if (!c_.live() || c_.cy0 >= 58) return;
  int cx = b_.w / 2;
  for (int y = c_.cy0; y < c_.cy1 && y < 58; y++) { int hw = halfW(y, 221); c_.blend(cx - hw, y, 2 * hw, 1, rgb(10, 9, 8), 216); }
  kd::Derived dv = g_.derived(); char a[32], b2[32];
  c_.text(Sb, cx, 14, place, GOLD, C);
  snprintf(a, sizeof a, "HP %d/%d", (int)ceil(hpNow()), (int)dv.hpMax); snprintf(b2, sizeof b2, "MP %d/%d", (int)ceil(mpNow()), (int)dv.mpMax);
  int w = textWidth(S, a) + 16 + textWidth(S, b2), x = cx - w / 2;
  c_.text(S, x, 35, a, HPTXT); c_.text(S, x + textWidth(S, a) + 16, 35, b2, MPTXT);
}

// ---- 技・薬・待機・攻撃 ----
void App::drawActionButtons(bool dim) {
  const kd::Player& p = g_.dun.player; const kd::JobDef& job = kd::JOBS[g_.save.job];
  int pots = potionCount(0) + potionCount(1) + potionCount(2);
  const char* wl = waitLabel(); bool ctx = strcmp(wl, "待機") != 0;
  Image wim = itemIcon(g_.save.equip[0]);
  char buf[24];
  if (!b_.round) {
    int cx = set_.leftHand ? 0 : 264;
    for (int i = 0; i < 6; i++) {
      int y = i * 40;
      if (i < 3) {
        bool lack = p.mp < job.skills[i].mp, cd = p.skillCd[i] > 0;
        Tone t = cd || lack ? TOFF : i == 2 ? TP : TN;
        button(dim ? Z_NONE : Z_SK + i, cx, y, 56, 40, "", t);
        c_.text(B, cx + 28, y + 4, kSkillShort[g_.save.job][i], toneInk(t), C);
        if (cd) snprintf(buf, sizeof buf, "あと%d", p.skillCd[i]); else snprintf(buf, sizeof buf, "MP%d", job.skills[i].mp);
        c_.text(S, cx + 28, y + 23, buf, cd ? DIM : lack ? rgb(255, 120, 120) : MPTXT, C);
      } else if (i == 3) {
        button(dim ? Z_NONE : Z_POTION, cx, y, 56, 40, "", over_ == Over::Potion ? TSEL : pots ? TN : TOFF);
        Image im = img("icon_potion_s"); c_.image(im, 0, cx + 5, y + 8, false, pots ? TintNone : TintDim);
        snprintf(buf, sizeof buf, "×%d", pots); c_.text(B, cx + 31, y + 12, buf, pots ? INK : OFFC);
      } else if (i == 4) button(dim ? Z_NONE : Z_WAIT, cx, y, 56, 40, wl, ctx ? TP : TN);
      else {
        button(dim ? Z_NONE : Z_ATK, cx, y, 56, 40, "", TN);
        if (wim.ok()) { c_.image(wim, 0, cx + 2, y + 8); c_.text(S, cx + 27, y + 14, "攻撃", INK); } else c_.text(M, cx + 28, y + 12, "攻撃", INK, C);
      }
    }
    return;
  }
  int c0 = b_.w / 2;
  for (int i = 0; i < 7; i++) {
    float a = (90 + (3 - i) * 21) * 0.0174533f; int x = (int)(c0 + 182 * cosf(a)), y = (int)(c0 + 182 * sinf(a)), r = 32;
    if (dim) { discBtn(Z_NONE, x, y, r, TOFF, 150); continue; }
    if (i == 0) { discBtn(Z_MENU, x, y, r, TN, 235, false); if (c_.live()) for (int k = 0; k < 3; k++) c_.fill(x - 12, y - 10 + k * 8, 24, 3, INK); }
    else if (i == 1) {
      discBtn(Z_POTION, x, y, r, pots ? TN : TOFF, 235, false);
      Image im = img("icon_potion_s"); c_.image(im, 0, x - im.w / 2, y - 7 - im.h / 2, false, pots ? TintNone : TintDim);
      snprintf(buf, sizeof buf, "×%d", pots); c_.text(S, x, y + 9, buf, pots ? INK : OFFC, C);
    } else if (i <= 4) {
      int k = i - 2; bool lack = p.mp < job.skills[k].mp, cd = p.skillCd[k] > 0; Tone t = cd || lack ? TOFF : k == 2 ? TP : TN;
      discBtn(Z_SK + k, x, y, r, t, 235, false);
      c_.text(M, x, y - 23, kSkillShort[g_.save.job][k], toneInk(t), C);
      if (cd) snprintf(buf, sizeof buf, "あと%d", p.skillCd[k]); else snprintf(buf, sizeof buf, "MP%d", job.skills[k].mp);
      c_.text(S, x, y + 4, buf, cd ? DIM : lack ? rgb(255, 120, 120) : MPTXT, C);
    } else if (i == 5) { discBtn(Z_WAIT, x, y, r, ctx ? TP : TN, 235, false); c_.text(M, x, y - 12, wl, toneInk(ctx ? TP : TN), C); }
    else {
      discBtn(Z_ATK, x, y, r, TN, 235, false);
      if (wim.ok()) { c_.image(wim, 0, x - wim.w / 2, y - 8 - wim.h / 2); c_.text(S, x, y + 9, "攻撃", INK, C); } else c_.text(M, x, y - 12, "攻撃", INK, C);
    }
  }
}

void App::drawBossBar() {
  const kd::Enemy* e = bossShown();
  if (!e || !c_.live()) return;
  double f = e->hpMax > 0 ? (double)e->hp / e->hpMax : 0; uint16_t col = e->mini ? rgb24(e->col) : rgb(232, 148, 46);
  if (!b_.round) {
    int cx = view_.x + 132; std::string n = std::string(e->name) + (e->mini ? " [中ボス]" : "");
    c_.textOutlined(S, cx, 27, n.c_str(), GOLD, C); bar(cx - 100, 41, 200, 9, f, col, rgb(30, 20, 10));
  } else { int cx = b_.w / 2; c_.textOutlined(S, cx, 60, e->name, GOLD, C); bar(cx - 120, 80, 240, 12, f, col, rgb(30, 20, 10)); }
}

// ---- 地図と、その上の物 ----
void App::drawView() {
  if (!c_.live()) return;
  const kd::MapState& m = g_.map; const kd::DungeonState& d = g_.dun; const kd::Player& pl = d.player;
  c_.clip(view_.x, view_.y, view_.w, view_.h);
  if (c_.cx1 <= c_.cx0 || c_.cy1 <= c_.cy0) { c_.noClip(); return; }
  float pfx, pfy; bool pmove; entPos(-1, pl.tx, pl.ty, pfx, pfy, &pmove);
  auto sxOf = [&](float tx) { return ppx_ + (int)lroundf((tx - pfx) * T); };
  auto syOf = [&](float ty) { return ppy_ + (int)lroundf((ty - pfy) * T); };
  int tx0 = (int)floorf(pfx + (float)(c_.cx0 - ppx_) / T) - 1, tx1 = (int)ceilf(pfx + (float)(c_.cx1 - ppx_) / T) + 1;
  int ty0 = (int)floorf(pfy + (float)(c_.cy0 - ppy_) / T) - 1, ty1 = (int)ceilf(pfy + (float)(c_.cy1 - ppy_) / T) + 1;
  auto tileAt = [&](int x, int y) -> int { return x < 0 || y < 0 || x >= kd::MW || y >= kd::MH ? (int)kd::T_WALL : (int)m.grid[y][x]; };
  auto open = [&](int x, int y) { int t = tileAt(x, y); return t != kd::T_WALL && t != kd::T_PILLAR && t != kd::T_LOCKDOOR; };
  Image floorIm = img(noExt(kd::THEMES[d.theme].floorTile).c_str()), wallIm = img("tile_wall"), waterIm = img("tile_water"), grassIm = img("tile_grass"), stoneIm = img("tile_stone");
  auto onBand = [&](int sy, int h) { return sy < c_.cy1 && sy + h > c_.cy0; };
  // 床と壁
  for (int ty = ty0; ty <= ty1; ty++) {
    int sy = syOf((float)ty);
    if (!onBand(sy, T)) continue;
    for (int tx = tx0; tx <= tx1; tx++) {
      int sx = sxOf((float)tx);
      if (sx >= c_.cx1 || sx + T <= c_.cx0) continue;
      if (tx < 0 || ty < 0 || tx >= kd::MW || ty >= kd::MH) { c_.fill(sx, sy, T, T, BLACK); continue; }
      int t = m.grid[ty][tx];
      if (t == kd::T_WALL || t == kd::T_LOCKDOOR) {
        bool below = open(tx, ty + 1);
        c_.image(wallIm, 0, sx, sy);
        c_.blend(sx, sy, T, T, BLACK, below ? 108 : 128);
        c_.blend(sx, sy, T, T / 12 > 0 ? T / 12 : 1, WHITE, 33);
        if (below) { c_.blend(sx, sy + T - T / 3, T, T / 3, BLACK, 102); c_.blend(sx, sy + T - T / 3, T, 1, WHITE, 20); } else c_.blend(sx, sy + T - 2, T, 2, BLACK, 128);
        if (t == kd::T_LOCKDOOR) { c_.fill(sx + 3, sy, T - 6, T, rgb(90, 82, 72)); c_.fill(sx + 3, sy + T / 4, T - 6, 3, rgb(40, 40, 46)); c_.fill(sx + 3, sy + T * 2 / 3, T - 6, 3, rgb(40, 40, 46)); }
        if (m.hasSecret && !d.secretOpen && m.secretWall.x == tx && m.secretWall.y == ty) { if (g_.save.eyeOpen) { c_.blend(sx, sy, T, T, GOLD, 90); c_.text(Sb, sx + T / 2, sy + (T - Sb.h()) / 2, "?", GOLD, C); } else c_.blend(sx, sy, T, T, rgb(255, 240, 200), 26); }
        continue;
      }
      if (t == kd::T_WATER) { c_.image(waterIm, 0, sx, sy); continue; }
      uint32_t v = (((uint32_t)tx * 73856093u) ^ ((uint32_t)ty * 19349663u)) % 100u;
      c_.image(t == kd::T_FLOOR && v < 10 ? grassIm : t == kd::T_FLOOR && v < 20 ? stoneIm : floorIm, 0, sx, sy);
      if (t == kd::T_POISON) c_.blend(sx, sy, T, T, rgb(90, 200, 70), 77);
      else if (t == kd::T_PIT) { c_.fill(sx + 2, sy + 3, T - 4, T - 5, rgb(4, 3, 2)); c_.blend(sx + 2, sy + 3, T - 4, 2, rgb(255, 220, 150), 40); }
      else if (t == kd::T_PILLAR) { c_.blend(sx + T / 2, sy + T * 2 / 3, T / 2, T / 4, BLACK, 77); c_.fill(sx + T / 6, sy, T - T / 3, T - T / 6, rgb(107, 101, 88)); c_.fill(sx + T / 6, sy, T - T / 3, 2, rgb(140, 134, 120)); c_.fill(sx + T / 6, sy + T - T / 6 - T / 5, T - T / 3, T / 5, rgb(74, 69, 60)); }
      if (!open(tx, ty - 1)) for (int k = 0; k < T / 3; k++) c_.blend(sx, sy + k, T, 1, BLACK, 115 - 115 * k / (T / 3));
    }
  }
  // マスの色（狙い・突進の予告・効果）
  bool showFace = aim_.empty();
  for (auto& a : aim_) { int sx = sxOf((float)a.x), sy = syOf((float)a.y); if (onBand(sy, T)) { c_.blend(sx + 1, sy + 1, T - 2, T - 2, GOLD, 51); c_.frame(sx + 1, sy + 1, T - 2, T - 2, mix(BLACK, GOLD, 150)); } }
  for (auto& w : d.warnings) for (auto& q : w.path) { int sx = sxOf((float)q.x), sy = syOf((float)q.y); if (onBand(sy, T)) { c_.blend(sx + 1, sy + 1, T - 2, T - 2, rgb(255, 60, 40), 97); c_.frame(sx + 1, sy + 1, T - 2, T - 2, rgb(255, 90, 60)); } }
  // 置いてある物
  auto centered = [&](const Image& im, int tx, int ty) { int sx = sxOf((float)tx), sy = syOf((float)ty); if (onBand(sy - T, 3 * T)) c_.image(im, 0, sx + T / 2 - im.w / 2, sy + T / 2 - im.h / 2); };
  centered(img("stairs"), m.exit.x, m.exit.y);
  if (m.upstairs.has) { centered(img("stairs_up"), m.upstairs.x, m.upstairs.y); int sx = sxOf((float)m.upstairs.x), sy = syOf((float)m.upstairs.y); if (onBand(sy, T)) c_.tri(sx + T / 2, sy + T / 2 - 1, T / 4, 3, GREEN); }
  if (m.gate.has) centered(img("gate"), m.gate.x, m.gate.y);
  if (m.savept.has) centered(img("savepoint"), m.savept.x, m.savept.y);
  if (m.trapSwitch.has && !d.trapDoorLocked) { int sx = sxOf((float)m.trapSwitch.x), sy = syOf((float)m.trapSwitch.y); if (onBand(sy, T)) { c_.fill(sx + T / 3, sy + T / 3, T / 3, T / 3, rgb(200, 160, 60)); c_.frame(sx + T / 3, sy + T / 3, T / 3, T / 3, rgb(90, 60, 20)); } }
  for (auto& tr : d.traps) {
    if (!tr.armed) continue;
    int sx = sxOf((float)tr.tx), sy = syOf((float)tr.ty);
    if (!onBand(sy, T)) continue;
    if (tr.kind == kd::TrapKind::Spike) for (int i = 0; i < 4; i++) c_.tri(sx + T / 4 + (i % 2) * T / 2, sy + T / 4 + (i / 2) * T / 2 + 1, T / 7 + 1, 3, rgb(200, 200, 210));
    else c_.circle(sx + T / 2, sy + T / 2, T / 3, 2, PURPLE);
  }
  Image chestIm = img("chest");
  for (auto& ch : d.chests) if (!ch.open) { int sx = sxOf((float)ch.tx), sy = syOf((float)ch.ty); if (onBand(sy - T, 2 * T)) c_.image(chestIm, 0, sx + T / 2 - chestIm.w / 2, sy + T - 1 - chestIm.h); }
  for (auto& dr : d.drops) {
    if (dr.got) continue;
    int sx = sxOf((float)dr.tx), sy = syOf((float)dr.ty);
    if (!onBand(sy, T)) continue;
    if (dr.item == kd::DROP_GOLD) { c_.disc(sx + T / 2, sy + T / 2, T / 6 + 1, rgb(140, 100, 20)); c_.disc(sx + T / 2, sy + T / 2, T / 6, GOLD); }
    else if (dr.item == kd::DROP_EXP) c_.disc(sx + T / 2, sy + T / 2, T / 8, rgb(126, 200, 255));
    else { Image im = itemIcon(dr.item); c_.image(im, 0, sx + T / 2 - im.w / 2, sy + T / 2 - im.h / 2); }
  }
  for (auto& f : flashes_) { int sx = sxOf((float)f.tx), sy = syOf((float)f.ty); if (onBand(sy, T)) c_.blend(sx, sy, T, T, f.col, 140); }
  // 敵・召喚獣・自分（奥から手前へ）
  struct Ent { int kind; const kd::Enemy* e; int ty; };
  Ent ents[48]; int n = 0;
  for (auto& e : d.enemies) if (!e.dead && n < 46 && abs(e.tx - pl.tx) <= 12 && abs(e.ty - pl.ty) <= 12) ents[n++] = {0, &e, e.ty};
  if (pl.hasSummon) ents[n++] = {1, nullptr, pl.summon.ty};
  ents[n++] = {2, nullptr, pl.ty};
  std::sort(ents, ents + n, [](const Ent& a, const Ent& b) { return a.ty != b.ty ? a.ty < b.ty : a.kind < b.kind; });
  for (int i = 0; i < n; i++) {
    const Ent& en = ents[i];
    if (en.kind == 2) {
      int sx = ppx_, sy = ppy_, cx = sx + T / 2, by = sy + T - 1; const int* v = kd::DIRS[pl.dirIdx & 7];
      if (showFace) { int fx = sxOf((float)(pl.tx + v[0])), fy = syOf((float)(pl.ty + v[1])); if (!pmove) c_.blend(fx + 2, fy + 2, T - 4, T - 4, GOLD, 41); }
      c_.blend(cx - T / 3, by - 2, T * 2 / 3, 3, BLACK, 90);
      uint32_t at; int anim = playerAnim(at, pmove);
      drawJob(g_.save.job, anim, pl.dirIdx & 7, at, cx, by - (g_.playerFlying() ? 4 : 0), playerHitUntil_ ? TintDark : TintNone);
      if (pl.charging) c_.circle(cx, sy + T / 2, T / 2 + 2, 2, CYAN);
      if (pl.guardT > 0) c_.circle(cx, sy + T / 2, T / 2 + 4, 1, rgb(138, 232, 255));
      continue;
    }
    if (en.kind == 1) {   // 召喚獣: 向き・動きで描き分ける（ジョブと同じ絵の束）
      const kd::SummonUnit& su = pl.summon; float fx, fy; bool mv; entPos(-2, su.tx, su.ty, fx, fy, &mv);
      int sx = sxOf(fx), sy = syOf(fy), cx = sx + T / 2, by = sy + T - 1;
      if (!onBand(sy - 3 * T, 5 * T)) continue;
      JobSprites& ss = summonSprites(su.idx);
      int anim = sumAttacking_ ? kd::SpriteSet::Attack : mv ? kd::SpriteSet::Walk : kd::SpriteSet::Idle;
      uint32_t at = sumAttacking_ ? now_ - sumAtkT0_ : mv ? now_ - tweenT0_ : now_;
      c_.blend(cx - T / 3, by - 2, T * 2 / 3, 3, BLACK, 90);
      drawBundle(ss, anim, su.dirIdx & 7, at, cx, by, sumHitUntil_ ? TintDark : TintNone);
      int hh = ss.set.ok() ? ss.set.footY(kd::SpriteSet::Idle) : T;
      if (su.hp < su.hpMax && su.hpMax > 0) { int w = T - 4, bh = T > 24 ? 4 : 3; c_.fill(cx - w / 2, by - hh - 5, w, bh, BLACK); int fw = (int)((double)w * su.hp / su.hpMax); c_.fill(cx - w / 2, by - hh - 5, fw < 1 ? 1 : fw, bh, GREEN); }
      char b2[8]; snprintf(b2, sizeof b2, "%d", su.stage); c_.textOutlined(S, cx + T / 2 - 2, by - S.h(), b2, GOLD, C);
      continue;
    }
    float fx, fy; bool mv; entPos(en.e->uid, en.e->tx, en.e->ty, fx, fy, &mv);
    int uid = en.e->uid; const char* name = en.e->defIdx >= 0 && kd::ENEMIES[en.e->defIdx].mimic ? "chest" : en.e->id; bool flip = kd::DIRS[en.e->dirIdx & 7][0] < 0;
    int sx = sxOf(fx), sy = syOf(fy), cx = sx + T / 2, by = sy + T - 1;
    Image im = img(name);
    if (!onBand(by - im.h - 20, im.h + 24)) continue;
    c_.blend(cx - im.w / 3, by - 2, im.w * 2 / 3, 3, BLACK, 90);
    bool hitNow = false;
    if (hitUntil_) for (int u : hitUids_) if (u == uid) hitNow = true;
    if (im.ok()) c_.image(im, mv ? 1 : 0, cx - im.w / 2, by - im.h, flip, hitNow ? TintWhite : TintNone);
    else c_.disc(cx, sy + T / 2, T / 3, rgb24(en.e->col));
    int top = by - (im.ok() ? im.h : T) - 5;
    const kd::Enemy& e = *en.e; bool boss = e.mini || e.kind == kd::EnemyKind::Boss;
    if (e.hp < e.hpMax && !boss) { int w = T - 4, hh = T > 24 ? 4 : 3; c_.fill(cx - w / 2, top, w, hh, BLACK); int fw = (int)((double)w * e.hp / e.hpMax); c_.fill(cx - w / 2, top, fw < 1 ? 1 : fw, hh, RED); }
    if (e.chargeWarn.active) c_.textOutlined(S, cx, top - S.h(), "!突進", rgb(255, 110, 80), C);
    else if (e.freezeT > 0) c_.textOutlined(S, cx, top - S.h(), "凍結", CYAN, C);
    else if (e.mini && !e.mbFight) c_.textOutlined(S, cx, top - S.h() + 2, "…", WHITE, C);
  }
  // 弾
  for (auto& bl : d.ebullets) { int sx = sxOf((float)bl.tx), sy = syOf((float)bl.ty); if (onBand(sy, T)) { c_.disc(sx + T / 2, sy + T / 2, T / 5 + 2, rgb(255, 120, 40), 110); c_.disc(sx + T / 2, sy + T / 2, T / 5, rgb(255, 200, 120)); } }
  for (auto& bl : d.pbullets) { int sx = sxOf((float)bl.tx), sy = syOf((float)bl.ty); if (onBand(sy, T)) { c_.disc(sx + T / 2, sy + T / 2, T / 6 + 1, bl.col ? rgb24(bl.col) : CYAN); c_.disc(sx + T / 2, sy + T / 2, T / 8, WHITE); } }
  // 数字
  for (auto& f : floats_) {
    float age = (float)(now_ - f.t0) / 700.0f;
    int x = sxOf(f.x - 0.5f) + T / 2, y = syOf(f.y - 0.5f - 0.5f * age) - Sb.h() / 2;
    if (onBand(y - 2, Sb.h() + 4)) c_.textOutlined(Sb, x, y, f.s.c_str(), f.col, C);
  }
  // 画面の外の近い敵は、ふちの赤い三角で知らせる
  for (auto& e : d.enemies) {
    if (e.dead) continue;
    int ddx = e.tx - pl.tx, ddy = e.ty - pl.ty;
    if (abs(ddx) > 8 || abs(ddy) > 8) continue;
    int cx = sxOf((float)e.tx) + T / 2, cy = syOf((float)e.ty) + T / 2;
    int dir = ((int)floorf((atan2f((float)ddy, (float)ddx) * 57.29578f + 22.5f) / 45.0f) % 8 + 8) % 8;
    if (b_.round) {
      int c0 = b_.w / 2; float dd = hypotf((float)(cx - c0), (float)(cy - c0));
      if (dd <= 218) continue;
      float a = atan2f((float)(cy - c0), (float)(cx - c0)); int ex = c0 + (int)(206 * cosf(a)), ey = c0 + (int)(206 * sinf(a));
      if (onBand(ey - 10, 20)) c_.arrow8(ex, ey, 9, dir, rgb(255, 70, 60));
    } else {
      if (cx >= view_.x && cx < view_.x + view_.w && cy >= view_.y && cy < view_.y + view_.h) continue;
      int ex = cx < view_.x + 7 ? view_.x + 7 : cx > view_.x + view_.w - 8 ? view_.x + view_.w - 8 : cx, ey = cy < view_.y + 7 ? view_.y + 7 : cy > view_.y + view_.h - 8 ? view_.y + view_.h - 8 : cy;
      if (onBand(ey - 8, 16)) c_.arrow8(ex, ey, 7, dir, rgb(255, 70, 60));
    }
  }
  if (screenFlashUntil_) c_.blend(c_.cx0, c_.cy0, c_.cx1 - c_.cx0, c_.cy1 - c_.cy0, WHITE, 110);
  c_.noClip();
}

}  // namespace kdui
