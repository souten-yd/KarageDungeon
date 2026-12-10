#!/usr/bin/env python3
"""素材の変換（web/assets・web/audio → 機器の形）。使い方は docs/ASSETS.md。外部から取得しない（Python3・PIL・ffmpeg・g++ だけ）。

  python3 tools/assets/build.py                  # 全部（画像・音・manifest・目録・本体へ埋め込む header）
  python3 tools/assets/build.py --only images    # images | audio | meta（manifest・目録・header だけ作り直す）
  python3 tools/assets/build.py --force          # 作り済みでも作り直す
  python3 tools/assets/fit.py                    # 機種ごとの絵の大きさの見積り（表）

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
import fit  # noqa: E402
import kdfmt  # noqa: E402
import sprites  # noqa: E402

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


# ---------------- 画像（変換は tools/assets/fit.py。見本 tools/mock と同じ関数）
def build_images(force):
    import hashlib
    SRC = os.path.join(WEB, "assets")
    # 印には変換の道具の全部を入れる（fit.py だけだと、絵の形（kdfmt.py の KDS2）を変えても古い出力が残った・2026-12-10）
    th = hashlib.sha1()
    for tool in ("fit.py", "kdfmt.py", "build.py"):
        th.update(open(os.path.join(HERE, tool), "rb").read())
    fit_hash = th.hexdigest()[:12]
    names = list(fit.SIZES["images"])
    n = 0
    want = {}
    h = hashlib.sha1(open(os.path.join(HERE, "sprites.py"), "rb").read() + open(os.path.join(HERE, "kdfmt.py"), "rb").read())
    for dp, _, fn in sorted(os.walk(sprites.SRC)):
        for f in sorted(fn):
            h.update(open(os.path.join(dp, f), "rb").read())
    sprite_hash = h.hexdigest()[:12]
    for board in BOARDS:
        os.makedirs(os.path.join(DATA, "img", board), exist_ok=True)
    for name in names:
        s = fit.spec(name)
        if s.get("device") is False:      # 旧の AI 絵（キャラの体）。機器の素材には入れない
            continue
        if s.get("sprite"):               # SpriteKiln の絵（assets/sprites/）から作る大きな絵
            for board in BOARDS:
                dst = os.path.join(DATA, "img", board, name + ".kds")
                want.setdefault(board, set()).add(name + ".kds")
                src = os.path.join(sprites.SRC, s["sprite"], board, "portrait.png")
                stamp = json.dumps([s, board, sprite_hash])
                if not force and os.path.exists(dst) and os.path.exists(dst + ".stamp") and open(dst + ".stamp").read() == stamp:
                    continue
                with open(dst, "wb") as f:
                    f.write(kdfmt.kds_best([sprites.portrait(s["sprite"], board)]))
                with open(dst + ".stamp", "w") as f:
                    f.write(stamp)
                n += 1
            continue
        srcs = [os.path.join(SRC, s["from"] + ".png")] + ([os.path.join(SRC, s["from"] + "_walk.png")] if s.get("frames", 1) == 2 else [])
        mt = max(os.path.getmtime(p) for p in srcs)
        ext = ".jpg" if s.get("format") == "jpg" else ".kds"
        for board in BOARDS:
            dst = os.path.join(DATA, "img", board, name + ext)
            want.setdefault(board, set()).add(name + ext)
            stamp = json.dumps([s, board, fit_hash], sort_keys=True)
            if not force and os.path.exists(dst) and os.path.getmtime(dst) >= mt and os.path.exists(dst + ".stamp") and open(dst + ".stamp").read() == stamp:
                continue
            frames = fit.fit(name, board)
            if ext == ".jpg":
                import io
                buf = io.BytesIO()
                frames[0].save(buf, "JPEG", quality=s.get("quality", 72), optimize=True)   # baseline（M5GFX の drawJpg が読める）
                data = buf.getvalue()
            else:
                data = kdfmt.kds_best(frames)
            with open(dst, "wb") as f:
                f.write(data)
            with open(dst + ".stamp", "w") as f:
                f.write(stamp)
            n += 1
    for board in BOARDS:   # キャラの体の絵の束（<頭>_<動作>.kds・<頭>.idx。頭 = job_<job> / summon_<id>。召喚獣は一覧の小さな絵 summon_<id>_icon.kds も）
        for job in sprites.ALL:
            st = sprites.stem(job)
            stamp = json.dumps(["job", job, board, sprite_hash, fit.SIZES["classes"]["icon"][board]])
            dst = os.path.join(DATA, "img", board, st + ".idx")
            want[board].update(["%s_%s.kds" % (st, a) for a in sprites.ANIMS] + [st + ".idx"])
            if job in sprites.SUMMONS:
                want[board].add(st + "_icon.kds")
            if not force and os.path.exists(dst) and os.path.exists(dst + ".stamp") and open(dst + ".stamp").read() == stamp:
                continue
            frames, idx, info = sprites.bundle(job, board)
            for a in sprites.ANIMS:
                with open(os.path.join(DATA, "img", board, "%s_%s.kds" % (st, a)), "wb") as f:
                    f.write(kdfmt.kds_best(frames[a]))
            if job in sprites.SUMMONS:
                with open(os.path.join(DATA, "img", board, st + "_icon.kds"), "wb") as f:
                    f.write(kdfmt.kds_best([sprites.icon(job, board, fit.SIZES["classes"]["icon"][board])]))
            with open(dst, "wb") as f:
                f.write(idx)
            with open(dst + ".stamp", "w") as f:
                f.write(stamp)
            n += 1
    for board in BOARDS:   # 表から消えた物・旧形式（.wav や古い名前）を掃除
        d = os.path.join(DATA, "img", board)
        for f in os.listdir(d):
            if (f.endswith(".kds") or f.endswith(".jpg") or f.endswith(".idx")) and f not in want[board]:
                for p in (os.path.join(d, f), os.path.join(d, f + ".stamp")):
                    if os.path.exists(p):
                        os.remove(p)
    print("画像: %d 件を作った（全 %d 種 × %d 機種）" % (n, len(names), len(BOARDS)))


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
    # 声（Irodori で作り直した物。tools/voice/）は web/audio の外の置き場から: KD_VOICE_DIR の voice_*.wav|ogg|flac（docs/ASSETS.md）
    voice_dir = os.environ.get("KD_VOICE_DIR", "")
    has_web = os.path.isdir(src_dir) and bool(os.listdir(src_dir))
    if not has_web and not voice_dir:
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
    srcs = [(f, os.path.join(src_dir, f)) for f in sorted(os.listdir(src_dir)) if f.endswith(".ogg")] if has_web else []
    if voice_dir and os.path.isdir(voice_dir):
        mine = [(f, os.path.join(voice_dir, f)) for f in sorted(os.listdir(voice_dir)) if f.startswith("voice_") and f.endswith((".wav", ".ogg", ".flac"))]
        have = {os.path.splitext(f)[0] for f, _ in mine}
        srcs = [e for e in srcs if os.path.splitext(e[0])[0] not in have] + mine   # 同じ名の声は作り直した方（元の版の voice_grandma_die を置き換える）
    for f, src in srcs:
        stem = os.path.splitext(f)[0]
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
def is_builtin(rel, sizes=None):
    """本体（像）へ埋める物: 絵（背景の JPEG も。sizes.json の class に "builtin": false があれば外す）・声以外の効果音・manifest"""
    if rel.startswith("sfx/") and not rel.startswith("sfx/voice_"):
        return True
    if rel.startswith("img/"):
        name = os.path.splitext(os.path.basename(rel))[0]
        if name.startswith("job_") or name.startswith("summon_"):
            return True
        return bool(fit.spec(name).get("builtin", True))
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
    ap.add_argument("--jobs", type=int, default=min(8, os.cpu_count() or 2))
    a = ap.parse_args()
    sizes = None
    os.makedirs(DATA, exist_ok=True)
    if a.only in (None, "images"):
        build_images(a.force)
    if a.only in (None, "audio"):
        build_audio(a.force, a.jobs)
    build_meta(sizes)


if __name__ == "__main__":
    main()
