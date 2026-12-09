#!/usr/bin/env python3
"""素材の変換（web/assets・web/audio → 機器の形）。使い方は docs/ASSETS.md。外部から取得しない（Python3・PIL・ffmpeg・g++ だけ）。

  python3 tools/assets/build.py                  # 全部（画像・音・manifest・目録・本体へ埋め込む header）
  python3 tools/assets/build.py --only images    # images | audio | meta（manifest・目録・header だけ作り直す）
  python3 tools/assets/build.py --force          # 作り済みでも作り直す
  python3 tools/assets/build.py --preview        # 画像の縮小の比べ（out/preview/*.png）

出力: out/data/（SD の /apps/karaage/data/ と ControlDeck の素材の置き場へそのまま置ける形）・out/data-index.txt（CDIDX1）・
      out/<機種>/builtin_assets.h（本体へ埋め込む物）。out/ は git に入れない。
"""
import argparse
import fnmatch
import json
import os
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import adpcm  # noqa: E402
import kdfmt  # noqa: E402

ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
WEB = os.path.join(ROOT, "web")
OUT = os.path.join(ROOT, "out")
DATA_ROOT = os.path.join(OUT, "data")     # 配布の木の根（SD の /apps/karaage/data/ にそのまま置く）
PREFIX = "kd/"                            # 木の中の 1 段（ControlDeck の素材の包みは root の接頭辞が要る。ストリーミングも同じパス）
DATA = os.path.join(DATA_ROOT, "kd")
BOARDS = ["cores3", "stopwatch"]
SD_ROOT = "/apps/karaage/data"
ENC_VERSION = "2"   # 符号化の仕様を変えたら上げる（作り済みの .kda を作り直す）
RATE = 16000


def load_json(name):
    with open(os.path.join(HERE, name), encoding="utf-8") as f:
        return json.load(f)


def is_fresh(dst, src, stamp=None):
    if not os.path.exists(dst) or os.path.getmtime(dst) < os.path.getmtime(src):
        return False
    if stamp is not None:
        sp = dst + ".stamp"
        return os.path.exists(sp) and open(sp).read() == stamp
    return True


# ---------------- 画像
def spec_for(name, sizes):
    if name in sizes.get("overrides", {}):
        return sizes["overrides"][name]
    for r in sizes["rules"]:
        if fnmatch.fnmatch(name, r["match"]):
            return r
    raise SystemExit("sizes.json に合う規則が無い: " + name)


def resize(img, size, method):
    from PIL import Image
    if img.size == tuple(size):
        return img.convert("RGBA")
    flt = {"area": Image.BOX, "nearest": Image.NEAREST, "bilinear": Image.BILINEAR, "bicubic": Image.BICUBIC, "lanczos": Image.LANCZOS}[method]
    img = img.convert("RGBA")
    # 透明の縁の色が混ざって汚れないよう、α で重みを付けた色（premultiplied = "RGBa"）で縮めてから戻す
    return img.convert("RGBa").resize(tuple(size), flt).convert("RGBA")


def build_images(force, sizes):
    from PIL import Image
    src_dir = os.path.join(WEB, "assets")
    names = sorted(f[:-4] for f in os.listdir(src_dir) if f.endswith(".png"))
    n = 0
    for board in BOARDS:
        os.makedirs(os.path.join(DATA, "img", board), exist_ok=True)
    stamp_all = json.dumps(sizes, sort_keys=True)
    for name in names:
        r = spec_for(name, sizes)
        if r.get("skip"):
            continue
        src = os.path.join(src_dir, name + ".png")
        im = Image.open(src)
        for board in BOARDS:
            dst = os.path.join(DATA, "img", board, name + ".kds")
            stamp = json.dumps([r[board], r.get("method", "area")])
            if not force and is_fresh(dst, src, stamp):
                continue
            data = kdfmt.kds_bytes(resize(im, r[board], r.get("method", "area")))
            with open(dst, "wb") as f:
                f.write(data)
            with open(dst + ".stamp", "w") as f:
                f.write(stamp)
            n += 1
    # 表から消えた・skip になった物を掃除
    keep = {name for name in names if not spec_for(name, sizes).get("skip")}
    for board in BOARDS:
        d = os.path.join(DATA, "img", board)
        for f in os.listdir(d):
            if f.endswith(".kds") and f[:-4] not in keep:
                os.remove(os.path.join(d, f))
    print("画像: %d 枚を作った（全 %d 種 × %d 機種）" % (n, len(keep), len(BOARDS)))


