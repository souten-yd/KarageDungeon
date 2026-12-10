#!/bin/sh
# ADPCM の host 試験: Python の符号器・復号と、C++（src/pure/Adpcm.h）の符号器・復号が bit 単位で一致するか。
# 使い方: tools/assets/test/run.sh   （g++・python3 が要る。外部から取得しない）
set -e
here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
root=$(cd "$here/../../.." && pwd)
g++ -std=c++17 -O2 -Wall -Wextra -o "$tmp/adpcm_enc" "$here/../adpcm_enc.cpp"
g++ -std=c++17 -O2 -Wall -Wextra -o "$tmp/formats_test" "$here/formats_test.cpp"
python3 -I "$here/adpcm_test.py" "$tmp"
"$tmp/formats_test"
# 絵の束の索引（build.py の出力）を ui/SpriteSet.h が読めるか（out/data が作ってあれば）
g++ -std=c++17 -O2 -Wall -Wextra -o "$tmp/sprite_set_test" "$here/sprite_set_test.cpp"
python3 -I - "$root" "$tmp" <<'PY'
import sys
sys.path.insert(0, sys.argv[1] + "/tools/assets")
import sprites
from kdfmt import kds_bytes
for job in ("hero", "mage", "summon_kame", "summon_hotori"):
    frames, idx, _ = sprites.bundle(job, "cores3")
    for a in sprites.ANIMS:
        open("%s/%s_%s.kds" % (sys.argv[2], sprites.stem(job), a), "wb").write(kds_bytes(frames[a]))
    open("%s/%s.idx" % (sys.argv[2], sprites.stem(job)), "wb").write(idx)
PY
for j in job_hero job_mage summon_kame summon_hotori; do "$tmp/sprite_set_test" "$tmp/$j.idx" "$tmp/${j}_idle.kds" "$tmp/${j}_walk.kds" "$tmp/${j}_attack.kds"; done
# KDS2（圧縮した絵）: Python の符号器の画素と C++（src/pure/Kds2.h）の復号が一致するか
g++ -std=c++17 -O2 -Wall -Wextra -o "$tmp/kds2_test" "$here/kds2_test.cpp"
mkdir "$tmp/k2"
python3 -I - "$root" "$tmp/k2" <<'PY'
import random, struct, sys
sys.path.insert(0, sys.argv[1] + "/tools/assets")
from PIL import Image
import kdfmt, fit, sprites
out = sys.argv[2]
def put(name, frames):
    r = kdfmt.kds2_encode(frames)
    px = r[1]
    w = max(f.width for f in frames); h = max(f.height for f in frames)   # 符号器は最大の枠へそろえる
    open("%s/%s.kds2" % (out, name), "wb").write(r[0])
    open("%s/%s.kds1" % (out, name), "wb").write(struct.pack("<4sHHHH", b"KDS1", w, h, len(frames), 0) + b"".join(struct.pack("<H", v) for v in px))
rnd = random.Random(1)
def noise(w, h, ncol, trans):
    im = Image.new("RGBA", (w, h))
    cols = [(rnd.randrange(256), rnd.randrange(256), rnd.randrange(256), 255) for _ in range(ncol)]
    im.putdata([(0, 0, 0, 0) if rnd.random() < trans else rnd.choice(cols) for _ in range(w * h)])
    return im
put("noise_few", [noise(17, 13, 5, 0.3), noise(17, 13, 5, 0.9)])
put("noise_many", [noise(24, 24, 900, 0.0)])                        # 256 色超（減色）
put("flat", [Image.new("RGBA", (40, 40), (10, 20, 30, 255))])       # 長い同色
put("clear", [Image.new("RGBA", (70, 5), (0, 0, 0, 0))])            # 全部透明（66 を超える連なり）
put("keycolour", [Image.new("RGBA", (3, 3), (255, 0, 255, 255))])   # 偶然 0xF81F になる色
put("two_sizes", [noise(20, 18, 7, 0.4), noise(14, 22, 7, 0.4)])    # 止まりと歩きで大きさが違う 2 コマ（12/10 の不具合）
for b in ("cores3", "stopwatch"):
    put("floor_" + b, fit.fit("tile_floor", b))
    fr, _, _ = sprites.bundle("hero", b)
    put("hero_attack_" + b, fr["attack"])
    for n in ("bat", "fire_imp", "mb_ignis", "summon_ken"):             # 12/10 に復号できなかった実物
        put("%s_%s" % (n, b), fit.fit(n, b))
PY
"$tmp/kds2_test" "$tmp/k2"
# 作ってある素材（build.py の出力）の KDS2 を全部復号できるか
if [ -d "$root/out/data/kd/img" ]; then "$tmp/kds2_test" --all "$root/out/data/kd/img"; fi
echo "合格"
