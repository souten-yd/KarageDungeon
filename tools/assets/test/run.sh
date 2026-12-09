#!/bin/sh
# ADPCM の host 試験: Python の符号器・復号と、C++（src/pure/Adpcm.h）の符号器・復号が bit 単位で一致するか。
# 使い方: tools/assets/test/run.sh   （g++・python3 が要る。外部から取得しない）
set -e
here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
g++ -std=c++17 -O2 -Wall -Wextra -o "$tmp/adpcm_enc" "$here/../adpcm_enc.cpp"
g++ -std=c++17 -O2 -Wall -Wextra -o "$tmp/formats_test" "$here/formats_test.cpp"
python3 -I "$here/adpcm_test.py" "$tmp"
"$tmp/formats_test"
# 絵の束の索引（build.py の出力）を ui/SpriteSet.h が読めるか（out/data が作ってあれば）
g++ -std=c++17 -O2 -Wall -Wextra -o "$tmp/sprite_set_test" "$here/sprite_set_test.cpp"
root=$(cd "$here/../../.." && pwd)
python3 -I - "$root" "$tmp" <<'PY'
import sys
sys.path.insert(0, sys.argv[1] + "/tools/assets")
import sprites
from kdfmt import kds_bytes
for job in ("hero", "mage"):
    frames, idx, _ = sprites.bundle(job, "cores3")
    for a in sprites.ANIMS:
        open("%s/job_%s_%s.kds" % (sys.argv[2], job, a), "wb").write(kds_bytes(frames[a]))
    open("%s/job_%s.idx" % (sys.argv[2], job), "wb").write(idx)
PY
for j in hero mage; do "$tmp/sprite_set_test" "$tmp/job_$j.idx" "$tmp/job_${j}_idle.kds" "$tmp/job_${j}_walk.kds" "$tmp/job_${j}_attack.kds"; done
echo "合格"
