// M5GFX の字形をそのまま取り出す道具（host）。見本（tools/mock/render.py）が、機器と同じ字形で文字を描くために使う。
//   fontdump <文字の一覧.txt（UTF-8）> <出力.bin>
// 出力（リトルエンディアン）: "KDF1"・フォント数 u16、フォントごとに 名前（16 バイト・0 詰め）・高さ u16・字数 u32、
//   字ごとに コードポイント u32・送り幅 u8・有無 u8（0 = 字形が無い）・行ごとのビット（幅 ≤ 32・u32 × 高さ・左が上位）。
// 段 2 では、同じやり方で「ゲームが使う字だけ」の小さなフォントを作る（docs/UI_DESIGN.md 3 章）。
#include <lgfx/v1/LGFXBase.hpp>
#include <lgfx/v1/LGFX_Sprite.hpp>
#include <lgfx/v1/lgfx_fonts.hpp>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
using lgfx::LGFX_Sprite; using lgfx::FontMetrics; using lgfx::textdatum_t;
struct F { const char* name; const lgfx::IFont* font; int h; };
static void put(FILE* f, uint32_t v, int n) { for (int i = 0; i < n; i++) fputc((v >> (8 * i)) & 255, f); }
int main(int argc, char** argv) {
  if (argc < 3) { fprintf(stderr, "usage: fontdump chars.txt out.bin\n"); return 2; }
  std::vector<uint32_t> cps;
  { FILE* f = fopen(argv[1], "rb"); if (!f) return 1; std::string s; int c; while ((c = fgetc(f)) != EOF) s.push_back(char(c)); fclose(f);
    for (size_t i = 0; i < s.size();) { uint8_t b = s[i]; uint32_t cp; int n;
      if (b < 0x80) { cp = b; n = 1; } else if (b < 0xE0) { cp = b & 31; n = 2; } else if (b < 0xF0) { cp = b & 15; n = 3; } else { cp = b & 7; n = 4; }
      for (int k = 1; k < n && i + k < s.size(); k++) cp = (cp << 6) | (uint8_t(s[i + k]) & 63);
      i += n; if (cp >= 32) cps.push_back(cp); } }
  F list[] = { {"efont12", &lgfx::fonts::efontJA_12, 12}, {"efont12b", &lgfx::fonts::efontJA_12_b, 12}, {"efont16", &lgfx::fonts::efontJA_16, 16}, {"efont16b", &lgfx::fonts::efontJA_16_b, 16},
                {"efont24", &lgfx::fonts::efontJA_24, 24}, {"efont24b", &lgfx::fonts::efontJA_24_b, 24}, {"gothic12", &lgfx::fonts::lgfxJapanGothic_12, 12}, {"gothic16", &lgfx::fonts::lgfxJapanGothic_16, 16},
                {"gothic20", &lgfx::fonts::lgfxJapanGothic_20, 20}, {"gothic24", &lgfx::fonts::lgfxJapanGothic_24, 24} };
  FILE* o = fopen(argv[2], "wb"); if (!o) return 1;
  fwrite("KDF1", 1, 4, o); put(o, sizeof list / sizeof list[0], 2);
  LGFX_Sprite sp; sp.setColorDepth(8); sp.createSprite(40, 40);
  for (auto& f : list) {
    char name[16]{}; strncpy(name, f.name, 15); fwrite(name, 1, 16, o); put(o, f.h, 2); put(o, cps.size(), 4);
    sp.setFont(f.font); sp.setTextSize(1); sp.setTextDatum(textdatum_t::top_left); sp.setTextColor(0xFFFFFFu);
    int missing = 0;
    for (uint32_t cp : cps) {
      char u[5]{}; if (cp < 0x80) u[0] = char(cp); else if (cp < 0x800) { u[0] = char(0xC0 | (cp >> 6)); u[1] = char(0x80 | (cp & 63)); }
      else if (cp < 0x10000) { u[0] = char(0xE0 | (cp >> 12)); u[1] = char(0x80 | ((cp >> 6) & 63)); u[2] = char(0x80 | (cp & 63)); }
      else { u[0] = char(0xF0 | (cp >> 18)); u[1] = char(0x80 | ((cp >> 12) & 63)); u[2] = char(0x80 | ((cp >> 6) & 63)); u[3] = char(0x80 | (cp & 63)); }
      FontMetrics m{}; f.font->getDefaultMetric(&m); bool has = cp < 0x10000 && f.font->updateFontMetric(&m, uint16_t(cp));
      sp.fillScreen(0); int adv = has ? sp.textWidth(u) : f.h; if (adv > 32) adv = 32;
      if (has) sp.drawString(u, 0, 0); else missing++;
      put(o, cp, 4); fputc(adv, o); fputc(has ? 1 : 0, o);
      for (int y = 0; y < f.h; y++) { uint32_t bits = 0; for (int x = 0; x < 32; x++) if (sp.readPixelValue(x, y)) bits |= 1u << (31 - x); put(o, bits, 4); }
    }
    fprintf(stderr, "%s: %zu 字・字形なし %d\n", f.name, cps.size(), missing);
  }
  fclose(o); return 0;
}
