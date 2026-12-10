"""見本の画面を描く部品（両機種で共通）。色・板・ボタン・バー・ダンジョンの描画。

機器の描画（段 2 の ui/）と同じ考え方で作る: 板やボタンは四角と線、文字は efont のビットマップ、絵は sizes.json の大きさ。
"""
import math, pathlib, sys
from PIL import Image, ImageDraw

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / 'assets'))
import fit as A   # noqa: E402

# ---- 色（docs/UI_DESIGN.md 3 章）----
BG = (8, 7, 6); PANEL = (30, 26, 20); PANEL_HI = (58, 48, 28); PANEL_OFF = (20, 18, 16)
LINE = (106, 90, 48); INK = (236, 224, 176); DIM = (156, 146, 116); OFF = (92, 86, 72)
GOLD = (255, 210, 74); RED = (228, 68, 68); RED_D = (84, 26, 26); BLUE = (86, 124, 240); BLUE_D = (26, 30, 86)
GREEN = (96, 240, 140); CYAN = (176, 226, 255); PURPLE = (200, 160, 255); ORANGE = (255, 154, 46); WHITE = (255, 255, 255); BLACK = (0, 0, 0)

_cache = {}


def spr(name, board, frame=0, flip=False):
    k = (name, board)
    if k not in _cache:
        _cache[k] = A.fit(name, board)
    im = _cache[k][min(frame, len(_cache[k]) - 1)]
    return im.transpose(Image.FLIP_LEFT_RIGHT) if flip else im


def put(img, im, x, y):
    """左上 (x, y) へ絵を置く（透明は抜く）"""
    if im.mode == 'RGBA':
        img.paste(im, (int(x), int(y)), im)
    else:
        img.paste(im, (int(x), int(y)))


