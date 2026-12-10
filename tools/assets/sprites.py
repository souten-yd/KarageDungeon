"""キャラの絵の束（SpriteKiln で描いた正本 assets/sprites/<job>/<board>/ → 機器の形）。形は docs/ASSETS.md 1 章の「絵の束」。

- job_<job>_<動作>.kds : KDS1（動作 idle・walk・attack ごと。向き→コマの順に縦に並べる。コマの大きさは動作の中で同じ）
- job_<job>.idx : 索引 KDX1（動作ごとのコマ数・ms・大きさ・足もと・向きごとの開始コマ）
- portrait_<job>.kds : ジョブ選択の大きな絵（1 コマ）
SpriteKiln は要らない（Pillow だけ）。ui/SpriteSet.h が索引を読む。
"""
import json
import os
import pathlib
import struct

from PIL import Image

ROOT = pathlib.Path(__file__).resolve().parent.parent.parent
SRC = ROOT / "assets" / "sprites"
JOBS = ["hero", "paladin", "mage", "summoner", "unjob"]
SUMMONS = ["summon_ken", "summon_ryu", "summon_kame", "summon_hotori", "summon_kitsune"]
ALL = JOBS + SUMMONS
STORED_DIRS = ["s", "se", "e", "ne", "n"]          # 絵に持つ向き。w・sw・nw は描くときに左右反転（SpriteSet.h）
ANIMS = ["idle", "walk", "attack"]
# 描いたコマ（6/8/8）から機器へ間引く（番号は SpriteKiln の出力の番号）。attack が 3 コマの職（魔術師・召喚士）は全部
PICK = {"idle": {6: [0, 3]}, "walk": {8: [0, 2, 4, 6]}, "attack": {8: [1, 3, 4, 6], 5: [0, 1, 2, 3, 4], 4: [0, 1, 2, 3], 3: [0, 1, 2]}}
ALPHA_MIN = 96


def stem(name):
    """機器の素材のファイル名の頭（ジョブ: job_<job>・召喚獣: summon_<id>）"""
    return name if name.startswith("summon_") else "job_" + name


def _load(job, board):
    d = SRC / job / board
    js = json.load(open(d / f"{job}.json", encoding="utf-8"))
    im = Image.open(d / f"{job}.png").convert("RGBA")
    fr = js["frames"]
    items = fr.items() if isinstance(fr, dict) else [(f["filename"], f) for f in fr]
    out = {}
    for k, v in items:
        f = v["frame"]
        out[k] = (im.crop((f["x"], f["y"], f["x"] + f["w"], f["y"] + f["h"])), v.get("duration", 100))
    return out


def _bbox(im):
    return im.getchannel("A").point(lambda a: 255 if a >= ALPHA_MIN else 0).getbbox()


def bundle(job, board):
    """→ ({動作: [コマ RGBA…]}, idx のバイト列, 情報 dict)。動作ごとに別の kds（動作ごとに中身の幅が違う: attack は剣で広い）"""
    fr = _load(job, board)
    fw, fh = fr["idle_s_0"][0].size
    cx = fw / 2.0                                   # 反転の軸＝元のコマの中央（足もとの x）
    foot0 = _bbox(fr["idle_s_0"][0])[3]
    out, recs, starts, info = {}, b"", b"", {}
    for a in ANIMS:
        n = len([k for k in fr if k.startswith(f"{a}_s_")])
        pick = PICK[a][n]
        sel = []                                    # (向き, 元の番号, ms)
        for d in STORED_DIRS:
            for i, src in enumerate(pick):
                nxt = pick[i + 1] if i + 1 < len(pick) else n
                sel.append((d, src, sum(fr[f"{a}_{d}_{j}"][1] for j in range(src, nxt))))
        boxes = [_bbox(fr[f"{a}_{d}_{i}"][0]) for d, i, _ in sel]
        half = max(max(cx - b[0], b[2] - cx) for b in boxes)
        x0, x1 = int(round(cx - half)), int(round(cx + half))
        top, bot = min(b[1] for b in boxes), max(b[3] for b in boxes)
        out[a] = [fr[f"{a}_{d}_{i}"][0].crop((x0, top, x1, bot)) for d, i, _ in sel]
        ms = [m for d, _, m in sel if d == "s"]
        foot = foot0 - top                          # 止まりの足の裏の行（コマの上端から）。攻撃で前へ踏み込むとその下へはみ出る
        recs += (struct.pack("<BB", len(pick), 0 if a == "attack" else 1) + b"".join(struct.pack("<H", m) for m in ms)
                 + b"\0\0" * (8 - len(ms)) + struct.pack("<HHH", x1 - x0, bot - top, foot))
        for k in range(len(STORED_DIRS)):
            starts += struct.pack("<H", k * len(pick))
        info[a] = {"w": x1 - x0, "h": bot - top, "foot": foot, "frames": len(sel)}
    idx = b"KDX1" + struct.pack("<BBH", len(ANIMS), len(STORED_DIRS), 0) + recs + starts
    return out, idx, info


def icon(name, board, px):
    """召喚獣の一覧の小さな絵: 下向き（s）・idle の 1 コマを、中身の長辺が px になるよう縮める"""
    c = _load(name, board)["idle_s_0"][0]
    c = c.crop(_bbox(c))
    k = px / max(c.size)
    w, h = max(1, round(c.width * k)), max(1, round(c.height * k))
    out = c.convert("RGBa").resize((w, h), Image.LANCZOS).convert("RGBA")
    out.putalpha(out.getchannel("A").point(lambda a: 255 if a >= 128 else 0))
    return out


def portrait(job, board):
    return Image.open(SRC / job / board / "portrait.png").convert("RGBA")
