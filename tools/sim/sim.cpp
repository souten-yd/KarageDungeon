// host の模擬。core + ui を動かし、台本（1 行 1 命令）どおりに操作して画面を PNG に出す。
//   kdsim <機種 cores3|stopwatch> <素材の木（out/data/kd）> <台本> <出力のフォルダ>
// 台本の命令（# から後ろは注釈）:
//   tap X Y / hold X Y ミリ秒 / flick X Y DX DY / key A|B [long]      … 画面の操作（座標は画面の px）
//   wait ミリ秒                                                        … 時間を進める
//   shot 名前                                                          … <出力>/<名前>.png を書く
//   act newgame N|continue|enter|move D|attack|wait|skill I|descend|stay … core へ直に Action
//   floor N / gold N / hp N / mp N / give ID 個数 / lv N / unlock 階… / maxfloor N / near exit|boss|up|gate / face D / over|clear / save / calm（中ボス以外の敵を消す）/ town
//   monkey 回数 種 … でたらめに押す
//   行の頭に c: か s: を付けると、その機種（CoreS3 / StopWatch）のときだけ実行する
//   open title|job N|town|menu|help N|map|bag|sell|skills|log|settings|shop N / potion / toast 文 / speech 話者 台詞
#include <lgfx/v1/LGFXBase.hpp>
#include <lgfx/v1/LGFX_Sprite.hpp>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#include "App.h"
#include "Formats.h"
#include "Kds2.h"

using namespace kdui;

static std::vector<uint8_t> readFile(const std::string& p) { std::ifstream f(p, std::ios::binary); return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>()); }

// 圧縮なしの PNG（確かめ用。大きさは気にしない）
static void writePng(const std::string& path, int w, int h, const std::vector<uint8_t>& rgba) {
  auto be = [](std::vector<uint8_t>& v, uint32_t x) { for (int i = 3; i >= 0; i--) v.push_back((uint8_t)(x >> (8 * i))); };
  std::vector<uint8_t> raw;
  for (int y = 0; y < h; y++) { raw.push_back(0); raw.insert(raw.end(), rgba.begin() + (size_t)y * w * 4, rgba.begin() + (size_t)(y + 1) * w * 4); }
  std::vector<uint8_t> z = {0x78, 0x01};
  uint32_t a = 1, b = 0;
  for (uint8_t c : raw) { a = (a + c) % 65521; b = (b + a) % 65521; }
  for (size_t o = 0; o < raw.size(); o += 65535) {
    size_t n = raw.size() - o < 65535 ? raw.size() - o : 65535;
    z.push_back(o + n >= raw.size() ? 1 : 0); z.push_back(n & 255); z.push_back(n >> 8); z.push_back(~n & 255); z.push_back((~n >> 8) & 255);
    z.insert(z.end(), raw.begin() + o, raw.begin() + o + n);
  }
  be(z, (b << 16) | a);
  std::vector<uint8_t> out = {0x89, 'P', 'N', 'G', 13, 10, 26, 10};
  auto chunk = [&](const char* t, const std::vector<uint8_t>& d) { be(out, (uint32_t)d.size()); std::vector<uint8_t> c(t, t + 4); c.insert(c.end(), d.begin(), d.end()); out.insert(out.end(), c.begin(), c.end()); be(out, kd::crc32(c.data(), c.size())); };
  std::vector<uint8_t> hd; be(hd, w); be(hd, h); hd.push_back(8); hd.push_back(6); hd.push_back(0); hd.push_back(0); hd.push_back(0);
  chunk("IHDR", hd); chunk("IDAT", z); chunk("IEND", {});
  std::ofstream f(path, std::ios::binary); f.write((const char*)out.data(), out.size());
}

