#!/usr/bin/env python3
"""両機種の全画面の実寸の見本を docs/ui-mock/ へ書く。

  M5GFX_SRC=<…/M5GFX/src> python3 tools/mock/render.py [--only cores3|stopwatch]

字形は M5GFX の efont をそのまま使う（kdfont.py）。絵は tools/assets/sizes.json の大きさ（tools/assets/fit.py）。色は RGB565 に丸める。
StopWatch は丸く切り抜く（円の外は透明）。overview-*.png は確かめるための一覧（2 倍）。
"""
import argparse, pathlib, sys, types
from PIL import Image, ImageDraw

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import kdfont, kit  # noqa: E402

OUT = HERE.parent.parent / 'docs/ui-mock'


def fonts_for(board, f):
    F = types.SimpleNamespace()
    if board == 'cores3':
        F.S, F.Sb, F.M, F.B, F.L = f['efont12'], f['efont12b'], f['efont16'], f['efont16b'], f['efont24']
    else:
        F.S, F.Sb, F.M, F.B, F.L = f['efont16'], f['efont16b'], f['efont24'], f['efont24b'], f['efont16b'].scaled(2)
    return F


def main():
    ap = argparse.ArgumentParser(); ap.add_argument('--only'); args = ap.parse_args()
    chars = ''.join(p.read_text(encoding='utf-8') for p in HERE.glob('*.py'))
    f = kdfont.load(chars)
    for board in ('cores3', 'stopwatch'):
        if args.only and args.only != board:
            continue
        try:
            mod = __import__(board)
        except ImportError:
            continue
        F = fonts_for(board, f)
        out = OUT / board; out.mkdir(parents=True, exist_ok=True)
        shots = []
        for name, fn in mod.SCREENS:
            img = kit.A.rgb565(fn(F).convert('RGBA'))
            if board == 'stopwatch':
                m = Image.new('L', img.size, 0); ImageDraw.Draw(m).ellipse((0, 0, img.width - 1, img.height - 1), fill=255); img.putalpha(m)
            img.save(out / f'{name}.png'); shots.append((name, img))
        cols = 4 if board == 'cores3' else 3
        w, h = shots[0][1].size; k = 2 if board == 'cores3' else 1
        for part in range(0, len(shots), cols * 3):
            chunk = shots[part:part + cols * 3]
            rows = (len(chunk) + cols - 1) // cols
            sheet = Image.new('RGBA', (cols * (w * k + 8) + 8, rows * (h * k + 8) + 8), (64, 64, 72, 255))
            for i, (name, img) in enumerate(chunk):
                big = img.resize((w * k, h * k), Image.NEAREST) if k > 1 else img
                sheet.alpha_composite(big, (8 + (i % cols) * (w * k + 8), 8 + (i // cols) * (h * k + 8)))
            sheet.convert('RGB').save(OUT / f'overview-{board}-{part // (cols * 3) + 1}.png')
        print(board, len(shots), '枚')


if __name__ == '__main__':
    main()
