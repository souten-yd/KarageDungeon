"""素材の形（KDS1・WAV・CRC32・manifest・CDIDX1）の書き出し。形は docs/ASSETS.md。"""
import hashlib
import os
import struct
import zlib

KEY = 0xF81F


def crc32_file(path):
    crc = 0
    with open(path, "rb") as f:
        while True:
            b = f.read(1 << 20)
            if not b:
                return crc & 0xFFFFFFFF
            crc = zlib.crc32(b, crc)


def rgb565(r, g, b):
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def kds_bytes(frames):
    """fit.fit() の [コマ（RGBA）…] → KDS1。コマは同じ大きさの縦並び。大きさが違うコマは、下端の中央をそろえた最大の枠へ置く
    （＝足もとは常にコマの下端の中央。画面側はそこをマスの下端の中央に合わせる）。α<128 は透明のキー、不透明なのにキーと同じ色になる画素は 1 つずらす"""
    from PIL import Image
    cw = max(f.width for f in frames)
    ch = max(f.height for f in frames)
    out = bytearray(struct.pack("<4sHHHH", b"KDS1", cw, ch, len(frames), 0))
    for fr in frames:
        canvas = Image.new("RGBA", (cw, ch), (0, 0, 0, 0))
        canvas.paste(fr.convert("RGBA"), ((cw - fr.width) // 2, ch - fr.height))
        px = canvas.load()
        for y in range(ch):
            for x in range(cw):
                r, g, b, a = px[x, y]
                v = KEY if a < 128 else rgb565(r, g, b)
                if a >= 128 and v == KEY:
                    v = KEY - 1
                out += struct.pack("<H", v)
    return bytes(out)


def wav_bytes(pcm_s16le, rate=16000):
    n = len(pcm_s16le) // 2 * 2
    return (b"RIFF" + struct.pack("<I", 36 + n) + b"WAVEfmt " + struct.pack("<IHHIIHH", 16, 1, 1, rate, rate * 2, 2, 16)
            + b"data" + struct.pack("<I", n) + pcm_s16le[:n])


def walk(data_root):
    """データの置き場の全ファイル → [(相対パス, 大きさ, crc32)]（パスのバイト順の昇順。ControlDeck の build_index と同じ規則）"""
    ents = []
    for dp, dn, fn in os.walk(data_root):
        for name in fn:
            full = os.path.join(dp, name)
            rel = os.path.relpath(full, data_root).replace(os.sep, "/")
            ents.append((rel, os.path.getsize(full), crc32_file(full)))
    ents.sort(key=lambda e: e[0].encode("utf-8"))
    return ents


def lines(ents):
    return "".join("%d %08x %s\n" % (size, crc, rel) for rel, size, crc in ents)


def cdidx1(ents, root, last):
    """ControlDeck の appdata.build_index と同じ形（CDIDX1）。last は後から置くファイルのカンマ区切り"""
    body = lines(ents)
    rev = hashlib.sha256(body.encode("utf-8")).hexdigest()[:16]
    return "CDIDX1 count=%d bytes=%d rev=%s root=%s last=%s\n%s" % (len(ents), sum(e[1] for e in ents), rev, root, last, body)


# ---- KDS2: パレット（256 色以下）＋ 透明・同じ色・そのままの連なり（RLE）。機器は読み込みの時に KDS1 の形（RGB565）へ戻す（src/pure/Kds2.h）
def _px565(frames):
    """コマ（RGBA）→ 画素 [RGB565 または KEY]（kds_bytes と同じ規則: α<128 は透明・不透明で偶然 KEY の色は KEY-1）"""
    out = []
    for fr in frames:
        px = fr.convert("RGBA").load()
        for y in range(fr.height):
            for x in range(fr.width):
                r, g, b, a = px[x, y]
                v = KEY if a < 128 else rgb565(r, g, b)
                if a >= 128 and v == KEY:
                    v = KEY - 1
                out.append(v)
    return out


def _quantize(px):
    """256 色を超えるときの色数の削減（Pillow の median cut）。透明は触らない。→ 画素（RGB565 または KEY）"""
    from PIL import Image
    ops = [v for v in px if v != KEY]
    strip = Image.new("RGB", (len(ops), 1))
    strip.putdata([(((v >> 11) & 31) * 255 // 31, ((v >> 5) & 63) * 255 // 63, (v & 31) * 255 // 31) for v in ops])
    q = strip.quantize(256, method=Image.MEDIANCUT, dither=Image.NONE)
    pal = q.getpalette()[:768]
    idx = list(q.getdata())
    conv = [rgb565(pal[i * 3], pal[i * 3 + 1], pal[i * 3 + 2]) for i in range(256)]
    conv = [KEY - 1 if c == KEY else c for c in conv]
    it = iter(idx)
    return [KEY if v == KEY else conv[next(it)] for v in px]


def _aligned(frames):
    """大きさが違うコマを、kds_bytes と同じく下端の中央をそろえた最大の枠へ置く（KDS1 と KDS2 で足もとの約束をそろえる）"""
    from PIL import Image
    cw = max(f.width for f in frames)
    ch = max(f.height for f in frames)
    out = []
    for fr in frames:
        if fr.size == (cw, ch):
            out.append(fr.convert("RGBA"))
            continue
        canvas = Image.new("RGBA", (cw, ch), (0, 0, 0, 0))
        canvas.paste(fr.convert("RGBA"), ((cw - fr.width) // 2, ch - fr.height))
        out.append(canvas)
    return out


def kds2_encode(frames, quantize=True):
    """→ (KDS2 のバイト列, 復号後の画素 [RGB565…]) 。256 色を超える絵は quantize=False なら None を返す
    大きさが違うコマは最大の枠へそろえてから書く（2026-12-10: 見出しは 1 コマ目の大きさなのに画素はコマごとの大きさで並べ、
    止まりと歩きの大きさが違う絵の約 4 割が機器で復号できなかった）"""
    frames = _aligned(frames)
    w, h = frames[0].size
    px = _px565(frames)
    cols = sorted(set(v for v in px if v != KEY))
    if len(cols) > 256:
        if not quantize:
            return None
        px = _quantize(px)
        cols = sorted(set(v for v in px if v != KEY))
    pos = {c: i for i, c in enumerate(cols)}
    body = bytearray()
    i, n = 0, len(px)
    while i < n:
        v = px[i]
        j = i
        while j < n and px[j] == v and j - i < 66:
            j += 1
        run = j - i
        if v == KEY:
            body.append(0x80 | (run - 1) if run <= 64 else 0x80 | 63)
            i += min(run, 64)
        elif run >= 3:
            body.append(0xC0 | (run - 3)); body.append(pos[v])
            i += run
        else:
            k = i
            lit = []
            while k < n and px[k] != KEY and len(lit) < 128:
                if k + 2 < n and px[k] == px[k + 1] == px[k + 2]:
                    break
                lit.append(pos[px[k]]); k += 1
            if not lit:                      # 先頭がちょうど 3 連の手前でなく、2 画素までの同色: そのまま 1 画素の literal
                lit = [pos[v]]; k = i + 1
            body.append(len(lit) - 1); body.extend(lit)
            i = k
    out = struct.pack("<4sHHHH", b"KDS2", w, h, len(frames), len(cols) % 65536) + b"".join(struct.pack("<H", c) for c in cols) + bytes(body)
    return out, px


def kds_best(frames):
    """KDS1 と KDS2 の小さいほう"""
    k1 = kds_bytes(frames)
    r = kds2_encode(frames)
    return r[0] if r and len(r[0]) < len(k1) else k1
