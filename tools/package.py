#!/usr/bin/env python3
"""Release の包みを dist/<版>/ に作る（ControlDeck の目録の取り込み apps.import_latest が読む形。ChaosHead の Release と同じ並び）。

  python3 tools/package.py                 # 両機種（先に pio run -e cores3-launcher -e stopwatch-launcher を済ませておく）
  python3 tools/package.py --build         # pio で作ってから包む
  python3 tools/package.py --board cores3  # 1 機種だけ（続けてもう 1 機種を包んでも、互いに上書きしない。manifest・素材は合成・再利用する）

出力（dist/<版>/）:
  karaage-launcher.bin           StopWatch のランチャー入りの像
  karaage-cores3-launcher.bin    CoreS3 のランチャー入りの像
  karaage-data.zip               素材（木の根 kd/ の下に manifest.txt・img/・sfx/・bgm/。ControlDeck の素材の口にそのまま入る。決定的＝同じ素材なら同じ sha256）
  manifest.json                  {id, version, size, sha256, file（StopWatch）, boards{stopwatch,cores3}, data{file,size,sha256,root,files,bytes}, color, icon}
Release へは 4 つとも資産として載せる（gh release create は Opus が行う）。ControlDeck の apps.APPS に karaage（repo souten-yd/KarageDungeon・
boards: stopwatch=karaage-launcher.bin・cores3=karaage-cores3-launcher.bin）を足す PR が別に要る。素材の置き場の木は kd/ の下（sd_root は既定の /apps/karaage/data）。
"""
import argparse
import base64
import hashlib
import json
import os
import re
import struct
import subprocess
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(HERE, "assets"))
PIO = os.path.expanduser("~/.platformio/penv/bin/pio")
APP_ID = "karaage"
BINS = {"stopwatch": "karaage-launcher.bin", "cores3": "karaage-cores3-launcher.bin"}
ENVS = {"stopwatch": "stopwatch-launcher", "cores3": "cores3-launcher"}
ZIP = "karaage-data.zip"
DATA_ROOT = os.path.join(ROOT, "out", "data")
PREFIX = "kd/"
ICON_SRC = os.path.join(ROOT, "web", "assets", "icon_karaage.png")   # 唐揚げの絵（32×32）


def version():
    m = re.search(r'KD_VERSION\s+"(\d+\.\d+\.\d+)"', open(os.path.join(ROOT, "src", "Version.h"), encoding="utf-8").read())
    if not m:
        raise SystemExit("src/Version.h に KD_VERSION（x.y.z）が無い")
    return m.group(1)


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()


