// マップ生成の突き合わせ: 元の JS（node）と同じ種で完全一致するか（格子・部屋・階段・ゲート・ハザード・隠し部屋・罠部屋）
#include "Game.h"
#include "golden_common.h"
#include <cstring>
using namespace kd;

static std::string gridStr(const uint8_t g[MH][MW]) {
  std::string s;
  for (int y = 0; y < MH; y++) { if (y) s += '/'; for (int x = 0; x < MW; x++) s += (char)('0' + g[y][x]); }
  return s;
}
static std::string opt(const OptPt& p) { return p.has ? "1 " + std::to_string(p.x) + " " + std::to_string(p.y) : "0"; }

int main(int argc, char** argv) {
  auto recs = readRecs(argc > 1 ? argv[1] : "maps.txt");
  for (auto& r : recs) {
    long long floor, seed;
    { std::istringstream is(r.head); std::string w; is >> w >> floor >> seed; }
    std::string tag = "floor " + std::to_string(floor) + " seed " + std::to_string(seed);
    MapState m;
    genMap(m, (int)floor, (int32_t)seed);
    CHECK_MSG(gridStr(m.grid) == r.get("grid0"), tag + " grid0");
    Rng rng(floorRngSeed((int)floor, (int32_t)seed));
    placeHazards(m, (int)floor, rng);
    CHECK_MSG(gridStr(m.grid) == r.get("grid"), tag + " grid(hazards)");
    std::string rooms = std::to_string(m.rooms.size());
    for (auto& q : m.rooms) rooms += " " + std::to_string(q.x) + " " + std::to_string(q.y) + " " + std::to_string(q.w) + " " + std::to_string(q.h) + " " + std::to_string(q.cx) + " " + std::to_string(q.cy);
    CHECK_MSG(rooms == r.get("rooms"), tag + " rooms");
    CHECK_MSG(std::to_string(m.entry.x) + " " + std::to_string(m.entry.y) == r.get("entry"), tag + " entry");
    CHECK_MSG(std::to_string(m.exit.x) + " " + std::to_string(m.exit.y) == r.get("exit"), tag + " exit");
    CHECK_MSG(opt(m.gate) == r.get("gate"), tag + " gate");
    CHECK_MSG(opt(m.savept) == r.get("savept"), tag + " savept");
    CHECK_MSG(opt(m.upstairs) == r.get("upstairs"), tag + " upstairs");
    std::string tr = "0";
    if (m.hasTrapRoom) tr = "1 " + std::to_string(m.trapRoom.x) + " " + std::to_string(m.trapRoom.y) + " " + std::to_string(m.trapRoom.w) + " " + std::to_string(m.trapRoom.h) + " " + std::to_string(m.trapRoom.cx) + " " + std::to_string(m.trapRoom.cy);
    CHECK_MSG(tr == r.get("traproom"), tag + " traproom");
    CHECK_MSG(opt(m.trapDoor) == r.get("trapdoor"), tag + " trapdoor");
    CHECK_MSG(opt(m.trapSwitch) == r.get("trapswitch"), tag + " trapswitch");
    std::string sw = "0";
    if (m.hasSecret) sw = "1 " + std::to_string(m.secretWall.x) + " " + std::to_string(m.secretWall.y) + " " + std::to_string(m.secretWall.ox) + " " + std::to_string(m.secretWall.oy);
    CHECK_MSG(sw == r.get("secret"), tag + " secret");
  }
  std::printf("maps: %zu records\n", recs.size());
  return finish("test_maps");
}
