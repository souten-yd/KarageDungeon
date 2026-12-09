// 素材の口。shim の launcher::assets（SD → ストリーミング → 本体）の上で、manifest（大きさ・CRC32）の照合と PSRAM の LRU キャッシュを持つ。
// どの道から来たかは意識しない。照合に落ちた・読めないときは、本体に埋め込んだ素材（kdgen）へ直に落ちる（あれば）。無ければ null / false を返す。
// 別のタスク（BGM のストリーミング）と同時に呼べるよう、shim への呼び出しは 1 本の mutex で順に通す（HTTP の取得の間、もう一方は待つ）。
// 画面側の使い方: const kd::KdsInfo* だけ持たず、画像は loadImage() が返す Image を持つ（pin = true なら捨てられない）。
#pragma once
#include <Arduino.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <map>
#include <string>
#include <vector>
#include "Board.h"
#include "builtin_assets.h"
#include "../shim/launcher_assets.h"
#include "pure/Formats.h"
#include "pure/Kds2.h"

namespace kdev {

struct Image {
  int w = 0, h = 0, frames = 0;
  const uint16_t *pixels = nullptr;   // RGB565（リトルエンディアン＝ uint16 そのまま）。透明は kd::kKdsKey。frames は縦に並ぶ（1 コマ = w*h）
  bool ok() const { return pixels != nullptr; }
  const uint16_t *frame(int i) const { return pixels + (size_t)w * h * (i < frames ? i : frames - 1); }
};

// 木の中の 1 段（tools/assets/build.py の PREFIX と同じ）。画面・音は論理パス（"img/cores3/hero.kds"）で呼び、ここで足す
constexpr const char *kRoot = "kd/";

class Assets {
 public:
  struct Rec { uint32_t size = 0, crc = 0; };
  // 統計（診断・画面に出す）
  uint32_t reads = 0, crcErrors = 0, builtinFallbacks = 0, misses = 0;

  void begin() {
    io_ = xSemaphoreCreateMutex();
    static launcher::assets::Builtin tbl[kdgen::kCount];
    for (size_t i = 0; i < kdgen::kCount; i++) tbl[i] = {kdgen::kEntries[i].path, kdgen::kEntries[i].data, kdgen::kEntries[i].size};
    launcher::assets::begin("karaage", tbl, kdgen::kCount);
    loadManifest();
  }

  size_t manifestCount() const { return manifest_.size(); }
  bool manifestOk() const { return !manifest_.empty(); }
  const Rec *rec(const char *path) const { auto it = manifest_.find(path); return it == manifest_.end() ? nullptr : &it->second; }
  // 最後に成功した道: 0=SD 1=ストリーミング 2=本体、-1=まだ無い
  int lastRoute() const { return launcher::assets::lastRoute(); }

  static String imagePath(const char *name) { return String("img/") + board::kName + "/" + name + ".kds"; }

  // 大きさの分だけ読む（部分読み。BGM のストリーミング用）。manifest の照合はしない（全体を読まないため）
  static String full(const char *path) { return String(kRoot) + path; }

  bool readRange(const char *path, uint32_t off, void *out, size_t n) {
    Lock l(io_);
    return launcher::assets::read(full(path).c_str(), off, out, n);
  }

