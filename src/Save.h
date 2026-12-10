// 保存（NVS の名前空間 "karaage"）。ゲームの保存は 1 つの blob（キー "save"）で 2KB 以下: [u32 CRC32][中身]。中身は 2040 バイトまで。
// 書くたびに、前の有効な保存を "savebak" へ写す（書き込み中の電源断・壊れた保存から 1 つ前へ戻る）。設定（音量など）は別のキー "set"。
// 中身の形（core の直列化）には立ち入らない。版の番号は中身の先頭に core が置く。
#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include "Audio.h"
#include "pure/Formats.h"

namespace kdev {

class Save {
 public:
  static constexpr size_t kMax = 2040;
  bool recovered = false;   // 直近の load が 1 つ前（bak）から読んだ
  bool writeFailed = false;

  bool open() { return opened_ || (opened_ = p_.begin("karaage", false)); }

  // 保存を読む。無い・壊れている → bak → 無ければ 0。戻りは中身の長さ
  size_t load(void *buf, size_t cap) {
    recovered = false;
    if (!open()) return 0;
    size_t n = read("save", buf, cap);
    if (n) return n;
    n = read("savebak", buf, cap);
    recovered = n != 0;
    return n;
  }
  bool store(const void *data, size_t len) {
    writeFailed = true;
    if (!open() || len == 0 || len > kMax) return false;
    uint8_t cur[4 + kMax];
    size_t have = p_.getBytesLength("save");
    if (have >= 5 && have <= sizeof cur && p_.getBytes("save", cur, have) == have && valid(cur, have)) {
      if (p_.putBytes("savebak", cur, have) != have) return false;
    }
    uint8_t out[4 + kMax];
    uint32_t crc = kd::crc32(data, len);
    memcpy(out, &crc, 4);   // リトルエンディアンの機種（ESP32）
    memcpy(out + 4, data, len);
    writeFailed = p_.putBytes("save", out, 4 + len) != 4 + len;
    return !writeFailed;
  }
  void erase() { if (open()) { p_.remove("save"); p_.remove("savebak"); } }

  AudioSettings loadSettings() {
    AudioSettings s;
    uint8_t b[3];
    if (open() && p_.getBytesLength("set") == sizeof b && p_.getBytes("set", b, sizeof b) == sizeof b) {
      s.bgm = b[0] > 10 ? 6 : b[0];
      s.sfx = b[1] > 10 ? 6 : b[1];
      s.mute = b[2] != 0;
    }
    return s;
  }
  void storeSettings(const AudioSettings &s) {
    uint8_t b[3] = {s.bgm, s.sfx, (uint8_t)(s.mute ? 1 : 0)};
    uint8_t old[3];
    if (open() && !(p_.getBytesLength("set") == 3 && p_.getBytes("set", old, 3) == 3 && memcmp(old, b, 3) == 0)) p_.putBytes("set", b, sizeof b);   // 変わったときだけ書く（NVS の摩耗）
  }

 private:
  static bool valid(const uint8_t *d, size_t n) { return n >= 5 && kd::rd32(d) == kd::crc32(d + 4, n - 4); }
  size_t read(const char *key, void *buf, size_t cap) {
    size_t n = p_.getBytesLength(key);
    if (n < 5 || n > 4 + kMax) return 0;
    uint8_t tmp[4 + kMax];
    if (p_.getBytes(key, tmp, n) != n || !valid(tmp, n) || n - 4 > cap) return 0;
    memcpy(buf, tmp + 4, n - 4);
    return n - 4;
  }
  Preferences p_;
  bool opened_ = false;
};

}  // namespace kdev
