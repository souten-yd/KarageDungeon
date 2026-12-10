// 帯（内蔵 RAM の小さな RGB565 の枠）へ描く部品。画面の座標で呼び、帯に掛かる分だけが描かれる。
// CoreS3 は PSRAM のスプライトが遅いので、画面を横長の帯に分けて「描く → 送る」をくり返す（docs/UI_DESIGN.md 9 章）。StopWatch も同じ道。
// 純粋な C++（M5GFX に依らない）。色は RGB565（uint16_t そのまま）。絵の透明は 0xF81F。
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "KdFont.h"

namespace kdui {

struct Image {
  int w = 0, h = 0, frames = 0;
  const uint16_t* pixels = nullptr;
  bool ok() const { return pixels != nullptr; }
};

constexpr uint16_t rgb(int r, int g, int b) { return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)); }
constexpr uint16_t kKey = 0xF81F;
inline uint16_t mix(uint16_t a, uint16_t b, int t) {   // a から b へ t/256
  int ar = a >> 11, ag = (a >> 5) & 63, ab = a & 31, br = b >> 11, bg = (b >> 5) & 63, bb = b & 31;
  return (uint16_t)(((ar + (br - ar) * t / 256) << 11) | ((ag + (bg - ag) * t / 256) << 5) | (ab + (bb - ab) * t / 256));
}

enum Align : uint8_t { L, C, R };
enum Tint : uint8_t { TintNone, TintWhite, TintDark, TintDim };

struct Font { const kdfont::Face* f; int scale; bool bold; int h() const { return f->h * scale; } };

inline uint32_t utf8Next(const char*& p) {
  uint8_t b = (uint8_t)*p;
  if (!b) return 0;
  uint32_t cp; int n;
  if (b < 0x80) { cp = b; n = 1; } else if (b < 0xE0) { cp = b & 31; n = 2; } else if (b < 0xF0) { cp = b & 15; n = 3; } else { cp = b & 7; n = 4; }
  p++;
  for (int k = 1; k < n && *p; k++, p++) cp = (cp << 6) | ((uint8_t)*p & 63);
  return cp;
}
inline int glyphIndex(const kdfont::Face* f, uint32_t cp) {
  int lo = 0, hi = f->count - 1;
  while (lo <= hi) { int m = (lo + hi) / 2; if (f->index[m] == cp) return m; if (f->index[m] < cp) lo = m + 1; else hi = m - 1; }
  return -1;
}
inline int advance(const Font& ft, uint32_t cp) { return (cp < 0x100 ? ft.f->half : ft.f->w) * ft.scale; }
inline int textWidth(const Font& ft, const char* s) { int w = 0; while (uint32_t cp = utf8Next(s)) w += advance(ft, cp); return w; }

class Canvas {
 public:
  uint16_t* buf = nullptr;
  int bx = 0, by = 0, bw = 0, bh = 0;   // 帯の四角（画面の座標）。bw = 0 なら何も描かない（押せる所の登録だけの回）
  int cx0 = 0, cy0 = 0, cx1 = 0, cy1 = 0;   // 切り抜き（画面の座標・帯の内側）

  void begin(uint16_t* b, int x, int y, int w, int h) { buf = b; bx = x; by = y; bw = w; bh = h; noClip(); }
  void none() { buf = nullptr; bw = bh = 0; noClip(); }
  bool live() const { return bw > 0; }
  void noClip() { cx0 = bx; cy0 = by; cx1 = bx + bw; cy1 = by + bh; }
  void clip(int x, int y, int w, int h) {
    cx0 = x < bx ? bx : x; cy0 = y < by ? by : y;
    cx1 = x + w > bx + bw ? bx + bw : x + w; cy1 = y + h > by + bh ? by + bh : y + h;
    if (cx1 < cx0) cx1 = cx0;
    if (cy1 < cy0) cy1 = cy0;
  }
  inline uint16_t* at(int x, int y) { return buf + (size_t)(y - by) * bw + (x - bx); }
  inline void px(int x, int y, uint16_t c) { if (x >= cx0 && x < cx1 && y >= cy0 && y < cy1) *at(x, y) = c; }

