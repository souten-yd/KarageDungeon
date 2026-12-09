#!/bin/sh
# 両機種の全画面を out/sim/<機種>/ へ出す。先に素材（python3 tools/assets/build.py --only images）と模擬（cmake）を作っておく。
set -e
cd "$(dirname "$0")/../.."
[ -x build/sim/kdsim ] || { cmake -S tools/sim -B build/sim >/dev/null && cmake --build build/sim -j 8 >/dev/null; }
[ -d out/data/kd/img ] || python3 tools/assets/build.py --only images
for b in cores3 stopwatch; do
  mkdir -p out/sim/$b
  build/sim/kdsim $b out/data/kd tools/sim/scripts/${1:-screens}.txt out/sim/$b
done
python3 tools/sim/sheet.py
