// 伝説の唐揚げダンジョン: 機器まわり（platform）の試験の画面。素材が読めたこと・道（sd/net/本体）・効果音と BGM の再生・入力・保存を確かめる。
// ゲームの画面（ui/）と中身（core/）が入ったら、この loop をそれらへ置き換える（Assets・Audio・Input・Save はそのまま使う）。
#include <M5Unified.h>
#include "Assets.h"
#include "Audio.h"
#include "Board.h"
#include "Input.h"
#include "Save.h"
#include "Version.h"
#include "Game.h"   // core/
#if APP_LAUNCHER
#include "../shim/launcher_shim.h"
#endif

namespace {
using namespace kdev;
Assets g_assets;
Audio g_audio;
Input g_input;
Save g_save;
launcher::Env g_env;

std::vector<std::string> g_sfxNames;
size_t g_sfxIdx = 0, g_bgmIdx = 0;
const char *kBgms[] = {"title", "town", "dungeon", "dun_00_a", "dun_05_b", "mb_01", "boss", "clear"};
constexpr size_t kBgmCount = sizeof(kBgms) / sizeof(kBgms[0]);
const char *kSprites[] = {"hero", "slime", "golem", "mb_nyx", "boss_karaage", "icon_sword", "icon_karaage", "tile_floor", "tile_wall", "chest"};
Image g_sprites[sizeof(kSprites) / sizeof(kSprites[0])];
std::string g_lastSfx = "-";
uint32_t g_boot = 0, g_drawAt = 0;
bool g_confirmed = false;
uint32_t g_runs = 0;
int g_imgOk = 0;
int g_coreEvents = -1;   // core の動作確認（新規 → 1F の出来事の数）

int X(int x) { return board::kOriginX + x; }
int Y(int y) { return board::kOriginY + y; }

void text(int x, int y, const String &s, uint16_t fg = TFT_WHITE, uint16_t bg = TFT_BLACK) {
  M5.Display.setTextColor(fg, bg);
  M5.Display.setCursor(X(x), Y(y));
  M5.Display.print(s);
}

const char *routeName(int r) { return r == 0 ? "SD" : (r == 1 ? "ストリーミング" : (r == 2 ? "本体" : "-")); }

void progress(size_t done, size_t total) {
  M5.Display.fillRect(X(0), Y(100), 320, 16, TFT_BLACK);
  text(8, 100, String("効果音を読み込み中 ") + done + "/" + total);
}

struct Button { const char *label; int x, w; };
const Button kButtons[] = {{"SFX", 0, 53}, {"BGM", 53, 53}, {"停止", 106, 54}, {"音-", 160, 53}, {"音+", 213, 53}, {"戻る", 266, 54}};
constexpr int kBtnY = 200, kBtnH = 40;

void drawButtons() {
  for (int i = 0; i < 6; i++) {
    const auto &b = kButtons[i];
    M5.Display.drawRect(X(b.x), Y(kBtnY), b.w, kBtnH, 0x7BEF);
    M5.Display.setTextColor(TFT_WHITE, TFT_BLACK);
    M5.Display.setCursor(X(b.x + 6), Y(kBtnY + 14));
    M5.Display.print(b.label);
  }
}

void draw() {
  const auto &st = g_audio.settings();
  uint32_t n;
  text(4, 2, String("KARAAGE platform ") + KD_VERSION + " [" + board::kName + "]", TFT_YELLOW);
  text(4, 18, String("環境: ") + (g_env.fromLauncher ? "ランチャー" : "単体") + " sd=" + g_env.sd + " net=" + g_env.net + "        ");
  text(4, 34, String("道: ") + routeName(g_assets.lastRoute()) + "  manifest " + (g_assets.manifestOk() ? String(g_assets.manifestCount()) + "件" : String("なし")) + "    ");
  text(4, 50, String("照合NG ") + g_assets.crcErrors + " 本体落ち " + g_assets.builtinFallbacks + " 無し " + g_assets.misses + "  ");
  text(4, 66, String("効果音 ") + g_audio.sfxCount() + "本 " + (g_audio.sfxBytes() / 1024) + "KB 絵 " + g_imgOk + "/" + (int)(sizeof(kSprites) / sizeof(kSprites[0])) + "  ");
  text(4, 82, String("最後の効果音: ") + g_lastSfx.c_str() + "        ");
  String bgm = g_audio.bgmRunning() ? String(g_audio.bgmName().c_str()) + (g_audio.bgmViaTask() ? "(通信)" : "") : String("停止");
  text(4, 130, String("BGM: ") + bgm + " 先読み " + g_audio.ringFill() + "/" + Audio::kRingBlocks + " 途切れ " + g_audio.queueGaps + " 失敗 " + g_audio.readErrors + "      ");
  text(4, 146, String("音量 BGM ") + st.bgm + " SFX " + st.sfx + (st.mute ? " 消音" : "      ") + "  core " + g_coreEvents + "  起動 " + g_runs + "回  入力落ち " + g_input.dropped + "  ");
  text(4, 162, String("空き PSRAM ") + (heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024) + "KB 内部 " + (heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024) + "KB   ");
  (void)n;
  // 絵（種類ごとの大きさのまま並べる）
  int x = 4, y = 178, rowH = 0;
  M5.Display.fillRect(X(0), Y(172), 320, 26, TFT_BLACK);
  y = 174;
  for (auto &im : g_sprites) {
    if (!im.ok()) continue;
    int h = im.h < 24 ? im.h : 24;   // 帯の高さに収まる分だけ
    if (x + im.w > 316) break;
    M5.Display.pushImage(X(x), Y(y), im.w, h, im.pixels, (uint16_t)kd::kKdsKey);
    x += im.w + 2;
    if (h > rowH) rowH = h;
  }
}

void nextSfx() {
  if (g_sfxNames.empty()) return;
  g_lastSfx = g_sfxNames[g_sfxIdx];
  g_audio.playSfx(g_lastSfx.c_str());
  g_sfxIdx = (g_sfxIdx + 1) % g_sfxNames.size();
}
void nextBgm() { g_audio.playBgm(kBgms[g_bgmIdx]); g_bgmIdx = (g_bgmIdx + 1) % kBgmCount; }
void volume(int d) {
  auto s = g_audio.settings();
  int v = (int)s.bgm + d;
  s.bgm = s.sfx = (uint8_t)(v < 0 ? 0 : (v > 10 ? 10 : v));
  g_audio.setSettings(s);
  g_save.storeSettings(s);
}
void toggleMute() { auto s = g_audio.settings(); s.mute = !s.mute; g_audio.setSettings(s); g_save.storeSettings(s); }
[[noreturn]] void goBack() {
  g_audio.end();
  M5.Speaker.stop();
#if APP_LAUNCHER
  launcher::back();
#endif
  for (;;) {}
}

void onTouch(int x, int y) {
  x -= board::kOriginX; y -= board::kOriginY;
  if (y < kBtnY || y >= kBtnY + kBtnH) return;
  for (int i = 0; i < 6; i++) {
    if (x < kButtons[i].x || x >= kButtons[i].x + kButtons[i].w) continue;
    switch (i) {
      case 0: nextSfx(); break;
      case 1: nextBgm(); break;
      case 2: g_audio.stopBgm(); break;
      case 3: volume(-1); break;
      case 4: volume(+1); break;
      case 5: goBack();
    }
  }
}
}  // namespace

