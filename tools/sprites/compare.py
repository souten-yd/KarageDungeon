#!/usr/bin/env python3
"""今の絵（tools/assets/fit.py）と SpriteKiln の絵を、同じ大きさ・ダンジョンの床の上で並べた PNG を作る。
  python3 tools/sprites/compare.py <job> <kiln 出力フォルダ cores3> <同 stopwatch> <出力フォルダ>
kiln 出力 = `python -m spritekiln render <yaml> -o <dir> --size N`（<job>.png と <job>.json が入る）。"""
import json, pathlib, sys
from PIL import Image
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / 'assets'))
import fit

DIRS8 = ['s', 'sw', 'w', 'nw', 'n', 'ne', 'e', 'se']
ZOOM = 4


def load(d, job):
    j = json.load(open(f'{d}/{job}.json'))
    im = Image.open(f'{d}/{job}.png').convert('RGBA')
    fr = j['frames']
    items = fr.items() if isinstance(fr, dict) else [(f['filename'], f) for f in fr]
    out = {}
    for k, v in items:
        f = v['frame']
        out[k] = im.crop((f['x'], f['y'], f['x'] + f['w'], f['y'] + f['h']))
    return out


def foot_row(im):
    return im.getchannel('A').point(lambda a: 255 if a >= 96 else 0).getbbox()[3]


def _floor2(floor):
    """床を 2×2 マスに敷く（キャラは 1 マスより背が高いので、上のマスにはみ出す）"""
    t = floor.width
    f = Image.new('RGBA', (t * 2, t * 2))
    for y in range(2):
        for x in range(2):
            f.paste(floor, (x * t, y * t))
    return f


def cell(floor, tile, spr, foot_y=None):
    """2×2 マスの床の、下のマスの中ほど（マスの下端の中央＝足もと）へ置く"""
    c = _floor2(floor)
    if foot_y is None:
        foot_y = foot_row(spr)
    c.alpha_composite(spr, (tile - spr.width // 2, 2 * tile - foot_y - 2))
    return c


def old_cell(floor, tile, im):
    c = _floor2(floor)
    c.alpha_composite(im, (tile - im.width // 2, 2 * tile - im.height - 2))
    return c


def sheet(job, board, kdir, tile, out):
    floor = fit.fit('tile_floor', board)[0].convert('RGBA')
    old = [fit.rgb565(i) for i in fit.fit(job, board)]
    new = load(kdir, job)
    fy = foot_row(new['idle_s_0'])
    pick = lambda k: fit.rgb565(new[k])
    W = tile * 2
    cols = 8
    n_att = len([k for k in new if k.startswith('attack_e_')])
    rows = [
        ('旧: 止まり/歩き', [old_cell(floor, tile, i) for i in old]),
        ('新 idle 8方向', [cell(floor, tile, pick(f'idle_{d}_0'), fy) for d in DIRS8]),
        ('新 walk 0..7 (e)', [cell(floor, tile, pick(f'walk_e_{i}'), fy) for i in range(8)]),
        ('新 walk 0..7 (s)', [cell(floor, tile, pick(f'walk_s_{i}'), fy) for i in range(8)]),
        ('新 attack (e)', [cell(floor, tile, pick(f'attack_e_{i}'), fy) for i in range(n_att)]),
    ]
    img = Image.new('RGBA', (W * cols, W * len(rows)), (20, 20, 28, 255))
    for r, (_, cs) in enumerate(rows):
        for c, ci in enumerate(cs):
            img.paste(ci, (c * W, r * W))
    img = img.resize((img.width * ZOOM, img.height * ZOOM), Image.NEAREST)
    out.mkdir(parents=True, exist_ok=True)
    img.convert('RGB').save(out / f'{job}_{board}.png')
    print(out / f'{job}_{board}.png', [r[0] for r in rows])


def overview(board, tile, jobs, kdirs, out):
    """5 ジョブ 1 枚: 各行 = 旧(止まり・歩き) | 新 idle 5 方向(s,se,e,ne,n) | 新 walk(e) の 4 コマ"""
    floor = fit.fit('tile_floor', board)[0].convert('RGBA')
    W = tile * 2
    img = Image.new('RGBA', (W * 11, W * len(jobs)), (20, 20, 28, 255))
    for r, (job, kd) in enumerate(zip(jobs, kdirs)):
        new = load(kd, job)
        fy = foot_row(new['idle_s_0'])
        cs = [old_cell(floor, tile, fit.rgb565(i)) for i in fit.fit(job, board)]
        cs += [cell(floor, tile, fit.rgb565(new[f'idle_{d}_0']), fy) for d in ('s', 'se', 'e', 'ne', 'n')]
        cs += [cell(floor, tile, fit.rgb565(new[f'walk_e_{i}']), fy) for i in (0, 2, 4, 6)]
        for c, ci in enumerate(cs):
            img.paste(ci, (c * W, r * W))
    img = img.resize((img.width * ZOOM, img.height * ZOOM), Image.NEAREST)
    img.convert('RGB').save(out)
    print(out)


if __name__ == '__main__' and sys.argv[1] == 'jobs':
    # python3 tools/sprites/compare.py jobs <cores3 の kiln 出力の親> <stopwatch の同> <出力のひな形 jobs_v2_{}.png>  （各 <親>/<job> に出力）
    jobs = ['hero', 'paladin', 'mage', 'summoner', 'unjob']
    for board, tile, root in (('cores3', 24, sys.argv[2]), ('stopwatch', 32, sys.argv[3])):
        overview(board, tile, jobs, [f'{root}/{j}' for j in jobs], pathlib.Path(sys.argv[4].format(board)))
elif __name__ == '__main__':
    job, k1, k2, out = sys.argv[1], sys.argv[2], sys.argv[3], pathlib.Path(sys.argv[4])
    sheet(job, 'cores3', k1, 24, out)
    sheet(job, 'stopwatch', k2, 32, out)