struct SimHost : Host {
  Board b; std::string root, name; lgfx::LGFX_Sprite screen; lgfx::LGFX_Sprite bg;
  std::map<std::string, std::vector<uint8_t>> files; std::string bgName;
  uint64_t pushed = 0; uint32_t pushes = 0, saves = 0; std::vector<std::string> sounds;
  void begin() { screen.setColorDepth(16); screen.createSprite(b.w, b.h); screen.fillScreen(0); screen.setSwapBytes(true); }
  Image image(const char* n) override {
    Image im; auto& d = files[n];
    if (d.empty()) {
      d = readFile(root + "/img/" + name + "/" + n + ".kds");
      if (kd::isKds2(d.data(), d.size())) {   // 圧縮した絵は機器（Assets::get）と同じく RGB565 へ戻して持つ
        std::vector<uint8_t> o(kd::kds2DecodedSize(d.data(), d.size()));
        if (o.empty() || !kd::kds2Decode(d.data(), d.size(), o.data(), o.size())) o.clear();
        d.swap(o);
      }
    }
    kd::KdsInfo k;
    if (d.empty() || !kd::parseKds(d.data(), d.size(), k)) { fprintf(stderr, "絵が無い: %s\n", n); return im; }
    im.w = k.w; im.h = k.h; im.frames = k.frames; im.pixels = (const uint16_t*)k.pixels;
    return im;
  }
  const uint16_t* background(const char* n, bool& swapped) override {
    swapped = true;
    if (bgName == n) return (const uint16_t*)bg.getBuffer();
    std::vector<uint8_t> d = readFile(root + "/img/" + name + "/" + n + ".jpg");
    if (d.empty()) return nullptr;
    bg.deleteSprite(); bg.setColorDepth(16); bg.createSprite(b.w, b.h); bg.fillScreen(0);
    bg.drawJpg(d.data(), d.size(), 0, 0);
    bgName = n;
    return (const uint16_t*)bg.getBuffer();
  }
  bool blob(const char* n, const uint8_t*& d, size_t& sz) override {
    auto& v = files[std::string("blob:") + n];
    if (v.empty()) v = readFile(root + "/img/" + name + "/" + n);
    d = v.data(); sz = v.size();
    return !v.empty();
  }
  void push(int x, int y, int w, int h, const uint16_t* px) override { screen.pushImage(x, y, w, h, px); pushed += (uint64_t)w * h; pushes++; }
  void sfx(const char* n) override { sounds.push_back(n); }
  void voice(const char* n) override { sounds.push_back(n); }
  void bgm(const char* n) override { sounds.push_back(n); }
  void bgmStop() override {}
  void saveGame(const std::vector<uint8_t>& d) override { saves++; if (d.size() > 2040) fprintf(stderr, "保存が大きすぎる: %zu\n", d.size()); }
  void applySettings(const Settings&) override {}
  void quit() override { printf("quit\n"); }
  void shot(const std::string& path) {
    std::vector<uint8_t> rgba((size_t)b.w * b.h * 4), row((size_t)b.w * 3);
    for (int y = 0; y < b.h; y++) {
      screen.readRectRGB(0, y, b.w, 1, row.data());
      for (int x = 0; x < b.w; x++) {
        uint8_t* o = &rgba[((size_t)y * b.w + x) * 4]; o[0] = row[x * 3]; o[1] = row[x * 3 + 1]; o[2] = row[x * 3 + 2]; o[3] = 255;
        if (b.round) { int dx = x - b.w / 2, dy = y - b.h / 2; if (dx * dx + dy * dy > (b.w / 2) * (b.w / 2)) o[3] = 0; }
      }
    }
    writePng(path, b.w, b.h, rgba);
  }
};

