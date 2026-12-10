// 伝説の唐揚げダンジョン — ゲームの中身（core）
// 純粋な C++17。Arduino / M5 / 時間 / 描画に依らない。ESP32 と Linux の両方でコンパイルできる。
// 例外・RTTI は使わない。
//
// 使い方（画面側）:
//   kd::Game g; g.init(runSeed, playSeed);
//   auto evs = g.step(kd::Action::newGame(0));     // 勇者で新規
//   evs = g.step(kd::Action::enterDungeon());       // 町 -> 1F
//   evs = g.step(kd::Action::move(0));              // 右へ 1 歩。敵の行動・弾の移動まで 1 回で終わる
//   // 画面側は evs を順に読んで演出を作る。状態 (g.dun, g.map, g.save ...) は常に「最後まで進んだ後」の値。
//
// core は時間を持たない。元の版の tween・パーティクル・待ち時間は出来事（Event）から画面側が作る。
// 「どのメニューが開いているか」は core に持たせない。ただし、ゲームの流れが止まる選択
// （降り階段の 降りる/留まる、ワープゲートの行き先）は choice として core が持つ（ターンが止まるため）。
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace kd {

constexpr int TILE = 32;  // 元の版の 1 マスのピクセル数（Float の座標の換算に使う）
constexpr int MW = 56;
constexpr int MH = 40;

// 方向 0..7 = → ↘ ↓ ↙ ← ↖ ↑ ↗（元の DIRS）
extern const int DIRS[8][2];

enum Tile : uint8_t { T_WALL = 0, T_FLOOR = 1, T_POISON = 2, T_PIT = 3, T_PILLAR = 4, T_LOCKDOOR = 5, T_WATER = 6 };

// ===================== データ表 (DataTables.cpp: tools から自動生成) =====================
enum class EnemyKind : uint8_t { Chase, Shoot, Charge, Flying, Boss };
enum class WKind : uint8_t { None, Melee, Wide, Pierce, Shot, Multi, Charge, Bomb, Flash };
enum class ItemCat : uint8_t { Weapon, Armor, Ring, Consumable };
enum class SummonAi : uint8_t { Melee, Shoot, Wall, Dash, Stalk };

struct Stats { double hp = 0, mp = 0, atk = 0, mag = 0, def = 0, spd = 0; };
struct SkillDef { const char* name; int cd; int mp; const char* desc; };
struct JobDef { const char* id; const char* name; const char* desc; Stats base; Stats grow; SkillDef skills[3]; };

struct EnemyDef {
  const char* id; const char* name; int theme; EnemyKind kind;
  int hp, atk, def; double spd; int xp; int gold0, gold1; int r; uint32_t col; int size; bool mimic;
};
struct MiniBossDef {
  int floor; const char* id; const char* name; char gender;  // 'm' / 'f'
  int weaponItem;  // ITEMS の添字
  int hp, atk, def; double spd; int xp; int gold0, gold1; int r; uint32_t col; int size;
  const char* open; const char* die;
};
struct ItemDef {
  const char* id; const char* name; const char* img; ItemCat cat;
  int atk = 0, mag = 0, def = 0; double spd = 0; int tier = 0; int price = 0; int minFloor = 0;
  bool noShop = false, legend = false;
  WKind wkind = WKind::None; int range = 0;
  double stagger = 0, followup = 0, mult = 0;  // mult==0 は未指定（1 扱い）
  int shots = 0, boom = 0, pull = 0, stun = 0, beam = 0, thunder = 0;
  double pitReduction = 0, poisonReduction = 0; int chargeMove = 0, flight = 0;
  int hp = 0, mpRecover = 0, summonMat = 0;
  const char* desc = "";
};
struct SummonDef { const char* id; const char* name; const char* img; uint32_t col; SummonAi ai; const char* desc; };
struct ThemeDef { const char* name; const char* floorTile; uint32_t wall; int enemyCount; int enemies[6]; uint32_t tint; };
struct TownShopDef { const char* id; int type; /*0 shop,1 sell,2 inn,3 gate,4 down*/ const char* name; double fx; int y; const char* desc; };

constexpr int JOB_COUNT = 5;
extern const JobDef JOBS[JOB_COUNT];
extern const int ENEMY_COUNT;
extern const EnemyDef ENEMIES[];
extern const MiniBossDef MBOSSES[9];          // 添字 = floor/10 - 1
extern const char* const MBV_LINES[6][3];     // m_mid f_mid m_low f_low m_die f_die
extern const SummonDef SUMMONS[5];
extern const double SUM_STAGE_HP[10];
extern const double SUM_STAGE_ATK[10];
extern const int ITEM_COUNT;
extern const ItemDef ITEMS[];                 // 武器(WEAPON_BEGIN..) 防具 指輪 消耗品 の順
extern const int WEAPON_BEGIN, WEAPON_END, ARMOR_BEGIN, ARMOR_END, RING_BEGIN, RING_END, CONS_BEGIN, CONS_END;
extern const ThemeDef THEMES[10];
extern const TownShopDef TOWN_SHOPS[9];

int itemIndex(const char* id);  // 見つからなければ -1
int enemyIndex(const char* id);
inline int themeIndex(int floor) { int t = (floor - 1) / 10; return t > 9 ? 9 : (t < 0 ? 0 : t); }
inline const ThemeDef& themeOf(int floor) { return THEMES[themeIndex(floor)]; }

// ドロップの id（アイテム以外）
constexpr int DROP_GOLD = -2;
constexpr int DROP_EXP = -3;

// ===================== 乱数 (元の mulberry32) =====================
struct Rng {
  uint32_t a = 0;
  Rng() {}
  explicit Rng(uint32_t seed) : a(seed) {}
  double next();  // [0,1)
};
uint32_t mapSeed(int floor, int32_t seed);       // genMap の種
uint32_t floorRngSeed(int floor, int32_t runSeed);  // enterFloor の種

// ===================== セーブ =====================
struct InvEntry { int item = -1; int n = 0; };
struct TeleEntry { int floor = 0; int enemy = 0; };
struct Save {
  int job = 0, lv = 1, xp = 0, gold = 300;
  double hp = 0, mp = 0;
  Stats stats;
  int equip[3] = {-1, -1, -1};            // 0 武器 1 防具 2 指輪（ITEMS の添字・なしは -1）
  std::vector<InvEntry> inv;
  std::vector<std::pair<int, double>> mastery;  // 勇者の武器習熟（武器の添字, 値）
  double magicXp = 0;
  std::vector<std::pair<int, int>> summons;     // 召喚獣（SUMMONS の添字, 段階）。追加順を保つ
  int carrySummon = -1;                         // 連れて行く召喚獣（SUMMONS の添字・-1 は最初の 1 体）。fixOriginalBugs のときだけ効く
  bool bossDown = false, cleared = false, eyeOpen = false, resBgmPending = false;
  bool floorsVisited[101] = {};
  int maxFloor = 1;
  std::vector<TeleEntry> teleQueue;
  bool miniBossDefeated[101] = {};        // 10,20..90 の添字だけ使う
  double masteryOf(int weapon) const;
  int summonStage(int idx) const;         // 0 = 未所持
};
constexpr int SAVE_MAX_BYTES = 2048;
constexpr int SAVE_VERSION = 2;   // 1 は読める（carrySummon なし）
std::vector<uint8_t> serialize(const Save& s);                       // 先頭 1 byte = 版。2KB 以下
bool deserialize(const uint8_t* data, size_t len, Save& out);        // 不正なら false（out は変えない）
inline bool deserialize(const std::vector<uint8_t>& v, Save& out) { return deserialize(v.data(), v.size(), out); }

// ===================== マップ =====================
struct Pt { int x = 0, y = 0; };
struct OptPt { bool has = false; int x = 0, y = 0; };
struct Room { int x = 0, y = 0, w = 0, h = 0, cx = 0, cy = 0; };
struct SecretWall { int x = 0, y = 0, ox = 0, oy = 0; };
struct MapState {
  uint8_t grid[MH][MW];
  int floor = 1; int32_t seed = 0;
  std::vector<Room> rooms;
  Pt entry, exit;            // entry = 上り階段（降りてきた場所）, exit = 降り階段
  OptPt gate, savept, upstairs;
  int theme = 0;
  bool hasTrapRoom = false; Room trapRoom; OptPt trapDoor, trapSwitch;
  bool hasSecret = false; SecretWall secretWall;
  MapState() { clearGrid(); }
  void clearGrid();
  bool isFloor(int x, int y) const { return x >= 0 && y >= 0 && x < MW && y < MH && grid[y][x] == T_FLOOR; }
  bool isWalkable(int x, int y) const;
  bool isWater(int x, int y) const { return x >= 0 && y >= 0 && x < MW && y < MH && grid[y][x] == T_WATER; }
};
// マップ生成（テスト・ツール用に単体で呼べる）
void genMap(MapState& m, int floor, int32_t seed);
void placeHazards(MapState& m, int floor, Rng& rng);

// ===================== ダンジョンの状態 =====================
struct SummonUnit {
  int idx = 0, stage = 1; int tx = 0, ty = 0, dirIdx = 0;
  double hp = 0, hpMax = 0, atk = 0; int fireCd = 1; int animT = 0; SummonAi ai = SummonAi::Melee; int atkBuffT = 0, actT = 0;
};
struct Player {
  int tx = 0, ty = 0, dirIdx = 0, faceX = 1;
  double hp = 0, mp = 0;
  int skillCd[3] = {0, 0, 0};
  int guardT = 0, dashBonusT = 0, flyT = 0, flySkillCd = 0;
  bool charging = false;
  bool hasSummon = false; SummonUnit summon;
};
struct ChargeWarn { bool active = false; int dx = 0, dy = 0; std::vector<Pt> path; };
struct Enemy {
  int uid = 0;
  int defIdx = -1;               // ENEMIES の添字（中ボスは -1）
  const char* id = ""; const char* name = "";
  int tx = 0, ty = 0, r = 0;
  int hp = 0, hpMax = 0, atk = 0, def = 0; double spd = 0; int xp = 0; int gold0 = 0, gold1 = 0;
  EnemyKind kind = EnemyKind::Chase; int theme = 0; uint32_t col = 0; int size = 0;
  int dirIdx = 4, fireCd = 0; ChargeWarn chargeWarn;
  int freezeT = 0; bool dead = false; bool flying = false; double animT = 0;
  bool mini = false; int mbFloor = 0; bool mbFight = false; int atkCd = 2; bool saidMid = false, saidLow = false;
  bool hasAtkCd = false;         // 元の atkCd==null 判定（中ボス以外のボスは未設定から始まる）
  bool trapRoomEnemy = false;
};
struct Drop { int tx = 0, ty = 0; int item = DROP_GOLD; int n = 1; int amount = 0; double bob = 0; bool got = false; };
enum class ChestType : uint8_t { Normal, Trap, Mimic };
struct ChestItem { ItemCat cat = ItemCat::Weapon; int item = 0; };
struct Chest { int tx = 0, ty = 0; bool open = false; ChestItem item; ChestType type = ChestType::Normal; bool rich = false; };
enum class TrapKind : uint8_t { Spike, Teleport };
struct Trap { int tx = 0, ty = 0; TrapKind kind = TrapKind::Spike; bool armed = true; };
struct EBullet { int tx = 0, ty = 0, dx = 0, dy = 0; int dmg = 0; uint32_t col = 0; };
struct PBullet { int tx = 0, ty = 0, dx = 0, dy = 0; int weapon = 0; double mult = 1; uint32_t col = 0; int boom = 0, pull = 0, dist = 0, maxDist = 0; };
struct Warning { int enemyUid = 0; int tx = 0, ty = 0; std::vector<Pt> path; uint32_t col = 0; };

struct DungeonState {
  int floor = 1; int theme = 0;
  std::vector<Enemy> enemies;
  std::vector<Drop> drops;
  std::vector<Chest> chests;
  std::vector<Trap> traps;
  std::vector<EBullet> ebullets;
  std::vector<PBullet> pbullets;
  std::vector<Warning> warnings;
  std::vector<Pt> pitScar;
  Player player;
  int turn = 1;
  bool bossDead = false, secretOpen = false, trapDoorLocked = false, miniBossFight = false;
  int trapEnemies = 0;
  bool hasSecretLoot = false; std::vector<Drop> secretDrops; Chest secretChest;
  std::string bgm;              // 今の BGM 名（拡張子なし）
};

// ===================== 出来事 =====================
// 画面側は step() が返す Event を順に読む。位置は特記なき限りマス座標（tx,ty）。
enum class Ev : uint8_t {
  Sfx,            // s=名前（"sfx_hit" など拡張子なし）, x=再生速度(rate, 0 なら 1)
  Voice,          // s=名前（"mbv_open_mb_gonta" など）
  Bgm,            // s=名前（"bgm_dun_00_a"）, a=1 でループ
  BgmStop,
  Toast,          // s=文言
  Speech,         // s=台詞, s2=話者, x=表示秒
  Float,          // 浮かぶ文字: s=文字, x,y=位置（マス単位の小数。マス中心=tx+0.5）, col, a=大きさ(元の px)
  Fx,             // 効果: a=FxKind, b,c=マス, d,e=パラメータ（FxKind の注釈）, col, x,y=終点(マス単位小数)
  Shake,          // a=強さ(元の値)
  ScreenFlash,    // x=秒, col=0 なら白
  ScreenTele,     // 転移の紫の遷移 x=秒
  ScreenWarp,     // 画面の歪み x=秒
  EnemyMoved,     // a=uid, b,c=元, d,e=先
  PlayerMoved,    // b,c=元, d,e=先（突進・無双乱舞・階段の脇への到着を含む）
  SummonMoved,    // b,c=元, d,e=先, a=向き(dirIdx)
  SummonSpawned,  // a=SUMMONS 添字, b,c=マス, d=段階
  SummonGone,     // b,c=マス
  DamageEnemy,    // a=uid, b=ダメージ, c,d=マス
  DamagePlayer,   // a=実ダメージ（Float も別に出る）
  HealPlayer,     // a=回復量
  EnemySpawned,   // a=uid, b=defIdx（中ボス -1）, c,d=マス
  EnemyDied,      // a=uid, c,d=マス
  EnemyFrozen,    // a=uid（凍結で動けなかった）
  ChargeWarn,     // a=uid（突進の予告。state.warnings に path）
  BulletSpawned,  // a=0 敵弾/1 自弾, b,c=マス, d,e=向き(dx,dy), col
  BulletMoved,    // a=0/1, b,c=元, d,e=先
  BulletGone,     // a=0/1, b,c=最後のマス, d=0 壁 1 命中 2 吸収 3 爆発
  DropSpawned,    // b,c=マス, a=item(DROP_GOLD..)
  DropPicked,     // b,c=マス, a=item, d=n, e=amount
  ChestOpened,    // b,c=マス, a=ChestType
  TileChanged,    // b,c=マス, d=新しい Tile（穴が埋まる・ドアの閉鎖/開錠・隠し壁の崩落）
  LevelUp,        // a=新しい Lv
  Equipped,       // a=ItemCat（スロット）, b=item
  FloorEntered,   // a=階, b=1 なら階段で戻った/降りた（fromGate=false）
  Screen,         // a=Screen（Town/Dungeon/GameOver/Clear）
  Choice,         // a=ChoiceKind。以後 choice が閉じるまで他の Action は受けない
  Save,           // 保存してよい節目（platform が serialize して NVS へ）
  Gameover,       // s=理由
  Cleared,
  Bump,           // ぶつかった（ターンを消費しない）
  Gold,           // a=増減
  SummonAttacked, // 召喚獣が攻撃した: a=対象 uid, b,c=召喚獣のマス, d,e=対象のマス
  SummonHit,      // 召喚獣が敵に殴られた: a=ダメージ, b,c=召喚獣のマス（Float も出る）
};
enum class FxKind : uint8_t {
  Hit,        // b,c=マス
  Death,      // b,c, col
  Arc,        // b,c=プレイヤー, d=dir(0..7), e=1 なら命中あり（大）
  Heal,       // b,c
  Guard,      // b,c
  Holy,       // b,c, d=1 big
  Ice,        // b,c
  Lightning,  // b,c
  Summon,     // b,c, col
  Berserk,    // b,c
  Muzzle,     // b,c, d=dir, col
  Bomb,       // b,c=爆心, d=半径, e=1 ブラックホール(pull)
  Beam,       // b,c=始点, x,y=終点(マス単位), d=太さ(元の px), col
  Ring,       // b,c, d=半径(px), col  輪
  Burst,      // b,c, d=個数, col  粒子の爆発（汎用）
  TileFlash,  // b,c, col(RGB)  マスの一瞬の色付け
  Fireball,   // b,c  火球が当たった所
  Charge,     // b,c  溜め
  Dash,       // b,c  突進の尾
  Ult,        // b,c, d=job 添字  必殺の起動（大エフェクト）
};
enum class ChoiceKind : uint8_t { None, Stairs, Gate };
enum class Screen : uint8_t { Title, Town, Dungeon, GameOver, Clear };

struct Event {
  Ev type = Ev::Toast;
  int a = 0, b = 0, c = 0, d = 0, e = 0;
  float x = 0, y = 0;
  uint32_t col = 0;
  std::string s, s2;
};

// ===================== 入力（Action） =====================
enum class ActType : uint8_t {
  None,
  // --- タイトル / 町 ---
  NewGame,       // a=ジョブ添字。新規セーブを作って町へ
  Continue,      // 続きから（hasSave が要る）
  OpenTownGate,  // 町のワープゲート（choice=Gate が開く）
  EnterDungeon,  // 町のダンジョン入口 -> 1F
  Buy,           // a=店の添字(TOWN_SHOPS), b=shopList の添字
  Sell,          // a=袋の添字（町の古物商・袋の売却 共通）
  Inn,           // 宿屋
  Quick,         // a=0 小回復薬 1 大回復薬 2 エーテル（町ではターン外・ダンジョンでは 1 ターン）
  BagUse,        // a=袋の添字。装備なら装着、薬なら使用（ターン外）
  BagSell,       // a=袋の添字（ターン外）
  Continue2,     // 倒れた/クリア画面から町へ
  PickSummon,    // 町: a=連れて行く召喚獣（SUMMONS の添字。育てた物だけ）
  // --- ダンジョン ---
  Move,          // a=方向(0..7)
  Face,          // a=方向 向きだけ変える（ターン外）
  Attack,        // 向いている方向への攻撃（話す・溜め・発射を含む）
  Skill,         // a=0..2
  Wait,          // 待機（上り階段の上なら一階上へ）
  FlightSkill,   // 賢者の「羽ばたく風」（ターン外）
  // --- 選択 ---
  StairsDescend, StairsStay,
  GateSelect,    // a=行き先の階。a=-1 は地上（町）へ
  GateCancel,
};
struct Action {
  ActType type = ActType::None; int a = 0, b = 0;
  static Action make(ActType t, int a = 0, int b = 0) { Action x; x.type = t; x.a = a; x.b = b; return x; }
  static Action newGame(int job) { return make(ActType::NewGame, job); }
  static Action cont() { return make(ActType::Continue); }
  static Action openTownGate() { return make(ActType::OpenTownGate); }
  static Action enterDungeon() { return make(ActType::EnterDungeon); }
  static Action buy(int shop, int entry) { return make(ActType::Buy, shop, entry); }
  static Action sell(int inv) { return make(ActType::Sell, inv); }
  static Action inn() { return make(ActType::Inn); }
  static Action quick(int slot) { return make(ActType::Quick, slot); }
  static Action bagUse(int inv) { return make(ActType::BagUse, inv); }
  static Action bagSell(int inv) { return make(ActType::BagSell, inv); }
  static Action pickSummon(int idx) { return make(ActType::PickSummon, idx); }
  static Action back() { return make(ActType::Continue2); }
  static Action move(int dir) { return make(ActType::Move, dir); }
  static Action face(int dir) { return make(ActType::Face, dir); }
  static Action attack() { return make(ActType::Attack); }
  static Action skill(int i) { return make(ActType::Skill, i); }
  static Action wait() { return make(ActType::Wait); }
  static Action flight() { return make(ActType::FlightSkill); }
  static Action stairsDescend() { return make(ActType::StairsDescend); }
  static Action stairsStay() { return make(ActType::StairsStay); }
  static Action gateSelect(int floor) { return make(ActType::GateSelect, floor); }
  static Action gateCancel() { return make(ActType::GateCancel); }
};

// 町の店の一覧の 1 行
struct ShopEntry {
  enum Kind : uint8_t { Item, Summon, Glasses } kind = Item;
  int ref = 0;      // Item: ITEMS の添字 / Summon: SUMMONS の添字
  int price = 0;
  int stage = 0;    // Summon: 今の段階（0=未所持, 10=最大）
  bool owned = false;  // Glasses: 獲得済み
};
struct GateChoice { bool fromTown = false; bool withTown = false; std::vector<int> floors; };

// ===================== Game =====================
struct Derived {  // 元の dStats()
  double atk = 0, mag = 0, def = 0, spd = 0, hpMax = 0, mpMax = 0;
  double poisonReduction = 0, pitReduction = 0; int chargeMove = 0, flight = 0;
};

class Game {
public:
  Game();
  // runSeed = 元の RUN_SEED（マップ生成の種）, playSeed = 元の Math.random 相当（戦闘の揺らぎ）
  void init(int32_t runSeed, uint32_t playSeed);
  void loadSave(const Save& s);      // 保存から読み込んだ後に呼ぶ（hasSave=true）
  bool hasSave = false;

  // 1 Action を最後まで進める。出来事の列を返す。
  std::vector<Event> step(const Action& act);

  // ---- 公開の状態（読み取り専用として扱う） ----
  Screen screen = Screen::Title;
  Save save;
  MapState map;
  DungeonState dun;            // screen==Dungeon の間だけ有効
  ChoiceKind choice = ChoiceKind::None;
  int stairsFrom = 0;          // choice==Stairs: 今の階
  GateChoice gate;             // choice==Gate
  std::string gameoverReason;
  int32_t runSeed = 0;

  // ---- 試験・ツール用 ----
  std::vector<Event> debugEnterFloor(int floor);   // 町を飛ばして指定の階へ（突き合わせ試験が使う）

  // ---- 補助 ----
  Derived derived() const;     // dStats()
  static int xpNeed(int lv);
  std::vector<ShopEntry> shopList(int shopIdx) const;   // 町の店の中身（価格つき）
  std::vector<int> gateFloors() const;                  // 解放済みの 10F 帯
  bool miniBossAlive() const;
  const Enemy* enemyAt(int tx, int ty) const;
  bool playerFlying() const;
  double rnd();                // 戦闘の乱数（Math.random 相当）
  // 元の版には効かない不具合がある。true（既定）なら直す（薬・レベルアップの回復がダンジョン内で消える）。
  // 突き合わせ試験では false にして元の挙動に合わせる。
  bool fixHealSync = true;
  // 召喚獣の動きも説明文どおりに直す: 雷鳥は 2 マス動く・鉄亀は叩いた敵を押し戻す・敵は主人公がとなりにいなければ召喚獣を殴る・連れて行く召喚獣を選べる。
  // 元の版の次の不具合も既定で直す（突き合わせ試験では false）: 神聖の盾が効かない・無双乱舞が 1 ターンしか効かない・
  // 売却の価格が全個数分なのに 1 個しか減らない・獣の鱗が使えず消える・閃光弾の余計な外れ音と弧。
  bool fixOriginalBugs = true;

private:
  struct Impl;
  Impl* p_;
public:
  ~Game();
  Game(const Game&) = delete;
  Game& operator=(const Game&) = delete;
};

}  // namespace kd
