#!/usr/bin/env python3
"""docs/summons-page の絵（img/sp_<id>.png の atlas）と、コマの表 sprites.js を assets/sprites/ の正本（stopwatch の大きさ）から作る。
  python3 tools/sprites/make_page.py
sprites.js: window.SPRITES = {<id>: {img, fw, fh, foot, frames: {"<動作>_<向き>_<番号>": [x, y, ms]}, counts: {動作: コマ数}}}"""
import json, pathlib, shutil
from PIL import Image

ROOT = pathlib.Path(__file__).resolve().parent.parent.parent
SRC = ROOT / 'assets' / 'sprites'
OUT = ROOT / 'docs' / 'summons-page'
IDS = ['hero', 'summon_ken', 'summon_ryu', 'summon_kame', 'summon_hotori', 'summon_kitsune']


def main():
    res = {}
    for i in IDS:
        d = SRC / i / 'stopwatch'
        js = json.load(open(d / f'{i}.json', encoding='utf-8'))
        fr = js['frames']
        items = list(fr.items()) if isinstance(fr, dict) else [(f['filename'], f) for f in fr]
        shutil.copy(d / f'{i}.png', OUT / 'img' / f'sp_{i}.png')
        im = Image.open(d / f'{i}.png').convert('RGBA')
        k0 = dict(items)['idle_s_0']['frame']
        c = im.crop((k0['x'], k0['y'], k0['x'] + k0['w'], k0['y'] + k0['h']))
        foot = c.getchannel('A').point(lambda a: 255 if a >= 96 else 0).getbbox()[3]
        frames, counts = {}, {}
        for name, v in items:
            f = v['frame']
            frames[name] = [f['x'], f['y'], v.get('duration', 100)]
            a = name.split('_')[0]
            counts[a] = max(counts.get(a, 0), int(name.rsplit('_', 1)[1]) + 1)
        res[i] = {'img': f'img/sp_{i}.png', 'fw': k0['w'], 'fh': k0['h'], 'foot': foot, 'frames': frames, 'counts': counts}
    (OUT / 'sprites.js').write_text('// 生成物（tools/sprites/make_page.py）。手で直さない\nwindow.SPRITES=' + json.dumps(res, separators=(',', ':')) + ';\n', encoding='utf-8')
    print('ok', {k: (v['fw'], v['fh'], v['foot']) for k, v in res.items()})


if __name__ == '__main__':
    main()
