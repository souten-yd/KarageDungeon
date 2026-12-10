// 画面と操作（docs/UI_DESIGN.md）。core（kd::Game）へ Action を渡し、返ってきた出来事を見せる。
// 機種の違いは Board の値だけで切り替える（1 つのコードで CoreS3 と StopWatch）。描く先は Host::push（帯ごと）。
#pragma once
#include <deque>
#include <string>
#include <vector>
#include "Game.h"
#include "Query.h"
#include "Host.h"
#include "SpriteSet.h"

namespace kdui {

enum class Scr : uint8_t { Title, Job, Town, List, Dungeon, Gate, Map, Menu, Help, GameOver, Clear };
enum class ListKind : uint8_t { Shop, Sell, Bag, Skills, Log, Settings };
enum class Over : uint8_t { None, Dialog, Potion, Stairs };   // 上に重ねる板

struct Rect { int16_t x, y, w, h; };

class App {
 public:
  App(const Board& b, Host& host, kd::Game& game, const Settings& set);
  void start();                         // タイトルを出す（BGM も）
  void input(const In& e);
  void tick(uint32_t now);              // 時間で進む物（歩きの拍・知らせ・長押し）
  bool paint();                         // 変わった所を送る。描いたら true
  bool idle() const { return !dirty_ && !animating_; }
  Scr screen() const { return scr_; }
  const Settings& settings() const { return set_; }
  // 模擬・試験用: 画面を直に開く
  void debugOpen(Scr s, int arg = 0);
  void debugOverlay(Over o);
  void debugAct(const kd::Action& a) { act(a); }
  void debugSummonAttack() { sumAttacking_ = true; sumAtkT0_ = now_; animating_ = true; }
  void redrawAll() { invalidate(); }

 private:
  // ---- 押せる所 ----
  struct Zone { int id; int16_t x, y, w, h; bool circle, focus; };
  enum : int {
    Z_NONE = 0, Z_BACK, Z_OK, Z_ANY, Z_BLOCK, Z_MAP, Z_MENU, Z_POTION, Z_WAIT, Z_ATK, Z_PGUP, Z_PGDN, Z_SELL, Z_PREV, Z_NEXT, Z_QUIT, Z_BAG, Z_TOWNMENU,
    Z_DLG_L, Z_DLG_R, Z_CONT, Z_NEW, Z_HELP,
    Z_SK = 100, Z_POT = 110, Z_JOB = 120, Z_TOWN = 130, Z_ROW = 150, Z_GATE = 170, Z_MENUI = 190,
  };
  void zone(int id, int x, int y, int w, int h, bool focus = true);
  void zoneCircle(int id, int cx, int cy, int r, bool focus = true);
  int hit(int x, int y) const;
  bool focused(int id) const;

  // ---- 描く ----
  void invalidate();
  void invalidate(int x, int y, int w, int h);
  void rebuild();                 // 押せる所を作り直して全部描き直す
  void draw();                    // 今の画面を c_ へ（帯ごとに呼ばれる）
  Image img(const char* name);
  Image itemIcon(int item);
  // 部品
  enum Tone : uint8_t { TN, TP, TOFF, TSEL, TWARN };
  void panel(int x, int y, int w, int h, bool hi = false);
  void button(int id, int x, int y, int w, int h, const char* label, Tone tone = TN, const Font* f = nullptr, const char* sub = nullptr, bool focus = true);
  void pill(int id, int cx, int cy, int w, int h, const char* label, Tone tone = TN, const Font* f = nullptr, int key = -1, bool hold = false);
  void discBtn(int id, int cx, int cy, int r, Tone tone, int alpha = 235, bool focus = true);
  void badge(int x, int y, int key, bool hold);
  void bar(int x, int y, int w, int h, double frac, uint16_t col, uint16_t back);
  void backBtn(int x, int y, int w, int h);
  int halfW(int y, int r) const;
  std::vector<std::string> wrap(const Font& f, const std::string& s, int w, int w2 = 0) const;
  void backdrop(const char* name, int dark);
  static uint16_t toneFill(Tone t);
  static uint16_t toneEdge(Tone t);
  static uint16_t toneInk(Tone t);

  // ---- 画面 ----
  void drawTitle(); void drawJobSelect(); void drawTown(); void drawList(); void drawDungeon(); void drawGate(); void drawMap(); void drawMenu(); void drawHelp();
  void drawGameOver(); void drawClear(); void drawDialog(); void drawPotion(); void drawStairs(); void drawSpeech(); void drawToast();
  void drawHud(int w, bool menu, const char* place); void drawRing(); void drawCap(const char* place); void drawActionButtons(bool dim);
  void drawView();
  void drawBossBar();
  const kd::Enemy* bossShown() const;
  void entPos(int uid, int tx, int ty, float& fx, float& fy, bool* moving = nullptr) const;

