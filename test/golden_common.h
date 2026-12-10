// 突き合わせ試験の共通部分: 行形式の golden の読み込みと簡単な CHECK
#pragma once
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

struct Rec {
  std::string head;                                   // "== " の後ろ
  std::vector<std::pair<std::string, std::string>> lines;  // key, rest
  std::string get(const std::string& k) const { for (auto& l : lines) if (l.first == k) return l.second; return std::string(); }
  std::vector<std::string> getAll(const std::string& k) const { std::vector<std::string> v; for (auto& l : lines) if (l.first == k) v.push_back(l.second); return v; }
};
inline std::vector<Rec> readRecs(const std::string& path) {
  std::vector<Rec> out;
  std::ifstream f(path);
  if (!f) { std::fprintf(stderr, "cannot open %s\n", path.c_str()); std::exit(2); }
  std::string line;
  while (std::getline(f, line)) {
    if (line.rfind("== ", 0) == 0) { out.emplace_back(); out.back().head = line.substr(3); continue; }
    if (out.empty() || line.empty()) continue;
    size_t sp = line.find(' ');
    if (sp == std::string::npos) out.back().lines.push_back({line, ""});
    else out.back().lines.push_back({line.substr(0, sp), line.substr(sp + 1)});
  }
  return out;
}
inline std::vector<long long> ints(const std::string& s) {
  std::vector<long long> v; std::istringstream is(s); std::string t;
  while (is >> t) v.push_back(std::atoll(t.c_str()));
  return v;
}
static int g_fail = 0, g_checks = 0;
#define CHECK_MSG(cond, msg) do { g_checks++; if (!(cond)) { g_fail++; if (g_fail <= 30) std::fprintf(stderr, "FAIL %s:%d: %s [%s]\n", __FILE__, __LINE__, #cond, std::string(msg).c_str()); } } while (0)
#define CHECK(cond) CHECK_MSG(cond, "")
#define CHECK_EQ(a, b, msg) do { g_checks++; auto _a = (a); auto _b = (b); if (!(_a == _b)) { g_fail++; if (g_fail <= 30) { std::ostringstream _o; _o << _a << " != " << _b; std::fprintf(stderr, "FAIL %s:%d: %s == %s (%s) [%s]\n", __FILE__, __LINE__, #a, #b, _o.str().c_str(), std::string(msg).c_str()); } } } while (0)
inline int finish(const char* name) {
  std::printf("%s: %d checks, %d failed\n", name, g_checks, g_fail);
  return g_fail ? 1 : 0;
}
