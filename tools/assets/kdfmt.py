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


def kds_bytes(img, alpha_threshold=128):
    """PIL の RGBA 画像 → KDS1（コマ数 1）。α が閾値未満の画素は透明のキー。不透明なのにキーと同じ色になる画素は 1 つずらす"""
    img = img.convert("RGBA")
    w, h = img.size
    px = img.load()
    out = bytearray(struct.pack("<4sHHHH", b"KDS1", w, h, 1, 0))
    for y in range(h):
        for x in range(w):
            r, g, b, a = px[x, y]
            v = KEY if a < alpha_threshold else rgb565(r, g, b)
            if a >= alpha_threshold and v == KEY:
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