int main(int argc, char** argv) {
  if (argc < 5) { fprintf(stderr, "usage: kdsim <cores3|stopwatch> <素材の木> <台本> <出力>\n"); return 2; }
  SimHost host; host.name = argv[1]; host.root = argv[2]; host.b = host.name == "stopwatch" ? boardStopWatch() : boardCoreS3();
  host.begin();
  kd::Game g; g.init(12345, 777);
  Settings set; App app(host.b, host, g, set);
  uint32_t now = 1000;
  auto settle = [&](uint32_t ms) { for (uint32_t t = 0; t <= ms; t += 20) { now += 20; app.tick(now); app.paint(); } };
  auto touch = [&](InType t, int x, int y) { In e{t, 0, (int16_t)x, (int16_t)y, now}; app.input(e); };
  app.start(); settle(40);
  std::ifstream sc(argv[3]); std::string line; int lineNo = 0, shots = 0;
  while (std::getline(sc, line)) {
    lineNo++;
    size_t hash = line.find('#'); if (hash != std::string::npos) line.resize(hash);
    std::istringstream is(line); std::string cmd; if (!(is >> cmd)) continue;
    if (cmd == "c:" || cmd == "s:") { if ((cmd == "s:") != host.b.round) continue; if (!(is >> cmd)) continue; }   // 機種ごとの行
    kd::Player& pl = g.dun.player;
    if (cmd == "tap") { int x, y; is >> x >> y; touch(InType::TouchDown, x, y); now += 60; app.tick(now); touch(InType::TouchUp, x, y); settle(60); }
    else if (cmd == "hold") { int x, y, ms; is >> x >> y >> ms; touch(InType::TouchDown, x, y); settle(ms); touch(InType::TouchUp, x, y); settle(60); }
    else if (cmd == "flick") { int x, y, dx, dy; is >> x >> y >> dx >> dy; touch(InType::TouchDown, x, y); now += 40; touch(InType::TouchMove, x + dx, y + dy); now += 40; touch(InType::TouchUp, x + dx, y + dy); settle(60); }
    else if (cmd == "key") { std::string k, l; is >> k >> l; In e{l == "long" ? InType::KeyLong : InType::KeyShort, (uint8_t)(k == "B" ? 1 : 0), 0, 0, now}; app.input(e); settle(60); }
    else if (cmd == "wait") { int ms; is >> ms; settle(ms); }
    else if (cmd == "shot") { std::string n; is >> n; app.redrawAll(); app.paint(); host.shot(std::string(argv[4]) + "/" + n + ".png"); shots++; }
    else if (cmd == "act") {
      std::string a; int v = 0; is >> a >> v; kd::Action x;
      if (a == "newgame") x = kd::Action::newGame(v); else if (a == "continue") x = kd::Action::cont(); else if (a == "enter") x = kd::Action::enterDungeon();
      else if (a == "move") x = kd::Action::move(v); else if (a == "attack") x = kd::Action::attack(); else if (a == "wait") x = kd::Action::wait();
      else if (a == "skill") x = kd::Action::skill(v); else if (a == "descend") x = kd::Action::stairsDescend(); else if (a == "stay") x = kd::Action::stairsStay();
      else if (a == "forward") x = kd::Action::move(pl.dirIdx); else if (a == "towngate") x = kd::Action::openTownGate(); else if (a == "buy") { int i = 0; is >> i; x = kd::Action::buy(v, i); }
      else { fprintf(stderr, "%d: act %s?\n", lineNo, a.c_str()); return 1; }
      app.debugAct(x); settle(200);
    }
    else if (cmd == "floor") { int f; is >> f; g.debugEnterFloor(f); app.debugOpen(Scr::Dungeon); settle(40); }
    else if (cmd == "gold") { is >> g.save.gold; }
    else if (cmd == "lv") { is >> g.save.lv; }
    else if (cmd == "maxfloor") { is >> g.save.maxFloor; }
    else if (cmd == "hp") { double v; is >> v; g.save.hp = pl.hp = v; }
    else if (cmd == "mp") { double v; is >> v; g.save.mp = pl.mp = v; }
    else if (cmd == "give") { std::string id; int n; is >> id >> n; int it = kd::itemIndex(id.c_str()); if (it < 0) { fprintf(stderr, "%d: %s?\n", lineNo, id.c_str()); return 1; } kd::InvEntry e; e.item = it; e.n = n; g.save.inv.push_back(e); }
    else if (cmd == "equip") { std::string id; int slot; is >> slot >> id; g.save.equip[slot] = kd::itemIndex(id.c_str()); }
    else if (cmd == "unlock") { int f; while (is >> f) g.save.miniBossDefeated[f] = true; }
    else if (cmd == "face") { int d; is >> d; g.step(kd::Action::face(d)); app.debugOpen(Scr::Dungeon); }
    else if (cmd == "near") {
      std::string what; is >> what; int tx = g.map.exit.x, ty = g.map.exit.y;
      if (what == "up" && g.map.upstairs.has) { tx = g.map.upstairs.x; ty = g.map.upstairs.y; }
      if (what == "gate" && g.map.gate.has) { tx = g.map.gate.x; ty = g.map.gate.y; }
      if (what == "boss") for (auto& e : g.dun.enemies) if (e.mini || e.kind == kd::EnemyKind::Boss) { tx = e.tx; ty = e.ty; }
      static const int order[4] = {2, 0, 4, 6};   // 下・右・左・上のとなりへ置く
      for (int k = 0; k < 4; k++) { int d = order[k], x = tx + kd::DIRS[d][0], y = ty + kd::DIRS[d][1]; if (g.map.isFloor(x, y) && !g.enemyAt(x, y)) { pl.tx = x; pl.ty = y; g.step(kd::Action::face((d + 4) % 8)); break; } }
      app.debugOpen(Scr::Dungeon); settle(40);
    }
    else if (cmd == "over") { g.screen = kd::Screen::GameOver; g.gameoverReason = "全ての装備・金・アイテムを失った…(レベルと解放した階は保持。HPは全回復)"; app.debugOpen(Scr::GameOver); }
    else if (cmd == "clear") { g.screen = kd::Screen::Clear; app.debugOpen(Scr::Clear); }
    else if (cmd == "save") { g.hasSave = true; }
    else if (cmd == "summon") { int i, st; is >> i >> st; bool f = false; for (auto& pr : g.save.summons) if (pr.first == i) { pr.second = st; f = true; } if (!f) g.save.summons.push_back({i, st}); }   // 召喚獣 i を段階 st に
    else if (cmd == "carry") { is >> g.save.carrySummon; }
    else if (cmd == "sumatk") { app.debugSummonAttack(); }   // 召喚獣の攻撃の動きを始める（途中のコマを撮る）
    else if (cmd == "atk") { app.debugAct(kd::Action::attack()); }   // 待たずに攻撃（動きの途中のコマを撮る）
    else if (cmd == "job") { int j; is >> j; g.save.job = j; }
    else if (cmd == "monkey") {   // でたらめに押す（落ちない・止まらないことの確かめ）
      int n; unsigned seed; is >> n >> seed; srand(seed);
      for (int i = 0; i < n; i++) {
        int r = rand() % 100, x = rand() % host.b.w, y = rand() % host.b.h;
        if (r < 70) { touch(InType::TouchDown, x, y); now += 50; app.tick(now); touch(InType::TouchUp, x, y); }
        else if (r < 80) { touch(InType::TouchDown, x, y); settle(500); touch(InType::TouchUp, x, y); }
        else if (r < 88) { touch(InType::TouchDown, x, y); now += 40; touch(InType::TouchMove, x + 40, y - 30); now += 40; touch(InType::TouchUp, x + 40, y - 30); }
        else if (host.b.keys) { In e{rand() % 4 == 0 ? InType::KeyLong : InType::KeyShort, (uint8_t)(rand() % 2), 0, 0, now}; app.input(e); }
        settle(40);
      }
    }
    else if (cmd == "calm") { auto& v = g.dun.enemies; for (size_t i = 0; i < v.size();) { if (!v[i].mini && v[i].kind != kd::EnemyKind::Boss) v.erase(v.begin() + i); else i++; } g.dun.ebullets.clear(); g.dun.warnings.clear(); }
    else if (cmd == "town") { g.screen = kd::Screen::Town; g.choice = kd::ChoiceKind::None; app.debugOpen(Scr::Town); settle(40); }
    else if (cmd == "potion") { app.debugOverlay(Over::Potion); }
    else if (cmd == "open") {
      std::string s; int v = 0; is >> s >> v;
      if (s == "title") app.debugOpen(Scr::Title); else if (s == "job") app.debugOpen(Scr::Job, v); else if (s == "town") app.debugOpen(Scr::Town); else if (s == "menu") app.debugOpen(Scr::Menu);
      else if (s == "help") app.debugOpen(Scr::Help, v); else if (s == "map") app.debugOpen(Scr::Map); else if (s == "dungeon") app.debugOpen(Scr::Dungeon);
      else if (s == "shop") app.debugOpen(Scr::List, ((int)ListKind::Shop << 8) | v); else if (s == "sell") app.debugOpen(Scr::List, (int)ListKind::Sell << 8); else if (s == "bag") app.debugOpen(Scr::List, (int)ListKind::Bag << 8);
      else if (s == "skills") app.debugOpen(Scr::List, (int)ListKind::Skills << 8); else if (s == "log") app.debugOpen(Scr::List, (int)ListKind::Log << 8); else if (s == "settings") app.debugOpen(Scr::List, (int)ListKind::Settings << 8);
      else { fprintf(stderr, "%d: open %s?\n", lineNo, s.c_str()); return 1; }
      settle(40);
    }
    else { fprintf(stderr, "%d: 知らない命令 %s\n", lineNo, cmd.c_str()); return 1; }
  }
  printf("%s: %d 枚・送った画素 %llu（%u 回）・保存 %u 回\n", argv[1], shots, (unsigned long long)host.pushed, host.pushes, host.saves);
  return 0;
}