  // 全体を読んで manifest で照合し、PSRAM に置く（呼び出し側が heap_caps_free で解放する）。照合に落ちたら本体の素材へ落ちる。失敗は null
  uint8_t *readAll(const char *path, uint32_t &size) {
    const Rec *r = rec(path);
    uint32_t n = 0;
    bool got = false;
    {
      Lock l(io_);
      got = launcher::assets::size(full(path).c_str(), n);
    }
    uint8_t *buf = nullptr;
    if (got && n && (!r || r->size == n)) {
      buf = (uint8_t *)heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
      if (buf) {
        Lock l(io_);
        got = launcher::assets::read(full(path).c_str(), 0, buf, n);
      }
    } else got = false;
    reads++;
    if (buf && got && (!r || kd::crc32(buf, n) == r->crc)) { size = n; return buf; }
    if (buf) { heap_caps_free(buf); if (got) crcErrors++; }
    // 本体へ落ちる
    for (size_t i = 0; i < kdgen::kCount; i++) {
      if (full(path) != kdgen::kEntries[i].path) continue;
      const auto &e = kdgen::kEntries[i];
      uint8_t *b = (uint8_t *)heap_caps_malloc(e.size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
      if (!b) return nullptr;
      memcpy(b, e.data, e.size);
      builtinFallbacks++;
      size = e.size;
      return b;
    }
    misses++;
    return nullptr;
  }

  // キャッシュ付き（LRU・budget を超えたら pin していない古い物から捨てる）。返した pointer は、pin しない限り次の get で消えうる
  const uint8_t *get(const char *path, uint32_t &size, bool pin = false) {
    std::string key(path);
    auto it = cache_.find(key);
    if (it != cache_.end()) { it->second.used = ++tick_; if (pin) it->second.pinned = true; size = it->second.size; return it->second.data; }
    uint32_t n = 0;
    uint8_t *d = readAll(path, n);
    if (!d) return nullptr;
    if (kd::isKds2(d, n)) {   // 圧縮した絵（KDS2）は、ここで KDS1 の形（RGB565）へ戻して持つ。圧縮した方は捨てる（ui は今までどおり Image を受け取る）
      size_t need = kd::kds2DecodedSize(d, n);
      uint8_t *o = need ? (uint8_t *)heap_caps_malloc(need, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) : nullptr;
      bool ok = o && kd::kds2Decode(d, n, o, need);
      heap_caps_free(d);
      if (!ok) { if (o) heap_caps_free(o); return nullptr; }
      d = o; n = (uint32_t)need;
    }
    evictFor(n);
    cache_[key] = {d, n, ++tick_, pin};
    cachedBytes_ += n;
    size = n;
    return d;
  }

  Image loadImage(const char *name, bool pin = true) {
    Image im;
    String p = imagePath(name);
    uint32_t n = 0;
    const uint8_t *d = get(p.c_str(), n, pin);
    kd::KdsInfo k;
    if (!d || !kd::parseKds(d, n, k)) return im;
    im.w = k.w; im.h = k.h; im.frames = k.frames; im.pixels = (const uint16_t *)k.pixels;   // 12 バイトの見出しの次は 2 バイト境界
    return im;
  }

  // 背景（JPEG・img/<機種>/bg_*.jpg）。返す pointer は get() と同じ扱い（pin しなければ次の get で消えうる。描いたら捨ててよい）
  static String backgroundPath(const char *name) { return String("img/") + board::kName + "/" + name + ".jpg"; }
  const uint8_t *loadBackground(const char *name, uint32_t &size, bool pin = false) { return get(backgroundPath(name).c_str(), size, pin); }

  size_t cachedBytes() const { return cachedBytes_; }
  void setBudget(size_t bytes) { budget_ = bytes; }

 private:
  struct Cached { uint8_t *data; uint32_t size; uint32_t used; bool pinned; };
  struct Lock {
    SemaphoreHandle_t m;
    explicit Lock(SemaphoreHandle_t mm) : m(mm) { if (m) xSemaphoreTake(m, portMAX_DELAY); }
    ~Lock() { if (m) xSemaphoreGive(m); }
  };

  void evictFor(uint32_t need) {
    while (cachedBytes_ + need > budget_) {
      auto victim = cache_.end();
      for (auto it = cache_.begin(); it != cache_.end(); ++it)
        if (!it->second.pinned && (victim == cache_.end() || it->second.used < victim->second.used)) victim = it;
      if (victim == cache_.end()) return;   // 全部 pin: 予算を超えて持つ
      cachedBytes_ -= victim->second.size;
      heap_caps_free(victim->second.data);
      cache_.erase(victim);
    }
  }

  void loadManifest() {
    // manifest.txt は 1 行 "<size> <crc32 hex> <path>"。manifest 自体の照合は無い（本体の物は信頼する・行の形が壊れた行は捨てる）
    uint32_t n = 0;
    uint8_t *d = nullptr;
    {
      Lock l(io_);
      if (!launcher::assets::size("kd/manifest.txt", n) || n == 0 || n > 256 * 1024) return;
      d = (uint8_t *)heap_caps_malloc(n + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
      if (!d || !launcher::assets::read("kd/manifest.txt", 0, d, n)) { if (d) heap_caps_free(d); return; }
    }
    d[n] = 0;
    char *p = (char *)d;
    while (*p) {
      char *eol = strchr(p, '\n');
      if (eol) *eol = 0;
      unsigned long sz = 0, crc = 0;
      int off = 0;
      if (sscanf(p, "%lu %lx %n", &sz, &crc, &off) == 2 && off > 0 && p[off]) {
        Rec r; r.size = (uint32_t)sz; r.crc = (uint32_t)crc;
        manifest_[std::string(p + off)] = r;
      }
      if (!eol) break;
      p = eol + 1;
    }
    heap_caps_free(d);
  }

  SemaphoreHandle_t io_ = nullptr;
  std::map<std::string, Rec> manifest_;
  std::map<std::string, Cached> cache_;
  size_t cachedBytes_ = 0, budget_ = 3 * 1024 * 1024;
  uint32_t tick_ = 0;
};

}  // namespace kdev