void setup() {
#if APP_LAUNCHER
  launcher::begin("karaage", KD_VERSION);   // 最初に。以後のリセットはランチャーへ戻る
#endif
  auto cfg = M5.config();
  M5.begin(cfg);
#if defined(APP_BOARD_STOPWATCH)
  M5.Imu.setAxisOrder(m5::IMU_Class::axis_y_pos, m5::IMU_Class::axis_x_neg, m5::IMU_Class::axis_z_pos);   // IMU の向きの補正（app-guide 2.1。StopWatch だけ）
#endif
  M5.Display.fillScreen(TFT_BLACK);
  M5.Display.setFont(&fonts::lgfxJapanGothic_12);
  g_boot = millis();
  text(8, 60, "読み込み中...");

  g_env = launcher::env();
  g_assets.begin();
  AudioSettings s = g_save.loadSettings();
  g_audio.begin(g_assets, s);
  g_input.begin();
  g_audio.preloadSfx(progress);
  for (size_t i = 0; i < kdgen::kCount; i++) {
    const char *p = kdgen::kEntries[i].path;
    if (strncmp(p, "kd/sfx/", 7) == 0 && strncmp(p, "kd/sfx/voice_", 13) != 0) {
      std::string n(p + 7);
      g_sfxNames.push_back(n.substr(0, n.size() - 4));
    }
  }
  for (size_t i = 0; i < sizeof(kSprites) / sizeof(kSprites[0]); i++) {
    g_sprites[i] = g_assets.loadImage(kSprites[i]);
    g_imgOk += g_sprites[i].ok();
  }
  {
    kd::Game *game = new kd::Game();
    game->init(1, 1);
    game->step(kd::Action::newGame(0));
    g_coreEvents = (int)game->step(kd::Action::enterDungeon()).size();
    delete game;
  }
  // 起動の回数（保存の試験: 2 バイト）
  uint16_t runs = 0;
  if (g_save.load(&runs, sizeof runs) == sizeof runs) g_runs = runs;
  g_runs++;
  runs = (uint16_t)g_runs;
  g_save.store(&runs, sizeof runs);
  M5.Display.fillScreen(TFT_BLACK);
  drawButtons();
  draw();
  nextBgm();
}

void loop() {
  M5.update();
  g_input.poll();
  RawEvent e;
  while (g_input.pop(e)) {
    switch (e.type) {
      case Ev::TouchDown: onTouch(e.x, e.y); break;
      case Ev::KeyShort: if (e.key == 0) nextSfx(); else nextBgm(); break;
      case Ev::KeyLong: if (e.key == 0) toggleMute(); else goBack(); break;
      default: break;
    }
  }
  g_audio.update();
  if (millis() - g_drawAt > 250) { g_drawAt = millis(); draw(); }
#if APP_LAUNCHER
  if (!g_confirmed && millis() - g_boot > 30000) { launcher::confirm(); g_confirmed = true; }
#endif
  delay(1);
}