  void fill(int x, int y, int w, int h, uint16_t c) {
    int x0 = x < cx0 ? cx0 : x, y0 = y < cy0 ? cy0 : y, x1 = x + w > cx1 ? cx1 : x + w, y1 = y + h > cy1 ? cy1 : y + h;
    for (int j = y0; j < y1; j++) { uint16_t* p = at(x0, j); for (int i = x0; i < x1; i++) *p++ = c; }
  }
  void blend(int x, int y, int w, int h, uint16_t c, int t) {
    int x0 = x < cx0 ? cx0 : x, y0 = y < cy0 ? cy0 : y, x1 = x + w > cx1 ? cx1 : x + w, y1 = y + h > cy1 ? cy1 : y + h;
    for (int j = y0; j < y1; j++) { uint16_t* p = at(x0, j); for (int i = x0; i < x1; i++, p++) *p = mix(*p, c, t); }
  }
  void frame(int x, int y, int w, int h, uint16_t c, int t = 1) {
    fill(x, y, w, t, c); fill(x, y + h - t, w, t, c); fill(x, y + t, t, h - 2 * t, c); fill(x + w - t, y + t, t, h - 2 * t, c);
  }
  // 絵（透明色を抜く）。flip = 左右反転。tint = 白い影・暗い影・薄暗く
  void image(const Image& im, int frame, int x, int y, bool flip = false, Tint tint = TintNone) {
    if (!im.ok() || !live()) return;
    if (frame >= im.frames) frame = im.frames - 1;
    const uint16_t* src = im.pixels + (size_t)im.w * im.h * frame;
    int y0 = y < cy0 ? cy0 : y, y1 = y + im.h > cy1 ? cy1 : y + im.h, x0 = x < cx0 ? cx0 : x, x1 = x + im.w > cx1 ? cx1 : x + im.w;
    for (int j = y0; j < y1; j++) {
      const uint16_t* row = src + (size_t)(j - y) * im.w;
      uint16_t* p = at(x0, j);
      for (int i = x0; i < x1; i++, p++) {
        uint16_t v = row[flip ? im.w - 1 - (i - x) : i - x];
        if (v == kKey) continue;
        *p = tint == TintNone ? v : tint == TintWhite ? 0xFFFF : tint == TintDark ? mix(v, rgb(20, 30, 60), 190) : mix(v, 0, 150);
      }
    }
  }
  // 絵を整数倍に拡大して置く（最近傍）
  void imageScaled(const Image& im, int frame, int x, int y, int k) {
    if (!im.ok() || !live()) return;
    if (k <= 1) { image(im, frame, x, y); return; }
    const uint16_t* src = im.pixels + (size_t)im.w * im.h * (frame < im.frames ? frame : im.frames - 1);
    int y0 = y < cy0 ? cy0 : y, y1 = y + im.h * k > cy1 ? cy1 : y + im.h * k, x0 = x < cx0 ? cx0 : x, x1 = x + im.w * k > cx1 ? cx1 : x + im.w * k;
    for (int j = y0; j < y1; j++) {
      const uint16_t* row = src + (size_t)((j - y) / k) * im.w;
      uint16_t* p = at(x0, j);
      for (int i = x0; i < x1; i++, p++) { uint16_t v = row[(i - x) / k]; if (v != kKey) *p = v; }
    }
  }
  // 画面と同じ大きさの背景（左上が画面の原点）を帯へ写し、黒へ dark/256 だけ寄せる。swapped = 画素のバイト順が逆（LGFX_Sprite の枠）
  void background(const uint16_t* px_, int w, int h, int dark, bool swapped) {
    if (!px_ || !live()) return;
    for (int j = cy0; j < cy1 && j < h; j++) {
      const uint16_t* row = px_ + (size_t)j * w; uint16_t* p = at(cx0, j);
      for (int i = cx0; i < cx1 && i < w; i++, p++) { uint16_t v = row[i]; if (swapped) v = (uint16_t)((v << 8) | (v >> 8)); *p = dark ? mix(v, rgb(5, 5, 10), dark) : v; }
    }
  }
  int text(const Font& ft, int x, int y, const char* s, uint16_t c, Align al = L) {
    int w = textWidth(ft, s);
    if (al == C) x -= w / 2; else if (al == R) x -= w;
    if (!live() || y >= cy1 || y + ft.h() <= cy0) return w;
    const kdfont::Face* f = ft.f; const int bs = (f->w + 7) >> 3, k = ft.scale;
    while (uint32_t cp = utf8Next(s)) {
      int adv = advance(ft, cp);
      if (x + adv > cx0 && x < cx1) {
        int gi = glyphIndex(f, cp);
        if (gi >= 0) {
          const uint8_t* g = f->bits + (size_t)gi * f->h * bs;
          int gw = cp < 0x100 ? f->half : f->w;
          for (int r = 0; r < f->h; r++) {
            int yy = y + r * k;
            if (yy >= cy1 || yy + k <= cy0) continue;
            const uint8_t* row = g + r * bs;
            for (int q = 0; q < gw; q++) {
              if (!(row[q >> 3] & (0x80 >> (q & 7)))) continue;
              fill(x + q * k, yy, k + (ft.bold ? 1 : 0), k, c);
            }
          }
        } else frame(x + 1, y + 1, adv - 2, ft.h() - 2, c);
      }
      x += adv;
    }
    return w;
  }
  // 黒いふちつき（ダメージの数字・背景の上の字）
  int textOutlined(const Font& ft, int x, int y, const char* s, uint16_t c, Align al = L, uint16_t edge = 0) {
    if (live()) for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) if (dx || dy) text(ft, x + dx * ft.scale, y + dy * ft.scale, s, edge, al);
    return text(ft, x, y, s, c, al);
  }
  // 塗った丸・輪。t = 輪の太さ（0 なら塗る）
  void disc(int cx, int cy, int r, uint16_t c, int alpha = 256) {
    int y0 = cy - r < cy0 ? cy0 : cy - r, y1 = cy + r + 1 > cy1 ? cy1 : cy + r + 1;
    for (int j = y0; j < y1; j++) {
      int dy = j - cy, hw = (int)sqrtf((float)(r * r - dy * dy));
      if (alpha >= 256) fill(cx - hw, j, 2 * hw + 1, 1, c); else blend(cx - hw, j, 2 * hw + 1, 1, c, alpha);
    }
  }
  void circle(int cx, int cy, int r, int t, uint16_t c) {
    int y0 = cy - r < cy0 ? cy0 : cy - r, y1 = cy + r + 1 > cy1 ? cy1 : cy + r + 1, ri = r - t;
    for (int j = y0; j < y1; j++) {
      int dy = j - cy, hw = (int)sqrtf((float)(r * r - dy * dy));
      int hi = (dy > -ri && dy < ri) ? (int)sqrtf((float)(ri * ri - dy * dy)) : -1;
      if (hi < 0) fill(cx - hw, j, 2 * hw + 1, 1, c);
      else { fill(cx - hw, j, hw - hi, 1, c); fill(cx + hi + 1, j, hw - hi, 1, c); }
    }
  }
  // 輪の一部（半径 r0〜r1・角度 a0〜a1 度。0 = 右、時計回り）
  void arc(int cx, int cy, int r0, int r1, float a0, float a1, uint16_t c) {
    if (!live() || a1 <= a0) return;
    int y0 = cy - r1 < cy0 ? cy0 : cy - r1, y1 = cy + r1 + 1 > cy1 ? cy1 : cy + r1 + 1;
    for (int j = y0; j < y1; j++) {
      int dy = j - cy, hw = (int)sqrtf((float)(r1 * r1 - dy * dy));
      int hi = (dy > -r0 && dy < r0) ? (int)sqrtf((float)(r0 * r0 - dy * dy)) : -1;
      for (int side = 0; side < 2; side++) {
        int xa = side ? cx + (hi < 0 ? 0 : hi + 1) : cx - hw, xb = side ? cx + hw + 1 : cx - (hi < 0 ? 0 : hi);
        for (int i = xa < cx0 ? cx0 : xa; i < xb && i < cx1; i++) {
          float a = atan2f((float)dy, (float)(i - cx)) * 57.29578f;
          if (a < 0) a += 360;
          if ((a >= a0 && a <= a1) || (a + 360 >= a0 && a + 360 <= a1)) *at(i, j) = c;
        }
      }
    }
  }
  // 角の丸い板（r = 角の半径）。edge の太さ t
  void roundRect(int x, int y, int w, int h, int r, uint16_t fillc, uint16_t edge, int t = 2) {
    if (!live() || y >= cy1 || y + h <= cy0) return;
    if (r * 2 > h) r = h / 2;
    if (r * 2 > w) r = w / 2;
    for (int j = (y < cy0 ? cy0 : y); j < y + h && j < cy1; j++) {
      int d = j - y < r ? r - (j - y) : (j - y >= h - r ? (j - y) - (h - r - 1) : 0);
      int in = d ? r - (int)sqrtf((float)(r * r - d * d)) : 0;
      fill(x + in, j, w - 2 * in, 1, edge);
      int jj = j - y;
      if (jj >= t && jj < h - t) {
        int d2 = jj < r ? r - jj : (jj >= h - r ? jj - (h - r - 1) : 0), ri = r - t;
        int in2 = d2 && ri > 0 && d2 <= ri ? r - (int)sqrtf((float)(ri * ri - d2 * d2)) : (d2 ? r : t);
        if (in2 < t) in2 = t;
        fill(x + in2, j, w - 2 * in2, 1, fillc);
      }
    }
  }
  // 三角（向き: 0 右 1 下 2 左 3 上）。中心 (cx, cy)・大きさ s
  void tri(int cx, int cy, int s, int dir, uint16_t c) {
    for (int i = 0; i <= s; i++) {
      int hw = s - i;
      switch (dir) {
        case 0: fill(cx - s / 2 + i, cy - hw, 1, 2 * hw + 1, c); break;
        case 2: fill(cx + s / 2 - i, cy - hw, 1, 2 * hw + 1, c); break;
        case 1: fill(cx - hw, cy - s / 2 + i, 2 * hw + 1, 1, c); break;
        default: fill(cx - hw, cy + s / 2 - i, 2 * hw + 1, 1, c); break;
      }
    }
  }
  // 8 方向の矢じり（DIRS の番号）。斜めは小さな四角の段々
  void arrow8(int cx, int cy, int s, int dir8, uint16_t c) {
    static const int dx[8] = {1, 1, 0, -1, -1, -1, 0, 1}, dy[8] = {0, 1, 1, 1, 0, -1, -1, -1};
    if (!(dir8 & 1)) { tri(cx, cy, s, dir8 / 2, c); return; }
    int tx = cx + dx[dir8] * s / 2, ty = cy + dy[dir8] * s / 2;   // 先の角
    for (int r = 0; r <= s; r++) { int len = s - r + 1; fill(dx[dir8] > 0 ? tx - len + 1 : tx, ty - dy[dir8] * r, len, 1, c); }
  }
  void line(int x0, int y0, int x1, int y1, uint16_t c) {
    int dx = abs(x1 - x0), dy = -abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, e = dx + dy;
    for (;;) { px(x0, y0, c); if (x0 == x1 && y0 == y1) break; int e2 = 2 * e; if (e2 >= dy) { e += dy; x0 += sx; } if (e2 <= dx) { e += dx; y0 += sy; } }
  }
};

}  // namespace kdui
