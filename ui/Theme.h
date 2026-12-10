// 色と文言（docs/UI_DESIGN.md 3 章）。
#pragma once
#include "Canvas.h"
namespace kdui {
constexpr uint16_t BG = rgb(8, 7, 6), PANEL = rgb(30, 26, 20), PANEL_HI = rgb(58, 48, 28), PANEL_OFF = rgb(20, 18, 16), HEAD = rgb(18, 16, 13);
constexpr uint16_t LINE = rgb(106, 90, 48), INK = rgb(236, 224, 176), DIM = rgb(156, 146, 116), OFFC = rgb(92, 86, 72);
constexpr uint16_t GOLD = rgb(255, 210, 74), RED = rgb(228, 68, 68), RED_D = rgb(84, 26, 26), BLUE = rgb(86, 124, 240), BLUE_D = rgb(26, 30, 86);
constexpr uint16_t GREEN = rgb(96, 240, 140), CYAN = rgb(176, 226, 255), PURPLE = rgb(200, 160, 255), ORANGE = rgb(255, 154, 46), WHITE = 0xFFFF, BLACK = 0;
constexpr uint16_t HPTXT = rgb(255, 150, 150), MPTXT = rgb(160, 185, 255), KEY_A = rgb(236, 200, 60), KEY_B = rgb(80, 140, 232);
inline uint16_t rgb24(uint32_t c) { return rgb((c >> 16) & 255, (c >> 8) & 255, c & 255); }

// ボタンに出す技の 2 字の略（ジョブ × 技）。正式な名前は使ったときの知らせと「技の説明」に出る
static const char* const kSkillShort[5][3] = {{"溜斬", "突進", "双月"}, {"聖斬", "聖盾", "審判"}, {"火球", "氷結", "星霜"}, {"召喚", "加護", "獣神"}, {"器用", "乱舞", "崩し"}};
static const char* const kTownName[8] = {"武器屋", "防具屋", "指輪屋", "召喚獣舎", "古物商", "宿屋", "ゲート", "雑貨屋"};
static const char* const kTownSub[8] = {"買う", "買う", "買う", "育てる", "売る", "100G", "ワープ", "メガネ"};
static const char* const kTownIcon[8] = {"icon_sword", "icon_plate", "icon_ring_atk", "icon_summonmat", "chest", "icon_potion_s", "gate", "icon_orb"};
static const char* const kThemeShort[9] = {"地下回廊", "地下墓", "石殿", "溶岩洞", "毒沼", "氷聖堂", "深淵", "城塞", "遺跡"};
}  // namespace kdui
