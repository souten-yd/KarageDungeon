// src/pure/Kds2.h の host 試験。使い方: kds2_test <dir>（dir に Python の符号器が <名前>.kds2 と、期待する復号後 <名前>.kds1 を置く）
// 復号した画素が Python の符号器の画素と 1 つも違わないか・壊れた入力を拒むか・範囲外へ書かないかを見る。
#include "../../../src/pure/Kds2.h"
#include <dirent.h>
#include <sys/stat.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <vector>

static std::vector<uint8_t> slurp(const std::string& p) {
  std::vector<uint8_t> v; FILE* f = fopen(p.c_str(), "rb"); if (!f) { printf("開けない %s\n", p.c_str()); exit(2); }
  uint8_t b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) v.insert(v.end(), b, b + n); fclose(f); return v;
}

// --all <木>: 作った素材（out/data/kd/img）の KDS2 を全部復号できるか（コマの大きさが違う絵・大きな絵・タイル・召喚獣の束）
static int walkAll(const std::string& dir, int& files, int& fails) {
  DIR* dp = opendir(dir.c_str()); if (!dp) return 2;
  for (dirent* e; (e = readdir(dp));) {
    std::string nm = e->d_name; if (nm == "." || nm == "..") continue;
    std::string p = dir + "/" + nm; struct stat st; if (stat(p.c_str(), &st) != 0) continue;
    if (S_ISDIR(st.st_mode)) { walkAll(p, files, fails); continue; }
    if (nm.size() < 5 || nm.substr(nm.size() - 4) != ".kds") continue;
    auto d = slurp(p);
    if (!kd::isKds2(d.data(), d.size())) continue;
    files++;
    size_t need = kd::kds2DecodedSize(d.data(), d.size());
    std::vector<uint8_t> out(need + 8, 0xAA);
    if (!need || !kd::kds2Decode(d.data(), d.size(), out.data(), need)) { printf("NG 復号 %s\n", p.c_str()); fails++; continue; }
    for (int i = 0; i < 8; i++) if (out[need + i] != 0xAA) { printf("NG 範囲外 %s\n", p.c_str()); fails++; break; }
    if (memcmp(out.data(), "KDS1", 4) != 0) { printf("NG 見出し %s\n", p.c_str()); fails++; }
  }
  closedir(dp);
  return 0;
}

int main(int argc, char** argv) {
  if (argc < 2) return 2;
  if (argc >= 3 && std::string(argv[1]) == "--all") {
    int files = 0, fails = 0; walkAll(argv[2], files, fails);
    if (!files) { puts("NG --all: KDS2 が無い"); return 1; }
    if (fails) { printf("失敗 %d\n", fails); return 1; }
    printf("kds2 全素材 合格（%d 件）\n", files);
    return 0;
  }
  std::string dir = argv[1];
  DIR* dp = opendir(dir.c_str()); if (!dp) return 2;
  int fails = 0, files = 0;
  for (dirent* e; (e = readdir(dp));) {
    std::string nm = e->d_name;
    if (nm.size() < 6 || nm.substr(nm.size() - 5) != ".kds2") continue;
    std::string base = nm.substr(0, nm.size() - 5);
    auto enc = slurp(dir + "/" + nm), want = slurp(dir + "/" + base + ".kds1");
    files++;
    size_t need = kd::kds2DecodedSize(enc.data(), enc.size());
    if (need != want.size()) { printf("NG 大きさ %s %zu != %zu\n", base.c_str(), need, want.size()); fails++; continue; }
    std::vector<uint8_t> out(need + 8, 0xAA);                      // 後ろに番兵
    if (!kd::kds2Decode(enc.data(), enc.size(), out.data(), need)) { printf("NG 復号 %s\n", base.c_str()); fails++; continue; }
    if (memcmp(out.data(), want.data(), need) != 0) { printf("NG 画素 %s\n", base.c_str()); fails++; }
    for (int i = 0; i < 8; i++) if (out[need + i] != 0xAA) { printf("NG 範囲外 %s\n", base.c_str()); fails++; break; }
    // 壊れた入力: 途中で切る・1 バイト余る・小さい出力
    std::vector<uint8_t> o2(need);
    if (kd::kds2Decode(enc.data(), enc.size() - 1, o2.data(), need)) { printf("NG 切れた入力を通した %s\n", base.c_str()); fails++; }
    auto more = enc; more.push_back(0);
    if (kd::kds2Decode(more.data(), more.size(), o2.data(), need)) { printf("NG 余りを通した %s\n", base.c_str()); fails++; }
    if (kd::kds2Decode(enc.data(), enc.size(), o2.data(), need - 2)) { printf("NG 小さい出力を通した %s\n", base.c_str()); fails++; }
  }
  closedir(dp);
  if (!files) { puts("NG 試験の入力が無い"); return 1; }
  if (fails) { printf("失敗 %d\n", fails); return 1; }
  printf("kds2 合格（%d 件）\n", files);
  return 0;
}