def put_c(img, im, cx, cy):
    put(img, im, cx - im.width // 2, cy - im.height // 2)


def shade(img, box, color, alpha):
    """四角を色で薄く塗る（機器では 2 色の混ぜ込みを表で行う。見本は普通の合成）"""
    x0, y0, x1, y1 = [int(v) for v in box]
    x0, y0 = max(0, x0), max(0, y0); x1, y1 = min(img.width, x1), min(img.height, y1)
    if x1 <= x0 or y1 <= y0:
        return
    ov = Image.new('RGBA', (x1 - x0, y1 - y0), tuple(color) + (int(alpha * 255),))
    img.alpha_composite(ov, (x0, y0))


def rect(img, x, y, w, h, fill=None, edge=None, width=1):
    ImageDraw.Draw(img).rectangle((x, y, x + w - 1, y + h - 1), fill=fill, outline=edge, width=width)


def panel(img, x, y, w, h, hi=False, fill=None):
    rect(img, x, y, w, h, fill or PANEL, GOLD if hi else LINE, 2 if hi else 1)
    if not hi:
        ImageDraw.Draw(img).line((x + 1, y + 1, x + w - 2, y + 1), fill=(70, 60, 40))


def button(img, x, y, w, h, tone='n'):
    """tone: n ふつう / p 主（金のふち）/ off 押せない / sel 選択中 / warn 取り返しのつかない操作"""
    fill = {'n': PANEL, 'p': PANEL_HI, 'off': PANEL_OFF, 'sel': PANEL_HI, 'warn': (70, 26, 22)}[tone]
    edge = {'n': LINE, 'p': GOLD, 'off': (56, 50, 40), 'sel': GOLD, 'warn': RED}[tone]
    d = ImageDraw.Draw(img)
    d.rectangle((x, y, x + w - 1, y + h - 1), fill=fill, outline=edge, width=2 if tone in 'p sel warn'.split() else 1)
    d.line((x + 2, y + 2, x + w - 3, y + 2), fill=tuple(min(255, c + 22) for c in fill))
    d.line((x + 2, y + h - 3, x + w - 3, y + h - 3), fill=tuple(max(0, c - 12) for c in fill))


def ink(tone):
    return {'n': INK, 'p': GOLD, 'off': OFF, 'sel': GOLD, 'warn': (255, 170, 150)}[tone]


def bar(img, x, y, w, h, frac, col, back):
    rect(img, x, y, w, h, back, BLACK)
    fw = int(round((w - 2) * max(0, min(1, frac))))
    if fw > 0:
        rect(img, x + 1, y + 1, fw, h - 2, col)
        ImageDraw.Draw(img).line((x + 1, y + 1, x + fw, y + 1), fill=tuple(min(255, c + 50) for c in col))


def tri(img, cx, cy, r, ang, color):
    """中心 (cx, cy)・大きさ r の三角。ang は度（0 = 右、時計回り）"""
    a = math.radians(ang)
    pts = [(cx + r * math.cos(a), cy + r * math.sin(a)), (cx + r * math.cos(a + 2.5), cy + r * math.sin(a + 2.5)), (cx + r * math.cos(a - 2.5), cy + r * math.sin(a - 2.5))]
    ImageDraw.Draw(img).polygon(pts, fill=color)


def wrap(font, text, widths):
    """幅の一覧（行ごとに違ってよい。足りなければ最後の幅を使う）で折り返す。行頭に 、。…! ) を置かない"""
    lines, cur, i = [], '', 0
    for ch in text:
        w = widths[min(i, len(widths) - 1)]
        if font.width(cur + ch) > w and cur and ch not in '、。…!)」・ー':
            lines.append(cur); cur = ''; i += 1
        cur += ch
    if cur:
        lines.append(cur)
    return lines


# ---- ダンジョン ----
DIRS = [(1, 0), (1, 1), (0, 1), (-1, 1), (-1, 0), (-1, -1), (0, -1), (1, -1)]
WALK = '.pos<>GSC'


class Scene:
    def __init__(self, rows, floor_tile, **kw):
        self.rows = rows; self.floor_tile = floor_tile
        self.player = kw.get('player', ('hero', 0, 0, 0))     # 絵・x・y・向き（DIRS の番号）
        self.enemies = kw.get('enemies', [])                   # (絵, x, y, HP の割合, {印})
        self.things = kw.get('things', [])                     # (種類, x, y)
        self.warn = kw.get('warn', [])                         # 突進の予告のマス
        self.bullets = kw.get('bullets', [])                   # 敵の弾 (x, y)
        self.floats = kw.get('floats', [])                     # (x, y, 文字, 色)
        self.aim = kw.get('aim', [])                           # 武器の届くマス
        self.summon = kw.get('summon')

    def at(self, x, y):
        if 0 <= y < len(self.rows) and 0 <= x < len(self.rows[y]):
            return self.rows[y][x]
        return '#'


def draw_dungeon(img, board, sc, view, ppx, ppy, fonts, small, hide_player=False, ring=None):
    """view = 描く四角 (x0, y0, x1, y1)。プレイヤーのマスの左上を (ppx, ppy) に置く"""
    T = A.SIZES['boards'][board]['tile']
    x0, y0, x1, y1 = view
    layer = Image.new('RGBA', img.size, (0, 0, 0, 0))
    _, px_, py_, pdir = sc.player
    floor = spr(sc.floor_tile, board); wall = spr('tile_wall', board); water = spr('tile_water', board)
    grass = spr('tile_grass', board); stone = spr('tile_stone', board)
    tx0 = px_ + math.floor((x0 - ppx) / T); tx1 = px_ + math.ceil((x1 - ppx) / T)
    ty0 = py_ + math.floor((y0 - ppy) / T); ty1 = py_ + math.ceil((y1 - ppy) / T)

    def scr(tx, ty):
        return ppx + (tx - px_) * T, ppy + (ty - py_) * T

    walk = lambda c: c in WALK or c == '~'
    for ty in range(ty0 - 1, ty1 + 1):
        for tx in range(tx0 - 1, tx1 + 1):
            c = sc.at(tx, ty); sx, sy = scr(tx, ty)
            if c == '#':
                put(layer, wall, sx, sy)
                below = walk(sc.at(tx, ty + 1))
                shade(layer, (sx, sy, sx + T, sy + T), BLACK, 0.42 if below else 0.5)
                shade(layer, (sx, sy, sx + T, sy + max(1, T // 12)), WHITE, 0.13)
                if below:
                    shade(layer, (sx, sy + T - T // 3, sx + T, sy + T), BLACK, 0.4)
                    shade(layer, (sx, sy + T - T // 3, sx + T, sy + T - T // 3 + 1), WHITE, 0.08)
                else:
                    shade(layer, (sx, sy + T - 2, sx + T, sy + T), BLACK, 0.5)
            elif c == '~':
                put(layer, water, sx, sy)
            else:
                v = ((tx * 73856093) ^ (ty * 19349663)) % 100
                put(layer, grass if v < 10 else stone if v < 20 else floor, sx, sy)
                shade(layer, (sx, sy, sx + T, sy + T), (255, 240, 200), 0.07)
                if c == 'p':
                    shade(layer, (sx, sy, sx + T, sy + T), (90, 200, 70), 0.3)
                if c == 'o':
                    ImageDraw.Draw(layer).ellipse((sx + 2, sy + 4, sx + T - 3, sy + T - 3), fill=(4, 3, 2))
                if not walk(sc.at(tx, ty - 1)):
                    for k in range(T // 3):
                        shade(layer, (sx, sy + k, sx + T, sy + k + 1), BLACK, 0.45 * (1 - k / (T / 3)))
    d = ImageDraw.Draw(layer)
    for (tx, ty) in sc.aim:
        sx, sy = scr(tx, ty); shade(layer, (sx + 1, sy + 1, sx + T - 1, sy + T - 1), GOLD, 0.2)
        d.rectangle((sx + 1, sy + 1, sx + T - 2, sy + T - 2), outline=(255, 210, 74, 150))
    for (tx, ty) in sc.warn:
        sx, sy = scr(tx, ty); shade(layer, (sx + 1, sy + 1, sx + T - 1, sy + T - 1), (255, 60, 40), 0.38)
        d.rectangle((sx + 1, sy + 1, sx + T - 2, sy + T - 2), outline=(255, 90, 60, 220))
    for kind, tx, ty in sc.things:
        sx, sy = scr(tx, ty); cx, by = sx + T // 2, sy + T
        if kind == 'stairs':
            put_c(layer, spr('stairs', board), cx, sy + T // 2)
        elif kind == 'up':
            put_c(layer, spr('stairs_up', board), cx, sy + T // 2); tri(layer, cx, sy + T // 2 - 1, T // 4, -90, GREEN)
        elif kind == 'gate':
            put_c(layer, spr('gate', board), cx, sy + T // 2)
        elif kind == 'save':
            put_c(layer, spr('savepoint', board), cx, sy + T // 2)
        elif kind == 'chest':
            im = spr('chest', board); put(layer, im, cx - im.width // 2, by - im.height - 1)
        elif kind == 'gold':
            r = T // 6; d.ellipse((cx - r, sy + T // 2 - r, cx + r, sy + T // 2 + r), fill=GOLD, outline=(140, 100, 20))
        elif kind == 'item':
            im = spr('icon_potion_s', board); im = im.resize((T * 2 // 3, T * 2 // 3), Image.NEAREST); put_c(layer, im, cx, sy + T // 2)
        elif kind == 'spike':
            for i in range(4):
                tri(layer, sx + T // 4 + (i % 2) * T // 2, sy + T // 4 + (i // 2) * T // 2 + 1, T // 7 + 1, -90, (200, 200, 210))
    order = [(e[2], 'e', e) for e in sc.enemies]
    if sc.summon:
        order.append((sc.summon[2], 's', sc.summon))
    if not hide_player:
        order.append((py_, 'p', sc.player))
    for _, kind, e in sorted(order, key=lambda o: (o[0], o[1] == 'p')):
        name, tx, ty = e[0], e[1], e[2]
        sx, sy = scr(tx, ty); cx, by = sx + T // 2, sy + T - 1
        if kind == 'p':
            v = DIRS[pdir]; fx, fy = scr(tx + v[0], ty + v[1])
            if not sc.aim:
                shade(layer, (fx + 2, fy + 2, fx + T - 2, fy + T - 2), GOLD, 0.16)
            im = spr(name, board, 0, flip=v[0] < 0)
            d.ellipse((cx - T // 3, by - T // 6, cx + T // 3, by + 1), fill=(0, 0, 0, 90))
            put(layer, im, cx - im.width // 2, by - im.height)
            tri(layer, cx + v[0] * (T * 0.62), sy + T // 2 + v[1] * (T * 0.62), max(4, T // 5), math.degrees(math.atan2(v[1], v[0])), GOLD)
            continue
        flags = e[4] if len(e) > 4 else {}
        im = spr(name, board, 0, flip=flags.get('left', tx > px_))
        d.ellipse((cx - im.width // 3, by - T // 6, cx + im.width // 3, by + 1), fill=(0, 0, 0, 90))
        if flags.get('hit'):
            white = Image.new('RGBA', im.size, (255, 255, 255, 255)); white.putalpha(im.getchannel('A')); im = white
        put(layer, im, cx - im.width // 2, by - im.height)
        if kind == 'e':
            hp = e[3]; top = by - im.height - 5
            if hp < 1 and not flags.get('boss'):
                w = T - 4; rect(layer, cx - w // 2, top, w, 4 if T > 24 else 3, (0, 0, 0), None)
                rect(layer, cx - w // 2, top, max(1, int(w * hp)), 4 if T > 24 else 3, RED, None)
            if flags.get('charge'):
                small.draw(layer, cx, top - small.h, '!突進', (255, 110, 80), 'c', BLACK)
            if flags.get('frozen'):
                small.draw(layer, cx, top - small.h, '凍結', CYAN, 'c', BLACK)
            if flags.get('talk'):
                small.draw(layer, cx, top - small.h + 2, '…', WHITE, 'c', BLACK)
        if kind == 's' and len(e) > 3:
            small.draw(layer, cx + im.width // 2 - 2, by - small.h, str(e[3]), GOLD, 'c', BLACK)
    for (tx, ty) in sc.bullets:
        sx, sy = scr(tx, ty); r = T // 5
        d.ellipse((sx + T // 2 - r - 2, sy + T // 2 - r - 2, sx + T // 2 + r + 2, sy + T // 2 + r + 2), fill=(255, 120, 40, 110))
        d.ellipse((sx + T // 2 - r, sy + T // 2 - r, sx + T // 2 + r, sy + T // 2 + r), fill=(255, 200, 120))
    for (tx, ty, text, col) in sc.floats:
        sx, sy = scr(tx, ty); fonts.draw(layer, sx + T // 2, sy - fonts.h + 2, text, col, 'c', BLACK)
    # 画面の外の近い敵は、ふちの赤い三角で知らせる
    for e in sc.enemies:
        sx, sy = scr(e[1], e[2]); cx, cy = sx + T // 2, sy + T // 2
        if max(abs(e[1] - px_), abs(e[2] - py_)) > 8:
            continue
        if ring:                                  # 丸い画面: (中心 x, 中心 y, 見える半径)
            rx, ry, rr = ring; dd = math.hypot(cx - rx, cy - ry)
            if dd > rr:
                a = math.atan2(cy - ry, cx - rx); tri(layer, rx + (rr - 12) * math.cos(a), ry + (rr - 12) * math.sin(a), 9, math.degrees(a), (255, 70, 60))
            continue
        if x0 <= cx < x1 and y0 <= cy < y1:
            continue
        ex, ey = min(max(cx, x0 + 7), x1 - 8), min(max(cy, y0 + 7), y1 - 8)
        tri(layer, ex, ey, 7, math.degrees(math.atan2(cy - ey, cx - ex)), (255, 70, 60))
    img.alpha_composite(layer.crop((x0, y0, x1, y1)), (x0, y0))


def minimap(img, sc, x, y, cell, seen_pad=99):
    """地図（56×40 のうち見本の部屋の分だけ）。cell = 1 マスの px"""
    d = ImageDraw.Draw(img)
    _, px_, py_, _ = sc.player
    for ty, row in enumerate(sc.rows):
        for tx, c in enumerate(row):
            if c == '#':
                nb = any(sc.at(tx + dx, ty + dy) != '#' for dx in (-1, 0, 1) for dy in (-1, 0, 1))
                if nb:
                    d.rectangle((x + tx * cell, y + ty * cell, x + tx * cell + cell - 1, y + ty * cell + cell - 1), fill=(70, 62, 48))
            else:
                col = (40, 70, 120) if c == '~' else (60, 110, 50) if c == 'p' else (150, 136, 100)
                d.rectangle((x + tx * cell, y + ty * cell, x + tx * cell + cell - 1, y + ty * cell + cell - 1), fill=col)
    mark = {'stairs': CYAN, 'up': GREEN, 'gate': PURPLE, 'save': GOLD, 'chest': ORANGE}
    for kind, tx, ty in sc.things:
        if kind in mark:
            d.rectangle((x + tx * cell - 1, y + ty * cell - 1, x + tx * cell + cell, y + ty * cell + cell), fill=mark[kind], outline=BLACK)
    for e in sc.enemies:
        if abs(e[1] - px_) <= 10 and abs(e[2] - py_) <= 5:
            d.rectangle((x + e[1] * cell, y + e[2] * cell, x + e[1] * cell + cell - 1, y + e[2] * cell + cell - 1), fill=RED)
    d.rectangle((x + px_ * cell - 1, y + py_ * cell - 1, x + px_ * cell + cell, y + py_ * cell + cell), fill=WHITE, outline=BLACK)