def icon_and_color():
    """app-guide 5.1: 32×32・RGB565 LE・2048 バイトの base64。色は絵の（暗くない）画素の平均"""
    from PIL import Image
    im = Image.open(ICON_SRC).convert("RGB").resize((32, 32))
    px = list(im.getdata())
    raw = b"".join(struct.pack("<H", ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)) for r, g, b in px)
    lit = [p for p in px if sum(p) > 150] or px
    r, g, b = (sum(c) // len(lit) for c in zip(*lit))
    return base64.b64encode(raw).decode(), "#%02X%02X%02X" % (r, g, b)


def make_zip(dest):
    """out/data/kd/ の全部を kd/<相対パス> で決定的に（時刻固定・名前順）詰める。返すのは (ファイル数, 展開後の合計バイト数)"""
    files = []
    for dp, _, fn in os.walk(os.path.join(DATA_ROOT, "kd")):
        for f in fn:
            if f.endswith(".stamp"):
                continue
            full = os.path.join(dp, f)
            files.append((os.path.relpath(full, DATA_ROOT).replace(os.sep, "/"), full))
    files.sort(key=lambda e: e[0].encode("utf-8"))
    total = 0
    tmp = dest + ".tmp"
    with zipfile.ZipFile(tmp, "w") as z:
        for rel, full in files:
            zi = zipfile.ZipInfo(rel, (2026, 1, 1, 0, 0, 0))
            zi.external_attr = 0o644 << 16
            zi.compress_type = zipfile.ZIP_STORED if rel.endswith(".kda") else zipfile.ZIP_DEFLATED   # ADPCM は縮まない
            with open(full, "rb") as f:
                data = f.read()
            total += len(data)
            z.writestr(zi, data)
    os.replace(tmp, dest)
    return len(files), total


def check_bin(path):
    data = open(path, "rb").read(4)
    size = os.path.getsize(path)
    if not 64 * 1024 <= size <= 4 * 1024 * 1024:
        raise SystemExit("%s の大きさが範囲外（64KiB〜4MiB）: %d" % (path, size))
    if data[0] != 0xE9:
        raise SystemExit("%s は ESP32 のアプリの像ではない" % path)
    with open(path, "rb") as f:
        if b"CDLAUNCHER-SHIM:1" not in f.read():
            raise SystemExit("%s にランチャーの目印（CDLAUNCHER-SHIM:1）が無い。戻れない像は配らない" % path)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--board", choices=["all", "stopwatch", "cores3"], default="all")
    ap.add_argument("--build", action="store_true", help="pio run で像を作ってから包む")
    ap.add_argument("--out", default=os.path.join(ROOT, "dist"))
    a = ap.parse_args()
    boards = list(BINS) if a.board == "all" else [a.board]
    ver = version()
    out = os.path.join(a.out, ver)
    os.makedirs(out, exist_ok=True)

    subprocess.check_call([sys.executable, os.path.join(HERE, "assets", "build.py")], cwd=ROOT)   # 素材（作り済みは飛ばす）
    if a.build:
        for b in boards:
            subprocess.check_call([PIO, "run", "-e", ENVS[b]], cwd=ROOT)

    mpath = os.path.join(out, "manifest.json")
    man = json.load(open(mpath, encoding="utf-8")) if os.path.exists(mpath) else {}
    if man.get("version") not in (None, ver):
        man = {}
    boards_meta = man.get("boards", {})
    for b in boards:
        src = os.path.join(ROOT, ".pio", "build", ENVS[b], "firmware.bin")
        if not os.path.exists(src):
            raise SystemExit("%s が無い。先に pio run -e %s（または --build）" % (src, ENVS[b]))
        check_bin(src)
        dst = os.path.join(out, BINS[b])
        with open(src, "rb") as f, open(dst + ".tmp", "wb") as g:
            g.write(f.read())
        os.replace(dst + ".tmp", dst)
        boards_meta[b] = {"file": BINS[b], "size": os.path.getsize(dst), "sha256": sha256_file(dst)}

    files, total = make_zip(os.path.join(out, ZIP))
    zp = os.path.join(out, ZIP)
    icon, color = icon_and_color()
    man = {"id": APP_ID, "version": ver}
    if "stopwatch" in boards_meta:   # 古い形の上の段は StopWatch 用（apps.import_latest）
        man.update({"size": boards_meta["stopwatch"]["size"], "sha256": boards_meta["stopwatch"]["sha256"], "file": BINS["stopwatch"]})
    man["boards"] = {k: boards_meta[k] for k in ("stopwatch", "cores3") if k in boards_meta}
    man["data"] = {"file": ZIP, "size": os.path.getsize(zp), "sha256": sha256_file(zp), "root": PREFIX, "files": files, "bytes": total}
    man["color"] = color
    man["icon"] = icon
    assert len(icon) == 2732 and len(base64.b64decode(icon)) == 2048
    with open(mpath, "w", encoding="utf-8", newline="\n") as f:
        json.dump(man, f, ensure_ascii=False, indent=1)
        f.write("\n")
    print("包み: %s" % os.path.relpath(out, ROOT))
    for name in sorted(os.listdir(out)):
        print("  %-30s %12d B" % (name, os.path.getsize(os.path.join(out, name))))
    missing = [k for k in BINS if k not in boards_meta]
    if missing:
        print("注意: まだ包んでいない機種: %s（続けて --board で包むと同じ dist/%s/ に足される）" % ("・".join(missing), ver))


if __name__ == "__main__":
    main()
