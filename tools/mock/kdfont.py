"""機器と同じ字形（M5GFX の efont）で文字を描く。字形は fontdump（host で M5GFX を動かす）で取り出して .cache に置く。

M5GFX のソースの場所: 環境変数 M5GFX_SRC（…/M5GFX/src）。無ければリポジトリの .pio/libdeps/*/M5GFX/src を探す。
"""
import glob, os, pathlib, struct, subprocess, sys
from PIL import Image

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent
CACHE = HERE / '.cache'
GFX_SOURCES = ['lgfx/v1/lgfx_v1.cpp', 'lgfx/v1/LGFXBase.cpp', 'lgfx/v1/lgfx_fonts.cpp', 'lgfx/v1/lgfx_v1_platforms.cpp', 'lgfx/v1/lgfx_v1_panel.cpp',
               'lgfx/v1/lgfx_v1_touch.cpp', 'lgfx/Fonts/efont/lgfx_efont_ja.c', 'lgfx/Fonts/efont/lgfx_efont_cn.c', 'lgfx/Fonts/efont/lgfx_efont_kr.c',
               'lgfx/Fonts/efont/lgfx_efont_tw.c', 'lgfx/Fonts/IPA/lgfx_font_japan.c', 'lgfx/utility/lgfx_miniz.c', 'lgfx/utility/lgfx_pngle.c',
               'lgfx/utility/lgfx_qoi.c', 'lgfx/utility/lgfx_qrcode.c', 'lgfx/utility/lgfx_tjpgd.c']


def gfx_src():
    env = os.environ.get('M5GFX_SRC')
    if env and pathlib.Path(env, 'lgfx').is_dir():
        return pathlib.Path(env)
    for p in sorted(glob.glob(str(ROOT / '.pio/libdeps/*/M5GFX/src'))):
        return pathlib.Path(p)
    sys.exit('M5GFX のソースが無い。M5GFX_SRC=<…/M5GFX/src> を渡すか、先に pio run を 1 回通す')


def build():
    exe = CACHE / 'fontdump'
    if exe.exists() and exe.stat().st_mtime > (HERE / 'fontdump.cpp').stat().st_mtime:
        return exe
    CACHE.mkdir(exist_ok=True)
    gfx = gfx_src()
    lib = CACHE / 'libgfx.a'
    if not lib.exists():
        objs, jobs = [], []
        for s in GFX_SOURCES:
            o = CACHE / (s.replace('/', '_') + '.o')
            cc = ['g++', '-std=gnu++17'] if s.endswith('.cpp') else ['gcc']
            jobs.append(subprocess.Popen(cc + ['-O2', '-w', '-DLGFX_LINUX_FB', f'-I{gfx}', '-c', str(gfx / s), '-o', str(o)]))
            objs.append(str(o))
        if any(j.wait() for j in jobs):
            sys.exit('M5GFX のビルドに失敗')
        subprocess.run(['ar', 'rcs', str(lib)] + objs, check=True)
        for o in objs:
            os.remove(o)
    subprocess.run(['g++', '-std=gnu++17', '-O2', '-w', '-DLGFX_LINUX_FB', f'-I{gfx}', str(HERE / 'fontdump.cpp'), str(lib), '-Wl,--gc-sections', '-o', str(exe)], check=True)
    return exe


class Font:
    def __init__(self, name, h, glyphs, scale=1):
        self.name, self.h0, self.glyphs, self.scale = name, h, glyphs, scale
        self.h = h * scale
        self._mask = {}

    def scaled(self, k):
        return Font(self.name, self.h0, self.glyphs, self.scale * k)

    def width(self, s):
        return sum(self.glyphs.get(c, (self.h0, None))[0] for c in s) * self.scale

    def mask(self, c):
        if c not in self._mask:
            adv, rows = self.glyphs.get(c, (self.h0, None))
            w = max(adv, 1)
            m = Image.new('L', (32, self.h0), 0)
            if rows is None:   # 字形が無い字は □（機器でも同じ見え方）
                for x in range(1, self.h0 - 1):
                    m.putpixel((x, 1), 255); m.putpixel((x, self.h0 - 2), 255)
                for y in range(1, self.h0 - 1):
                    m.putpixel((1, y), 255); m.putpixel((self.h0 - 2, y), 255)
            else:
                px = m.load()
                for y, bits in enumerate(rows):
                    for x in range(32):
                        if bits & (1 << (31 - x)):
                            px[x, y] = 255
            if self.scale != 1:
                m = m.resize((32 * self.scale, self.h0 * self.scale), Image.NEAREST)
            self._mask[c] = (m, adv * self.scale)
        return self._mask[c]

    def draw(self, img, x, y, s, color, align='l', outline=None):
        """align: l/c/r（x の意味）。y は字の上端。outline を渡すと 1px のふち"""
        w = self.width(s)
        x = x - w // 2 if align == 'c' else x - w if align == 'r' else x
        if outline is not None:
            for dx, dy in ((-1, 0), (1, 0), (0, -1), (0, 1), (-1, -1), (1, -1), (-1, 1), (1, 1)):
                self._run(img, x + dx * self.scale, y + dy * self.scale, s, outline)
        self._run(img, x, y, s, color)
        return w

    def _run(self, img, x, y, s, color):
        for c in s:
            m, adv = self.mask(c)
            img.paste(color, (x, y), m)
            x += adv


def load(chars):
    """chars に入っている字の字形を取り出して、{名前: Font} を返す"""
    CACHE.mkdir(exist_ok=True)
    txt = CACHE / 'chars.txt'
    out = CACHE / 'glyphs.bin'
    body = ''.join(sorted(set(chars) | set(chr(c) for c in range(32, 127))))
    if not out.exists() or not txt.exists() or txt.read_text(encoding='utf-8') != body:
        txt.write_text(body, encoding='utf-8')
        subprocess.run([str(build()), str(txt), str(out)], check=True, stderr=subprocess.DEVNULL)
    d = out.read_bytes()
    n = struct.unpack_from('<H', d, 4)[0]
    o = 6
    fonts = {}
    for _ in range(n):
        name = d[o:o + 16].rstrip(b'\0').decode()
        h, cnt = struct.unpack_from('<HI', d, o + 16)
        o += 22
        g = {}
        for _ in range(cnt):
            cp, adv, has = struct.unpack_from('<IBB', d, o)
            rows = struct.unpack_from('<%dI' % h, d, o + 6)
            o += 6 + 4 * h
            g[chr(cp)] = (adv, rows if has else None)
        fonts[name] = Font(name, h, g)
    return fonts
