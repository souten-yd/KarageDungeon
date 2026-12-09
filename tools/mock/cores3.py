"""CoreS3（320×240・タッチだけ）の全画面の見本。配置の数値は docs/UI_DESIGN.md 5 章と同じ。"""
from PIL import Image, ImageDraw
from kit import *
import data as D

W, H, BOARD = 320, 240, 'cores3'
VIEW = (0, 24, 264, 240)          # ダンジョンの見える範囲（11×9 マス）
PPX, PPY = 120, 120               # プレイヤーのマスの左上
COLX, COLW, BTNH = 264, 56, 40    # 右のボタンの列


def new(bg=BG):
    return Image.new('RGBA', (W, H), bg + (255,))


def backdrop(name, dark=0.45):
    img = new(); put(img, spr(name, BOARD), 0, 0); shade(img, (0, 0, W, H), (5, 5, 10), dark); return img


def text_btn(img, F, x, y, w, h, label, tone='n', font=None, sub=None):
    button(img, x, y, w, h, tone); f = font or F.M
    if sub:
        f.draw(img, x + w // 2, y + h // 2 - f.h + 1, label, ink(tone), 'c'); F.S.draw(img, x + w // 2, y + h // 2 + 2, sub, DIM if tone != 'off' else OFF, 'c')
    else:
        f.draw(img, x + w // 2, y + (h - f.h) // 2, label, ink(tone), 'c')


def hud(img, F, hp=(96, 120), mp=(22, 30), floor='34F 溶岩洞窟', gold=1280, lv=9, w=264, menu=True):
    rect(img, 0, 0, w, 24, (18, 16, 13)); ImageDraw.Draw(img).line((0, 23, w - 1, 23), fill=LINE)
    for i, (lab, v, col, back) in enumerate((('HP', hp, RED, RED_D), ('MP', mp, BLUE, BLUE_D))):
        y = i * 11 + 1
        F.S.draw(img, 3, y - 1, lab, (255, 150, 150) if i == 0 else (160, 180, 255))
        bar(img, 18, y + 1, 84, 9, v[0] / v[1], col if v[0] / v[1] > 0.3 or i else (255, 120, 40), back)
        F.S.draw(img, 105, y - 1, f'{v[0]}/{v[1]}', INK)
    x = 156 if w <= 264 else 180
    F.S.draw(img, x, 0, floor, GOLD)
    put(img, spr('icon_gold', BOARD), x, 12); F.S.draw(img, x + 14, 11, f'{gold}G', GOLD); F.S.draw(img, x + 58, 11, f'Lv{lv}', DIM)
    if menu:
        for k in range(3):
            rect(img, w - 17, 6 + k * 5, 12, 2, DIM)


def column(img, F, skills=None, cd=(0, 2, 0), mp=22, potion=4, wait='待機', weapon='icon_sword', hot=None):
    skills = skills or D.JOBS[0][4]
    names = D.SKILL_SHORT
    for i in range(6):
        y = i * BTNH
        if i < 3:
            lack = mp < skills[i][1]
            tone = 'off' if cd[i] or lack else ('p' if i == 2 else 'n')
            button(img, COLX, y, COLW, BTNH, 'sel' if hot == i else tone)
            F.B.draw(img, COLX + COLW // 2, y + 4, names[i], ink(tone), 'c')
            if cd[i]:
                F.S.draw(img, COLX + COLW // 2, y + 21, f'あと{cd[i]}', DIM, 'c')
            else:
                F.S.draw(img, COLX + COLW // 2, y + 21, f'MP{skills[i][1]}', (255, 120, 120) if lack else (150, 175, 255), 'c')
        elif i == 3:
            button(img, COLX, y, COLW, BTNH, 'sel' if hot == 3 else 'n')
            put(img, spr('icon_potion_s', BOARD), COLX + 5, y + 8); F.B.draw(img, COLX + 31, y + 12, f'×{potion}', INK)
        elif i == 4:
            tone = 'p' if wait != '待機' else 'n'
            button(img, COLX, y, COLW, BTNH, tone); F.M.draw(img, COLX + COLW // 2, y + 12, wait, ink(tone), 'c')
        else:
            button(img, COLX, y, COLW, BTNH, 'sel' if hot == 5 else 'n')
            put(img, spr(weapon, BOARD), COLX + 2, y + 8); F.S.draw(img, COLX + 27, y + 14, '攻撃', GOLD if hot == 5 else INK)


def toast(img, F, msg, y1=236):
    if F.M.width(msg) <= 248:
        w = F.M.width(msg) + 16; x = 132 - w // 2
        rect(img, x, y1 - 24, w, 24, (12, 10, 8), LINE); F.M.draw(img, 132, y1 - 20, msg, GOLD, 'c')
    else:
        lines = wrap(F.S, msg, [248])
        hh = len(lines) * 13 + 8
        rect(img, 4, y1 - hh, 256, hh, (12, 10, 8), LINE)
        for i, l in enumerate(lines):
            F.S.draw(img, 132, y1 - hh + 4 + i * 13, l, GOLD, 'c')


def dungeon(F, sc=None, **kw):
    img = new()
    draw_dungeon(img, BOARD, sc or D.scene(), VIEW, PPX, PPY, F.Sb, F.S)
    hud(img, F, **{k: v for k, v in kw.items() if k in ('hp', 'mp', 'floor', 'gold', 'lv')})
    column(img, F, **{k: v for k, v in kw.items() if k in ('cd', 'potion', 'wait', 'weapon', 'hot', 'mp_now')})
    return img


def list_screen(F, title, rows, sel, action, gold=1280, page='1/2', action_tone='p', extra=None, top=24, rowh=43, n=4, sell=None):
    """店・売却・袋で共通の一覧。rows = (絵, 名前, 右の文字, 2 行目, 右の色)"""
    img = new()
    rect(img, 0, 0, W, 22, (18, 16, 13)); F.B.draw(img, 6, 3, title, GOLD)
    put(img, spr('icon_gold', BOARD), 246, 5); F.M.draw(img, 314, 3, f'{gold}G', GOLD, 'r')
    if extra:
        extra(img)
    for i, r in enumerate(rows[:n]):
        y = top + i * rowh
        button(img, 2, y, 316, rowh - 2, 'sel' if i == sel else 'n')
        im = spr(r[0], BOARD); put_c(img, im, 18, y + rowh // 2 - 1)
        F.M.draw(img, 36, y + 4, r[1], GOLD if i == sel else INK)
        F.M.draw(img, 312, y + 4, r[2], r[4] if len(r) > 4 else GOLD, 'r')
        F.S.draw(img, 36, y + 25, r[3], DIM)
    y = 198
    text_btn(img, F, 2, y, 62, 40, '戻る', 'n'); tri(img, 12, y + 19, 5, 180, INK)
    text_btn(img, F, 68, y, 36, 40, '', 'n'); tri(img, 86, y + 19, 7, -90, INK)
    text_btn(img, F, 106, y, 36, 40, '', 'n'); tri(img, 124, y + 19, 7, 90, INK)
    F.S.draw(img, 158, y + 13, page, DIM, 'c')
    if sell:
        text_btn(img, F, 176, y, 54, 40, sell, 'n'); text_btn(img, F, 234, y, 84, 40, action, action_tone)
    else:
        text_btn(img, F, 176, y, 142, 40, action, action_tone)
    return img


def dialog(img, F, title, lines, buttons, y=60, h=None):
    h = h or (36 + len(lines) * 18 + 56)
    shade(img, (0, 0, W, H), BLACK, 0.55); panel(img, 24, y, 272, h, True)
    F.B.draw(img, 160, y + 10, title, GOLD, 'c')
    for i, l in enumerate(lines):
        F.M.draw(img, 160, y + 34 + i * 18, l, INK, 'c')
    bw = (272 - 16 - 8 * (len(buttons) - 1)) // len(buttons)
    for i, (lab, tone) in enumerate(buttons):
        text_btn(img, F, 32 + i * (bw + 8), y + h - 52, bw, 44, lab, tone)


# ---- 画面 ----
def s_title(F):
    img = backdrop('bg_title', 0.35)
    F.L.draw(img, 160, 18, '伝説の唐揚げダンジョン', GOLD, 'c', (60, 30, 0))
    F.S.draw(img, 160, 50, '〜100階の深淵から、黄金の唐揚げを取り戻せ〜', INK, 'c', BLACK)
    text_btn(img, F, 40, 84, 240, 52, 'つづきから', 'p', F.B, '勇者 Lv9 ・ 最深 34F')
    text_btn(img, F, 40, 142, 240, 40, 'はじめから', 'n')
    text_btn(img, F, 40, 190, 116, 40, 'あそびかた', 'n'); text_btn(img, F, 164, 190, 116, 40, 'おわる', 'n')
    F.S.draw(img, 316, 226, 'v0.1.0', OFF, 'r')
    return img


def s_job(F, sel=0):
    img = backdrop('bg_title', 0.72)
    for i, j in enumerate(D.JOBS):
        button(img, i * 64, 0, 64, 46, 'sel' if i == sel else 'n')
        im = spr(j[0], BOARD); put(img, im, i * 64 + 32 - im.width // 2, 30 - im.height)
        F.S.draw(img, i * 64 + 32, 31, j[1], GOLD if i == sel else INK, 'c')
    j = D.JOBS[sel]
    panel(img, 2, 48, 316, 148)
    put_c(img, spr('portrait_' + j[0], BOARD), 40, 86)
    F.L.draw(img, 80, 54, j[1], GOLD)
    F.S.draw(img, 80, 82, j[3][:14], DIM); F.S.draw(img, 80, 95, j[3][15:], DIM)
    for i, l in enumerate(wrap(F.S, j[2], [304])[:2]):
        F.S.draw(img, 8, 122 + i * 13, l, INK)
    for i, (n, mp, cd) in enumerate(j[4]):
        F.S.draw(img, 8, 152 + i * 14, ('必殺 ' if i == 2 else f'技{i + 1}  ') + n, GOLD if i == 2 else INK)
        F.S.draw(img, 312, 152 + i * 14, f'MP{mp} 間隔{cd}', (150, 175, 255), 'r')
    text_btn(img, F, 2, 198, 62, 40, '戻る', 'n'); tri(img, 12, 218, 5, 180, INK)
    text_btn(img, F, 68, 198, 250, 40, f'{j[1]}で始める', 'p', F.B)
    return img


def s_town(F):
    img = backdrop('bg_town', 0.4)
    hud(img, F, hp=(120, 120), mp=(30, 30), floor='旅の始まりの町', w=320, menu=False)
    for i, (ic, name, sub) in enumerate(D.TOWN):
        x, y = 4 + (i % 4) * 79, 28 + (i // 4) * 84
        button(img, x, y, 75, 80, 'n')
        im = spr(ic, BOARD); put_c(img, im, x + 37, y + 24)
        F.M.draw(img, x + 37, y + 42, name, INK, 'c'); F.S.draw(img, x + 37, y + 62, sub, GOLD if 'G' in sub else DIM, 'c')
    text_btn(img, F, 4, 198, 75, 40, '袋・装備', 'n', F.S); text_btn(img, F, 83, 198, 75, 40, 'メニュー', 'n', F.S)
    text_btn(img, F, 162, 198, 154, 40, 'ダンジョンへ', 'p', F.B); tri(img, 304, 218, 6, 0, GOLD)
    return img


def s_shop(F):
    rows = [(w[0], w[1], f'{w[4]}G', f'{w[2]}  {w[3]}', GOLD if w[4] <= 1280 else RED) for w in D.WEAPONS]
    return list_screen(F, '武器屋「刃」', rows[:3] + rows[5:], 1, '買って装備 420G', page='1/6')


def s_summon(F):
    rows = [(s[0], s[1], f'{300 + s[3] * 400}G', f'段階{s[3]}/10  {s[2][:17]}') for s in D.SUMMONS]
    return list_screen(F, '召喚獣舎「獣」', rows, 0, '強化する 1500G', gold=2100, page='1/2')


def s_sell(F):
    rows = [(b[0], f'{b[2]} ×{b[3]}', f'{b[5]}G', b[4]) for b in D.BAG]
    return list_screen(F, '古物商「宝」', rows, 2, '売る 230G', page='1/2', action_tone='warn')


def s_inn(F):
    img = s_town(F); dialog(img, F, '宿屋「火」', ['100G で泊まりますか?', '全回復してセーブします'], [('やめる', 'n'), ('泊まる 100G', 'p')], y=52)
    return img


def s_dungeon(F):
    img = dungeon(F); toast(img, F, '溶岩クモに 24 のダメージ'); return img


def s_guide(F):
    """操作の図（説明書きつき）: プレイヤーからの向きで 8 つに分ける"""
    import math
    img = dungeon(F, D.scene(warn=[], bullets=[], floats=[], enemies=[('lava_spider', 9, 5, 0.55, {})]))
    d = ImageDraw.Draw(img, 'RGBA'); cx, cy = 132, 132
    for k in range(8):
        a = math.radians(22.5 + k * 45)
        d.line((cx + 14 * math.cos(a), cy + 14 * math.sin(a), cx + 190 * math.cos(a), cy + 190 * math.sin(a)), fill=(255, 255, 255, 110))
    hud(img, F); column(img, F)
    for k, lab in enumerate('→↘↓↙←↖↑↗'):
        a = math.radians(k * 45); F.M.draw(img, int(cx + 74 * math.cos(a)), int(cy + 70 * math.sin(a)) - 8, lab, WHITE, 'c', BLACK)
    d.ellipse((cx - 14, cy - 14, cx + 14, cy + 14), outline=(255, 255, 255, 200))
    rect(img, 4, 196, 256, 40, (12, 10, 8), LINE)
    F.S.draw(img, 132, 200, '押す = その向きへ1歩 / 敵なら攻撃', INK, 'c'); F.S.draw(img, 132, 215, '長押し = 歩き続ける ・ はじく = 向きだけ', INK, 'c')
    return img


def s_aim(F):
    sc = D.scene(job='hero', facing=7, warn=[], bullets=[], floats=[], aim=[(9, 4), (10, 3), (11, 2)])
    img = dungeon(F, sc, weapon='icon_spear', hot=5); toast(img, F, '向き ↗ ・ 槍は 3 マス貫通')
    return img


def s_potion(F):
    img = dungeon(F, hot=3, hp=(41, 120))
    shade(img, (0, 24, 264, 240), BLACK, 0.5); panel(img, 8, 76, 248, 112, True)
    F.B.draw(img, 132, 82, 'どれを使う? (1ターン)', GOLD, 'c')
    for i, (ic, name, n, eff) in enumerate((('icon_potion_s', 'HP薬(小)', 3, 'HP+60'), ('icon_potion_l', 'HP薬(大)', 0, 'HP+200'), ('icon_ethers', 'エーテル', 1, 'MP+80'))):
        x = 14 + i * 80; tone = 'off' if n == 0 else 'n'
        button(img, x, 104, 76, 78, tone)
        put_c(img, spr(ic, BOARD), x + 22, 124); F.B.draw(img, x + 40, 116, f'×{n}', ink(tone))
        F.S.draw(img, x + 38, 142, name, ink(tone), 'c'); F.S.draw(img, x + 38, 158, eff, GREEN if n else OFF, 'c')
    return img


def s_bag(F):
    rows = [(b[0], f'[{b[1]}] {b[2]} ×{b[3]}', '', b[4]) for b in D.BAG]

    def equip(img):
        for i, (lab, name, st) in enumerate((('武器', '鋼の剣', '攻+6'), ('防具', '革の鎧', '守+4'), ('指輪', 'なし', ''))):
            x = 2 + i * 106; panel(img, x, 23, 104, 32)
            F.S.draw(img, x + 4, 25, lab, DIM); F.S.draw(img, x + 100, 25, st, (150, 175, 255), 'r'); F.S.draw(img, x + 4, 39, name, INK if st else OFF)
    return list_screen(F, '袋・装備', rows, 2, '装備する', page='1/2', extra=equip, top=57, rowh=47, n=3, sell='売る')


def s_gate(F):
    img = new(); rect(img, 0, 0, W, 22, (18, 16, 13)); F.B.draw(img, 6, 3, 'ワープゲート', PURPLE); F.S.draw(img, 314, 6, '中ボスを倒した階へ行ける', DIM, 'r')
    text_btn(img, F, 4, 26, 312, 40, '地上(町)へ戻る', 'n')
    for i in range(9):
        x, y = 4 + (i % 5) * 63, 70 + (i // 5) * 62
        tone = 'sel' if i == 2 else 'n' if i < 3 else 'off'
        button(img, x, y, 60, 58, tone); F.B.draw(img, x + 30, y + 12, f'{(i + 1) * 10}F', ink(tone), 'c')
        F.S.draw(img, x + 30, y + 36, ['地下回廊', '地下墓', '石殿'][i] if i < 3 else '未解放', ink(tone) if i < 3 else OFF, 'c')
    text_btn(img, F, 2, 198, 62, 40, '戻る', 'n'); tri(img, 12, 218, 5, 180, INK)
    text_btn(img, F, 68, 198, 250, 40, '30F へワープ', 'p', F.B)
    return img


def s_stairs(F):
    sc = D.scene(warn=[], bullets=[], floats=[], enemies=[], things=[t for t in D.THINGS if t[0] != 'stairs'] + [('stairs', 8, 5)])
    img = dungeon(F, sc)
    panel(img, 8, 150, 248, 86, True); F.B.draw(img, 132, 157, '35F へ降りますか?', CYAN, 'c')
    text_btn(img, F, 16, 180, 112, 48, '留まる', 'n'); text_btn(img, F, 136, 180, 112, 48, '降りる', 'p', F.B); tri(img, 232, 204, 6, 90, GOLD)
    return img


def speech(img, F, who, text):
    """話す相手が自分より上にいるときは下に出す（相手の絵を隠さない）"""
    lines = wrap(F.M, text, [244])
    hh = 16 + len(lines) * 18; top = 236 - hh
    rect(img, 4, top, 256, hh, (14, 10, 18), (138, 90, 42), 2)
    w = F.S.width(who) + 12; rect(img, 132 - w // 2, top - 9, w, 16, (90, 58, 26)); F.S.draw(img, 132, top - 7, who, GOLD, 'c')
    for i, l in enumerate(lines):
        F.M.draw(img, 132, top + 11 + i * 18, l, (242, 234, 216), 'c')


def boss_bar(img, F, name, frac, col):
    F.S.draw(img, 132, 27, name, GOLD, 'c', BLACK); bar(img, 32, 41, 200, 9, frac, col, (30, 20, 10))


def s_talk(F):
    img = dungeon(F, D.boss_scene(), floor='10F 地下回廊', wait='話す'); toast(img, F, '鼠王がこちらを見ている'); return img


def s_speech(F):
    img = dungeon(F, D.fight_scene(), floor='10F 地下回廊'); speech(img, F, *D.SPEECH); boss_bar(img, F, 'トンネルの鼠王「ゴンタ」[中ボス]', 0.62, (168, 120, 62)); return img


def s_speech_long(F):
    img = dungeon(F, D.fight_scene(), floor='80F 天使の遺跡'); speech(img, F, *D.SPEECH_LONG); return img


def s_toast(F):
    img = dungeon(F, D.scene(floats=[(8, 5, 'LEVEL UP!', GOLD)]), lv=10); toast(img, F, '見透かしメガネ: 隠し部屋の壁が見えるようになった!(金光)'); return img


def s_map(F):
    img = new(); rect(img, 0, 0, W, 22, (18, 16, 13)); F.B.draw(img, 6, 3, '34F 溶岩洞窟の地図', GOLD); F.S.draw(img, 314, 6, 'どこでも押すと閉じる', DIM, 'r')
    minimap(img, D.scene(), 20 + 60, 24 + 50, 5)
    for i, (lab, col) in enumerate((('自分', WHITE), ('降りる', CYAN), ('上る', GREEN), ('宝箱', ORANGE), ('敵', RED), ('ゲート', PURPLE))):
        x = 6 + i * 53; rect(img, x, 228, 7, 7, col); F.S.draw(img, x + 10, 225, lab, DIM)
    return img


def s_menu(F):
    img = new(); rect(img, 0, 0, W, 22, (18, 16, 13)); F.B.draw(img, 6, 3, 'メニュー', GOLD); F.S.draw(img, 314, 6, '34F ・ 132 ターン', DIM, 'r')
    panel(img, 2, 24, 316, 36); F.S.draw(img, 8, 28, '勇者 Lv9   攻32 魔6 守22 速10.4', INK); F.S.draw(img, 8, 42, '次のLvまで 412', DIM); bar(img, 104, 44, 208, 8, 0.6, (126, 200, 255), (20, 30, 40))
    labs = [('袋・装備', 'n'), ('地図', 'n'), ('技の説明', 'n'), ('これまでの記録', 'n'), ('設定', 'n'), ('あそびかた', 'n')]
    for i, (lab, tone) in enumerate(labs):
        text_btn(img, F, 2 + (i % 2) * 159, 64 + (i // 2) * 45, 157, 42, lab, tone)
    text_btn(img, F, 2, 198, 62, 40, '戻る', 'n'); tri(img, 12, 218, 5, 180, INK)
    text_btn(img, F, 68, 198, 250, 40, '中断してタイトルへ', 'n')
    return img


def s_help(F):
    img = new(); rect(img, 0, 0, W, 22, (18, 16, 13)); F.B.draw(img, 6, 3, 'あそびかた', GOLD); F.S.draw(img, 314, 6, '1/4', DIM, 'r')
    lines = [('動く・戦う', GOLD), ('・画面を押すと、自分から見たその向きへ 1 歩。', INK), ('・その向きのとなりに敵がいれば攻撃する。', INK), ('・押したままで歩き続ける。敵が見えたら止まる。', INK),
             ('・はじくと向きだけ変わる(ターンは進まない)。', INK), ('・「攻撃」は向いているマスへ。弓や槍はこれで撃つ。', INK), ('ターン', GOLD),
             ('・自分が動くまで敵は動かない。じっくり考えてよい。', INK), ('・赤いマス = 次に敵が突進してくる道。横へよける。', INK), ('・敵の弾は 1 ターンに 1 マス進む。', INK)]
    for i, (l, c) in enumerate(lines):
        F.S.draw(img, 8, 28 + i * 17, l, c)
    text_btn(img, F, 2, 198, 62, 40, '戻る', 'n'); tri(img, 12, 218, 5, 180, INK)
    text_btn(img, F, 176, 198, 68, 40, '前へ', 'off'); text_btn(img, F, 250, 198, 68, 40, '次へ', 'p')
    return img


def s_gameover(F):
    img = backdrop('bg_title', 0.8); shade(img, (0, 0, W, H), (60, 0, 0), 0.3)
    F.L.scaled(2).draw(img, 160, 14, '倒れた…', RED, 'c', BLACK)
    for i, l in enumerate(wrap(F.M, '「' + D.GRANDMA + '」', [288])):
        F.M.draw(img, 160, 76 + i * 19, l, INK, 'c')
    for i, l in enumerate(wrap(F.S, D.LOST, [296])):
        F.S.draw(img, 160, 124 + i * 14, l, DIM, 'c')
    F.M.draw(img, 160, 160, '最深記録 34F', GOLD, 'c')
    text_btn(img, F, 60, 190, 200, 44, '町へ戻る', 'p', F.B)
    return img


def s_clear(F):
    img = backdrop('bg_clear', 0.4)
    F.L.draw(img, 160, 12, '伝説の唐揚げ、奪還!', GOLD, 'c', (60, 30, 0))
    put_c(img, spr('icon_karaage', BOARD), 160, 80)
    F.M.draw(img, 160, 120, '唐揚げ魔王を倒し、', INK, 'c', BLACK); F.M.draw(img, 160, 139, '黄金の唐揚げを手にした。', INK, 'c', BLACK)
    F.S.draw(img, 160, 164, '最終: 勇者 Lv58 ・ クリア後も遊べる', DIM, 'c', BLACK)
    text_btn(img, F, 60, 190, 200, 44, '町へ戻る', 'p', F.B)
    return img


SCREENS = [('01-title', s_title), ('02-job', s_job), ('03-town', s_town), ('04-shop', s_shop), ('05-summon', s_summon), ('06-sell', s_sell), ('07-inn', s_inn),
           ('08-dungeon', s_dungeon), ('09-guide', s_guide), ('10-aim', s_aim), ('11-potion', s_potion), ('12-bag', s_bag), ('13-gate', s_gate), ('14-stairs', s_stairs),
           ('15-talk', s_talk), ('16-speech', s_speech), ('17-speech-long', s_speech_long), ('18-toast', s_toast), ('19-map', s_map), ('20-menu', s_menu), ('21-help', s_help),
           ('22-gameover', s_gameover), ('23-clear', s_clear)]
