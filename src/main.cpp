// 伝説の唐揚げダンジョン: 機器の glue。画面は ui/（kdui::App）、中身は core/（kd::Game）。ここは素材・音・保存・入力をつなぐだけ。
#include <M5Unified.h>
#include <Preferences.h>
#include <esp_random.h>
#include "Assets.h"
#include "Audio.h"
#include "Board.h"
#include "Input.h"
#include "Save.h"
#include "VoicePlan.h"
#include "Version.h"
#include "Game.h"        // core/
#include "App.h"         // ui/
#include "KdFontGfx.h"   // ui/（読み込み中の表示に使う）
#if APP_LAUNCHER
#include "../shim/launcher_shim.h"
#endif

namespace {
using namespace kdev;
Assets g_assets;
Audio g_audio;
Input g_input;
Save g_save;
kd::Game *g_game = nullptr;
kdui::App *g_app = nullptr;
uint32_t g_boot = 0;
bool g_confirmed = false;
int g_ox = 0, g_oy = 0;   // 画面の中の置き場（StopWatch のパネルは 468 幅）

[[noreturn]] void goBack() {
  g_audio.end();
  M5.Speaker.stop();
#if APP_LAUNCHER
  launcher::back();
#endif
  ESP.restart();
  for (;;) {}
}

class DeviceHost : public kdui::Host {
 public:
  kdui::Image image(const char *name) override {
    kdev::Image im = g_assets.loadImage(name);
    kdui::Image o;
    if (im.ok()) { o.w = im.w; o.h = im.h; o.frames = im.frames; o.pixels = im.pixels; }
    return o;
  }
  // 背景は JPEG を PSRAM のスプライトへ 1 回だけ展開し、帯へ写す（描き直すたびに展開しない）
  const uint16_t *background(const char *name, bool &swapped) override {
    swapped = true;
    if (bgName_ == name) return bgOk_ ? (const uint16_t *)bg_.getBuffer() : nullptr;
    bgName_ = name; bgOk_ = false;
    uint32_t n = 0;
    const uint8_t *d = g_assets.loadBackground(name, n);
    if (!d || !n) return nullptr;
    if (!bg_.getBuffer()) { bg_.setPsram(true); bg_.setColorDepth(16); if (!bg_.createSprite(board::kW, board::kH)) return nullptr; }
    bg_.fillScreen(0);
    bgOk_ = bg_.drawJpg(d, n, 0, 0);
    return bgOk_ ? (const uint16_t *)bg_.getBuffer() : nullptr;
  }
  bool blob(const char *name, const uint8_t *&data, size_t &size) override {
    uint32_t n = 0;
    const uint8_t *d = g_assets.get((String("img/") + board::kName + "/" + name).c_str(), n, true);   // pin: ずっと持つ
    data = d; size = n;
    return d != nullptr;
  }
  void push(int x, int y, int w, int h, const uint16_t *px) override { M5.Display.pushImage(g_ox + x, g_oy + y, w, h, px); }
  void sfx(const char *name) override { g_audio.playSfx(strncmp(name, "sfx_", 4) == 0 ? name + 4 : name); }
  void voice(const char *name) override {   // 声は本体に無い。場面の前に取っておいた物だけ鳴らす（無ければ鳴らさない・その場で取りに行かない）
    if (strncmp(name, "voice_", 6) != 0) return;
    g_audio.playSfx(name, true);
  }
  // 声の取り置き（VoicePlan.h）: いつもの声＋いまの階の声。階の切り替えの間に別のタスクが取り、前の階の声は捨てる
  // SD のある機種（CoreS3）は SD が画面と同じバスなので、別のタスクから読まない（app-guide 4.3）。メインのタスクで待って取る（SD は速い）
  void floorEntered(int floor) override { floorVoices_ = kdvoice::forFloor(floor); sendVoices(board::kHasSd); }
  void jobKnown(int job) override { if (job != job_) { job_ = job; sendVoices(board::kHasSd); } }
  void sendVoices(bool blocking) {
    std::vector<std::string> v = kdvoice::always(job_);
    v.insert(v.end(), floorVoices_.begin(), floorVoices_.end());
    g_audio.setVoices(v, blocking);
  }
  void startVoices(int job) { job_ = job; sendVoices(true); }   // 起動の読み込み（取り終えるまで待つ）
  void bgm(const char *name) override { g_audio.playBgm(strncmp(name, "bgm_", 4) == 0 ? name + 4 : name); }
  void bgmStop() override { g_audio.stopBgm(); }
  void saveGame(const std::vector<uint8_t> &data) override { g_save.store(data.data(), data.size()); }
  void applySettings(const kdui::Settings &s) override {
    AudioSettings a; a.bgm = s.bgm; a.sfx = s.sfx; a.mute = s.mute;
    g_audio.setSettings(a);
    g_save.storeSettings(a);
    uint8_t b[3] = {(uint8_t)s.aimAssist, (uint8_t)s.leftHand, s.keyB}, old[3] = {255, 255, 255};
    Preferences p;
    if (p.begin("karaage", false)) { if (!(p.getBytesLength("ui") == 3 && p.getBytes("ui", old, 3) == 3 && memcmp(old, b, 3) == 0)) p.putBytes("ui", b, 3); p.end(); }
  }
  void quit() override { goBack(); }
  static kdui::Settings loadSettings() {
    kdui::Settings s;
    AudioSettings a = g_save.loadSettings();
    s.bgm = a.bgm; s.sfx = a.sfx; s.mute = a.mute;
    uint8_t b[3];
    Preferences p;
    if (p.begin("karaage", true)) { if (p.getBytesLength("ui") == 3 && p.getBytes("ui", b, 3) == 3) { s.aimAssist = b[0] == 1; s.leftHand = b[1] == 1; s.keyB = b[2] & 3; } p.end(); }
    return s;
  }

