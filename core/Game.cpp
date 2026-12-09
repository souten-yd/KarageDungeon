// （最初の版: 型だけ。中身は順に移す）
#include "Game.h"
namespace kd {
double Rng::next() {
  a += 0x6D2B79F5u;
  uint32_t t = (a ^ (a >> 15)) * (1u | a);
  t = (t + ((t ^ (t >> 7)) * (61u | t))) ^ t;
  return (double)(t ^ (t >> 14)) / 4294967296.0;
}
uint32_t mapSeed(int floor, int32_t seed) { return (uint32_t)((uint64_t)((int64_t)seed * 7349 + (int64_t)floor * 104729)); }
uint32_t floorRngSeed(int floor, int32_t runSeed) { return (uint32_t)((int32_t)runSeed ^ (int32_t)(uint32_t)((uint64_t)floor * 2654435761ULL)); }
double Save::masteryOf(int w) const { for (auto& m : mastery) if (m.first == w) return m.second; return 0; }
int Save::summonStage(int i) const { for (auto& m : summons) if (m.first == i) return m.second; return 0; }
void MapState::clearGrid() { for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) grid[y][x] = T_WALL; }
bool MapState::isWalkable(int x, int y) const { if (x < 0 || y < 0 || x >= MW || y >= MH) return false; uint8_t t = grid[y][x]; return t == T_FLOOR || t == T_POISON || t == T_PIT; }
std::vector<uint8_t> serialize(const Save&) { return std::vector<uint8_t>(); }
bool deserialize(const uint8_t*, size_t, Save&) { return false; }
struct Game::Impl { };
Game::Game() : p_(new Impl) {}
Game::~Game() { delete p_; }
void Game::init(int32_t rs, uint32_t) { runSeed = rs; }
void Game::loadSave(const Save& s) { save = s; hasSave = true; }
std::vector<Event> Game::step(const Action&) { return std::vector<Event>(); }
Derived Game::derived() const { return Derived(); }
int Game::xpNeed(int) { return 0; }
std::vector<ShopEntry> Game::shopList(int) const { return std::vector<ShopEntry>(); }
std::vector<int> Game::gateFloors() const { return std::vector<int>(); }
bool Game::miniBossAlive() const { return false; }
const Enemy* Game::enemyAt(int, int) const { return nullptr; }
bool Game::playerFlying() const { return false; }
double Game::rnd() { return 0; }
}  // namespace kd
