#!/usr/bin/env python3
"""5 ジョブの絵を SpriteKiln で描き直して、正本 assets/sprites/<job>/<board>/ へ置く（ビルドは SpriteKiln を要らない）。

  SPRITEKILN_PY=<SpriteKiln の venv の python> python3 tools/sprites/render_all.py [job|summon_<id> ...]
- 召喚獣（summon_ken など）: 体と同じ形の atlas。size は止まり（e 向き）の中身の長辺が SUMMON_PX になるように探す。大きな絵は無い。

- 体の絵: 右向き 5 方向（s,se,e,ne,n）× idle・walk・attack。atlas = <job>.png と <job>.json（Aseprite 形式）。
- 大きな絵（ジョブ選択）: s 向き・idle の 1 コマ。portrait.png（中身で切った 1 コマ。中身の長辺が sizes.json の portrait の px になる size を探して描く）。
- YAML の正本は tools/sprites/<job>.yaml。CPU だけ・外部取得なし。同じ YAML は同じ画素になる。
"""
import json, os, pathlib, shutil, subprocess, sys, tempfile
from PIL import Image

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent
OUT = ROOT / 'assets' / 'sprites'
JOBS = ['hero', 'paladin', 'mage', 'summoner', 'unjob']
BODY = {'cores3': 56, 'stopwatch': 76}          # フレームの一辺。体の高さは CoreS3 約 35px・StopWatch 約 47px
PORTRAIT = {'cores3': 64, 'stopwatch': 96}      # 中身の長辺（px）
DIRS = 's,se,e,ne,n'
SUMMONS = ['summon_ken', 'summon_ryu', 'summon_kame', 'summon_hotori', 'summon_kitsune']
SUMMON_PX = {'cores3': 28, 'stopwatch': 38}      # 召喚獣: 止まり（e 向き）の中身の長辺（sizes.json の summon）


def run(py, yaml, out, size, dirs, anims):
    cmd = [py, '-m', 'spritekiln', 'render', str(yaml), '-o', str(out), '--size', str(size), '--dirs', dirs, '--force']
    if anims:
        cmd += ['--anims', anims]
    r = subprocess.run(cmd, capture_output=True, text=True, cwd=str(out.parent))
    if r.returncode != 0:
        sys.exit('render failed: %s\n%s' % (yaml, r.stdout[-800:] + r.stderr[-800:]))
    return r.stdout


def bbox(png):
    im = Image.open(png).convert('RGBA')
    return im.getchannel('A').point(lambda a: 255 if a >= 96 else 0).getbbox()


def main():
    py = os.environ.get('SPRITEKILN_PY')
    if not py:
        sys.exit('環境変数 SPRITEKILN_PY（SpriteKiln の venv の python）を指す')
    jobs = sys.argv[1:] or JOBS + SUMMONS
    for job in jobs:
        yaml = HERE / f'{job}.yaml'
        for board in BODY:
            if job in SUMMONS:
                dst = OUT / job / board
                shutil.rmtree(dst, ignore_errors=True)
                dst.mkdir(parents=True)
                size = 48
                with tempfile.TemporaryDirectory() as t:
                    t = pathlib.Path(t)
                    for _ in range(3):
                        shutil.rmtree(t / 'o', ignore_errors=True)
                        run(py, yaml, t / 'o', size, 'e', 'idle')
                        d = json.load(open(t / 'o' / f'{job}.json')); fr = d['frames']
                        f0 = (list(fr.values())[0] if isinstance(fr, dict) else fr[0])['frame']
                        b = Image.open(t / 'o' / f'{job}.png').convert('RGBA').crop((f0['x'], f0['y'], f0['x'] + f0['w'], f0['y'] + f0['h'])).getchannel('A').point(lambda a: 255 if a >= 96 else 0).getbbox()
                        L = max(b[2] - b[0], b[3] - b[1])
                        if L == SUMMON_PX[board]:
                            break
                        size = max(16, round(size * SUMMON_PX[board] / L))
                    shutil.rmtree(t / 'o', ignore_errors=True)
                    run(py, yaml, t / 'o', size, DIRS, None)
                    shutil.copy(t / 'o' / f'{job}.png', dst / f'{job}.png')
                    shutil.copy(t / 'o' / f'{job}.json', dst / f'{job}.json')
                print(job, board, 'size', size, 'long side', L)
                continue
            dst = OUT / job / board
            shutil.rmtree(dst, ignore_errors=True)
            dst.mkdir(parents=True)
            with tempfile.TemporaryDirectory() as t:
                t = pathlib.Path(t)
                run(py, yaml, t / 'o', BODY[board], DIRS, None)
                shutil.copy(t / 'o' / f'{job}.png', dst / f'{job}.png')
                shutil.copy(t / 'o' / f'{job}.json', dst / f'{job}.json')
                # 大きな絵: 長辺が目標に合う size を 2 回で探す
                size = round(BODY[board] * PORTRAIT[board] / 35 / (1 if board == 'cores3' else 1.34))
                for _ in range(2):
                    shutil.rmtree(t / 'p', ignore_errors=True)
                    run(py, yaml, t / 'p', size, 's', 'idle')
                    d = json.load(open(t / 'p' / f'{job}.json'))
                    fr = d['frames']
                    f0 = (list(fr.values())[0] if isinstance(fr, dict) else fr[0])['frame']
                    im = Image.open(t / 'p' / f'{job}.png').convert('RGBA').crop((f0['x'], f0['y'], f0['x'] + f0['w'], f0['y'] + f0['h']))
                    b = im.getchannel('A').point(lambda a: 255 if a >= 96 else 0).getbbox()
                    L = max(b[2] - b[0], b[3] - b[1])
                    if L == PORTRAIT[board]:
                        break
                    size = max(16, round(size * PORTRAIT[board] / L))
                im.crop(b).save(dst / 'portrait.png')
                print(job, board, 'body size', BODY[board], 'portrait size', size, 'long side', L)


if __name__ == '__main__':
    main()
