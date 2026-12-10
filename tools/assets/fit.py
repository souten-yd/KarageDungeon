#!/usr/bin/env python3
"""sizes.json のとおりに web/assets の絵を機器の大きさへ合わせる（見本 tools/mock と、段 2 の変換が同じ関数を使う）。

  python3 tools/assets/fit.py            # 機種ごとの埋め込みの大きさの見積りを表で出す
"""
import io, json, pathlib, sys
from PIL import Image, ImageDraw

ROOT = pathlib.Path(__file__).resolve().parent.parent.parent
ASSETS = ROOT / 'web/assets'
SIZES = json.loads((pathlib.Path(__file__).resolve().parent / 'sizes.json').read_text(encoding='utf-8'))
ALPHA_MIN = 96      # これより薄い画素は「無い」とみなす（元の絵のふちに薄い残りがある）


def spec(name):
    v = SIZES['images'][name]
    if isinstance(v, str):
        v = {'class': v}
    c = dict(SIZES['classes'][v['class']])
    c.update(v)
    c.setdefault('from', name)
    return c


def _bbox(im):
    return im.getchannel('A').point(lambda a: 255 if a >= ALPHA_MIN else 0).getbbox() or (0, 0, im.width, im.height)


def _key_corners(im, tol=44):
    """背景が不透明な暗い色で塗られている絵（icon_gold・icon_karaage）: 四隅からつながる暗い所を透明にする"""
    rgb = im.convert('RGB')
    mark = (255, 0, 255)
    for p in ((0, 0), (im.width - 1, 0), (0, im.height - 1), (im.width - 1, im.height - 1)):
        if rgb.getpixel(p) != mark:
            ImageDraw.floodfill(rgb, p, mark, thresh=tol)
    out = im.copy()
    px, src = out.load(), rgb.load()
    for y in range(im.height):
        for x in range(im.width):
            if src[x, y] == mark:
                px[x, y] = (0, 0, 0, 0)
    return out


def _scale(im, w, h):
    """透明のふちが黒くにじまないよう、色に不透明度を掛けてから縮める。透明かどうかは 2 値にする（機器は透明色 1 色）"""
    if (w, h) == im.size:
        out = im.copy()
    elif w >= im.width and h >= im.height and w % im.width == 0:
        out = im.resize((w, h), Image.NEAREST)
    else:
        out = im.convert('RGBa').resize((w, h), Image.LANCZOS).convert('RGBA')
    a = out.getchannel('A').point(lambda v: 255 if v >= 128 else 0)
    out.putalpha(a)
    return out


def fit(name, board):
    """[コマ…]（RGBA）を返す。背景は RGB"""
    s = spec(name)
    px = s[board]
    src = s['from']
    if s.get('fit') == 'cover':
        im = Image.open(ASSETS / f'{src}.png').convert('RGB')
        w, h = px
        k = max(w / im.width, h / im.height)
        im = im.resize((round(im.width * k), round(im.height * k)), Image.LANCZOS)
        x, y = (im.width - w) // 2, (im.height - h) // 2
        return [im.crop((x, y, x + w, y + h))]
    files = [f'{src}.png'] + ([f'{src}_walk.png'] if s.get('frames', 1) == 2 else [])
    ims = [Image.open(ASSETS / f).convert('RGBA') for f in files]
    if s.get('key') == 'corners':
        ims = [_key_corners(i) for i in ims]
    if s.get('flip') == 'v':
        ims = [i.transpose(Image.FLIP_TOP_BOTTOM) for i in ims]
    if s.get('opaque') or s.get('fit') == 'stretch':
        return [_scale(i, px, px) for i in ims]
    # 止まっている絵の中身（外接の四角）の長い辺を box に合わせる。歩く絵は同じ倍率で縮めるが、
    # 元の絵の縮尺がコマで違うもの（中身の高さが 1 割より大きく違う。元の版の T51 の「歩くと縮む」）は、高さを止まっている絵にそろえる
    px = round(px * s.get('scale', 1))
    b0 = _bbox(ims[0])
    k = px / max(b0[2] - b0[0], b0[3] - b0[1])
    h0 = max(1, round((b0[3] - b0[1]) * k))
    out = []
    for i in ims:
        b = _bbox(i)
        c = i.crop(b)
        kk = k
        if not 0.9 <= c.height / (b0[3] - b0[1]) <= 1.11:
            kk = h0 / c.height
        w, h = max(1, round(c.width * kk)), max(1, round(c.height * kk))
        if max(w, h) > px * 1.15:                # はみ出すときは枠に収める
            q = px * 1.15 / max(w, h); w, h = max(1, round(w * q)), max(1, round(h * q))
        out.append(_scale(c, w, h))
    return out


def rgb565(im):
    """機器の色（RGB565）に丸めた絵を返す（見本用）"""
    r, g, b, *a = im.split()
    r = r.point(lambda v: (v & 0xF8) | (v >> 5)); g = g.point(lambda v: (v & 0xFC) | (v >> 6)); b = b.point(lambda v: (v & 0xF8) | (v >> 5))
    return Image.merge(im.mode, (r, g, b, *a))


def estimate():
    rows = {}
    for board in SIZES['boards']:
        tot = {}
        for name in SIZES['images']:
            s = spec(name)
            frames = fit(name, board)
            if s.get('format') == 'jpg':
                buf = io.BytesIO(); frames[0].save(buf, 'JPEG', quality=s.get('quality', 72), optimize=True)
                n = buf.tell()
            else:
                n = sum(12 + f.width * f.height * 2 for f in frames)
            c = tot.setdefault(s['class'], [0, 0]); c[0] += 1; c[1] += n
        rows[board] = tot
    boards = list(rows)
    print('| 種類 | 枚数 | ' + ' | '.join(f'{b} の px' for b in boards) + ' | ' + ' | '.join(f'{b} の合計' for b in boards) + ' |')
    print('|---|---|' + '---|' * (2 * len(boards)))
    for c, v in SIZES['classes'].items():
        if c not in rows[boards[0]]:
            continue
        px = ' | '.join(('×'.join(map(str, v[b])) if isinstance(v[b], list) else str(v[b])) for b in boards)
        print(f"| {c} | {rows[boards[0]][c][0]}{'×2 コマ' if v.get('frames') == 2 else ''} | {px} | " + ' | '.join(f'{rows[b][c][1] / 1024:.0f} KB' for b in boards) + ' |')
    print('| **合計** | | | | ' + ' | '.join(f'**{sum(x[1] for x in rows[b].values()) / 1024:.0f} KB**' for b in boards) + ' |')


if __name__ == '__main__':
    estimate()