 private:
  M5Canvas bg_;
  int job_ = -1;
  std::vector<std::string> floorVoices_;
  String bgName_;
  bool bgOk_ = false;
};
DeviceHost g_host;

void progress(size_t done, size_t total) {
  int w = 200, x = (M5.Display.width() - w) / 2, y = M5.Display.height() / 2 + 16;
  M5.Display.drawRect(x, y, w, 10, 0x6AC6);
  M5.Display.fillRect(x + 1, y + 1, total ? (int)((w - 2) * done / total) : 0, 8, 0xFE89);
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
  g_ox = (M5.Display.width() - board::kW) / 2; g_oy = (M5.Display.height() - board::kH) / 2;
  if (g_ox < 0) g_ox = 0;
  if (g_oy < 0) g_oy = 0;
  M5.Display.fillScreen(TFT_BLACK);
  M5.Display.setSwapBytes(true);   // 帯は RGB565 の uint16_t そのまま
  M5.Display.setFont(&kdfont::gfx16);
  M5.Display.setTextColor(0xFE89, TFT_BLACK);
  M5.Display.setTextDatum(middle_center);
  M5.Display.drawString("読み込み中", M5.Display.width() / 2, M5.Display.height() / 2 - 8);
  g_boot = millis();

  g_assets.begin();
  kdui::Settings set = DeviceHost::loadSettings();
  AudioSettings a; a.bgm = set.bgm; a.sfx = set.sfx; a.mute = set.mute;
  g_audio.begin(g_assets, a);
  g_input.begin();
  g_audio.preloadSfx(progress);

  g_game = new kd::Game();
  g_game->init((int32_t)(esp_random() & 0x7fffffff), esp_random());
  {
    static uint8_t buf[Save::kMax];
    size_t n = g_save.load(buf, sizeof buf);
    kd::Save sv;
    if (n && kd::deserialize(buf, n, sv)) g_game->loadSave(sv);
  }
#if defined(APP_BOARD_STOPWATCH)
  kdui::Board b = kdui::boardStopWatch();
#else
  kdui::Board b = kdui::boardCoreS3();
#endif
  g_host.startVoices(g_game->hasSave ? g_game->save.job : 0);   // 声は場面の前に取る（app-guide 4.4）
  g_app = new kdui::App(b, g_host, *g_game, set);
  M5.Display.fillScreen(TFT_BLACK);
  g_app->start();
}

void loop() {
  M5.update();
  g_input.poll();
  RawEvent e;
  while (g_input.pop(e)) {
    kdui::In in{kdui::InType::TouchDown, e.key, (int16_t)(e.x - g_ox), (int16_t)(e.y - g_oy), e.t};
    switch (e.type) {
      case Ev::TouchDown: in.type = kdui::InType::TouchDown; break;
      case Ev::TouchMove: in.type = kdui::InType::TouchMove; break;
      case Ev::TouchUp: in.type = kdui::InType::TouchUp; break;
      case Ev::KeyShort: in.type = kdui::InType::KeyShort; break;
      case Ev::KeyLong: in.type = kdui::InType::KeyLong; break;
      default: continue;
    }
    g_app->input(in);
  }
  g_app->tick(millis());
  if (g_app->paint()) { /* 描いた */ }
  g_audio.update();
#if APP_LAUNCHER
  if (!g_confirmed && millis() - g_boot > 30000) { launcher::confirm(); g_confirmed = true; }
#endif
  delay(1);
}
