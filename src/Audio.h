// 音: BGM（KDA1 を少しずつ読んで ADPCM を解き M5.Speaker.playRaw へ）と効果音（PSRAM の PCM）。手本は ChaosHead の AudioBank。
// - BGM: 圧縮のブロックを PSRAM のリング（256 ブロック ≒ 8 秒）へ先読みし、8 ブロック（4040 サンプル ≒ 252ms）ずつ復号して 3 枚の PCM を回す。
//   リングへの補充: SD・本体の道は loop() から update() の中（メインのタスク。SD は画面と同じバスなので別のタスクから触らない）。
//   ストリーミングの道は別のタスクが 16KB ずつ取る（HTTP の待ちで描画を止めない）。どちらでも update() が復号して鳴らす。
// - 曲の終わりは loop 区間の頭へ戻る（KDA1 の見出し）。切り替えは今の曲を止めて新しい曲を開く（キュー済みの 0.25 秒は鳴り切る）。
// - 効果音: sfx/<名前>.kda（ADPCM）を読んで PSRAM の PCM へ復号して持つ（preloadSfx）。チャンネル 1 = 重要（BGM を一時的に下げる）・2/3 = 通常。BGM = チャンネル 0。
// - 音量 0..10（6 が基準）・消音。設定は Settings（Save.h が NVS へ）。
#pragma once
#include <Arduino.h>
#include <M5Unified.h>
#include <atomic>
#include <map>
#include <set>
#include <vector>
#include <string>
#include "Assets.h"
#include "pure/Adpcm.h"
#include "pure/Formats.h"

namespace kdev {

struct AudioSettings {
  uint8_t bgm = 6, sfx = 6;   // 0..10
  bool mute = false;
};

class Audio {
 public:
  static constexpr int kRingBlocks = 256;       // ADPCM の先読み（8 秒）
  static constexpr int kChunkBlocks = 64;       // ストリーミングの 1 回の取得（16KB・2 秒）
  static constexpr int kPcmBlocks = 8;          // 1 枚の PCM = 8 ブロック
  static constexpr int kPcmSamples = kPcmBlocks * kd::adpcm::kSamplesPerBlock;
  // 統計（診断）
  uint32_t queueGaps = 0, readErrors = 0, bgmStarts = 0;

