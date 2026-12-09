#!/usr/bin/env python3
"""out/sim/<機種>/*.png を一覧（out/sim/sheet-<機種>-N.png）に並べる。見本（docs/ui-mock）と見比べるため。"""
import pathlib
from PIL import Image

ROOT = pathlib.Path(__file__).resolve().parent.parent.parent
for board, cols, k in (('cores3', 4, 2), ('stopwatch', 3, 1)):
    files = sorted((ROOT / 'out/sim' / board).glob('*.png'))
    for part in range(0, len(files), cols * 3):
        chunk = files[part:part + cols * 3]
        ims = [Image.open(f).convert('RGBA') for f in chunk]
        w, h = ims[0].size
        rows = (len(ims) + cols - 1) // cols
        sheet = Image.new('RGBA', (cols * (w * k + 8) + 8, rows * (h * k + 8) + 8), (64, 64, 72, 255))
        for i, im in enumerate(ims):
            if k > 1:
                im = im.resize((w * k, h * k), Image.NEAREST)
            sheet.alpha_composite(im, (8 + (i % cols) * (w * k + 8), 8 + (i // cols) * (h * k + 8)))
        sheet.convert('RGB').save(ROOT / 'out/sim' / f'sheet-{board}-{part // (cols * 3) + 1}.png')