  // ---- 操作 ----
  void onZone(int id);
  void onKey(int key, bool hold);
  void mapTap(int x, int y);
  void mapFlick(int dx, int dy);
  bool walkStep(int dir);         // 長押しの 1 歩。止めるなら false
  int dirFrom(int dx, int dy) const;
  void act(const kd::Action& a);  // core へ渡して出来事を見せる
  void handle(const std::vector<kd::Event>& evs);
  void go(Scr s);
  void openList(ListKind k, int shop = -1);
  void buildList();
  void listDo();
  void openDialog(int code, const char* title, const char* l1, const char* l2, const char* left, const char* right);
  void dialogYes();
  void doAttack();
  void doWait();
  void toast(const std::string& s);
  void markSeen();
  int potionCount(int slot) const;
  double hpNow() const; double mpNow() const;
  std::string placeName() const;
  const char* waitLabel() const;
  void applySettings();

  Board b_; Host& host_; kd::Game& g_; Settings set_;
  Canvas c_; uint16_t* band_ = nullptr; int bandH_ = 24;
  bool dirty_ = true; int dx0_ = 0, dy0_ = 0, dx1_ = 0, dy1_ = 0;
  std::vector<Zone> zones_; bool zoning_ = false; int focus_ = -1; int pressed_ = Z_NONE;
  Font S, Sb, M, B, Lg, XL;
  uint32_t now_ = 0;

  Scr scr_ = Scr::Title; Scr listFrom_ = Scr::Town; Scr menuFrom_ = Scr::Town; Scr helpFrom_ = Scr::Title;
  Over over_ = Over::None;
  int jobSel_ = 0, helpPage_ = 0, gateSel_ = -2, townSel_ = 8;
  // 一覧
  struct Row { std::string icon, name, right, desc; uint16_t rightCol; bool ok; };
  ListKind listKind_ = ListKind::Shop; int listShop_ = 0; std::string listTitle_, listAction_; Tone listTone_ = TP; std::vector<Row> rows_; int sel_ = 0; bool sellArmed_ = false;
  // 板
  int dlgCode_ = 0; std::string dlgTitle_, dlgL1_, dlgL2_, dlgLeft_, dlgRight_;
  // 知らせ・会話
  std::string toast_; uint32_t toastUntil_ = 0; std::deque<std::string> log_;
  std::string speech_, speaker_; uint32_t speechUntil_ = 0;
  // ダンジョンの見せ方
  struct Float { float x, y; std::string s; uint16_t col; uint32_t t0; };
  struct Flash { int16_t tx, ty; uint16_t col; uint32_t until; };
  struct Tween { int uid; int fx, fy, tx, ty; bool mid = false; int mx = 0, my = 0; };   // uid -1 = 自分, -2 = 召喚獣。mid = 2 歩（途中のマスを通る）
  std::vector<Float> floats_; std::vector<Flash> flashes_; std::vector<Tween> tweens_; std::vector<int> hitUids_;
  uint32_t tweenT0_ = 0, tweenDur_ = 90, hitUntil_ = 0, playerHitUntil_ = 0, screenFlashUntil_ = 0, lastAnimPaint_ = 0;
  bool animating_ = false;
  uint8_t seen_[kd::MH][kd::MW / 8];
  std::vector<kd::Pt> aim_; uint32_t aimUntil_ = 0;
  // 地図のタッチ
  bool mapDown_ = false, holding_ = false, holdStopped_ = false; int mx0_ = 0, my0_ = 0, mx_ = 0, my_ = 0; uint32_t mt0_ = 0;
  // 絵の覚え
  struct Cached { const char* key; std::string name; Image im; };
  std::vector<Cached> images_;
  const uint16_t* bg_ = nullptr; bool bgSwapped_ = false; std::string bgName_;
  // ダンジョンの配置
  Rect view_{0, 24, 264, 216}; int ppx_ = 120, ppy_ = 120, T = 24, vision_ = 5;
  void layoutDungeon();
  // キャラの絵の束（向き・動きで描き分ける。ui/SpriteSet.h）
  struct JobSprites { bool tried = false; kd::SpriteSet set; Image im[3]; };
  JobSprites jobs_[kd::JOB_COUNT], summons_[5];
  JobSprites& jobSprites(int job);
  JobSprites& summonSprites(int idx);
  void loadBundle(JobSprites& js, const std::string& base);
  void drawBundle(JobSprites& js, int anim, int dir8, uint32_t t, int footX, int footY, Tint tint = TintNone);
  uint32_t sumAtkT0_ = 0, sumHitUntil_ = 0; bool sumAttacking_ = false; int lastSumIdle_ = -1;
  int carriedSummon() const;   // 連れて行く召喚獣（いなければ -1）
  // 足もと（下端の中央）を (footX, footY) に合わせて描く
  void drawJob(int job, int anim, int dir8, uint32_t t, int footX, int footY, Tint tint = TintNone);
  uint32_t attackT0_ = 0; bool attacking_ = false; int lastIdleFrame_ = -1;
  int playerAnim(uint32_t& t, bool moving) const;
};

}  // namespace kdui
