#!/usr/bin/env python3
"""ゲームが使う字だけの小さなフォント（ui/KdFont.h）を作る。

  M5GFX_SRC=<…/M5GFX/src> python3 tools/font/make_font.py

- 字の集め先: core/*.cpp・core/*.h・ui/*.h・ui/*.cpp の中の全部の字（ASCII の 0x20〜0x7E は必ず入れる）。
- 字形: M5GFX の efont（efontJA_12・16・24）を host で動かして取り出す（tools/mock/fontdump.cpp）。
- 形: M5GFX の lgfx::BDFfont（コードの昇順の表＋固定の大きさのビット列）。M5GFX の setFont でも、ui/Canvas.h でも描ける。
  0x100 未満は半角（幅 = 高さ/2）、それ以外は全角。efont で半角の記号（…・矢印など）は全角の枠の中央へ寄せる。
- efont に無い字は □ になるので、無い字があれば一覧を出して失敗する（文言を直すか、絵で出す）。
"""
import pathlib, sys

ROOT = pathlib.Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / 'tools/mock'))
import kdfont  # noqa: E402

SIZES = [('efont12', 12), ('efont16', 16), ('efont24', 24)]


def main():
    text = ''
    for pat in ('core/*.cpp', 'core/*.h', 'ui/*.h', 'ui/*.cpp'):
        for p in sorted(ROOT.glob(pat)):
            if p.name != 'KdFont.h':
                text += p.read_text(encoding='utf-8')
    chars = sorted(set(c for c in text if 0x7f < ord(c) < 0x10000) | set(chr(c) for c in range(0x20, 0x7f)))
    fonts = kdfont.load(''.join(chars) + (ROOT / 'tools/mock/data.py').read_text(encoding='utf-8'))
    missing = [c for c in chars if fonts['efont16'].glyphs.get(c, (0, None))[1] is None]
    if missing:
        print('efont に無い字（文言を直す）:', ''.join(missing)); sys.exit(1)
    out = ['// tools/font/make_font.py が書く。手で直さない。',
           '// ゲームが使う字だけのフォント（%d 字）。字形の元は M5GFX に入っている efont（Electronic Font Open Laboratory /efont/ のビットマップ）。' % len(chars),
           '#pragma once', '#include <stdint.h>', 'namespace kdfont {',
           'struct Face { const uint8_t* bits; const uint16_t* index; uint16_t count; uint8_t w, half, h; };',
           'static const uint16_t kIndex[%d] = {' % len(chars)]
    for i in range(0, len(chars), 16):
        out.append('  ' + ','.join('0x%04X' % ord(c) for c in chars[i:i + 16]) + ',')
    out.append('};')
    total = 0
    for name, h in SIZES:
        g = fonts[name].glyphs; bs = (h + 7) // 8
        out.append('static const uint8_t kBits%d[] = {' % h)
        for c in chars:
            adv, rows = g[c]
            want = h // 2 if ord(c) < 0x100 else h
            shift = (want - adv) // 2 if adv < want else 0
            b = bytearray()
            for r in rows:
                v = (r >> shift) >> (32 - bs * 8)
                b += v.to_bytes(bs, 'big')
            out.append('  ' + ','.join(str(x) for x in b) + ',')
            total += len(b)
        out.append('};')
        out.append('static const Face kFace%d = {kBits%d, kIndex, %d, %d, %d, %d};' % (h, h, len(chars), h, h // 2, h))
    out.append('}  // namespace kdfont')
    (ROOT / 'ui/KdFont.h').write_text('\n'.join(out) + '\n', encoding='utf-8')
    print('%d 字・字形 %d KB' % (len(chars), total // 1024))


if __name__ == '__main__':
    main()
