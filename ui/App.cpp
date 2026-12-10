// 画面の土台: 帯へ描いて送る・押せる所・部品・入力の解釈・core の出来事の受け取り。
#include "App.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "Theme.h"
#if defined(ESP_PLATFORM)
#include <esp_heap_caps.h>
#endif

namespace kdui {
using kd::Action;

App::App(const Board& b, Host& host, kd::Game& game, const Settings& set) : b_(b), host_(host), g_(game), set_(set) {
  bandH_ = 24;
  // 帯は内蔵 RAM に置く（PSRAM への書き込みは遅い。ふつうの malloc は大きいと PSRAM へ行く）
#if defined(ESP_PLATFORM)
  band_ = (uint16_t*)heap_caps_malloc((size_t)b_.w * bandH_ * 2, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
#else
  band_ = (uint16_t*)malloc((size_t)b_.w * bandH_ * 2);
#endif
  if (b_.round) {
    S = {&kdfont::kFace16, 1, false}; Sb = {&kdfont::kFace16, 1, true}; M = {&kdfont::kFace24, 1, false}; B = {&kdfont::kFace24, 1, true};
    Lg = {&kdfont::kFace16, 2, true}; XL = {&kdfont::kFace16, 4, true};
  } else {
    S = {&kdfont::kFace12, 1, false}; Sb = {&kdfont::kFace12, 1, true}; M = {&kdfont::kFace16, 1, false}; B = {&kdfont::kFace16, 1, true};
    Lg = {&kdfont::kFace24, 1, false}; XL = {&kdfont::kFace24, 2, false};
  }
  memset(seen_, 0, sizeof seen_);
  layoutDungeon();
}

void App::layoutDungeon() {
  T = b_.tile;
  if (b_.round) { view_ = {0, 0, (int16_t)b_.w, (int16_t)b_.h}; ppx_ = 217; ppy_ = 189; vision_ = 6; }
  else { view_ = {(int16_t)(set_.leftHand ? 56 : 0), 24, 264, 216}; ppx_ = view_.x + 120; ppy_ = 120; vision_ = 5; }
}

void App::start() { scr_ = Scr::Title; host_.bgm("bgm_title"); rebuild(); }

// ---------------- 描いて送る ----------------
void App::invalidate() { dirty_ = true; dx0_ = 0; dy0_ = 0; dx1_ = b_.w; dy1_ = b_.h; }
void App::invalidate(int x, int y, int w, int h) {
  if (!dirty_) { dirty_ = true; dx0_ = x; dy0_ = y; dx1_ = x + w; dy1_ = y + h; return; }
  if (x < dx0_) dx0_ = x;
  if (y < dy0_) dy0_ = y;
  if (x + w > dx1_) dx1_ = x + w;
  if (y + h > dy1_) dy1_ = y + h;
}
void App::rebuild() {
  zones_.clear(); zoning_ = true; c_.none(); draw(); zoning_ = false;
  bool ok = false, hasOk = false, hasEntry = false; int first = Z_NONE;
  for (auto& z : zones_) {
    if (!z.focus) continue;
    if (z.id == focus_) ok = true;
    if (z.id == Z_OK) hasOk = true;
    if (z.id == Z_TOWN + 8) hasEntry = true;
    if (first == Z_NONE) first = z.id;
  }
  if (!ok) focus_ = hasOk ? Z_OK : hasEntry ? Z_TOWN + 8 : first;
  invalidate();
}
bool App::paint() {
  if (!dirty_ || !band_) return false;
  if (dx0_ < 0) dx0_ = 0;
  if (dy0_ < 0) dy0_ = 0;
  if (dx1_ > b_.w) dx1_ = b_.w;
  if (dy1_ > b_.h) dy1_ = b_.h;
  dirty_ = false;
  for (int y = dy0_; y < dy1_; y += bandH_) {
    int h = dy1_ - y < bandH_ ? dy1_ - y : bandH_, x0 = dx0_, x1 = dx1_;
    if (b_.round) {   // 円の外は送らない
      int cy = b_.h / 2, r = b_.w / 2, ya = y, yb = y + h - 1;
      int near = (ya <= cy && yb >= cy) ? 0 : (abs(ya - cy) < abs(yb - cy) ? abs(ya - cy) : abs(yb - cy));
      if (near >= r) continue;
      int hw = (int)sqrtf((float)(r * r - near * near)) + 1;
      if (x0 < r - hw) x0 = r - hw;
      if (x1 > r + hw) x1 = r + hw;
    }
    if (x1 <= x0) continue;
    c_.begin(band_, x0, y, x1 - x0, h);
    draw();
    host_.push(x0, y, x1 - x0, h, band_);
  }
  lastAnimPaint_ = now_;
  return true;
}

void App::draw() {
  if (c_.live()) c_.fill(c_.bx, c_.by, c_.bw, c_.bh, BG);
  switch (scr_) {
    case Scr::Title: drawTitle(); break;
    case Scr::Job: drawJobSelect(); break;
    case Scr::Town: drawTown(); break;
    case Scr::List: drawList(); break;
    case Scr::Dungeon: drawDungeon(); break;
    case Scr::Gate: drawGate(); break;
    case Scr::Map: drawMap(); break;
    case Scr::Menu: drawMenu(); break;
    case Scr::Help: drawHelp(); break;
    case Scr::GameOver: drawGameOver(); break;
    case Scr::Clear: drawClear(); break;
  }
  if (over_ == Over::Potion) drawPotion();
  else if (over_ == Over::Stairs) drawStairs();
  if (scr_ != Scr::Dungeon) drawToast();
  if (over_ == Over::Dialog) drawDialog();
}

// ---------------- 押せる所 ----------------
void App::zone(int id, int x, int y, int w, int h, bool focus) { if (zoning_) zones_.push_back({id, (int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h, false, focus}); }
void App::zoneCircle(int id, int cx, int cy, int r, bool focus) { if (zoning_) zones_.push_back({id, (int16_t)(cx - r), (int16_t)(cy - r), (int16_t)(2 * r), (int16_t)(2 * r), true, focus}); }
int App::hit(int x, int y) const {
  for (int i = (int)zones_.size() - 1; i >= 0; i--) {
    const Zone& z = zones_[i];
    if (x < z.x || y < z.y || x >= z.x + z.w || y >= z.y + z.h) continue;
    if (z.circle) { int r = z.w / 2, ddx = x - (z.x + r), ddy = y - (z.y + r); if (ddx * ddx + ddy * ddy > r * r) continue; }
    return z.id;
  }
  return Z_NONE;
}
bool App::focused(int id) const { return b_.keys && id == focus_ && id != Z_NONE; }

// ---------------- 部品 ----------------
uint16_t App::toneFill(Tone t) { return t == TP || t == TSEL ? PANEL_HI : t == TOFF ? PANEL_OFF : t == TWARN ? rgb(70, 26, 22) : PANEL; }
uint16_t App::toneEdge(Tone t) { return t == TP || t == TSEL ? GOLD : t == TOFF ? rgb(56, 50, 40) : t == TWARN ? RED : LINE; }
uint16_t App::toneInk(Tone t) { return t == TP || t == TSEL ? GOLD : t == TOFF ? OFFC : t == TWARN ? rgb(255, 170, 150) : INK; }

void App::panel(int x, int y, int w, int h, bool hi) {
  c_.fill(x, y, w, h, PANEL); c_.frame(x, y, w, h, hi ? GOLD : LINE, hi ? 2 : 1);
  if (!hi) c_.fill(x + 1, y + 1, w - 2, 1, rgb(70, 60, 40));
}
void App::button(int id, int x, int y, int w, int h, const char* label, Tone tone, const Font* f, const char* sub, bool focus) {
  if (id != Z_NONE) zone(id, x, y, w, h, focus && tone != TOFF);
  if (!c_.live()) return;
  if (focused(id) && tone != TOFF && tone != TWARN) tone = TSEL;
  uint16_t fl = toneFill(tone);
  c_.fill(x, y, w, h, fl); c_.frame(x, y, w, h, toneEdge(tone), tone == TP || tone == TSEL || tone == TWARN ? 2 : 1);
  c_.fill(x + 2, y + 2, w - 4, 1, mix(fl, WHITE, 22));
  const Font& ft = f ? *f : M;
  if (sub) { c_.text(ft, x + w / 2, y + h / 2 - ft.h() + 1, label, toneInk(tone), C); c_.text(S, x + w / 2, y + h / 2 + 2, sub, tone == TOFF ? OFFC : DIM, C); }
  else if (label && *label) c_.text(ft, x + w / 2, y + (h - ft.h()) / 2, label, toneInk(tone), C);
}
void App::badge(int x, int y, int key, bool hold) {
  uint16_t col = key == 0 ? KEY_A : KEY_B;
  if (hold) { c_.circle(x, y, 10, 2, col); c_.disc(x, y, 6, col); }
  else { c_.disc(x, y, 10, col); c_.text(S, x, y - 8, key == 0 ? "A" : "B", BLACK, C); }
}
void App::pill(int id, int cx, int cy, int w, int h, const char* label, Tone tone, const Font* f, int key, bool hold) {
  if (id != Z_NONE) zone(id, cx - w / 2, cy - h / 2, w, h, tone != TOFF);
  if (!c_.live()) return;
  if (focused(id) && tone != TOFF && tone != TWARN) tone = TSEL;
  c_.roundRect(cx - w / 2, cy - h / 2, w, h, h < 60 ? h / 2 : 16, toneFill(tone), toneEdge(tone), tone == TN || tone == TOFF ? 2 : 3);
  const Font& ft = f ? *f : M;
  if (!b_.keys) key = -1;
  int off = key >= 0 ? 12 : 0;
  c_.text(ft, cx + off, cy - ft.h() / 2, label, toneInk(tone), C);
  if (key >= 0) badge(cx - textWidth(ft, label) / 2 - 4, cy, key, hold);
}
void App::discBtn(int id, int cx, int cy, int r, Tone tone, int alpha, bool focus) {
  if (id != Z_NONE) zoneCircle(id, cx, cy, r, focus && tone != TOFF);
  if (!c_.live()) return;
  if (focused(id) && tone != TOFF) tone = TSEL;
  c_.disc(cx, cy, r, toneFill(tone), alpha * 256 / 255);
  c_.circle(cx, cy, r, tone == TP || tone == TSEL ? 3 : 2, toneEdge(tone));
}
void App::bar(int x, int y, int w, int h, double frac, uint16_t col, uint16_t back) {
  if (frac < 0) frac = 0;
  if (frac > 1) frac = 1;
  c_.fill(x, y, w, h, back); c_.frame(x, y, w, h, BLACK);
  int fw = (int)((w - 2) * frac + 0.5);
  if (fw > 0) { c_.fill(x + 1, y + 1, fw, h - 2, col); c_.fill(x + 1, y + 1, fw, 1, mix(col, WHITE, 50)); }
}
void App::backBtn(int x, int y, int w, int h) {
  button(Z_BACK, x, y, w, h, "戻る", TN);
  if (c_.live()) c_.tri(x + 9, y + h / 2, 5, 2, INK);
}
int App::halfW(int y, int r) const { int a = abs(y - b_.h / 2); return a >= r ? 0 : (int)sqrtf((float)(r * r - a * a)); }

std::vector<std::string> App::wrap(const Font& f, const std::string& s, int w, int w2) const {
  std::vector<std::string> out; std::string cur; int cw = 0; const char* p = s.c_str();
  while (*p) {
    const char* q = p; uint32_t cp = utf8Next(q); int a = advance(f, cp);
    int lim = out.empty() ? w : (w2 ? w2 : w);
    bool noHead = cp == 0x3001 || cp == 0x3002 || cp == 0x2026 || cp == '!' || cp == ')' || cp == 0x300D || cp == 0x30FB || cp == 0x30FC;
    if (cw + a > lim && !cur.empty() && !noHead) { out.push_back(cur); cur.clear(); cw = 0; }
    cur.append(p, q - p); cw += a; p = q;
  }
  if (!cur.empty()) out.push_back(cur);
  return out;
}
void App::backdrop(const char* name, int dark) {
  if (!c_.live()) return;
  if (bgName_ != name) { bgName_ = name; bg_ = host_.background(name, bgSwapped_); }
  if (bg_) c_.background(bg_, b_.w, b_.h, dark, bgSwapped_);
}
Image App::img(const char* name) {
  for (auto& e : images_) if (e.name == name) return e.im;
  Cached cd; cd.key = name; cd.name = name; cd.im = host_.image(name);
  images_.push_back(cd);
  return cd.im;
}
Image App::itemIcon(int item) {
  if (item < 0 || item >= kd::ITEM_COUNT) return Image();
  std::string n = kd::ITEMS[item].img; size_t dot = n.find('.');
  if (dot != std::string::npos) n.resize(dot);
  for (auto& e : images_) if (e.name == n) return e.im;
  Cached cd; cd.key = nullptr; cd.name = n; cd.im = host_.image(n.c_str());
  images_.push_back(cd);
  return cd.im;
}

void App::loadBundle(JobSprites& js, const std::string& base) {
  js.tried = true;
  static const char* const an[3] = {"idle", "walk", "attack"};
  const uint8_t* d = nullptr; size_t n = 0;
  if (host_.blob((base + ".idx").c_str(), d, n) && js.set.parse(d, n))
    for (int a = 0; a < 3; a++) js.im[a] = host_.image((base + "_" + an[a]).c_str());
}
App::JobSprites& App::jobSprites(int job) {
  if (job < 0 || job >= kd::JOB_COUNT) job = 0;
  if (!jobs_[job].tried) loadBundle(jobs_[job], std::string("job_") + kd::JOBS[job].id);
  return jobs_[job];
}
App::JobSprites& App::summonSprites(int idx) {
  if (idx < 0 || idx >= 5) idx = 0;
  if (!summons_[idx].tried) loadBundle(summons_[idx], kd::SUMMONS[idx].id);   // id = "summon_ken" など
  return summons_[idx];
}
void App::drawBundle(JobSprites& js, int anim, int dir8, uint32_t t, int footX, int footY, Tint tint) {
  if (!c_.live()) return;
  if (!js.set.ok() || !js.im[anim].ok()) { c_.disc(footX, footY - T / 2, T / 3, GOLD); return; }   // 絵が無いときの代わり
  kd::SpriteSet::Frame f = js.set.frame(anim, dir8, t);
  const Image& im = js.im[anim];
  c_.image(im, f.index, footX - im.w / 2, footY - js.set.footY(anim), f.flip, tint);
}
void App::drawJob(int job, int anim, int dir8, uint32_t t, int footX, int footY, Tint tint) { drawBundle(jobSprites(job), anim, dir8, t, footX, footY, tint); }
int App::carriedSummon() const {
  const kd::Save& sv = g_.save;
  if (sv.carrySummon >= 0 && sv.summonStage(sv.carrySummon) > 0) return sv.carrySummon;
  for (auto& pr : sv.summons) if (pr.second > 0) return pr.first;
  return -1;
}
int App::playerAnim(uint32_t& t, bool moving) const {
  if (attacking_) { t = now_ - attackT0_; return kd::SpriteSet::Attack; }
  if (moving) { t = now_ - tweenT0_; return kd::SpriteSet::Walk; }
  t = now_;
  return kd::SpriteSet::Idle;
}

// ---------------- 状態の読み取り ----------------
double App::hpNow() const { return g_.screen == kd::Screen::Dungeon ? g_.dun.player.hp : g_.save.hp; }
double App::mpNow() const { return g_.screen == kd::Screen::Dungeon ? g_.dun.player.mp : g_.save.mp; }
int App::potionCount(int slot) const {
  static const char* ids[3] = {"p_hp_s", "p_hp_l", "p_mp"};
  int it = kd::itemIndex(ids[slot]);
  for (auto& e : g_.save.inv) if (e.item == it) return e.n;
  return 0;
}
std::string App::placeName() const {
  if (g_.screen != kd::Screen::Dungeon) return "旅の始まりの町";
  char buf[48]; snprintf(buf, sizeof buf, "%dF %s", g_.dun.floor, kd::themeOf(g_.dun.floor).name);
  return buf;
}
const char* App::waitLabel() const {
  if (g_.screen != kd::Screen::Dungeon) return "待機";
  kd::Context cx = kd::context(g_);
  return cx.primary == kd::ContextKind::Talk ? "話す" : cx.primary == kd::ContextKind::GoUp ? "上る" : cx.primary == kd::ContextKind::DownStairs ? "階段" : "待機";
}
void App::markSeen() {
  if (g_.screen != kd::Screen::Dungeon) return;
  // 元の版の画面（20×11.25 マス。端では止まる）に映る範囲を記す
  double cx = g_.dun.player.tx + 0.5 - 10, cy = g_.dun.player.ty + 0.5 - 5.625;
  if (cx < 0) cx = 0;
  if (cx > kd::MW - 20) cx = kd::MW - 20;
  if (cy < 0) cy = 0;
  if (cy > kd::MH - 11.25) cy = kd::MH - 11.25;
  for (int y = (int)cy; y < kd::MH && y < cy + 11.25; y++) for (int x = (int)cx; x < kd::MW && x < cx + 20; x++) seen_[y][x >> 3] |= (uint8_t)(1 << (x & 7));
}
void App::toast(const std::string& s) {
  toast_ = s; toastUntil_ = now_ + 3000;
  log_.push_back(s);
  if (log_.size() > 24) log_.pop_front();
}
void App::applySettings() { host_.applySettings(set_); layoutDungeon(); }

// ---------------- core とのやりとり ----------------
void App::act(const Action& a) {
  if (a.type == kd::ActType::Attack || a.type == kd::ActType::Skill) { attacking_ = true; attackT0_ = now_; }
  std::vector<kd::Event> evs = g_.step(a);
  handle(evs);
  // 画面を core の状態に合わせる
  if (g_.choice == kd::ChoiceKind::Gate) {
    if (scr_ != Scr::Gate) { scr_ = Scr::Gate; gateSel_ = -2; over_ = Over::None; }
  } else if (scr_ == Scr::Gate || scr_ == Scr::Town || scr_ == Scr::Dungeon || scr_ == Scr::GameOver || scr_ == Scr::Clear || scr_ == Scr::Title || scr_ == Scr::Job) {
    switch (g_.screen) {
      case kd::Screen::Town: scr_ = Scr::Town; break;
      case kd::Screen::Dungeon: scr_ = Scr::Dungeon; break;
      case kd::Screen::GameOver: scr_ = Scr::GameOver; toast_.clear(); toastUntil_ = 0; speech_.clear(); speechUntil_ = 0; break;
      case kd::Screen::Clear: scr_ = Scr::Clear; toast_.clear(); toastUntil_ = 0; speech_.clear(); speechUntil_ = 0; break;
      default: break;
    }
  }
  if (g_.choice == kd::ChoiceKind::Stairs && scr_ == Scr::Dungeon) over_ = Over::Stairs;
  else if (over_ == Over::Stairs) over_ = Over::None;
  if (scr_ != Scr::Dungeon && (over_ == Over::Potion)) over_ = Over::None;
  if (scr_ == Scr::List) buildList();
  markSeen();
  rebuild();
}

void App::handle(const std::vector<kd::Event>& evs) {
  bool moved = false;
  for (const kd::Event& e : evs) {
    switch (e.type) {
      case kd::Ev::Sfx: host_.sfx(e.s.c_str()); break;
      case kd::Ev::Voice: host_.voice(e.s.c_str()); break;
      case kd::Ev::Bgm: host_.bgm(e.s.c_str()); break;
      case kd::Ev::BgmStop: host_.bgmStop(); break;
      case kd::Ev::Toast: toast(e.s); break;
      case kd::Ev::Speech: speech_ = e.s; speaker_ = e.s2; speechUntil_ = now_ + (uint32_t)((e.x > 0 ? e.x : 4.2f) * 1000); break;
      case kd::Ev::Float: floats_.push_back({e.x, e.y, e.s, e.col ? rgb24(e.col) : WHITE, now_}); if (floats_.size() > 12) floats_.erase(floats_.begin()); break;
      case kd::Ev::Fx: {
        uint16_t col = e.col ? rgb24(e.col) : WHITE; uint32_t until = now_ + 140;
        auto add = [&](int x, int y, uint16_t cc) { if (flashes_.size() < 64) flashes_.push_back({(int16_t)x, (int16_t)y, cc, until}); };
        switch ((kd::FxKind)e.a) {
          case kd::FxKind::Bomb: for (int yy = -e.d; yy <= e.d; yy++) for (int xx = -e.d; xx <= e.d; xx++) add(e.b + xx, e.c + yy, e.e ? PURPLE : ORANGE); break;
          case kd::FxKind::Beam: {
            int x1 = (int)floorf(e.x), y1 = (int)floorf(e.y), n = abs(x1 - e.b) > abs(y1 - e.c) ? abs(x1 - e.b) : abs(y1 - e.c);
            for (int i = 0; i <= n; i++) add(e.b + (n ? (x1 - e.b) * i / n : 0), e.c + (n ? (y1 - e.c) * i / n : 0), col);
            break;
          }
          case kd::FxKind::Arc: add(e.b + kd::DIRS[e.d & 7][0], e.c + kd::DIRS[e.d & 7][1], e.e ? WHITE : rgb(150, 150, 150)); break;
          case kd::FxKind::Ult: screenFlashUntil_ = now_ + 90; break;
          case kd::FxKind::Heal: add(e.b, e.c, GREEN); break;
          case kd::FxKind::Guard: case kd::FxKind::Ice: add(e.b, e.c, CYAN); break;
          case kd::FxKind::Holy: case kd::FxKind::Lightning: case kd::FxKind::Charge: add(e.b, e.c, GOLD); break;
          case kd::FxKind::Fireball: case kd::FxKind::Berserk: add(e.b, e.c, ORANGE); break;
          case kd::FxKind::Death: case kd::FxKind::Summon: case kd::FxKind::TileFlash: case kd::FxKind::Burst: case kd::FxKind::Ring: add(e.b, e.c, col); break;
          default: break;
        }
        break;
      }
      case kd::Ev::ScreenFlash: case kd::Ev::ScreenTele: screenFlashUntil_ = now_ + 90; break;
      case kd::Ev::PlayerMoved: case kd::Ev::EnemyMoved: case kd::Ev::SummonMoved: {
        int uid = e.type == kd::Ev::PlayerMoved ? -1 : e.type == kd::Ev::SummonMoved ? -2 : e.a;
        bool found = false;
        for (auto& t : tweens_) if (t.uid == uid) { if (!t.mid) { t.mid = true; t.mx = t.tx; t.my = t.ty; } t.tx = e.d; t.ty = e.e; found = true; }   // 同じ番の 2 歩目は途中のマスを通す
        if (!found) { Tween t; t.uid = uid; t.fx = e.b; t.fy = e.c; t.tx = e.d; t.ty = e.e; tweens_.push_back(t); }
        moved = true;
        break;
      }
      case kd::Ev::DamageEnemy: hitUids_.push_back(e.a); hitUntil_ = now_ + 130; break;
      case kd::Ev::DamagePlayer: playerHitUntil_ = now_ + 130; break;
      case kd::Ev::SummonAttacked: sumAttacking_ = true; sumAtkT0_ = now_; break;
      case kd::Ev::SummonHit: sumHitUntil_ = now_ + 130; break;
      case kd::Ev::SummonGone: case kd::Ev::SummonSpawned: sumAttacking_ = false; sumHitUntil_ = 0; break;
      case kd::Ev::Screen: host_.jobKnown(g_.save.job); break;
      case kd::Ev::FloorEntered: host_.floorEntered(e.a); memset(seen_, 0, sizeof seen_); tweens_.clear(); floats_.clear(); flashes_.clear(); aim_.clear(); moved = false; screenFlashUntil_ = 0; break;
      case kd::Ev::Save: host_.saveGame(kd::serialize(g_.save)); break;
      default: break;
    }
  }
  if (moved) tweenT0_ = now_;
  else if (!tweens_.empty() && now_ - tweenT0_ >= tweenDur_) tweens_.clear();
  animating_ = attacking_ || sumAttacking_ || sumHitUntil_ > now_ || !tweens_.empty() || !floats_.empty() || !flashes_.empty() || hitUntil_ > now_ || playerHitUntil_ > now_ || screenFlashUntil_ > now_;
}

void App::tick(uint32_t now) {
  now_ = now;
  // 長押しで歩き続ける
  if (mapDown_ && scr_ == Scr::Dungeon && over_ == Over::None) {
    if (!holding_ && !holdStopped_ && now - mt0_ >= 300) holding_ = true;
    if (holding_ && !holdStopped_ && (tweens_.empty() || now - tweenT0_ >= tweenDur_)) {
      int ddx = mx_ - (ppx_ + T / 2), ddy = my_ - (ppy_ + T / 2);
      if (ddx * ddx + ddy * ddy >= (T * 2 / 3) * (T * 2 / 3)) { if (!walkStep(dirFrom(ddx, ddy))) holdStopped_ = true; }
    }
  }
  bool vdirty = false;
  if (!tweens_.empty() && now - tweenT0_ >= tweenDur_) { tweens_.clear(); vdirty = true; }
  for (size_t i = 0; i < floats_.size();) { if (now - floats_[i].t0 >= 700) { floats_.erase(floats_.begin() + i); vdirty = true; } else i++; }
  for (size_t i = 0; i < flashes_.size();) { if (now >= flashes_[i].until) { flashes_.erase(flashes_.begin() + i); vdirty = true; } else i++; }
  if (hitUntil_ && now >= hitUntil_) { hitUntil_ = 0; hitUids_.clear(); vdirty = true; }
  if (playerHitUntil_ && now >= playerHitUntil_) { playerHitUntil_ = 0; vdirty = true; }
  if (screenFlashUntil_ && now >= screenFlashUntil_) { screenFlashUntil_ = 0; vdirty = true; }
  if (aimUntil_ && now >= aimUntil_) { aimUntil_ = 0; aim_.clear(); vdirty = true; }
  if (attacking_ && now - attackT0_ >= (uint32_t)jobSprites(g_.save.job).set.totalMs(kd::SpriteSet::Attack)) { attacking_ = false; vdirty = true; }
  if (sumAttacking_ && (!g_.dun.player.hasSummon || now - sumAtkT0_ >= (uint32_t)summonSprites(g_.dun.player.summon.idx).set.totalMs(kd::SpriteSet::Attack))) { sumAttacking_ = false; vdirty = true; }
  if (sumHitUntil_ && now >= sumHitUntil_) { sumHitUntil_ = 0; vdirty = true; }
  bool was = animating_;
  animating_ = attacking_ || sumAttacking_ || sumHitUntil_ || !tweens_.empty() || !floats_.empty() || !flashes_.empty() || hitUntil_ || playerHitUntil_ || screenFlashUntil_;
  if (scr_ == Scr::Dungeon && ((animating_ && now - lastAnimPaint_ >= 40) || vdirty || (was && !animating_))) invalidate(view_.x, view_.y, view_.w, view_.h);
  if ((scr_ == Scr::Dungeon || scr_ == Scr::Job) && over_ == Over::None && !animating_ && !dirty_) {
    JobSprites& js = jobSprites(scr_ == Scr::Job ? jobSel_ : g_.save.job);
    if (js.set.ok()) {
      int f = js.set.frame(kd::SpriteSet::Idle, 2, now).index;
      if (f != lastIdleFrame_) {
        lastIdleFrame_ = f;
        if (scr_ == Scr::Dungeon) { int w = js.set.w(kd::SpriteSet::Idle), h = js.set.h(kd::SpriteSet::Idle); invalidate(ppx_ + T / 2 - w / 2 - 2, ppy_ + T - h - 6, w + 4, h + 10); }
        else if (b_.round) invalidate(0, 0, b_.w, 120); else invalidate(0, 0, b_.w, 49);
      }
    }
  }
  if (scr_ == Scr::Dungeon && over_ == Over::None && !animating_ && g_.dun.player.hasSummon) {
    const kd::SummonUnit& su = g_.dun.player.summon; JobSprites& ss = summonSprites(su.idx);
    if (ss.set.ok()) {
      int f = ss.set.frame(kd::SpriteSet::Idle, su.dirIdx, now).index;
      if (f != lastSumIdle_) {
        lastSumIdle_ = f; int w = ss.set.w(kd::SpriteSet::Idle), h = ss.set.h(kd::SpriteSet::Idle);
        invalidate(ppx_ + (su.tx - g_.dun.player.tx) * T + T / 2 - w / 2 - 2, ppy_ + (su.ty - g_.dun.player.ty) * T + T - h - 6, w + 4, h + 10);
      }
    }
  }
  if (toastUntil_ && now >= toastUntil_) { toastUntil_ = 0; toast_.clear(); invalidate(); }
  if (speechUntil_ && now >= speechUntil_) { speechUntil_ = 0; speech_.clear(); rebuild(); }
}

// ---------------- 入力 ----------------
int App::dirFrom(int dx, int dy) const {
  float a = atan2f((float)dy, (float)dx) * 57.29578f;
  int d = (int)floorf((a + 22.5f) / 45.0f);
  return ((d % 8) + 8) % 8;
}
void App::input(const In& e) {
  now_ = e.t;
  if (e.type == InType::KeyShort || e.type == InType::KeyLong) { onKey(e.key, e.type == InType::KeyLong); return; }
  if (e.type == InType::TouchDown) {
    if (speechUntil_) { speechUntil_ = 0; speech_.clear(); pressed_ = Z_NONE; rebuild(); return; }   // 会話は押すと閉じる（ターンは進まない）
    pressed_ = hit(e.x, e.y);
    if (pressed_ == Z_MAP) { mapDown_ = true; holding_ = false; holdStopped_ = false; mx0_ = mx_ = e.x; my0_ = my_ = e.y; mt0_ = e.t; }
    return;
  }
  if (e.type == InType::TouchMove) { if (mapDown_) { mx_ = e.x; my_ = e.y; } return; }
  // TouchUp
  int id = pressed_; pressed_ = Z_NONE;
  if (id == Z_MAP) {
    bool wasHold = holding_; mapDown_ = false; holding_ = false;
    if (wasHold || scr_ != Scr::Dungeon || over_ != Over::None) return;
    int ddx = e.x - mx0_, ddy = e.y - my0_;
    if (ddx * ddx + ddy * ddy >= 24 * 24) mapFlick(ddx, ddy); else mapTap(e.x, e.y);
    return;
  }
  if (id != Z_NONE && hit(e.x, e.y) == id) onZone(id);
}

void App::mapTap(int x, int y) {
  int ddx = x - (ppx_ + T / 2), ddy = y - (ppy_ + T / 2), dead = b_.round ? 20 : 14;
  if (ddx * ddx + ddy * ddy < dead * dead) return;   // 自分の上は何もしない
  int dir = dirFrom(ddx, ddy);
  kd::Neighbor n = kd::neighbor(g_, dir);
  tweenDur_ = 90;
  if (n.enemy) {
    g_.step(Action::face(dir));
    if (n.mbIdle) { rebuild(); return; }   // 話す前の中ボス: 向くだけ（始めるのは「話す」）
    act(Action::attack());
  } else act(Action::move(dir));
}
void App::mapFlick(int dx, int dy) {
  int dir = dirFrom(dx, dy);
  g_.step(Action::face(dir));
  aim_ = kd::attackTiles(g_, dir).tiles; aimUntil_ = now_ + 2000;
  rebuild();
}
bool App::walkStep(int dir) {
  if (kd::walkStopBefore(g_, dir) != 0) return false;
  kd::MoveOutcome mo = kd::moveOutcome(g_, dir);
  if (mo.kind != kd::MoveKind::Walk) return false;
  std::vector<int> seen = kd::visibleEnemies(g_, vision_);
  std::vector<kd::Event> evs = g_.step(Action::move(dir));
  tweenDur_ = 60;
  handle(evs);
  uint32_t stop = kd::walkStopAfter(g_, evs, vision_, seen);
  // act() と同じ後始末
  if (g_.choice == kd::ChoiceKind::Gate) { scr_ = Scr::Gate; gateSel_ = -2; }
  else if (g_.screen == kd::Screen::Town) scr_ = Scr::Town;
  else if (g_.screen == kd::Screen::GameOver) scr_ = Scr::GameOver;
  else if (g_.screen == kd::Screen::Clear) scr_ = Scr::Clear;
  if (g_.choice == kd::ChoiceKind::Stairs && scr_ == Scr::Dungeon) over_ = Over::Stairs;
  markSeen();
  rebuild();
  return stop == 0 && scr_ == Scr::Dungeon && over_ == Over::None;
}
void App::doAttack() {
  if (set_.aimAssist) {   // 狙いの助け: 向いている先に敵がいなくて、別の向きなら当たるとき、その向きへ
    auto hits = [&](int d) { kd::Aim a = kd::attackTiles(g_, d); if (a.blocked) return false; for (auto& p : a.tiles) if (g_.enemyAt(p.x, p.y)) return true; return a.talk; };
    int cur = g_.dun.player.dirIdx;
    if (!g_.dun.player.charging && !hits(cur)) for (int k = 1; k < 8; k++) { int d = (cur + (k % 2 ? (k + 1) / 2 : 8 - k / 2)) % 8; if (hits(d)) { g_.step(Action::face(d)); break; } }
  }
  tweenDur_ = 90;
  act(Action::attack());
}
void App::doWait() {
  kd::Context cx = kd::context(g_);
  tweenDur_ = 90;
  act(cx.primary == kd::ContextKind::Talk ? Action::attack() : Action::wait());
}

void App::go(Scr s) {
  scr_ = s; over_ = Over::None;
  if (s != Scr::Town && s != Scr::Dungeon && s != Scr::List) { toast_.clear(); toastUntil_ = 0; }   // 知らせは町・ダンジョン・一覧だけ
  rebuild();
}
void App::openDialog(int code, const char* title, const char* l1, const char* l2, const char* left, const char* right) {
  dlgCode_ = code; dlgTitle_ = title; dlgL1_ = l1; dlgL2_ = l2; dlgLeft_ = left; dlgRight_ = right; over_ = Over::Dialog; focus_ = Z_DLG_R; rebuild();
}
void App::dialogYes() {
  int code = dlgCode_; over_ = Over::None;
  if (code == 1) act(Action::inn());
  else if (code == 2) { jobSel_ = 0; go(Scr::Job); }
  else if (code == 3) host_.quit();
  else rebuild();
}

void App::onZone(int id) {
  if (over_ == Over::Dialog) {
    if (id == Z_DLG_R) dialogYes(); else if (id == Z_DLG_L || id == Z_BACK) { over_ = Over::None; rebuild(); }
    return;
  }
  if (over_ == Over::Potion) {
    if (id >= Z_POT && id < Z_POT + 3) { over_ = Over::None; tweenDur_ = 90; act(Action::quick(id - Z_POT)); }
    else if (id == Z_BACK || id == Z_BLOCK) { over_ = Over::None; rebuild(); }
    return;
  }
  if (over_ == Over::Stairs) {
    if (id == Z_OK) act(Action::stairsDescend()); else if (id == Z_BACK) act(Action::stairsStay());
    return;
  }
  if (id == Z_BACK) {
    switch (scr_) {
      case Scr::Job: go(Scr::Title); break;
      case Scr::List: sellArmed_ = false; if (listKind_ == ListKind::Shop || listKind_ == ListKind::Sell) go(Scr::Town); else if (listKind_ == ListKind::Bag && listFrom_ != Scr::Menu) go(listFrom_); else go(Scr::Menu); break;
      case Scr::Gate: act(Action::gateCancel()); break;
      case Scr::Map: go(Scr::Dungeon); break;
      case Scr::Menu: go(menuFrom_); break;
      case Scr::Help: go(helpFrom_); break;
      default: break;
    }
    return;
  }
  switch (scr_) {
    case Scr::Title:
      if (id == Z_CONT) act(Action::cont());
      else if (id == Z_NEW) { if (g_.hasSave) openDialog(2, "はじめから", "いまのセーブを消して", "新しく始めますか?", "やめる", "始める"); else { jobSel_ = 0; go(Scr::Job); } }
      else if (id == Z_HELP) { helpFrom_ = Scr::Title; helpPage_ = 0; go(Scr::Help); }
      else if (id == Z_QUIT) host_.quit();
      break;
    case Scr::Job:
      if (id >= Z_JOB && id < Z_JOB + 5) { jobSel_ = id - Z_JOB; rebuild(); }
      else if (id == Z_OK) act(Action::newGame(jobSel_));
      break;
    case Scr::Town:
      if (id >= Z_TOWN && id <= Z_TOWN + 8) {
        int i = id - Z_TOWN; focus_ = id;
        if (i == 4) openList(ListKind::Sell);
        else if (i == 5) openDialog(1, "宿屋「火」", "100G で泊まりますか?", "全回復してセーブします", "やめる", "泊まる");
        else if (i == 6) act(Action::openTownGate());
        else if (i == 8) act(Action::enterDungeon());
        else openList(ListKind::Shop, i);
      } else if (id == Z_BAG) { listFrom_ = Scr::Town; openList(ListKind::Bag); }
      else if (id == Z_TOWNMENU) { menuFrom_ = Scr::Town; go(Scr::Menu); }
      break;
    case Scr::List: {
      int n = b_.round ? 1 : (listKind_ == ListKind::Bag ? 3 : 4), cnt = (int)rows_.size();
      if (id >= Z_ROW && id < Z_ROW + 8) {
        if (b_.round) sel_ += id == Z_ROW ? -1 : 1; else sel_ = sel_ / n * n + (id - Z_ROW);
      } else if (id == Z_PGUP) sel_ = sel_ - n < 0 ? 0 : (sel_ / n - 1) * n;
      else if (id == Z_PGDN) { if ((sel_ / n + 1) * n < cnt) sel_ = (sel_ / n + 1) * n; }
      else if (id == Z_OK) { listDo(); return; }
      else if (id == Z_SELL) {
        if (!sellArmed_) sellArmed_ = true; else { sellArmed_ = false; act(Action::bagSell(sel_)); return; }
        rebuild(); return;
      }
      if (sel_ >= cnt) sel_ = cnt - 1;
      if (sel_ < 0) sel_ = 0;
      sellArmed_ = false;
      rebuild();
      break;
    }
    case Scr::Dungeon:
      if (id >= Z_SK && id < Z_SK + 3) { tweenDur_ = 90; act(Action::skill(id - Z_SK)); }
      else if (id == Z_POTION) { over_ = Over::Potion; focus_ = Z_POT; rebuild(); }
      else if (id == Z_WAIT) doWait();
      else if (id == Z_ATK) doAttack();
      else if (id == Z_MENU) { menuFrom_ = Scr::Dungeon; go(Scr::Menu); }
      break;
    case Scr::Gate:
      if (id >= Z_GATE && id < Z_GATE + 10) { gateSel_ = id == Z_GATE ? -1 : (id - Z_GATE) * 10; rebuild(); }
      else if (id == Z_OK && gateSel_ != -2) act(Action::gateSelect(gateSel_));
      break;
    case Scr::Map: go(Scr::Dungeon); break;
    case Scr::Menu:
      if (id == Z_MENUI) { listFrom_ = Scr::Menu; openList(ListKind::Bag); }
      else if (id == Z_MENUI + 1) { if (menuFrom_ == Scr::Dungeon) go(Scr::Map); }
      else if (id == Z_MENUI + 2) openList(ListKind::Skills);
      else if (id == Z_MENUI + 3) openList(ListKind::Log);
      else if (id == Z_MENUI + 4) openList(ListKind::Settings);
      else if (id == Z_MENUI + 5) { helpFrom_ = Scr::Menu; helpPage_ = 0; go(Scr::Help); }
      else if (id == Z_QUIT) openDialog(3, "おわる", "ここまでの記録を残して", "ランチャーへ戻りますか?", "やめる", "おわる");
      break;
    case Scr::Help:
      if (id == Z_NEXT && helpPage_ < 3) { helpPage_++; rebuild(); } else if (id == Z_PREV && helpPage_ > 0) { helpPage_--; rebuild(); }
      break;
    case Scr::GameOver: case Scr::Clear:
      if (id == Z_OK) act(Action::back());
      break;
  }
}

void App::onKey(int key, bool hold) {
  if (speechUntil_) { speechUntil_ = 0; speech_.clear(); rebuild(); return; }
  bool plain = over_ == Over::None;
  if (scr_ == Scr::Dungeon && plain) {
    if (key == 0) { if (hold) doWait(); else doAttack(); }
    else if (hold) { menuFrom_ = Scr::Dungeon; go(Scr::Menu); }
    else if (set_.keyB == 2) { over_ = Over::Potion; focus_ = Z_POT; rebuild(); }
    else if (set_.keyB == 3) doWait();
    else { tweenDur_ = 90; act(Action::skill(set_.keyB)); }
    return;
  }
  if (plain && key == 0) {   // A = 次・前。一覧・ジョブ・ゲートは「選ぶ物」を送る
    int d = hold ? -1 : 1;
    if (scr_ == Scr::List) { int cnt = (int)rows_.size(); if (cnt) { sel_ = (sel_ + d + cnt) % cnt; sellArmed_ = false; rebuild(); } return; }
    if (scr_ == Scr::Job) { jobSel_ = (jobSel_ + d + 5) % 5; rebuild(); return; }
    if (scr_ == Scr::Gate) {
      std::vector<int> opts; if (g_.gate.withTown) opts.push_back(-1);
      for (int f : g_.gate.floors) opts.push_back(f);
      if (opts.empty()) return;
      int i = 0; for (size_t k = 0; k < opts.size(); k++) if (opts[k] == gateSel_) i = (int)k;
      gateSel_ = opts[(i + d + opts.size()) % opts.size()]; rebuild(); return;
    }
    if (scr_ == Scr::Help) { onZone(hold ? Z_PREV : Z_NEXT); return; }
  }
  if (key == 0) {   // 押せる所を順に
    std::vector<int> ids; for (auto& z : zones_) if (z.focus && z.id != Z_BACK && z.id != Z_BLOCK && z.id != Z_MAP && z.id != Z_ANY && z.id != Z_DLG_L) ids.push_back(z.id);
    if (over_ == Over::Dialog) { ids.clear(); ids.push_back(Z_DLG_R); }
    if (ids.empty()) return;
    int i = -1; for (size_t k = 0; k < ids.size(); k++) if (ids[k] == focus_) i = (int)k;
    focus_ = ids[((i < 0 ? 0 : i + (hold ? -1 : 1)) + ids.size()) % ids.size()];
    invalidate();
    return;
  }
  // B = 決定・戻る
  if (hold) {
    if (over_ == Over::Dialog) { onZone(Z_DLG_L); return; }
    if (scr_ == Scr::Map) { go(Scr::Dungeon); return; }
    for (auto& z : zones_) if (z.id == Z_BACK) { onZone(Z_BACK); return; }
    return;
  }
  if (scr_ == Scr::Map) { go(Scr::Dungeon); return; }
  if (plain && (scr_ == Scr::List || scr_ == Scr::Job || scr_ == Scr::Gate)) { onZone(Z_OK); return; }
  for (auto& z : zones_) if (z.id == focus_) { onZone(focus_); return; }
}

void App::debugOpen(Scr s, int arg) {
  if (s == Scr::List) { listFrom_ = g_.screen == kd::Screen::Dungeon ? Scr::Menu : Scr::Town; openList((ListKind)(arg >> 8), arg & 255); return; }
  if (s == Scr::Menu) menuFrom_ = g_.screen == kd::Screen::Dungeon ? Scr::Dungeon : Scr::Town;
  if (s == Scr::Help) { helpFrom_ = Scr::Title; helpPage_ = arg; }
  if (s == Scr::Job) jobSel_ = arg;
  go(s);
}
void App::debugOverlay(Over o) { over_ = o; if (o == Over::Potion) focus_ = Z_POT; rebuild(); }

}  // namespace kdui
