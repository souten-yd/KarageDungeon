// どの声をいつ取っておくか（app-guide 4.4: 遊んでいる最中に通信を待たない）。声の名と中ボスの id・性別は core の表から。
//   いつも: voice_grandma_die・voice_shop・いまのジョブの voice_<job>_ult
//   10 の倍数の階: その階の中ボスの open（ニクスは無言）・性別の束 mid/low/die の 1〜3（90 階の die は voice_mbv_die_<id>）
//   100 階: voice_boss_in・voice_boss_die・voice_clear
#pragma once
#include <string>
#include <vector>
#include "Game.h"

namespace kdvoice {

inline std::string ult(int job) {
  return job >= 0 && job < kd::JOB_COUNT ? std::string("voice_") + kd::JOBS[job].id + "_ult" : std::string();
}

inline std::vector<std::string> forFloor(int floor) {
  std::vector<std::string> v;
  if (floor == 100) return {"voice_boss_in", "voice_boss_die", "voice_clear"};
  if (floor < 10 || floor % 10 != 0 || floor / 10 > 9) return v;
  const kd::MiniBossDef &mb = kd::MBOSSES[floor / 10 - 1];
  if (std::string(mb.id) == "mb_nyx") return v;
  const std::string g = mb.gender == 'm' ? "m_" : "f_";
  v.push_back(std::string("voice_mbv_open_") + mb.id);
  for (const char *k : {"mid_", "low_", "die_"})
    for (int i = 1; i <= 3; i++) {
      if (floor == 90 && std::string(k) == "die_") continue;
      v.push_back("voice_mbv_" + g + k + std::to_string(i));
    }
  if (floor == 90) v.push_back(std::string("voice_mbv_die_") + mb.id);
  return v;
}

// いつもの声（起動時）
inline std::vector<std::string> always(int job) {
  std::vector<std::string> v = {"voice_grandma_die", "voice_shop"};
  std::string u = ult(job);
  if (!u.empty()) v.push_back(u);
  return v;
}

}  // namespace kdvoice