def preview(sizes):
    """縮小の方法の比べ: 行ごとに 元・area・nearest・bilinear・lanczos を並べ、濃い灰色の背景に重ねて見る"""
    from PIL import Image
    os.makedirs(os.path.join(OUT, "preview"), exist_ok=True)
    pick = ["hero", "slime", "bat", "golem", "mb_nyx", "boss_karaage", "icon_sword", "icon_potion_s", "tile_wall", "chest", "summon_kitsune", "ghost"]
    for board in BOARDS:
        rows = []
        for name in pick:
            r = spec_for(name, sizes)
            im = Image.open(os.path.join(WEB, "assets", name + ".png"))
            tiles = [im.convert("RGBA")]
            for m in ["area", "nearest", "bilinear", "lanczos"]:
                tiles.append(resize(im, r[board], m))
            rows.append(tiles)
        scale = 3
        cw = max(t.size[0] for row in rows for t in row)
        sheet = Image.new("RGBA", (5 * (cw * scale + 4), sum(max(t.size[1] for t in row) * scale + 4 for row in rows)), (60, 60, 70, 255))
        y = 0
        for row in rows:
            x = 0
            for i, t in enumerate(row):
                t2 = t.resize((t.size[0] * scale, t.size[1] * scale), Image.NEAREST) if i else t.resize((t.size[0] * scale // max(1, t.size[0] // cw or 1), t.size[1] * scale // max(1, t.size[0] // cw or 1)), Image.NEAREST)
                sheet.alpha_composite(t2, (x, y))
                x += cw * scale + 4
            y += max(t.size[1] for t in row) * scale + 4
        p = os.path.join(OUT, "preview", board + ".png")
        sheet.convert("RGB").save(p)
        print("比べ:", p)


# ---------------- 音
def ffmpeg_pcm(src):
    p = subprocess.run(["ffmpeg", "-v", "error", "-i", src, "-ac", "1", "-ar", str(RATE), "-f", "s16le", "-"], stdout=subprocess.PIPE, check=True)
    return p.stdout


def ensure_encoder():
    exe = os.path.join(OUT, "adpcm_enc")
    srcs = [os.path.join(HERE, "adpcm_enc.cpp"), os.path.join(ROOT, "src", "pure", "Adpcm.h"), os.path.join(ROOT, "src", "pure", "Formats.h")]
    if os.path.exists(exe) and all(os.path.getmtime(exe) >= os.path.getmtime(s) for s in srcs):
        return exe
    os.makedirs(OUT, exist_ok=True)
    try:
        subprocess.run(["g++", "-std=c++17", "-O2", "-o", exe, srcs[0]], check=True)
        return exe
    except (OSError, subprocess.CalledProcessError):
        print("g++ が無い・失敗: Python の符号器（遅い）で作る")
        return None


def one_sfx(name, src, dst, exe):
    """効果音も KDA1（ADPCM。最後のブロックは 0 で埋める＝総サンプル数が本当の長さ）。本体では起動時に PSRAM へ PCM へ復号する"""
    pcm = ffmpeg_pcm(src)
    if exe:
        with tempfile.NamedTemporaryFile(suffix=".raw", dir=OUT) as t:
            t.write(pcm)
            t.flush()
            subprocess.run([exe, "enc", t.name, dst, str(RATE), "0", "pad"], check=True)
    else:
        with open(dst, "wb") as f:
            f.write(adpcm.encode_kda(pcm, RATE, 0, pad=True))


def one_bgm(name, src, dst, loop_sec, exe):
    pcm = ffmpeg_pcm(src)
    loop_block = int(loop_sec * RATE) // adpcm.SAMPLES_PER_BLOCK
    if exe:
        with tempfile.NamedTemporaryFile(suffix=".raw", dir=OUT) as t:
            t.write(pcm)
            t.flush()
            subprocess.run([exe, "enc", t.name, dst, str(RATE), str(loop_block)], check=True)
    else:
        with open(dst, "wb") as f:
            f.write(adpcm.encode_kda(pcm, RATE, loop_block))


def build_audio(force, jobs):
    src_dir = os.path.join(WEB, "audio")
    if not os.path.isdir(src_dir) or not os.listdir(src_dir):
        print("音: web/audio が無いので飛ばす")
        return
    loops = load_json("loops.json")["loops"]
    exe = ensure_encoder()
    for d in ["sfx", "bgm"]:
        os.makedirs(os.path.join(DATA, d), exist_ok=True)
    for f in os.listdir(os.path.join(DATA, "sfx")):   # 旧形式（wav）の掃除
        if f.endswith(".wav"):
            os.remove(os.path.join(DATA, "sfx", f))
    work = []
    for f in sorted(os.listdir(src_dir)):
        if not f.endswith(".ogg"):
            continue
        stem = f[:-4]
        src = os.path.join(src_dir, f)
        if stem.startswith("bgm_"):
            n = stem[4:]
            dst = os.path.join(DATA, "bgm", n + ".kda")
            if force or not is_fresh(dst, src, ENC_VERSION + ":" + str(loops.get(n, 0))):
                work.append((one_bgm, (n, src, dst, loops.get(n, 0), exe), dst, ENC_VERSION + ":" + str(loops.get(n, 0))))
        else:   # sfx_* は sfx_ を外す。voice_* はそのまま（sfx/ に置く）
            n = stem[4:] if stem.startswith("sfx_") else stem
            dst = os.path.join(DATA, "sfx", n + ".kda")
            if force or not is_fresh(dst, src, ENC_VERSION):
                work.append((one_sfx, (n, src, dst, exe), dst, ENC_VERSION))

    def run(w):
        w[0](*w[1])
        if w[3] is not None:
            open(w[2] + ".stamp", "w").write(w[3])
    with ThreadPoolExecutor(max_workers=jobs) as ex:
        list(ex.map(run, work))
    print("音: %d 本を作った" % len(work))


# ---------------- manifest・目録・本体へ埋め込む header
def is_builtin(rel, sizes):
    if rel.startswith("sfx/") and not rel.startswith("sfx/voice_"):
        return True
    if rel.startswith("img/"):
        board, name = rel.split("/")[1], os.path.basename(rel)[:-4]
        return bool(spec_for(name, sizes).get("builtin", True))
    return rel == "manifest.txt"


def build_meta(sizes):
    for root, _, fn in os.walk(DATA):   # .stamp は配らない
        for f in fn:
            if f.endswith(".stamp"):
                pass
    # manifest.txt（木の中 kd/manifest.txt）は接頭辞を除いた論理パスで書く（アプリは "img/cores3/hero.kds" のように呼ぶ）
    ents = [e for e in kdfmt.walk(DATA) if not e[0].endswith(".stamp") and e[0] != "manifest.txt"]
    with open(os.path.join(DATA, "manifest.txt"), "w", encoding="utf-8", newline="\n") as f:
        f.write(kdfmt.lines(ents))
    all_ents = [e for e in kdfmt.walk(DATA) if not e[0].endswith(".stamp")]
    idx_ents = [(PREFIX + rel, size, crc) for rel, size, crc in all_ents]
    idx_ents.sort(key=lambda e: e[0].encode("utf-8"))
    with open(os.path.join(OUT, "data-index.txt"), "w", encoding="utf-8", newline="\n") as f:
        f.write(kdfmt.cdidx1(idx_ents, SD_ROOT, PREFIX + "manifest.txt"))
    tot = sum(e[1] for e in all_ents)
    print("manifest: %d 件・SD/配布の全体 %.1fMB・目録 out/data-index.txt" % (len(all_ents), tot / 1e6))
    for board in BOARDS:
        write_builtin(board, all_ents, sizes)
    bgm = sum(e[1] for e in all_ents if e[0].startswith("bgm/"))
    print("BGM 合計 %.1fMB（SD かストリーミング）" % (bgm / 1e6))


def cname(rel):
    return "kA_" + "".join(c if c.isalnum() else "_" for c in rel)


def write_builtin(board, ents, sizes):
    sel = [e for e in ents if is_builtin(e[0], sizes) and (not e[0].startswith("img/") or e[0].startswith("img/%s/" % board))]
    os.makedirs(os.path.join(OUT, board), exist_ok=True)
    path = os.path.join(OUT, board, "builtin_assets.h")
    total = 0
    with open(path, "w", encoding="utf-8") as f:
        f.write("// 生成物（tools/assets/build.py）。手で直さない。本体へ埋め込む素材: %s\n#pragma once\n#include <stdint.h>\n#include <stddef.h>\n" % board)
        f.write("namespace kdgen {\nstruct Entry { const char *path; const uint8_t *data; uint32_t size; };\n")
        for rel, size, crc in sel:
            with open(os.path.join(DATA, rel), "rb") as g:
                data = g.read()
            total += len(data)
            f.write("static const uint8_t %s[] __attribute__((aligned(4))) = {" % cname(rel))
            for i in range(0, len(data), 32):
                f.write("\n" + ",".join(str(b) for b in data[i:i + 32]) + ",")
            f.write("};\n")
        f.write("static const Entry kEntries[] = {\n")
        for rel, size, crc in sel:
            f.write('  {"%s%s", %s, %d},\n' % (PREFIX, rel, cname(rel), size))
        f.write("};\nconstexpr size_t kCount = %d;\nconstexpr uint32_t kTotalBytes = %d;\n}  // namespace kdgen\n" % (len(sel), total))
    img = sum(e[1] for e in sel if e[0].startswith("img/"))
    sfx = sum(e[1] for e in sel if e[0].startswith("sfx/"))
    print("本体へ埋め込む(%s): %d 件 合計 %.2fMB（絵 %.2fMB・効果音 %.2fMB・manifest %.1fKB）→ %s" % (
        board, len(sel), total / 1e6, img / 1e6, sfx / 1e6, (total - img - sfx) / 1e3, os.path.relpath(path, ROOT)))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--only", choices=["images", "audio", "meta"])
    ap.add_argument("--force", action="store_true")
    ap.add_argument("--preview", action="store_true")
    ap.add_argument("--jobs", type=int, default=min(8, os.cpu_count() or 2))
    a = ap.parse_args()
    sizes = load_json("sizes.json")
    if a.preview:
        preview(sizes)
        return
    os.makedirs(DATA, exist_ok=True)
    if a.only in (None, "images"):
        build_images(a.force, sizes)
    if a.only in (None, "audio"):
        build_audio(a.force, a.jobs)
    build_meta(sizes)


if __name__ == "__main__":
    main()
