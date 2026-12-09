// 画面が読む問い合わせ（状態を変えない const の関数）。docs/UI_DESIGN.md 11 章の要望に対応。
// どれも Action の実際の動きと矛盾しない（test/test_query.cpp で確かめている）。
#pragma once
#include "Game.h"

namespace kd {

// ---- 2. となりのマス ----
struct Neighbor {
  int tx = 0, ty = 0;          // となりのマス（dir 方向）
  bool inMap = false;
  int tile = T_WALL;           // Tile
  bool walkable = false;       // プレイヤーが踏める（毒・穴を含む。飛翔 2 なら水面も）
  const Enemy* enemy = nullptr;  // 生きている敵（なければ nullptr）
  double hpRatio = 0;          // enemy の HP の割合 0..1
  bool mbIdle = false;         // 話す前の中ボス（攻撃は「話す」になる）
  bool diagBlocked = false;    // 斜めで、直交の片方が歩けない（攻撃も移動もそのままは出来ない）
};
Neighbor neighbor(const Game& g, int dir);

// Move(dir) が実際に起こすこと
enum class MoveKind : uint8_t {
  Walk,        // 歩く。tx,ty = 着く先（斜めで壁を挟むときは直交にずれた先）
  Wall,        // ぶつかる（向きだけ変わる・0 ターン）
  Enemy,       // 敵にぶつかる（向きだけ変わる・0 ターン）。enemy = その敵
  SecretWall,  // 隠し部屋の壁を崩す（1 ターン）
};
struct MoveOutcome { MoveKind kind = MoveKind::Wall; int tx = 0, ty = 0; const Enemy* enemy = nullptr; };
MoveOutcome moveOutcome(const Game& g, int dir);

// ---- 3. 届くマス ----
struct Aim {
  std::vector<Pt> tiles;   // 当たる（効く）マス。範囲の中心から外れたマスも含む。壁の手前で止まる
  bool blocked = false;    // 斜めで壁を挟むため攻撃できない（Attack は「ぶつかった」になる）
  bool talk = false;       // 向いている先が話す前の中ボス（Attack は「話す」・ダメージなし）
  bool chargeOnly = false; // 溜め武器でまだ溜めていない。次の Attack は溜めるだけで、その次に tiles へ当たる
};
Aim attackTiles(const Game& g, int dir);          // 今の武器（素手を含む）の Attack
Aim skillTiles(const Game& g, int i, int dir);    // 技 i（0..2）。効果が自分だけの技（神聖の盾・召喚など）は tiles が空

// ---- 4. その場でできること ----
enum class ContextKind : uint8_t { None, GoUp, DownStairs, Talk, Gate, SavePoint };
struct Context {
  ContextKind primary = ContextKind::None;   // 「待機」ボタンの名前に使う（優先: 話す > 上る > 降りる > ゲート > セーブ）
  bool onUpstairs = false;      // Wait で一階上へ（1F は町へ）
  bool onDownstairs = false;    // Wait/踏むと「降りる/留まる」の板が出る
  bool stairsBlocked = false;   // 降り階段が中ボスなどで塞がれている（板は出ない）
  bool canTalk = false;         // 向いている先に話す前の中ボス（Attack で話す）
  bool onGate = false;          // ワープゲートの上
  bool gateBlocked = false;     // 中ボスが守っていて開かない
  bool onSavePoint = false;
  bool flightReady = false;     // 賢者の「羽ばたく風」が今使える（FlightSkill・MP 22）
  int flightCooldown = 0;
};
Context context(const Game& g);

// ---- 5. 長押しで歩き続けるときの止まる条件 ----
enum StopBits : uint32_t {
  STOP_NONE = 0,
  STOP_ENEMY = 1,     // 敵が見える範囲に新しく入った
  STOP_DAMAGED = 2,   // ダメージを受けた
  STOP_STAIRS = 4,    // 階段（上り・降り）
  STOP_CHEST = 8,     // 宝箱
  STOP_DROP = 16,     // 落とし物
  STOP_TRAP = 32,     // 罠（尖刺・転移）
  STOP_HAZARD = 64,   // 毒・穴の手前
  STOP_DEADEND = 128, // 行き止まり（壁・敵・水面）
  STOP_SPOT = 256,    // ワープゲート・セーブポイント・隠し壁
  STOP_CHANGED = 512, // 階・画面・選択（板）が変わった
};
// 1 歩を踏む前に、次のマスだけを見て止めるべきか（階段・宝箱・落とし物・罠・毒・穴の「手前」と、行き止まり）。
uint32_t walkStopBefore(const Game& g, int dir);
// 1 歩の後（step の出来事を渡す）。ダメージ・拾った・階段などの「上」・階や画面の変化・新しく見えた敵。
// seenBefore は歩く前の visibleEnemies の結果。
std::vector<int> visibleEnemies(const Game& g, int visionRadius);   // 見える範囲の生きている敵の uid
uint32_t walkStopAfter(const Game& g, const std::vector<Event>& events, int visionRadius, const std::vector<int>& seenBefore);

}  // namespace kd