  void begin(Assets &assets, const AudioSettings &s) {
    assets_ = &assets;
    set_ = s;
    ring_ = (uint8_t *)heap_caps_malloc((size_t)kRingBlocks * kd::adpcm::kBlockBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    stage_ = (uint8_t *)heap_caps_malloc((size_t)kChunkBlocks * kd::adpcm::kBlockBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    pcm_ = (int16_t(*)[kPcmSamples])heap_caps_calloc(3, sizeof(int16_t) * kPcmSamples, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    mu_ = xSemaphoreCreateMutex();
    sfxMu_ = xSemaphoreCreateMutex();
    M5.Speaker.setBufferReleaseCallback(this, &Audio::released);
    M5.Speaker.begin();
    applyVolumes();
  }

  void setSettings(const AudioSettings &s) { set_ = s; applyVolumes(); }
  const AudioSettings &settings() const { return set_; }

  // ---- 効果音
  // 名前（拡張子なし。例 "hit"・"voice_grandma_die"）を PSRAM へ。戻りは読めた本数
  bool loadSfx(const char *name) {
    if (hasSfx(name)) return true;
    String p = String("sfx/") + name + ".kda";
    uint32_t n = 0;
    uint8_t *d = assets_->readAll(p.c_str(), n);   // 圧縮（KDA1）のまま取り、PSRAM の PCM へ復号して圧縮のほうは捨てる
    if (!d) return false;
    kd::KdaInfo info;
    if (!kd::parseKda(d, n, n, info) || info.sampleRate != 16000 || info.totalSamples == 0 || info.totalSamples > info.blockCount * kd::adpcm::kSamplesPerBlock) { heap_caps_free(d); return false; }
    int16_t *pcm = (int16_t *)heap_caps_malloc((size_t)info.blockCount * kd::adpcm::kSamplesPerBlock * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!pcm) { heap_caps_free(d); return false; }
    for (uint32_t b = 0; b < info.blockCount; b++) kd::adpcm::decodeBlock(d + kd::kKdaHeader + (size_t)b * kd::adpcm::kBlockBytes, pcm + (size_t)b * kd::adpcm::kSamplesPerBlock);
    heap_caps_free(d);
    xSemaphoreTake(sfxMu_, portMAX_DELAY);
    auto old = sfx_.find(name);
    if (old != sfx_.end()) { heap_caps_free(pcm); }   // 別のタスクが先に置いた
    else { sfx_[name] = {pcm, info.totalSamples}; sfxBytes_ += (size_t)info.totalSamples * 2; }
    xSemaphoreGive(sfxMu_);
    return true;
  }
  bool hasSfx(const char *name) {
    xSemaphoreTake(sfxMu_, portMAX_DELAY);
    bool r = sfx_.count(name) != 0;
    xSemaphoreGive(sfxMu_);
    return r;
  }

  // ---- 声（voice_*。本体に無い。SD・ストリーミングから、場面の前にまとめて取る＝app-guide 4.4）
  // 「いま要る声」の集合を渡す（ここに無い声は、鳴らし終わってから捨てて PSRAM を空ける）。無い・取れない声は 1 回だけ試して諦める。
  // blocking = true なら取り終えるまで待つ（起動の読み込み）。false なら別のタスクが取る（階の切り替えの間に始めて、描画を止めない）。
  // 鳴らすのは playSfx(name, true)。まだ取れていない声は鳴らない（その場で取りに行かない）。
  void setVoices(const std::vector<std::string> &names, bool blocking) {
    xSemaphoreTake(sfxMu_, portMAX_DELAY);
    wanted_ = names;
    xSemaphoreGive(sfxMu_);
    reapVoices();
    if (blocking) loadWanted();
    else { ensureVoiceTask(); voiceWork_ = true; }
  }
  size_t voiceCount() {
    size_t n = 0;
    xSemaphoreTake(sfxMu_, portMAX_DELAY);
    for (auto &kv : sfx_) if (strncmp(kv.first.c_str(), "voice_", 6) == 0) n++;
    xSemaphoreGive(sfxMu_);
    return n;
  }
  // 本体の素材にある効果音を全部（voice は除く）。progress は (済, 全) を呼ぶ
  size_t preloadSfx(void (*progress)(size_t, size_t) = nullptr) {
    size_t total = 0, ok = 0;
    for (size_t i = 0; i < kdgen::kCount; i++) if (strncmp(kdgen::kEntries[i].path, "kd/sfx/", 7) == 0) total++;
    size_t done = 0;
    for (size_t i = 0; i < kdgen::kCount; i++) {
      const char *path = kdgen::kEntries[i].path;
      if (strncmp(path, "kd/sfx/", 7) != 0) continue;
      String name = String(path + 7);
      name.remove(name.length() - 4);   // .kda
      if (loadSfx(name.c_str())) ok++;
      if (progress) progress(++done, total);
    }
    return ok;
  }
  size_t sfxCount() { xSemaphoreTake(sfxMu_, portMAX_DELAY); size_t n = sfx_.size(); xSemaphoreGive(sfxMu_); return n; }
  size_t sfxBytes() const { return sfxBytes_; }

  bool playSfx(const char *name, bool important = false) {
    xSemaphoreTake(sfxMu_, portMAX_DELAY);
    auto it = sfx_.find(name);
    const bool voice = strncmp(name, "voice_", 6) == 0;
    bool found = it != sfx_.end();
    Sfx s{};
    if (found) s = it->second;
    xSemaphoreGive(sfxMu_);
    if (!found && !voice && loadSfx(name)) { xSemaphoreTake(sfxMu_, portMAX_DELAY); it = sfx_.find(name); found = it != sfx_.end(); if (found) s = it->second; xSemaphoreGive(sfxMu_); }
    if (!found) return false;   // 声はその場で取りに行かない
    int ch = important ? 1 : (!M5.Speaker.isPlaying(2) ? 2 : (!M5.Speaker.isPlaying(3) ? 3 : -1));
    if (ch < 0) return false;
    if (important) { duckUntil_ = millis() + s.samples / 16; M5.Speaker.setChannelVolume(0, bgmVolume(38)); }
    return M5.Speaker.playRaw(s.pcm, s.samples, 16000, false, 1, ch, important);
  }

  // ---- BGM
  // 名前（拡張子なし。例 "title"・"dun_03_b"）。無い・読めない・壊れているときは false（無音で続く）。再生中の曲と同じなら何もしない
  bool playBgm(const char *name) {
    if (running_ && cur_ == name) return true;
    stopBgm();
    String p = String("bgm/") + name + ".kda";
    uint8_t hdr[kd::kKdaHeader];
    if (!assets_->readRange(p.c_str(), 0, hdr, sizeof hdr)) { readErrors++; return false; }
    const int route = assets_->lastRoute();
    uint32_t size = 0;
    const auto *r = assets_->rec(p.c_str());
    size = r ? r->size : 0;
    kd::KdaInfo info;
    if (!kd::parseKda(hdr, sizeof hdr, size ? size : kd::kKdaHeader + (uint64_t)kd::rd32(hdr + 8) * 256, info)) { readErrors++; return false; }
    xSemaphoreTake(mu_, portMAX_DELAY);
    path_ = p; info_ = info; cur_ = name;
    wr_ = 0; rd_ = 0; next_ = info.loopStart; fails_ = 0;
    gen_++;
    taskMode_ = route == 1;   // ストリーミングだけ別のタスク
    running_ = true; hasQueued_ = starved_ = false;
    xSemaphoreGive(mu_);
    bgmStarts++;
    if (taskMode_) ensureTask();
    else for (int i = 0; i < 2 && ringCount() < 32; i++) produce(kPcmBlocks * 4);   // 初めの 8KB（SD・本体は速い）を先に
    return true;
  }
  void stopBgm() {
    xSemaphoreTake(mu_, portMAX_DELAY);
    running_ = false; gen_++; cur_ = ""; wr_ = 0; rd_ = 0;
    xSemaphoreGive(mu_);
    M5.Speaker.stop(0);
    for (auto &b : busy_) b.store(false);
  }
  bool bgmRunning() const { return running_; }
  const std::string &bgmName() const { return cur_; }
  bool bgmViaTask() const { return taskMode_; }
  int ringFill() const { return ringCount(); }

  // 戻る前・終了前に。スピーカーも止める
  void end() {
    stopBgm();
    quit_ = true;
    for (int i = 0; i < 100 && (task_ || voiceTask_); i++) delay(10);
    M5.Speaker.stop();
    M5.Speaker.end();
  }

  // loop() ごとに（M5.update() の後）。復号して PCM を鳴らす。SD・本体の道ならここでリングも補充
  void update() {
    if (reapPending_) reapVoices();
    M5.Speaker.setChannelVolume(0, bgmVolume(millis() < duckUntil_ ? 38 : 80));
    if (!running_) return;
    if (!taskMode_) {
      for (int i = 0; i < 2 && kRingBlocks - ringCount() >= kPcmBlocks; i++) if (!produce(kPcmBlocks)) break;   // 1 回 2KB。メインのタスクで SD を読む
    }
    for (int fill = 0; fill < 3; fill++) {
      if (M5.Speaker.isPlaying(0) >= 2) return;
      if (ringCount() < kPcmBlocks) {
        if (hasQueued_ && !M5.Speaker.isPlaying(0) && !starved_) { queueGaps++; starved_ = true; }
        return;
      }
      int slot = -1;
      for (int j = 0; j < 3; j++) { int i = (next_pcm_ + j) % 3; if (!busy_[i].load(std::memory_order_acquire)) { slot = i; break; } }
      if (slot < 0) return;
      for (int b = 0; b < kPcmBlocks; b++) {
        uint32_t idx = ((uint32_t)rd_ + b) % kRingBlocks;
        kd::adpcm::decodeBlock(ring_ + (size_t)idx * kd::adpcm::kBlockBytes, pcm_[slot] + b * kd::adpcm::kSamplesPerBlock);
      }
      rd_ += kPcmBlocks;
      busy_[slot].store(true, std::memory_order_release);
      if (!M5.Speaker.playRaw(pcm_[slot], kPcmSamples, 16000, false, 1, 0, false)) busy_[slot].store(false);
      else { next_pcm_ = (slot + 1) % 3; hasQueued_ = true; starved_ = false; }
    }
  }

 private:
  struct Sfx { int16_t *pcm; uint32_t samples; };

  // 要らない声を捨てる。声は ch1 で鳴るので、鳴っている間は捨てず、update() が鳴り終わりに再び試す
  void reapVoices() {
    if (M5.Speaker.isPlaying(1)) { reapPending_ = true; return; }
    reapPending_ = false;
    xSemaphoreTake(sfxMu_, portMAX_DELAY);
    for (auto it = sfx_.begin(); it != sfx_.end();) {
      bool voice = strncmp(it->first.c_str(), "voice_", 6) == 0, keep = false;
      for (auto &w : wanted_) if (w == it->first) { keep = true; break; }
      if (voice && !keep) { sfxBytes_ -= (size_t)it->second.samples * 2; heap_caps_free(it->second.pcm); it = sfx_.erase(it); }
      else ++it;
    }
    xSemaphoreGive(sfxMu_);
  }
  void loadWanted() {
    std::vector<std::string> list;
    xSemaphoreTake(sfxMu_, portMAX_DELAY);
    list = wanted_;
    xSemaphoreGive(sfxMu_);
    for (auto &n : list) {
      if (missing_.count(n)) continue;
      if (!loadSfx(n.c_str())) missing_.insert(n);   // 無い声は 1 回で諦める（取れない通信を繰り返さない）
    }
  }
  void ensureVoiceTask() {
    if (voiceTask_) return;
    xTaskCreatePinnedToCore(&Audio::voiceMain, "kdvoice", 16384, this, 1, &voiceTask_, 0);
  }
  static void voiceMain(void *arg) {
    auto *self = (Audio *)arg;
    while (!self->quit_) {
      if (self->voiceWork_.exchange(false)) self->loadWanted();
      vTaskDelay(pdMS_TO_TICKS(50));
    }
    self->voiceTask_ = nullptr;
    vTaskDelete(nullptr);
  }

  uint8_t bgmVolume(int base) const { int v = base * set_.bgm / 6; return (uint8_t)(v > 255 ? 255 : v); }
  uint8_t sfxVolume() const { int v = 150 * set_.sfx / 6; return (uint8_t)(v > 255 ? 255 : v); }
  void applyVolumes() {
    M5.Speaker.setVolume(set_.mute ? 0 : 128);
    M5.Speaker.setChannelVolume(0, bgmVolume(80));
    for (int i = 1; i < 4; i++) M5.Speaker.setChannelVolume(i, sfxVolume());
  }
  static void released(void *arg, const void *data, uint8_t channel) {
    if (channel != 0) return;
    auto *self = (Audio *)arg;
    for (int i = 0; i < 3; i++) if (data == self->pcm_[i]) self->busy_[i].store(false, std::memory_order_release);
  }
  int ringCount() const { return (int)(wr_.load() - rd_.load()); }

  // リングへ最大 maxBlocks ブロック補充（読んでから、曲が変わっていなければ置く）。読めたら true。メインのタスクと取得のタスクのどちらからも呼ぶ
  bool produce(int maxBlocks) {
    xSemaphoreTake(mu_, portMAX_DELAY);
    if (!running_) { xSemaphoreGive(mu_); return false; }
    int space = kRingBlocks - ringCount();
    uint32_t gen = gen_, from = next_;
    uint32_t n = (uint32_t)maxBlocks;
    if (n > (uint32_t)space) n = space;
    if (n > info_.loopEnd - from) n = info_.loopEnd - from;   // 区間の終わりまで（次の補充で頭へ戻る）
    if (n > (uint32_t)kChunkBlocks) n = kChunkBlocks;
    String path = path_;
    xSemaphoreGive(mu_);
    if (n == 0) return false;
    bool ok = assets_->readRange(path.c_str(), kd::kKdaHeader + (size_t)from * kd::adpcm::kBlockBytes, stage_, (size_t)n * kd::adpcm::kBlockBytes);
    xSemaphoreTake(mu_, portMAX_DELAY);
    if (gen == gen_) {
      if (ok) {
        for (uint32_t b = 0; b < n; b++) memcpy(ring_ + (size_t)(((uint32_t)wr_ + b) % kRingBlocks) * kd::adpcm::kBlockBytes, stage_ + (size_t)b * kd::adpcm::kBlockBytes, kd::adpcm::kBlockBytes);
        wr_ += n;
        next_ = from + n;
        if (next_ >= info_.loopEnd) next_ = info_.loopStart;
        fails_ = 0;
      } else {
        readErrors++;
        if (++fails_ >= 5) { running_ = false; gen_++; }   // 道が切れた: 無音で続ける（ゲームは止めない）
      }
    }
    xSemaphoreGive(mu_);
    return ok;
  }

  void ensureTask() {
    if (task_) return;
    quit_ = false;
    xTaskCreatePinnedToCore(&Audio::taskMain, "kdbgm", 16384, this, 1, &task_, 0);
  }
  static void taskMain(void *arg) {
    auto *self = (Audio *)arg;
    while (!self->quit_) {
      bool did = false;
      if (self->running_ && self->taskMode_ && kRingBlocks - self->ringCount() >= kChunkBlocks) did = self->produce(kChunkBlocks);
      vTaskDelay(pdMS_TO_TICKS(did ? 5 : 40));
    }
    self->task_ = nullptr;
    vTaskDelete(nullptr);
  }

  Assets *assets_ = nullptr;
  AudioSettings set_;
  uint8_t *ring_ = nullptr, *stage_ = nullptr;
  int16_t (*pcm_)[kPcmSamples] = nullptr;
  SemaphoreHandle_t mu_ = nullptr;
  TaskHandle_t task_ = nullptr;
  volatile bool quit_ = false;
  std::atomic<bool> busy_[3]{};
  std::map<std::string, Sfx> sfx_;
  SemaphoreHandle_t sfxMu_ = nullptr;
  std::vector<std::string> wanted_;
  std::set<std::string> missing_;
  TaskHandle_t voiceTask_ = nullptr;
  std::atomic<bool> voiceWork_{false};
  bool reapPending_ = false;
  size_t sfxBytes_ = 0;
  // BGM の状態（mu_ で守る。wr_・rd_ は単調増加のブロック数）
  std::atomic<bool> running_{false}, taskMode_{false};
  std::atomic<uint32_t> wr_{0}, rd_{0}, gen_{0};
  uint32_t next_ = 0;
  int fails_ = 0, next_pcm_ = 0;
  bool hasQueued_ = false, starved_ = false;
  kd::KdaInfo info_;
  String path_;
  std::string cur_;
  uint32_t duckUntil_ = 0;
};

}  // namespace kdev
