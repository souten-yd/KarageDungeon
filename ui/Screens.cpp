// ダンジョン以外の画面と、上に重ねる板（配置は docs/UI_DESIGN.md 5・6 章、見本は docs/ui-mock/）。
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include "App.h"
#include "Theme.h"

namespace kdui {
using kd::Action;

static std::string fmt(const char* f, ...) __attribute__((format(printf, 1, 2)));
static std::string fmt(const char* f, ...) { char b[160]; va_list ap; va_start(ap, f); vsnprintf(b, sizeof b, f, ap); va_end(ap); return b; }
static std::string num1(double v) { char b[24]; if (fabs(v - floor(v + 0.5)) < 0.05) snprintf(b, sizeof b, "%d", (int)floor(v + 0.5)); else snprintf(b, sizeof b, "%.1f", v); return b; }
static std::string statLine(const kd::ItemDef& it) {
  std::string s;
  if (it.atk) s += fmt("攻+%d ", it.atk);
  if (it.mag) s += fmt("魔+%d ", it.mag);
  if (it.def) s += fmt("守+%d ", it.def);
  if (it.spd) s += "速+" + num1(it.spd) + " ";
  if (it.hp) s += fmt("HP+%d ", it.hp);
  if (it.mpRecover) s += fmt("MP+%d ", it.mpRecover);
  return s;
}
static std::string noExt(const char* n) { std::string s = n; size_t d = s.find('.'); if (d != std::string::npos) s.resize(d); return s; }
static const char* slotMark(kd::ItemCat c) { return c == kd::ItemCat::Weapon ? "武" : c == kd::ItemCat::Armor ? "防" : c == kd::ItemCat::Ring ? "輪" : "消"; }

// ---------------- タイトル ----------------
void App::drawTitle() {
  backdrop("bg_title", 90);
  const kd::Save& sv = g_.save;
  std::string info = g_.hasSave ? fmt("%s Lv%d ・ 最深 %dF", kd::JOBS[sv.job].name, sv.lv, sv.maxFloor) : std::string("セーブはまだありません");
  if (!b_.round) {
    c_.textOutlined(Lg, 160, 18, "伝説の唐揚げダンジョン", GOLD, C, rgb(60, 30, 0));
    c_.textOutlined(S, 160, 50, "〜100階の深淵から、黄金の唐揚げを取り戻せ〜", INK, C);
    button(Z_CONT, 40, 84, 240, 52, "つづきから", g_.hasSave ? TP : TOFF, &B, info.c_str());
    button(Z_NEW, 40, 142, 240, 40, "はじめから", g_.hasSave ? TN : TP);
    button(Z_HELP, 40, 190, 116, 40, "あそびかた"); button(Z_QUIT, 164, 190, 116, 40, "おわる");
    return;
  }
  int cx = b_.w / 2;
  c_.textOutlined(Lg, cx, 62, "伝説の唐揚げ", GOLD, C, rgb(60, 30, 0)); c_.textOutlined(Lg, cx, 98, "ダンジョン", GOLD, C, rgb(60, 30, 0));
  c_.textOutlined(S, cx, 140, "〜100階の深淵から唐揚げを取り戻せ〜", INK, C);
  Tone t = g_.hasSave ? (focused(Z_CONT) ? TSEL : TP) : TOFF;
  zone(Z_CONT, 63, 176, 340, 74, g_.hasSave);
  c_.roundRect(63, 176, 340, 74, 20, toneFill(t), toneEdge(t), 3);
  c_.text(B, cx, 186, "つづきから", toneInk(t), C); c_.text(S, cx, 220, info.c_str(), DIM, C);
  pill(Z_NEW, cx, 290, 300, 54, "はじめから", g_.hasSave ? TN : TP);
  pill(Z_HELP, cx - 78, 356, 148, 52, "あそびかた"); pill(Z_QUIT, cx + 78, 356, 148, 52, "おわる");
  badge(cx - 60, 414, 0, false); c_.textOutlined(S, cx - 46, 406, "次", INK); badge(cx + 14, 414, 1, false); c_.textOutlined(S, cx + 28, 406, "決定", INK);
}

// ---------------- ジョブ選択 ----------------
void App::drawJobSelect() {
  backdrop("bg_title", 185);
  const kd::JobDef& j = kd::JOBS[jobSel_];
  std::string st1 = fmt("HP%d MP%d 攻%d", (int)j.base.hp, (int)j.base.mp, (int)j.base.atk), st2 = fmt("魔%d 守%d 速", (int)j.base.mag, (int)j.base.def) + num1(j.base.spd);
  if (!b_.round) {
    for (int i = 0; i < 5; i++) {
      button(Z_JOB + i, i * 64, 0, 64, 49, "", i == jobSel_ ? TSEL : TN, nullptr, nullptr, false);
      drawJob(i, kd::SpriteSet::Idle, 2, i == jobSel_ ? now_ : 0, i * 64 + 32, 36);
      c_.text(S, i * 64 + 32, 36, kd::JOBS[i].name, i == jobSel_ ? GOLD : INK, C);
    }
    panel(2, 50, 316, 146);
    Image po = img((std::string("portrait_") + j.id).c_str()); c_.image(po, 0, 40 - po.w / 2, 86 - po.h / 2);
    c_.text(Lg, 80, 54, j.name, GOLD); c_.text(S, 80, 82, st1.c_str(), DIM); c_.text(S, 80, 95, st2.c_str(), DIM);
    auto ls = wrap(S, j.desc, 304);
    for (size_t i = 0; i < ls.size() && i < 2; i++) c_.text(S, 8, 122 + (int)i * 13, ls[i].c_str(), INK);
    for (int i = 0; i < 3; i++) {
      c_.text(S, 8, 152 + i * 14, (std::string(i == 2 ? "必殺 " : fmt("技%d  ", i + 1).c_str()) + j.skills[i].name).c_str(), i == 2 ? GOLD : INK);
      c_.text(S, 312, 152 + i * 14, fmt("MP%d 間隔%d", j.skills[i].mp, j.skills[i].cd).c_str(), MPTXT, R);
    }
    backBtn(2, 198, 62, 40);
    button(Z_OK, 68, 198, 250, 40, (std::string(j.name) + "で始める").c_str(), TP, &B);
    return;
  }
  int cx = b_.w / 2;
  for (int i = 0; i < 5; i++) {
    float a = (-90 + (i - 2) * 27) * 0.0174533f; int x = (int)(cx + 178 * cosf(a)), y = (int)(cx + 178 * sinf(a));
    discBtn(Z_JOB + i, x, y, 36, i == jobSel_ ? TSEL : TN, 255, false);
    drawJob(i, kd::SpriteSet::Idle, 2, i == jobSel_ ? now_ : 0, x, y + 22);
  }
  Image po = img((std::string("portrait_") + j.id).c_str()); c_.image(po, 0, 110 - po.w / 2, 190 - po.h / 2);
  c_.text(Lg, 180, 140, j.name, GOLD); c_.text(S, 180, 182, st1.c_str(), DIM); c_.text(S, 180, 202, st2.c_str(), DIM);
  auto ls = wrap(S, j.desc, 400);
  for (size_t i = 0; i < ls.size() && i < 2; i++) c_.text(S, cx, 246 + (int)i * 20, ls[i].c_str(), INK, C);
  for (int i = 0; i < 3; i++) {
    c_.text(S, 60, 294 + i * 21, (std::string(i == 2 ? "必殺 " : fmt("技%d ", i + 1).c_str()) + j.skills[i].name).c_str(), i == 2 ? GOLD : INK);
    c_.text(S, b_.w - 60, 294 + i * 21, fmt("MP%d 間隔%d", j.skills[i].mp, j.skills[i].cd).c_str(), MPTXT, R);
  }
  pill(Z_BACK, cx - 62, 400, 112, 50, "戻る", TN, nullptr, 1, true); pill(Z_OK, cx + 62, 400, 112, 50, "始める", TP, nullptr, 1, false);
}

// ---------------- 町 ----------------
void App::drawTown() {
  backdrop("bg_town", b_.round ? 128 : 102);
  if (!b_.round) {
    drawHud(320, false, "旅の始まりの町");
    for (int i = 0; i < 8; i++) {
      int x = 4 + (i % 4) * 79, y = 28 + (i / 4) * 84;
      button(Z_TOWN + i, x, y, 75, 80, "");
      Image im = img(kTownIcon[i]); c_.image(im, 0, x + 37 - im.w / 2, y + 24 - im.h / 2);
      c_.text(M, x + 37, y + 42, kTownName[i], INK, C); c_.text(S, x + 37, y + 62, kTownSub[i], i == 5 ? GOLD : DIM, C);
    }
    button(Z_BAG, 4, 198, 75, 40, "袋・装備", TN, &S); button(Z_TOWNMENU, 83, 198, 75, 40, "メニュー", TN, &S);
    button(Z_TOWN + 8, 162, 198, 154, 40, "ダンジョンへ", TP, &B);
    if (c_.live()) c_.tri(304, 218, 6, 0, GOLD);
    return;
  }
  int cx = b_.w / 2;
  for (int i = 0; i < 8; i++) {
    float a = (-90 + i * 45) * 0.0174533f; int x = (int)(cx + 158 * cosf(a)), y = (int)(cx + 158 * sinf(a));
    discBtn(Z_TOWN + i, x, y, 50, TN);
    Image im = img(kTownIcon[i]); c_.image(im, 0, x - im.w / 2, y - 16 - im.h / 2);
    c_.text(S, x, y + 4, kTownName[i], focused(Z_TOWN + i) ? GOLD : INK, C); c_.text(S, x, y + 21, kTownSub[i], i == 5 ? GOLD : DIM, C);
  }
  discBtn(Z_TOWN + 8, cx, cx, 62, TP, 255);
  Image st = img("stairs"); c_.image(st, 0, cx - st.w / 2, cx - 22 - st.h / 2);
  c_.text(B, cx, cx, "冒険へ", GOLD, C); c_.text(S, cx, cx + 28, "入口 1F", DIM, C);
  // 袋とメニューは左右の小さな丸
  discBtn(Z_BAG, cx - 92, cx, 24, TN); c_.text(S, cx - 92, cx - 8, "袋", INK, C);
  discBtn(Z_TOWNMENU, cx + 92, cx, 24, TN);
  if (c_.live()) for (int k = 0; k < 3; k++) c_.fill(cx + 92 - 9, cx - 7 + k * 6, 18, 2, INK);
  drawRing();
}

// ---------------- 一覧（店・売却・袋・技・記録・設定）----------------
void App::openList(ListKind k, int shop) { listKind_ = k; listShop_ = shop; sel_ = 0; sellArmed_ = false; buildList(); if (k == ListKind::Log && !rows_.empty()) sel_ = (int)rows_.size() - 1; go(Scr::List); }
void App::buildList() {
  rows_.clear(); listTone_ = TP;
  const kd::Save& sv = g_.save;
  switch (listKind_) {
    case ListKind::Shop: {
      listTitle_ = kd::TOWN_SHOPS[listShop_].name; listAction_ = "買う";
      bool stable = false; int carry = carriedSummon();
      for (const kd::ShopEntry& se : g_.shopList(listShop_)) {
        Row r; r.ok = sv.gold >= se.price; r.rightCol = r.ok ? GOLD : RED; r.right = fmt("%dG", se.price);
        if (se.kind == kd::ShopEntry::Item) { const kd::ItemDef& it = kd::ITEMS[se.ref]; r.icon = noExt(it.img); r.name = it.name; r.desc = statLine(it) + " " + it.desc; listAction_ = "買って装備"; }
        else if (se.kind == kd::ShopEntry::Summon) {
          const kd::SummonDef& sd = kd::SUMMONS[se.ref]; stable = true;
          static const char* const tag[5] = {"", "【離れて撃つ】", "【敵を押し戻す】", "【1ターンに2マス】", ""};   // 動きの要点（SummonAi の順）
          if (rows_.empty()) {   // 先頭の行: 連れて行く召喚獣（育てた物から選ぶ。押すたびに次へ）
            Row c; int owned = 0; for (auto& pr : sv.summons) if (pr.second > 0) owned++;
            c.ok = owned >= 2; c.rightCol = carry >= 0 ? GOLD : DIM; c.name = "連れて行く"; c.right = carry >= 0 ? kd::SUMMONS[carry].name : "まだいない";
            c.icon = carry >= 0 ? std::string(kd::SUMMONS[carry].id) + "_icon" : std::string("icon_summonmat");
            c.desc = owned >= 2 ? "育てた召喚獣から選ぶ。押すたびに次へ" : owned == 1 ? "ほかの召喚獣も育てると選べる" : "下の一覧から仲間にする";
            rows_.push_back(c);
          }
          r.icon = std::string(sd.id) + "_icon"; r.name = std::string(se.ref == carry ? "◎" : "") + sd.name; r.desc = fmt("段階%d/10 ", se.stage) + tag[(int)sd.ai] + sd.desc;
          if (se.stage >= 10) { r.ok = false; r.right = "最大"; r.rightCol = DIM; }
        } else { r.icon = "icon_orb"; r.name = "見透かしメガネ"; r.desc = "各階の隠し部屋の壁が見える。倒れても残る"; if (se.owned) { r.ok = false; r.right = "獲得済"; r.rightCol = DIM; } }
        rows_.push_back(r);
      }
      if (stable) listAction_ = sel_ == 0 ? "替える" : (sel_ - 1 < 5 && sv.summonStage(sel_ - 1) > 0 ? "強化する" : "仲間にする");
      break;
    }
    case ListKind::Sell: case ListKind::Bag:
      listTitle_ = listKind_ == ListKind::Sell ? "古物商「宝」" : "袋・装備"; listAction_ = listKind_ == ListKind::Sell ? "売る" : "使う";
      if (listKind_ == ListKind::Sell) listTone_ = TWARN;
      for (const kd::InvEntry& e : sv.inv) {
        const kd::ItemDef& it = kd::ITEMS[e.item]; Row r; r.icon = noExt(it.img); r.ok = true; r.rightCol = GOLD;
        int price = (int)floor((it.price ? it.price : 30) * 0.5); if (price < 1) price = 1;
        if (listKind_ == ListKind::Sell) { r.name = fmt("%s ×%d", it.name, e.n); r.right = fmt("%dG", price); }
        else r.name = fmt("[%s] %s ×%d", slotMark(it.cat), it.name, e.n);
        r.desc = statLine(it) + it.desc; rows_.push_back(r);
      }
      if (listKind_ == ListKind::Bag && sel_ < (int)sv.inv.size() && !sv.inv.empty()) listAction_ = kd::ITEMS[sv.inv[sel_].item].cat == kd::ItemCat::Consumable ? "使う" : "装備する";
      break;
    case ListKind::Skills: {
      listTitle_ = "技の説明"; listAction_ = "";
      const kd::JobDef& j = kd::JOBS[sv.job];
      for (int i = 0; i < 3; i++) { Row r; r.ok = true; r.rightCol = MPTXT; r.name = j.skills[i].name; r.right = fmt("MP%d 間隔%d", j.skills[i].mp, j.skills[i].cd); r.desc = j.skills[i].desc; rows_.push_back(r); }
      if (sv.job == 2) {
        Row r; r.name = "羽ばたく風"; r.right = "MP22 間隔16"; r.rightCol = MPTXT; r.desc = "12ターン水面を渡れる・毒と穴が効かない(ターンは進まない)";
        kd::Context cx = g_.screen == kd::Screen::Dungeon ? kd::context(g_) : kd::Context(); r.ok = cx.flightReady; rows_.push_back(r);
        if (sel_ == 3) listAction_ = "使う";
      }
      break;
    }
    case ListKind::Log:
      listTitle_ = "これまでの記録"; listAction_ = "";
      for (auto& s : log_) { Row r; r.ok = true; r.rightCol = DIM; r.name = s; rows_.push_back(r); }
      if (rows_.empty()) { Row r; r.ok = true; r.rightCol = DIM; r.name = "まだ何もない"; rows_.push_back(r); }
      break;
    case ListKind::Settings: {
      listTitle_ = "設定"; listAction_ = "変える";
      auto add = [&](const char* n, std::string v, const char* d) { Row r; r.ok = true; r.rightCol = GOLD; r.name = n; r.right = v; r.desc = d; rows_.push_back(r); };
      add("BGM の音量", fmt("%d", set_.bgm), "0〜10。押すたびに 1 上がる"); add("効果音の音量", fmt("%d", set_.sfx), "0〜10。押すたびに 1 上がる");
      add("消音", set_.mute ? "入" : "切", "音を全部止める"); add("狙いの助け", set_.aimAssist ? "入" : "切", "攻撃が空振りになるとき、当たる敵の方を向く");
      if (b_.round) { static const char* kb[4] = {"技1", "技2", "薬", "待機"}; add("青のキー", kb[set_.keyB & 3], "青のキーを押したときにすること"); }
      else add("ボタンの列", set_.leftHand ? "左" : "右", "ダンジョンのボタンを置く側");
      break;
    }
  }
  if (sel_ >= (int)rows_.size()) sel_ = (int)rows_.size() - 1;
  if (sel_ < 0) sel_ = 0;
}
void App::listDo() {
  if (rows_.empty() || sel_ >= (int)rows_.size()) return;
  switch (listKind_) {
    case ListKind::Shop:
      if (listShop_ == 3) {   // 召喚獣舎: 先頭の行は「連れて行く」を次の育てた召喚獣へ
        if (sel_ == 0) { int cur = carriedSummon(); for (int k = 1; k <= 5; k++) { int i = ((cur < 0 ? 0 : cur) + k) % 5; if (g_.save.summonStage(i) > 0 && i != cur) { act(Action::pickSummon(i)); break; } } }
        else act(Action::buy(listShop_, sel_ - 1));
      } else act(Action::buy(listShop_, sel_));
      break;
    case ListKind::Sell: act(Action::sell(sel_)); break;
    case ListKind::Bag: if (!g_.save.inv.empty()) act(Action::bagUse(sel_)); break;
    case ListKind::Skills: if (sel_ == 3 && rows_[3].ok) { scr_ = Scr::Dungeon; act(Action::flight()); } break;
    case ListKind::Settings:
      if (sel_ == 0) set_.bgm = (uint8_t)((set_.bgm + 1) % 11); else if (sel_ == 1) set_.sfx = (uint8_t)((set_.sfx + 1) % 11);
      else if (sel_ == 2) set_.mute = !set_.mute; else if (sel_ == 3) set_.aimAssist = !set_.aimAssist;
      else if (b_.round) set_.keyB = (uint8_t)((set_.keyB + 1) & 3); else set_.leftHand = !set_.leftHand;
      applySettings(); buildList(); rebuild();
      break;
    default: break;
  }
}
void App::drawList() {
  if (zoning_ && (listKind_ == ListKind::Bag || listKind_ == ListKind::Skills || (listKind_ == ListKind::Shop && listShop_ == 3))) buildList();   // 選んだ行で実行の名前が変わる
  const kd::Save& sv = g_.save;
  bool bag = listKind_ == ListKind::Bag, hasAct = !listAction_.empty();
  int cnt = (int)rows_.size();
  bool selOk = cnt > 0 && sel_ < cnt && rows_[sel_].ok && !(bag && sv.inv.empty()) && !(listKind_ == ListKind::Sell && sv.inv.empty());
  std::string actLabel = listAction_;
  if (selOk && (listKind_ == ListKind::Shop || listKind_ == ListKind::Sell) && !b_.round && listAction_ != "替える") actLabel += " " + rows_[sel_].right;
  Tone actTone = selOk ? listTone_ : TOFF;
  bool money = listKind_ == ListKind::Shop || listKind_ == ListKind::Sell || bag;
  if (!b_.round) {
    c_.fill(0, 0, 320, 22, HEAD); c_.text(B, 6, 3, listTitle_.c_str(), GOLD);
    if (money) { Image gi = img("icon_gold"); c_.image(gi, 0, 246, 5); c_.text(M, 314, 3, fmt("%dG", sv.gold).c_str(), GOLD, R); }
    int top = 24, rowh = 43, n = 4;
    if (bag) {
      top = 57; rowh = 47; n = 3;
      static const char* lab[3] = {"武器", "防具", "指輪"};
      for (int i = 0; i < 3; i++) {
        int x = 2 + i * 106; panel(x, 23, 104, 32);
        int it = sv.equip[i];
        c_.text(S, x + 4, 25, lab[i], DIM);
        if (it >= 0) { std::string st = statLine(kd::ITEMS[it]); c_.text(S, x + 100, 25, st.c_str(), MPTXT, R); }
        std::string nm = it >= 0 ? kd::ITEMS[it].name : "なし";
        while (textWidth(S, nm.c_str()) > 96 && nm.size() > 3) nm.resize(nm.size() - 3);
        c_.text(S, x + 4, 39, nm.c_str(), it >= 0 ? INK : OFFC);
      }
    }
    int page = sel_ / n, pages = (cnt + n - 1) / n;
    for (int i = 0; i < n && page * n + i < cnt; i++) {
      const Row& r = rows_[page * n + i]; int y = top + i * rowh; bool s = page * n + i == sel_;
      button(Z_ROW + i, 2, y, 316, rowh - 2, "", s ? TSEL : TN, nullptr, nullptr, false);
      if (!c_.live()) continue;
      int tx = 8;
      if (!r.icon.empty()) { Image im = img(r.icon.c_str()); c_.image(im, 0, 18 - im.w / 2, y + rowh / 2 - 1 - im.h / 2); tx = 36; }
      int rw = c_.text(M, 312, y + 4, r.right.c_str(), r.rightCol, R);
      const Font& nf = textWidth(M, r.name.c_str()) > 300 - tx - rw ? S : M;
      if (r.desc.empty()) { auto ls = wrap(nf, r.name, 306 - tx - rw); for (size_t k = 0; k < ls.size() && k < 2; k++) c_.text(nf, tx, y + (ls.size() > 1 ? 5 : 12) + (int)k * (nf.h() + 2), ls[k].c_str(), s ? GOLD : INK); }
      else {
        c_.text(nf, tx, y + 4 + (M.h() - nf.h()) / 2, r.name.c_str(), s ? GOLD : INK);
        std::string d = r.desc; while (textWidth(S, d.c_str()) > 312 - tx && d.size() > 3) { d.resize(d.size() - 1); while (!d.empty() && ((uint8_t)d.back() & 0xC0) == 0x80) d.pop_back(); if (!d.empty() && (uint8_t)d.back() >= 0xC0) d.pop_back(); }
        c_.text(S, tx, y + 25, d.c_str(), DIM);
      }
    }
    if (cnt == 0 || (money && listKind_ != ListKind::Shop && sv.inv.empty())) c_.text(M, 160, top + 50, "何もない", DIM, C);
    int y = 198;
    backBtn(2, y, 62, 40);
    button(Z_PGUP, 68, y, 36, 40, "", page > 0 ? TN : TOFF, nullptr, nullptr, false); button(Z_PGDN, 106, y, 36, 40, "", page + 1 < pages ? TN : TOFF, nullptr, nullptr, false);
    if (c_.live()) { c_.tri(86, y + 20, 7, 3, page > 0 ? INK : OFFC); c_.tri(124, y + 20, 7, 1, page + 1 < pages ? INK : OFFC); c_.text(S, 158, y + 14, fmt("%d/%d", page + 1, pages ? pages : 1).c_str(), DIM, C); }
    if (bag) {
      bool can = !sv.inv.empty();
      button(Z_SELL, 176, y, 54, 40, sellArmed_ ? "本当に?" : "売る", !can ? TOFF : sellArmed_ ? TWARN : TN, sellArmed_ ? &S : nullptr, nullptr, false);
      button(Z_OK, 234, y, 84, 40, actLabel.c_str(), actTone);
    } else if (hasAct) button(Z_OK, 176, y, 142, 40, actLabel.c_str(), actTone, textWidth(M, actLabel.c_str()) > 134 ? &S : nullptr);
    return;
  }
  // StopWatch: 選んだ行がいつも中央
  int cx = b_.w / 2;
  c_.text(B, cx, 30, listTitle_.c_str(), GOLD, C);
  if (money) { std::string s = fmt("%dG", sv.gold); int w = textWidth(S, s.c_str()) + 20; Image gi = img("icon_gold"); c_.image(gi, 0, cx - w / 2, 60); c_.text(S, cx - w / 2 + 20, 60, s.c_str(), GOLD); }
  for (int k = 0; k < 2; k++) {
    int i = sel_ + (k ? 1 : -1), y = k ? 322 : 122;
    if (i < 0 || i >= cnt) continue;
    const Row& r = rows_[i]; int w = 2 * halfW(y + (k ? 25 : -25), 226) - 28;
    zone(Z_ROW + k, cx - w / 2, y - 25, w, 50, false);
    if (!c_.live()) continue;
    c_.roundRect(cx - w / 2, y - 25, w, 50, 10, PANEL, rgb(70, 60, 40), 2);
    int tx = cx - w / 2 + 16;
    if (!r.icon.empty()) { Image im = img(r.icon.c_str()); c_.image(im, 0, cx - w / 2 + 28 - im.w / 2, y - im.h / 2); tx = cx - w / 2 + 52; }
    int rw = c_.text(S, cx + w / 2 - 12, y - 8, r.right.c_str(), DIM, R);
    std::string nm = r.name; const Font& nf = textWidth(M, nm.c_str()) > cx + w / 2 - 24 - rw - tx ? S : M;
    while (textWidth(nf, nm.c_str()) > cx + w / 2 - 24 - rw - tx && nm.size() > 3) { nm.pop_back(); while (!nm.empty() && ((uint8_t)nm.back() & 0xC0) == 0x80) nm.pop_back(); if (!nm.empty() && (uint8_t)nm.back() >= 0xC0) nm.pop_back(); }
    c_.text(nf, tx, y - nf.h() / 2, nm.c_str(), DIM);
    c_.tri(cx, y + (k ? 34 : -34), 8, k ? 1 : 3, DIM);
  }
  int y = 222;
  if (c_.live()) c_.roundRect(26, y - 62, b_.w - 52, 124, 14, PANEL_HI, GOLD, 3);
  if (cnt > 0 && sel_ < cnt && c_.live()) {
    const Row& r = rows_[sel_]; int tx = 40;
    if (!r.icon.empty()) { Image im = img(r.icon.c_str()); c_.image(im, 0, 60 - im.w / 2, y - 30 - im.h / 2); tx = 92; }
    int rw = c_.text(M, b_.w - 40, y - 20, r.right.c_str(), r.rightCol, R);
    if (r.desc.empty()) { auto ls = wrap(S, r.name, b_.w - 80 - tx + 40); for (size_t k = 0; k < ls.size() && k < 4; k++) c_.text(S, tx, y - 50 + (int)k * 20, ls[k].c_str(), GOLD); }
    else {
      const Font& nf = textWidth(M, r.name.c_str()) > b_.w - 40 - tx ? Sb : M;
      c_.text(nf, tx, y - 50 + (24 - nf.h()) / 2, r.name.c_str(), GOLD);
      auto ls = wrap(S, r.desc, b_.w - 40 - tx - rw - 12, b_.w - 88);
      for (size_t k = 0; k < ls.size() && k < 3; k++) c_.text(S, k == 0 ? tx : 40, y - 18 + (int)k * 19 + (k ? 2 : 0), ls[k].c_str(), INK);
    }
    c_.text(S, 40, y + 40, fmt("%d/%d", sel_ + 1, cnt).c_str(), DIM);
    badge(b_.w - 160, y + 48, 0, false); c_.text(S, b_.w - 146, y + 40, "次", DIM); badge(b_.w - 106, y + 48, 0, true); c_.text(S, b_.w - 92, y + 40, "前", DIM);
  } else if (c_.live()) c_.text(M, cx, y - 12, "何もない", DIM, C);
  if (bag) {
    pill(Z_BACK, cx - 110, 396, 92, 48, "戻る", TN, &S, 1, true);
    pill(Z_SELL, cx, 404, 100, 48, sellArmed_ ? "本当に?" : "売る", sv.inv.empty() ? TOFF : sellArmed_ ? TWARN : TN, &S);
    pill(Z_OK, cx + 110, 396, 100, 48, listAction_ == "装備する" ? "装備" : listAction_.c_str(), actTone, &S, 1, false);
  } else if (hasAct) {
    std::string a = listAction_ == "買って装備" ? "買う" : listAction_ == "強化する" ? "強化" : listAction_ == "仲間にする" ? "仲間に" : listAction_;
    pill(Z_BACK, cx - 62, 400, 112, 50, "戻る", TN, nullptr, 1, true); pill(Z_OK, cx + 62, 400, 112, 50, a.c_str(), actTone, nullptr, 1, false);
  } else pill(Z_BACK, cx, 404, 150, 50, "戻る", TN, nullptr, 1, true);
}

// ---------------- ワープゲート ----------------
void App::drawGate() {
  const kd::GateChoice& gc = g_.gate;
  auto open = [&](int f) { for (int x : gc.floors) if (x == f) return true; return false; };
  if (zoning_ && gateSel_ == -2) gateSel_ = !gc.floors.empty() ? gc.floors.back() : (gc.withTown ? -1 : -2);
  std::string go = gateSel_ == -1 ? "地上(町)へ" : gateSel_ > 0 ? fmt("%dF へワープ", gateSel_) : "行き先がない";
  if (!b_.round) {
    c_.fill(0, 0, 320, 22, HEAD); c_.text(B, 6, 3, "ワープゲート", PURPLE); c_.text(S, 314, 6, "中ボスを倒した階へ行ける", DIM, R);
    button(Z_GATE, 4, 26, 312, 40, "地上(町)へ戻る", !gc.withTown ? TOFF : gateSel_ == -1 ? TSEL : TN, nullptr, nullptr, false);
    for (int i = 0; i < 9; i++) {
      int x = 4 + (i % 5) * 63, y = 70 + (i / 5) * 62, f = (i + 1) * 10; bool ok = open(f);
      Tone t = !ok ? TOFF : gateSel_ == f ? TSEL : TN;
      button(Z_GATE + i + 1, x, y, 60, 58, "", t, nullptr, nullptr, false);
      c_.text(B, x + 30, y + 12, fmt("%dF", f).c_str(), toneInk(t), C); c_.text(S, x + 30, y + 36, ok ? kThemeShort[i] : "未解放", ok ? toneInk(t) : OFFC, C);
    }
    backBtn(2, 198, 62, 40);
    button(Z_OK, 68, 198, 250, 40, go.c_str(), gateSel_ == -2 ? TOFF : TP, &B);
    return;
  }
  int cx = b_.w / 2;
  for (int i = 1; i <= 9; i++) {
    float a = (-90 + i * 36) * 0.0174533f; int x = (int)(cx + 176 * cosf(a)), y = (int)(cx + 176 * sinf(a)), f = i * 10; bool ok = open(f);
    Tone t = !ok ? TOFF : gateSel_ == f ? TSEL : TN;
    discBtn(Z_GATE + i, x, y, 40, t, 255, false); c_.text(Sb, x, y - 8, fmt("%dF", f).c_str(), toneInk(t), C);
  }
  Tone tt = !gc.withTown ? TOFF : gateSel_ == -1 ? TSEL : TN;
  discBtn(Z_GATE, cx, 57, 40, tt, 255, false); c_.text(Sb, cx, 41, "地上", toneInk(tt), C); c_.text(S, cx, 59, "(町)", DIM, C);
  c_.text(Sb, cx, 128, "ワープゲート", PURPLE, C); c_.text(S, cx, 152, "行き先", DIM, C);
  c_.text(Lg, cx, 172, gateSel_ == -1 ? "地上" : gateSel_ > 0 ? fmt("%dF", gateSel_).c_str() : "--", GOLD, C);
  c_.text(M, cx, 212, gateSel_ == -1 ? "旅の始まりの町" : gateSel_ > 0 ? kd::themeOf(gateSel_).name : "中ボスを倒すと開く", INK, C);
  pill(Z_OK, cx, 272, 190, 56, "ワープ", gateSel_ == -2 ? TOFF : TP, nullptr, 1, false); pill(Z_BACK, cx, 336, 150, 48, "戻る", TN, nullptr, 1, true);
}

// ---------------- 地図 ----------------
void App::drawMap() {
  zone(Z_ANY, 0, 0, b_.w, b_.h, false);
  if (!c_.live()) return;
  int cell = b_.round ? 6 : 5, ox = (b_.w - kd::MW * cell) / 2, oy = b_.round ? (b_.h - kd::MH * cell) / 2 : 22 + (198 - kd::MH * cell) / 2 + 1;
  std::string title = placeName();
  if (b_.round) c_.text(B, b_.w / 2, 30, title.c_str(), GOLD, C);
  else { c_.fill(0, 0, 320, 22, HEAD); c_.text(B, 6, 3, (title + "の地図").c_str(), GOLD); c_.text(S, 314, 6, "どこでも押すと閉じる", DIM, R); }
  const kd::MapState& m = g_.map; const kd::DungeonState& d = g_.dun;
  auto seen = [&](int x, int y) { return x >= 0 && y >= 0 && x < kd::MW && y < kd::MH && (seen_[y][x >> 3] >> (x & 7) & 1); };
  for (int y = 0; y < kd::MH; y++) {
    int sy = oy + y * cell;
    if (sy + cell <= c_.cy0 || sy >= c_.cy1) continue;
    for (int x = 0; x < kd::MW; x++) {
      if (!seen(x, y)) continue;
      uint8_t t = m.grid[y][x]; uint16_t col;
      if (t == kd::T_WALL || t == kd::T_LOCKDOOR) {
        bool nb = false;
        for (int dy = -1; dy <= 1 && !nb; dy++) for (int dx = -1; dx <= 1; dx++) { int xx = x + dx, yy = y + dy; if (xx >= 0 && yy >= 0 && xx < kd::MW && yy < kd::MH && m.grid[yy][xx] != kd::T_WALL) { nb = true; break; } }
        if (!nb) continue;
        col = t == kd::T_LOCKDOOR ? rgb(120, 90, 60) : rgb(70, 62, 48);
      } else col = t == kd::T_WATER ? rgb(40, 70, 120) : t == kd::T_POISON ? rgb(60, 110, 50) : t == kd::T_PIT ? rgb(30, 26, 22) : t == kd::T_PILLAR ? rgb(100, 94, 80) : rgb(150, 136, 100);
      c_.fill(ox + x * cell, sy, cell, cell, col);
    }
  }
  auto mark = [&](int x, int y, uint16_t col) { if (seen(x, y)) { c_.fill(ox + x * cell - 1, oy + y * cell - 1, cell + 2, cell + 2, BLACK); c_.fill(ox + x * cell, oy + y * cell, cell, cell, col); } };
  mark(m.exit.x, m.exit.y, CYAN);
  if (m.upstairs.has) mark(m.upstairs.x, m.upstairs.y, GREEN);
  if (m.gate.has) mark(m.gate.x, m.gate.y, PURPLE);
  if (m.savept.has) mark(m.savept.x, m.savept.y, GOLD);
  for (auto& ch : d.chests) if (!ch.open) mark(ch.tx, ch.ty, ORANGE);
  for (auto& e : d.enemies) if (!e.dead && abs(e.tx - d.player.tx) <= 10 && abs(e.ty - d.player.ty) <= 5) mark(e.tx, e.ty, RED);
  c_.fill(ox + d.player.tx * cell - 2, oy + d.player.ty * cell - 2, cell + 4, cell + 4, BLACK); c_.fill(ox + d.player.tx * cell - 1, oy + d.player.ty * cell - 1, cell + 2, cell + 2, WHITE);
  static const char* lab[5] = {"自分", "降りる", "上る", "宝箱", "敵"}; const uint16_t cols[5] = {WHITE, CYAN, GREEN, ORANGE, RED};
  if (b_.round) {
    static const int xs[5] = {78, 136, 210, 268, 332};
    for (int i = 0; i < 5; i++) { c_.fill(xs[i], 366, 10, 10, cols[i]); c_.text(S, xs[i] + 14, 362, lab[i], DIM); }
    pill(Z_NONE, b_.w / 2, 410, 150, 48, "閉じる", TN, nullptr, 1, true);
  } else for (int i = 0; i < 5; i++) { int x = 6 + i * 62; c_.fill(x, 228, 7, 7, cols[i]); c_.text(S, x + 10, 225, lab[i], DIM); }
}

// ---------------- メニュー ----------------
void App::drawMenu() {
  const kd::Save& sv = g_.save; kd::Derived dv = g_.derived();
  bool dun = menuFrom_ == Scr::Dungeon;
  std::string st = fmt("攻%d 魔%d 守%d", (int)dv.atk, (int)dv.mag, (int)dv.def);
  double xf = (double)sv.xp / kd::Game::xpNeed(sv.lv);
  static const char* labs[6] = {"袋・装備", "地図", "技の説明", "これまでの記録", "設定", "あそびかた"};
  if (!b_.round) {
    c_.fill(0, 0, 320, 22, HEAD); c_.text(B, 6, 3, "メニュー", GOLD);
    if (dun) c_.text(S, 314, 6, fmt("%dF ・ %d ターン", g_.dun.floor, g_.dun.turn).c_str(), DIM, R);
    panel(2, 24, 316, 36);
    c_.text(S, 8, 28, (fmt("%s Lv%d   ", kd::JOBS[sv.job].name, sv.lv) + st + " 速" + num1(dv.spd)).c_str(), INK);
    c_.text(S, 8, 42, fmt("次のLvまで %d", kd::Game::xpNeed(sv.lv) - sv.xp).c_str(), DIM); bar(104, 44, 208, 8, xf, rgb(126, 200, 255), rgb(20, 30, 40));
    for (int i = 0; i < 6; i++) button(Z_MENUI + i, 2 + (i % 2) * 159, 64 + (i / 2) * 45, 157, 42, labs[i], i == 1 && !dun ? TOFF : TN);
    backBtn(2, 198, 62, 40);
    button(Z_QUIT, 68, 198, 250, 40, "中断しておわる", TN);
    return;
  }
  int cx = b_.w / 2;
  static const char* icons[6] = {"icon_leather", "gate", "icon_staff", "icon_exp", "icon_ring_def", "icon_orb"};
  static const char* sl[6] = {"袋・装備", "地図", "技の説明", "記録", "設定", "遊び方"};
  for (int i = 0; i < 6; i++) {
    float a = (-90 + i * 60) * 0.0174533f; int x = (int)(cx + 160 * cosf(a)), y = (int)(cx + 160 * sinf(a));
    Tone t = i == 1 && !dun ? TOFF : TN;
    discBtn(Z_MENUI + i, x, y, 48, t, 255);
    Image im = img(icons[i]); c_.image(im, 0, x - im.w / 2, y - 16 - im.h / 2, false, t == TOFF ? TintDim : TintNone);
    c_.text(S, x, y + 4, sl[i], focused(Z_MENUI + i) ? GOLD : toneInk(t), C);
  }
  c_.text(Sb, cx, 168, fmt("%s Lv%d", kd::JOBS[sv.job].name, sv.lv).c_str(), GOLD, C); c_.text(S, cx, 190, st.c_str(), INK, C);
  if (dun) c_.text(S, cx, 208, fmt("%dF ・ %dターン", g_.dun.floor, g_.dun.turn).c_str(), DIM, C);
  bar(cx - 60, 230, 120, 8, xf, rgb(126, 200, 255), rgb(20, 30, 40));
  pill(Z_BACK, cx, 266, 120, 48, "戻る", TN, &S, 1, true);
  pill(Z_QUIT, cx, 316, 120, 40, "おわる", TN, &S);
}

// ---------------- あそびかた ----------------
void App::drawHelp() {
  static const char* const pagesC[4][11] = {
    {"動く・戦う", "・画面を押すと、自分から見たその向きへ 1 歩。", "・その向きのとなりに敵がいれば攻撃する。", "・押したままで歩き続ける。敵が見えたら止まる。", "・はじくと向きだけ変わる(ターンは進まない)。",
     "・「攻撃」は向いているマスへ。弓や槍はこれで撃つ。", "ターン", "・自分が動くまで敵は動かない。じっくり考えてよい。", "・赤いマス = 次に敵が突進してくる道。横へよける。", "・敵の弾は 1 ターンに 1 マス進む。", nullptr},
    {"階段・ゲート・中ボス", "・降り階段を踏むと「降りる / 留まる」を選べる。", "・上り階段(緑の矢印)の上で「上る」と 1 階上へ。", "・10 階ごとに中ボスが階段とゲートを守っている。", "・となりで「話す」を押すと戦いが始まる。",
     "・倒すとその階のワープゲートが開き、町と行き来できる。", "・セーブポイントは踏むと記録される。", "ボタン", "・技は MP を使い、使った後しばらく待ちが要る。", "・薬は使うと 1 ターン進む。上の帯を押すとメニュー。", nullptr},
    {"町", "・武器・防具・指輪は買うとその場で装備する。", "・召喚獣舎は召喚士の獣を強くする。", "・古物商は持ち物を半額で買い取る。", "・宿屋は 100G で全回復してセーブする。", "倒れたとき",
     "・装備・金・持ち物を全部失う。", "・レベルと、開いたワープゲートは残る。", "・HP と MP は全回復して町へ戻る。", "ゴール", "・100 階の唐揚げ魔王を倒し、伝説の唐揚げを取り戻す。"},
    {"ジョブ", "・勇者: 武器を使うほどその武器が強くなる。", "・聖騎士: 神聖の盾で次の敵の番のダメージを 75% 減らす。", "・賢者: 魔法を撃つほど魔力が上がる。", "  メニューの「技の説明」から羽ばたく風で飛べる。",
     "・召喚士: 召喚獣が毎ターン自分で戦い、育つ。", "・無職: 初めは弱いが、育つのが誰よりも速い。", "地図", "・メニューの「地図」で、歩いて見た所を確かめられる。", "・画面の外の近い敵は、ふちの赤い三角で分かる。", nullptr}};
  static const char* const pagesR[4][9] = {
    {"動く・戦う", "画面を押すと、自分から見た", "その向きへ 1 歩。となりに敵がいれば攻撃。", "押したままで歩き続ける。敵が見えたら止まる。", "はじくと向きだけ変わる(ターンは進まない)。", "黄のキー = 攻撃(向いているマス)。長押しで待機。",
     "青のキー = 技1。長押しでメニュー。", "赤いマス = 敵が突進してくる道。横へよける。", "敵の弾は 1 ターンに 1 マス進む。"},
    {"階段・ゲート・中ボス", "降り階段を踏むと", "「降りる / 留まる」を選べる。", "上り階段(緑の矢印)の上で「上る」と 1 階上へ。", "10 階ごとに中ボスが階段とゲートを守る。", "となりで「話す」を押すと戦いが始まる。",
     "倒すとワープゲートが開き、町と行き来できる。", "技は MP を使い、使った後は待ちが要る。", "薬は使うと 1 ターン進む。"},
    {"町・倒れたとき", "武器・防具・指輪は", "買うとその場で装備する。", "古物商は持ち物を半額で買い取る。", "宿屋は 100G で全回復してセーブする。", "倒れると装備・金・持ち物を全部失う。",
     "レベルと、開いたワープゲートは残る。", "100 階の唐揚げ魔王を倒し、", "伝説の唐揚げを取り戻す。"},
    {"ジョブ・地図", "勇者: 武器を使うほど強くなる。", "聖騎士: 神聖の盾でダメージを 75% 減らす。", "賢者: 魔法を撃つほど魔力が上がる。", "召喚士: 召喚獣が自分で戦い、育つ。", "無職: 初めは弱いが、育つのが速い。",
     "メニューの「地図」で歩いた所を確かめられる。", "画面の外の近い敵は、", "ふちの赤い三角で分かる。"}};
  auto head = [](const char* s) { return s && (uint8_t)s[0] != 0xE3 ? true : (s && strncmp(s, "・", 3) != 0 && strncmp(s, "「", 3) != 0); };
  if (!b_.round) {
    c_.fill(0, 0, 320, 22, HEAD); c_.text(B, 6, 3, "あそびかた", GOLD); c_.text(S, 314, 6, fmt("%d/4", helpPage_ + 1).c_str(), DIM, R);
    for (int i = 0; i < 11; i++) { const char* l = pagesC[helpPage_][i]; if (!l) continue; bool h = strncmp(l, "・", 3) != 0 && l[0] != ' '; c_.text(S, 8, 27 + i * 15, l, h ? GOLD : INK); }
    backBtn(2, 198, 62, 40);
    button(Z_PREV, 176, 198, 68, 40, "前へ", helpPage_ > 0 ? TN : TOFF); button(Z_NEXT, 250, 198, 68, 40, "次へ", helpPage_ < 3 ? TP : TOFF);
    (void)head;
    return;
  }
  int cx = b_.w / 2;
  c_.text(B, cx, 30, fmt("あそびかた %d/4", helpPage_ + 1).c_str(), GOLD, C);
  for (int i = 0; i < 9; i++) c_.text(S, cx, 72 + i * 32, pagesR[helpPage_][i], i == 0 ? GOLD : INK, C);
  pill(Z_BACK, cx - 62, 400, 112, 50, "戻る", TN, nullptr, 1, true); pill(Z_NEXT, cx + 62, 400, 112, 50, "次へ", helpPage_ < 3 ? TP : TOFF, nullptr, 0, false);
}

// ---------------- 倒れた・クリア ----------------
void App::drawGameOver() {
  backdrop("bg_title", 205);
  if (c_.live()) c_.blend(c_.cx0, c_.cy0, c_.cx1 - c_.cx0, c_.cy1 - c_.cy0, rgb(60, 0, 0), 76);
  const char* grandma = "「死んでしまうとは情け無い。伝説のからあげへの道は遠いのぉ。」";
  int cx = b_.w / 2;
  if (!b_.round) {
    c_.textOutlined(XL, cx, 14, "倒れた…", RED, C);
    auto a = wrap(M, grandma, 288); for (size_t i = 0; i < a.size() && i < 2; i++) c_.text(M, cx, 76 + (int)i * 19, a[i].c_str(), INK, C);
    auto l = wrap(S, g_.gameoverReason, 296); for (size_t i = 0; i < l.size() && i < 2; i++) c_.text(S, cx, 124 + (int)i * 14, l[i].c_str(), DIM, C);
    c_.text(M, cx, 160, fmt("最深記録 %dF", g_.save.maxFloor).c_str(), GOLD, C);
    button(Z_OK, 60, 190, 200, 44, "町へ戻る", TP, &B);
    return;
  }
  c_.textOutlined(XL, cx, 56, "倒れた…", RED, C);
  auto a = wrap(M, grandma, 380); for (size_t i = 0; i < a.size() && i < 3; i++) c_.text(M, cx, 150 + (int)i * 30, a[i].c_str(), INK, C);
  auto l = wrap(S, g_.gameoverReason, 400); for (size_t i = 0; i < l.size() && i < 3; i++) c_.text(S, cx, 250 + (int)i * 20, l[i].c_str(), DIM, C);
  c_.text(M, cx, 322, fmt("最深記録 %dF", g_.save.maxFloor).c_str(), GOLD, C);
  pill(Z_OK, cx, 392, 220, 58, "町へ戻る", TP, nullptr, 1, false);
}
void App::drawClear() {
  backdrop("bg_clear", 102);
  int cx = b_.w / 2; Image k = img("icon_karaage");
  std::string fin = fmt("最終: %s Lv%d ・ クリア後も遊べる", kd::JOBS[g_.save.job].name, g_.save.lv);
  if (!b_.round) {
    c_.textOutlined(Lg, cx, 12, "伝説の唐揚げ、奪還!", GOLD, C, rgb(60, 30, 0));
    c_.image(k, 0, cx - k.w / 2, 80 - k.h / 2);
    c_.textOutlined(M, cx, 120, "唐揚げ魔王を倒し、", INK, C); c_.textOutlined(M, cx, 139, "黄金の唐揚げを手にした。", INK, C);
    c_.textOutlined(S, cx, 164, fin.c_str(), DIM, C);
    button(Z_OK, 60, 190, 200, 44, "町へ戻る", TP, &B);
    return;
  }
  c_.textOutlined(Lg, cx, 50, "伝説の唐揚げ", GOLD, C, rgb(60, 30, 0)); c_.textOutlined(Lg, cx, 86, "奪還!", GOLD, C, rgb(60, 30, 0));
  c_.image(k, 0, cx - k.w / 2, 190 - k.h / 2);
  c_.textOutlined(M, cx, 256, "唐揚げ魔王を倒し、", INK, C); c_.textOutlined(M, cx, 286, "黄金の唐揚げを手にした。", INK, C);
  c_.textOutlined(S, cx, 326, fin.c_str(), DIM, C);
  pill(Z_OK, cx, 392, 220, 58, "町へ戻る", TP, nullptr, 1, false);
}

// ---------------- 上に重ねる板 ----------------
void App::drawDialog() {
  zone(Z_BLOCK, 0, 0, b_.w, b_.h, false);
  if (c_.live()) c_.blend(c_.cx0, c_.cy0, c_.cx1 - c_.cx0, c_.cy1 - c_.cy0, BLACK, 150);
  if (!b_.round) {
    int y = 52, h = 128;
    if (c_.live()) { c_.fill(24, y, 272, h, PANEL); c_.frame(24, y, 272, h, GOLD, 2); }
    c_.text(B, 160, y + 10, dlgTitle_.c_str(), GOLD, C); c_.text(M, 160, y + 34, dlgL1_.c_str(), INK, C); c_.text(M, 160, y + 52, dlgL2_.c_str(), INK, C);
    button(Z_DLG_L, 32, y + h - 52, 124, 44, dlgLeft_.c_str(), TN, nullptr, nullptr, false); button(Z_DLG_R, 164, y + h - 52, 124, 44, dlgRight_.c_str(), TP);
    return;
  }
  int cx = b_.w / 2, y = 128, h = 206;
  c_.roundRect(48, y, b_.w - 96, h, 18, PANEL, GOLD, 3);
  c_.text(B, cx, y + 16, dlgTitle_.c_str(), GOLD, C); c_.text(M, cx, y + 54, dlgL1_.c_str(), INK, C); c_.text(M, cx, y + 84, dlgL2_.c_str(), INK, C);
  pill(Z_DLG_L, cx - 88, y + h - 44, 160, 56, dlgLeft_.c_str(), TN, nullptr, 1, true); pill(Z_DLG_R, cx + 88, y + h - 44, 160, 56, dlgRight_.c_str(), TP, nullptr, 1, false);
}
void App::drawPotion() {
  static const char* names[3] = {"HP薬(小)", "HP薬(大)", "エーテル"}; static const char* eff[3] = {"HP+60", "HP+200", "MP+80"}; static const char* ic[3] = {"icon_potion_s", "icon_potion_l", "icon_ethers"};
  zone(Z_BLOCK, 0, 0, b_.w, b_.h, false);
  if (!b_.round) {
    if (c_.live()) { c_.clip(view_.x, view_.y, view_.w, view_.h); c_.blend(view_.x, view_.y, view_.w, view_.h, BLACK, 128); c_.noClip(); }
    int ox = view_.x;
    if (c_.live()) { c_.fill(ox + 8, 76, 248, 112, PANEL); c_.frame(ox + 8, 76, 248, 112, GOLD, 2); }
    c_.text(B, ox + 132, 82, "どれを使う? (1ターン)", GOLD, C);
    for (int i = 0; i < 3; i++) {
      int x = ox + 14 + i * 80, n = potionCount(i); Tone t = n ? TN : TOFF;
      button(Z_POT + i, x, 104, 76, 78, "", t);
      Image im = img(ic[i]); c_.image(im, 0, x + 22 - im.w / 2, 124 - im.h / 2, false, n ? TintNone : TintDim);
      c_.text(B, x + 40, 116, fmt("×%d", n).c_str(), toneInk(focused(Z_POT + i) && n ? TSEL : t)); c_.text(S, x + 38, 142, names[i], toneInk(t), C); c_.text(S, x + 38, 158, eff[i], n ? GREEN : OFFC, C);
    }
    return;
  }
  int cx = b_.w / 2;
  if (c_.live()) c_.blend(c_.cx0, c_.cy0 < 58 ? 58 : c_.cy0, c_.cx1 - c_.cx0, c_.cy1 - (c_.cy0 < 58 ? 58 : c_.cy0), BLACK, 128);
  c_.textOutlined(B, cx, 110, "どれを使う?", GOLD, C); c_.textOutlined(S, cx, 140, "使うと 1 ターン進む", INK, C);
  for (int i = 0; i < 3; i++) {
    int x = cx + (i - 1) * 132, n = potionCount(i); Tone t = n ? TN : TOFF;
    discBtn(Z_POT + i, x, 240, 62, t, 255);
    Image im = img(ic[i]); c_.image(im, 0, x - 14 - im.w / 2, 214 - im.h / 2, false, n ? TintNone : TintDim);
    c_.text(B, x + 6, 202, fmt("×%d", n).c_str(), toneInk(t)); c_.text(S, x, 238, names[i], toneInk(t), C); c_.text(S, x, 260, eff[i], n ? GREEN : OFFC, C);
  }
  pill(Z_BACK, cx, 352, 150, 50, "やめる", TN, nullptr, 1, true);
}
void App::drawStairs() {
  zone(Z_BLOCK, 0, 0, b_.w, b_.h, false);
  std::string q = fmt("%dF へ降りますか?", g_.stairsFrom + 1);
  if (!b_.round) {
    int ox = view_.x;
    if (c_.live()) { c_.fill(ox + 8, 150, 248, 86, PANEL); c_.frame(ox + 8, 150, 248, 86, GOLD, 2); }
    c_.text(B, ox + 132, 157, q.c_str(), CYAN, C);
    button(Z_BACK, ox + 16, 180, 112, 48, "留まる", TN, nullptr, nullptr, false); button(Z_OK, ox + 136, 180, 112, 48, "降りる", TP, &B);
    if (c_.live()) c_.tri(ox + 232, 204, 6, 1, GOLD);
    return;
  }
  int cx = b_.w / 2;
  c_.roundRect(60, 246, b_.w - 120, 146, 18, PANEL, GOLD, 3);
  c_.text(B, cx, 258, q.c_str(), CYAN, C);
  pill(Z_BACK, cx - 84, 340, 152, 64, "留まる", TN, nullptr, 1, true); pill(Z_OK, cx + 84, 340, 152, 64, "降りる", TP, nullptr, 1, false);
}
void App::drawToast() {
  if (toast_.empty() || !c_.live()) return;
  if (!b_.round) {
    int cx = scr_ == Scr::Dungeon ? view_.x + 132 : 160, maxw = scr_ == Scr::Dungeon ? 248 : 300, y1 = scr_ == Scr::Dungeon ? 236 : 194;
    if (textWidth(M, toast_.c_str()) <= maxw) {
      int w = textWidth(M, toast_.c_str()) + 16; c_.fill(cx - w / 2, y1 - 24, w, 24, rgb(12, 10, 8)); c_.frame(cx - w / 2, y1 - 24, w, 24, LINE); c_.text(M, cx, y1 - 20, toast_.c_str(), GOLD, C);
    } else {
      auto ls = wrap(S, toast_, maxw); int n = ls.size() > 3 ? 3 : (int)ls.size(), hh = n * 13 + 8;
      c_.fill(cx - maxw / 2 - 4, y1 - hh, maxw + 8, hh, rgb(12, 10, 8)); c_.frame(cx - maxw / 2 - 4, y1 - hh, maxw + 8, hh, LINE);
      for (int i = 0; i < n; i++) c_.text(S, cx, y1 - hh + 4 + i * 13, ls[i].c_str(), GOLD, C);
    }
    return;
  }
  int cx = b_.w / 2, y = scr_ == Scr::Dungeon ? (bossShown() ? 100 : 64) : 84;
  auto ls = wrap(Sb, toast_, 2 * halfW(y + 8, 205) - 28, 2 * halfW(y + 27, 205) - 28); int n = ls.size() > 3 ? 3 : (int)ls.size(), w = 0;
  for (int i = 0; i < n; i++) { int tw = textWidth(Sb, ls[i].c_str()) + 1; if (tw > w) w = tw; }
  w += 20; int hh = n * 19 + 8;
  c_.roundRect(cx - w / 2, y, w, hh, 8, rgb(12, 10, 8), LINE, 1);
  for (int i = 0; i < n; i++) c_.text(Sb, cx, y + 5 + i * 19, ls[i].c_str(), GOLD, C);
}
void App::drawSpeech() {
  if (speech_.empty()) return;
  bool below = true;   // 話す相手が自分より下にいれば上へ出す
  for (auto& e : g_.dun.enemies) if (!e.dead && (e.mini || e.kind == kd::EnemyKind::Boss) && e.ty > g_.dun.player.ty) below = false;
  if (!c_.live()) return;
  if (!b_.round) {
    int cx = view_.x + 132; auto ls = wrap(M, speech_, 244); int n = ls.size() > 4 ? 4 : (int)ls.size(), hh = 16 + n * 18, top = below ? 236 - hh : 62;
    c_.fill(cx - 128, top, 256, hh, rgb(14, 10, 18)); c_.frame(cx - 128, top, 256, hh, rgb(138, 90, 42), 2);
    int w = textWidth(S, speaker_.c_str()) + 12; c_.fill(cx - w / 2, top - 9, w, 16, rgb(90, 58, 26)); c_.text(S, cx, top - 7, speaker_.c_str(), GOLD, C);
    for (int i = 0; i < n; i++) c_.text(M, cx, top + 11 + i * 18, ls[i].c_str(), rgb(242, 234, 216), C);
    return;
  }
  int cx = b_.w / 2, top = below ? 252 : 76;
  int lim = 9999; for (int i = 0; i < 4; i++) { int v = 2 * halfW(top + 24 + i * 28, 214) - 44; if (v < lim) lim = v; }
  auto ls = wrap(M, speech_, lim); int n = ls.size() > 4 ? 4 : (int)ls.size(), hh = 20 + n * 28, w = textWidth(S, speaker_.c_str()) + 40;
  for (int i = 0; i < n; i++) { int tw = textWidth(M, ls[i].c_str()) + 28; if (tw > w) w = tw; }
  c_.roundRect(cx - w / 2, top, w, hh, 12, rgb(14, 10, 18), rgb(138, 90, 42), 3);
  int tw = textWidth(S, speaker_.c_str()) + 16; c_.roundRect(cx - tw / 2, top - 14, tw, 22, 6, rgb(90, 58, 26), rgb(90, 58, 26), 1); c_.text(S, cx, top - 11, speaker_.c_str(), GOLD, C);
  for (int i = 0; i < n; i++) c_.text(M, cx, top + 14 + i * 28, ls[i].c_str(), rgb(242, 234, 216), C);
  c_.textOutlined(S, cx, top + hh + 6, "押すと閉じる", DIM, C);
}

}  // namespace kdui
