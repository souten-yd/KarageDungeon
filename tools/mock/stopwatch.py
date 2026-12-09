"""StopWatch（丸い 466×466・タッチと A/B の 2 つのキー）の全画面の見本。配置の数値は docs/UI_DESIGN.md 6 章と同じ。"""
import math
from PIL import Image, ImageDraw
from kit import *
import data as D

W = H = 466; C = 233; R = 226; BOARD = 'stopwatch'     # R = 大事な物を置いてよい半径（ふちから 7px 内側）
PPX, PPY = 217, 189                                   # プレイヤーのマスの左上（中心より 28px 上: 下のボタンの分）
KEY_A, KEY_B = (236, 200, 60), (80, 140, 232)


def half(y, r=R):
    a = abs(y - C); return 0 if a >= r else int(math.sqrt(r * r - a * a))


def new(bg=BG):
    return Image.new('RGBA', (W, H), bg + (255,))


def backdrop(name, dark=0.45):
    img = new(); put(img, spr(name, BOARD), 0, 0); shade(img, (0, 0, W, H), (5, 5, 10), dark); return img


def badge(img, F, x, y, key, hold=False):
    """キーの印。塗った丸 = 押す、二重の丸 = 長押し"""
    col = KEY_A if key == 'A' else KEY_B; d = ImageDraw.Draw(img)
    if hold:
        d.ellipse((x - 10, y - 10, x + 10, y + 10), outline=col, width=2); d.ellipse((x - 6, y - 6, x + 6, y + 6), fill=col)
    else:
        d.ellipse((x - 10, y - 10, x + 10, y + 10), fill=col); F.S.draw(img, x, y - 8, key, BLACK, 'c')


def pill(img, F, cx, cy, w, h, label, tone='n', font=None, key=None, hold=False):
    fill = {'n': PANEL, 'p': PANEL_HI, 'off': PANEL_OFF, 'sel': PANEL_HI, 'warn': (70, 26, 22)}[tone]
    edge = {'n': LINE, 'p': GOLD, 'off': (56, 50, 40), 'sel': GOLD, 'warn': RED}[tone]
    ImageDraw.Draw(img).rounded_rectangle((cx - w // 2, cy - h // 2, cx + w // 2, cy + h // 2), radius=h // 2 if h < 60 else 16, fill=fill, outline=edge, width=3 if tone in ('p', 'sel', 'warn') else 2)
    f = font or F.M
    off = 12 if key else 0
    f.draw(img, cx + off, cy - f.h // 2, label, ink(tone), 'c')
    if key:
        badge(img, F, cx - f.width(label) // 2 - 4, cy, key, hold)


def disc(img, cx, cy, r, tone='n', alpha=235):
    fill = {'n': PANEL, 'p': PANEL_HI, 'off': PANEL_OFF, 'sel': PANEL_HI}[tone]; edge = {'n': LINE, 'p': GOLD, 'off': (56, 50, 40), 'sel': GOLD}[tone]
    ov = Image.new('RGBA', img.size, (0, 0, 0, 0))
    ImageDraw.Draw(ov).ellipse((cx - r, cy - r, cx + r, cy + r), fill=fill + (alpha,), outline=edge + (255,), width=3 if tone in ('p', 'sel') else 2)
    img.alpha_composite(ov)


def arc(img, r0, r1, a0, a1, col):
    """輪の一部。角度は度（0 = 右、時計回り。PIL と同じ）"""
    ImageDraw.Draw(img).arc((C - r1, C - r1, C + r1, C + r1), a0, a1, fill=col, width=r1 - r0)


def ring(img, hp, mp):
    arc(img, 221, 233, 0, 360, (10, 9, 8))
    arc(img, 222, 232, 100, 260, RED_D); arc(img, 222, 232, 280, 440, BLUE_D)
    f = hp[0] / hp[1]; arc(img, 222, 232, 100, 100 + 160 * f, RED if f > 0.3 else (255, 120, 40))
    f = mp[0] / mp[1]; arc(img, 222, 232, 440 - 160 * f, 440, BLUE)


def cap(img, F, floor, hp, mp):
    ov = Image.new('RGBA', img.size, (0, 0, 0, 0)); d = ImageDraw.Draw(ov)
    d.pieslice((C - 221, C - 221, C + 221, C + 221), 180, 360, fill=(10, 9, 8, 215))
    ov.paste((0, 0, 0, 0), (0, 58, W, H)); img.alpha_composite(ov)
    F.Sb.draw(img, C, 14, floor, GOLD, 'c')
    s1, s2 = f'HP {hp[0]}/{hp[1]}', f'MP {mp[0]}/{mp[1]}'
    w = F.S.width(s1 + '  ' + s2); x = C - w // 2
    F.S.draw(img, x, 35, s1, (255, 150, 150)); F.S.draw(img, x + F.S.width(s1 + '  '), 35, s2, (160, 185, 255))


ARC_R, ARC_D, ARC_STEP = 182, 64, 21


def arc_pos(i):
    a = math.radians(90 + (3 - i) * ARC_STEP); return int(C + ARC_R * math.cos(a)), int(C + ARC_R * math.sin(a))


def buttons(img, F, cd=(0, 2, 0), mp=22, potion=4, wait='待機', weapon='icon_sword', hot=None, dim=False):
    skills = D.JOBS[0][4]
    for i in range(7):
        x, y = arc_pos(i); r = ARC_D // 2
        if dim:
            disc(img, x, y, r, 'off', 150); continue
        if i == 0:
            disc(img, x, y, r, 'n')
            for k in range(3):
                rect(img, x - 12, y - 10 + k * 8, 24, 3, INK)
        elif i == 1:
            disc(img, x, y, r, 'sel' if hot == 1 else 'n'); put_c(img, spr('icon_potion_s', BOARD), x, y - 7); F.S.draw(img, x, y + 9, f'×{potion}', INK, 'c')
        elif i <= 4:
            k = i - 2; lack = mp < skills[k][1]; tone = 'off' if cd[k] or lack else ('p' if k == 2 else 'n')
            disc(img, x, y, r, tone); F.M.draw(img, x, y - 23, D.SKILL_SHORT[k], ink(tone), 'c')
            F.S.draw(img, x, y + 4, f'あと{cd[k]}' if cd[k] else f'MP{skills[k][1]}', DIM if cd[k] else (255, 120, 120) if lack else (150, 175, 255), 'c')
        elif i == 5:
            tone = 'p' if wait != '待機' else 'n'; disc(img, x, y, r, tone); F.M.draw(img, x, y - 12, wait, ink(tone), 'c')
        else:
            disc(img, x, y, r, 'sel' if hot == 6 else 'n'); put_c(img, spr(weapon, BOARD), x, y - 8); F.S.draw(img, x, y + 9, '攻撃', INK, 'c')


def toast(img, F, msg, y=64):
    lines = wrap(F.Sb, msg, [2 * half(y + 8, 205) - 24, 2 * half(y + 26, 205) - 24])
    hh = len(lines) * 19 + 8; w = max(F.Sb.width(l) for l in lines) + 20
    ImageDraw.Draw(img).rounded_rectangle((C - w // 2, y, C + w // 2, y + hh), radius=8, fill=(12, 10, 8), outline=LINE)
    for i, l in enumerate(lines):
        F.Sb.draw(img, C, y + 5 + i * 19, l, GOLD, 'c')


def dungeon(F, sc=None, hp=(96, 120), mp=(22, 30), floor='34F 溶岩洞窟', **kw):
    img = new()
    draw_dungeon(img, BOARD, sc or D.scene(), (0, 0, W, H), PPX, PPY, F.Sb, F.S, ring=(C, C, 218))
    cap(img, F, floor, hp, mp); buttons(img, F, **kw); ring(img, hp, mp)
    return img


def header(img, F, title, sub=None, col=GOLD):
    F.B.draw(img, C, 30, title, col, 'c')
    if sub:
        F.S.draw(img, C, 60, sub, DIM, 'c')


def gold_line(img, F, gold, y=60):
    s = f'{gold}G'; w = F.S.width(s) + 20
    put(img, spr('icon_gold', BOARD), C - w // 2, y); F.S.draw(img, C - w // 2 + 20, y, s, GOLD)


def footer(img, F, action=None, tone='p', back='戻る'):
    if action:
        pill(img, F, C - 62, 400, 112, 50, back, 'n', key='B', hold=True); pill(img, F, C + 62, 400, 112, 50, action, tone, key='B')
    else:
        pill(img, F, C, 404, 150, 50, back, 'n', key='B', hold=True)


def wheel(F, title, rows, sel, action, gold=1280, tone='p', n_total=None):
    """店・売却・袋で共通の一覧。選んだ行がいつも中央（上下の行は薄い）。rows = (絵, 名前, 右の文字, 2 行目)"""
    img = new(); header(img, F, title); gold_line(img, F, gold)
    d = ImageDraw.Draw(img)
    for off, y, hh in ((-1, 122, 50), (1, 322, 50)):
        i = sel + off
        if 0 <= i < len(rows):
            r = rows[i]; w = 2 * half(y + (hh // 2 if off > 0 else -hh // 2)) - 28
            d.rounded_rectangle((C - w // 2, y - hh // 2, C + w // 2, y + hh // 2), radius=10, fill=PANEL, outline=(70, 60, 40))
            put_c(img, spr(r[0], BOARD), C - w // 2 + 28, y); nm = r[1]
            while F.M.width(nm) > w - 76 - F.S.width(r[2]):
                nm = nm[:-1]
            F.M.draw(img, C - w // 2 + 52, y - 12, nm, DIM); F.S.draw(img, C + w // 2 - 12, y - 8, r[2], DIM, 'r')
            tri(img, C, y + (-34 if off < 0 else 34), 8, -90 if off < 0 else 90, DIM)
    r = rows[sel]; y = 222
    d.rounded_rectangle((26, y - 62, W - 26, y + 62), radius=14, fill=PANEL_HI, outline=GOLD, width=3)
    put_c(img, spr(r[0], BOARD).resize((48, 48), Image.NEAREST) if spr(r[0], BOARD).width == 32 else spr(r[0], BOARD), 60, y - 26)
    f = F.M if F.M.width(r[1]) <= 250 else F.Sb
    f.draw(img, 92, y - 50 + (24 - f.h) // 2, r[1], GOLD); F.M.draw(img, W - 40, y - 20, r[2], r[4] if len(r) > 4 else GOLD, 'r')
    for i, l in enumerate(wrap(F.S, r[3], [W - 80 - 28 - (F.M.width(r[2]) + 70), W - 80 - 8])[:3]):
        F.S.draw(img, 92 if i == 0 else 40, y - 18 + i * 19 + (2 if i else 0), l, INK)
    F.S.draw(img, 40, y + 40, f'{sel + 1}/{n_total or len(rows)}', DIM)
    badge(img, F, W - 160, y + 48, 'A'); F.S.draw(img, W - 146, y + 40, '次', DIM); badge(img, F, W - 106, y + 48, 'A', True); F.S.draw(img, W - 92, y + 40, '前', DIM)
    footer(img, F, action, tone)
    return img


def radial(img, F, nodes, r=150, d=92, sel=None):
    for i, (ic, name, sub) in enumerate(nodes):
        a = math.radians(-90 + i * 360 / len(nodes)); x, y = int(C + r * math.cos(a)), int(C + r * math.sin(a))
        disc(img, x, y, d // 2, 'sel' if i == sel else 'n')
        if ic:
            put_c(img, spr(ic, BOARD), x, y - 16); F.S.draw(img, x, y + 4, name, GOLD if i == sel else INK, 'c')
            if sub:
                F.S.draw(img, x, y + 21, sub, GOLD if 'G' in sub else DIM, 'c') if d >= 100 else None
        else:
            F.S.draw(img, x, y - 8, name, GOLD if i == sel else INK, 'c')


def dialog(img, F, title, lines, left, right, y=128):
    shade(img, (0, 0, W, H), BLACK, 0.6); h = 76 + len(lines) * 30 + 70
    ImageDraw.Draw(img).rounded_rectangle((48, y, W - 48, y + h), radius=18, fill=PANEL, outline=GOLD, width=3)
    F.B.draw(img, C, y + 16, title, GOLD, 'c')
    for i, l in enumerate(lines):
        F.M.draw(img, C, y + 54 + i * 30, l, INK, 'c')
    pill(img, F, C - 88, y + h - 44, 160, 56, left, 'n', key='B', hold=True); pill(img, F, C + 88, y + h - 44, 160, 56, right, 'p', key='B')


# ---- 画面 ----
def s_title(F):
    img = backdrop('bg_title', 0.35)
    F.L.draw(img, C, 62, '伝説の唐揚げ', GOLD, 'c', (60, 30, 0)); F.L.draw(img, C, 98, 'ダンジョン', GOLD, 'c', (60, 30, 0))
    F.S.draw(img, C, 140, '〜100階の深淵から唐揚げを取り戻せ〜', INK, 'c', BLACK)
    ImageDraw.Draw(img).rounded_rectangle((63, 176, 403, 250), radius=20, fill=PANEL_HI, outline=GOLD, width=3)
    F.B.draw(img, C, 186, 'つづきから', GOLD, 'c'); F.S.draw(img, C, 220, '勇者 Lv9 ・ 最深 34F', DIM, 'c')
    pill(img, F, C, 290, 300, 54, 'はじめから')
    pill(img, F, C - 78, 356, 148, 52, 'あそびかた', font=F.M); pill(img, F, C + 78, 356, 148, 52, 'おわる')
    badge(img, F, C - 60, 414, 'A'); F.S.draw(img, C - 46, 406, '次', INK, outline=BLACK); badge(img, F, C + 14, 414, 'B'); F.S.draw(img, C + 28, 406, '決定', INK, outline=BLACK)
    return img


def s_job(F, sel=0):
    img = backdrop('bg_title', 0.74)
    for i, j in enumerate(D.JOBS):
        a = math.radians(-90 + (i - 2) * 27); x, y = int(C + 178 * math.cos(a)), int(C + 178 * math.sin(a))
        disc(img, x, y, 36, 'sel' if i == sel else 'n'); im = spr(j[0], BOARD); put(img, im, x - im.width // 2, y + 20 - im.height)
    j = D.JOBS[sel]
    put_c(img, spr('portrait_' + j[0], BOARD), 110, 190)
    F.L.draw(img, 180, 140, j[1], GOLD)
    F.S.draw(img, 180, 182, j[3][:14], DIM); F.S.draw(img, 180, 202, j[3][15:], DIM)
    for i, l in enumerate(wrap(F.S, j[2], [400])[:2]):
        F.S.draw(img, C, 246 + i * 20, l, INK, 'c')
    for i, (n, mp, cd) in enumerate(j[4]):
        F.S.draw(img, 60, 294 + i * 21, ('必殺 ' if i == 2 else f'技{i + 1} ') + n, GOLD if i == 2 else INK); F.S.draw(img, W - 60, 294 + i * 21, f'MP{mp} 間隔{cd}', (150, 175, 255), 'r')
    footer(img, F, '始める')
    return img


def s_town(F):
    img = backdrop('bg_town', 0.5)
    radial(img, F, D.TOWN, r=158, d=100)
    disc(img, C, C, 62, 'p'); put_c(img, spr('stairs', BOARD), C, C - 22); F.B.draw(img, C, C, '冒険へ', GOLD, 'c'); F.S.draw(img, C, C + 28, '入口 1F', DIM, 'c')
    ring(img, (120, 120), (30, 30))
    return img


def s_shop(F):
    rows = [(w[0], w[1], f'{w[4]}G', f'{w[2]}  {w[3]}', GOLD if w[4] <= 1280 else RED) for w in D.WEAPONS]
    return wheel(F, '武器屋「刃」', rows, 1, '買う', n_total=22)


def s_shop_long(F):
    rows = [(w[0], w[1], f'{w[4]}G', f'{w[2]}  {w[3]}', GOLD if w[4] <= 1280 else RED) for w in D.WEAPONS]
    return wheel(F, '武器屋「刃」', rows, 5, '買う', n_total=22, tone='off')


def s_summon(F):
    rows = [(s[0], s[1], f'{300 + s[3] * 400}G', f'段階{s[3]}/10  {s[2]}') for s in D.SUMMONS]
    return wheel(F, '召喚獣舎「獣」', rows, 0, '強化', gold=2100)


def s_sell(F):
    rows = [(b[0], f'{b[2]} ×{b[3]}', f'{b[5]}G', b[4]) for b in D.BAG]
    return wheel(F, '古物商「宝」', rows, 2, '売る', tone='warn')


def s_inn(F):
    img = s_town(F); dialog(img, F, '宿屋「火」', ['100G で泊まりますか?', '全回復してセーブします'], 'やめる', '泊まる'); return img


def s_dungeon(F):
    img = dungeon(F); toast(img, F, '溶岩クモに 24 のダメージ'); return img


def s_guide(F):
    img = new(); sc = D.scene(warn=[], bullets=[], floats=[], enemies=[('lava_spider', 9, 5, 0.55, {})])
    draw_dungeon(img, BOARD, sc, (0, 0, W, H), PPX, PPY, F.Sb, F.S)
    d = ImageDraw.Draw(img, 'RGBA'); cx, cy = C, PPY + 16
    for k in range(8):
        a = math.radians(22.5 + k * 45); d.line((cx + 20 * math.cos(a), cy + 20 * math.sin(a), cx + 300 * math.cos(a), cy + 300 * math.sin(a)), fill=(255, 255, 255, 110))
    d.ellipse((cx - 20, cy - 20, cx + 20, cy + 20), outline=(255, 255, 255, 200))
    for k, lab in enumerate('→↘↓↙←↖↑↗'):
        a = math.radians(k * 45); F.M.draw(img, int(cx + 100 * math.cos(a)), int(cy + 100 * math.sin(a)) - 12, lab, WHITE, 'c', BLACK)
    cap(img, F, '34F 溶岩洞窟', (96, 120), (22, 30)); buttons(img, F); ring(img, (96, 120), (22, 30))
    toast(img, F, '押す=その向きへ1歩/敵なら攻撃 長押し=歩き続ける', 62)
    return img


def s_aim(F):
    sc = D.scene(facing=7, warn=[], bullets=[], floats=[], aim=[(9, 4), (10, 3), (11, 2)])
    img = dungeon(F, sc, weapon='icon_spear', hot=6); toast(img, F, '向き ↗ ・ 槍は 3 マス貫通'); return img


def s_potion(F):
    img = dungeon(F, hp=(41, 120), hot=1, dim=True); shade(img, (0, 58, W, H), BLACK, 0.5)
    F.B.draw(img, C, 110, 'どれを使う?', GOLD, 'c', BLACK); F.S.draw(img, C, 140, '使うと 1 ターン進む', INK, 'c', BLACK)
    for i, (ic, name, n, eff) in enumerate((('icon_potion_s', 'HP薬(小)', 3, 'HP+60'), ('icon_potion_l', 'HP薬(大)', 0, 'HP+200'), ('icon_ethers', 'エーテル', 1, 'MP+80'))):
        x = C + (i - 1) * 132; tone = 'off' if n == 0 else 'n'
        disc(img, x, 240, 62, tone, 255); put_c(img, spr(ic, BOARD), x - 14, 214); F.B.draw(img, x + 6, 202, f'×{n}', ink(tone))
        F.S.draw(img, x, 238, name, ink(tone), 'c'); F.S.draw(img, x, 260, eff, GREEN if n else OFF, 'c')
    pill(img, F, C, 352, 150, 50, 'やめる', 'n', key='B', hold=True)
    return img


def s_bag(F):
    rows = [(b[0], f'[{b[1]}] {b[2]} ×{b[3]}', '', b[4] + '。いまの武器は 鋼の剣 攻+6') for b in D.BAG]
    img = wheel(F, '袋・装備', rows, 2, '装備')
    return img


def s_gate(F):
    img = new()
    nodes = [(None, '地上', None)] + [(None, f'{(i + 1) * 10}F', None) for i in range(9)]
    for i, (_, name, _) in enumerate(nodes):
        a = math.radians(-90 + i * 36); x, y = int(C + 176 * math.cos(a)), int(C + 176 * math.sin(a))
        if i == 0:
            continue
        tone = 'sel' if i == 3 else 'n' if i <= 3 else 'off'
        disc(img, x, y, 40, tone); F.Sb.draw(img, x, y - 8, name, ink(tone), 'c')
    disc(img, C, 78, 40, 'n'); F.Sb.draw(img, C, 62, '地上', INK, 'c'); F.S.draw(img, C, 80, '(町)', DIM, 'c')
    F.Sb.draw(img, C, 128, 'ワープゲート', PURPLE, 'c'); F.S.draw(img, C, 152, '行き先', DIM, 'c'); F.L.draw(img, C, 172, '30F', GOLD, 'c'); F.M.draw(img, C, 212, 'ゴレムの石殿', INK, 'c')
    pill(img, F, C, 272, 190, 56, 'ワープ', 'p', key='B'); pill(img, F, C, 334, 150, 46, '戻る', 'n', key='B', hold=True)
    return img


def s_stairs(F):
    sc = D.scene(warn=[], bullets=[], floats=[], enemies=[], things=[t for t in D.THINGS if t[0] != 'stairs'] + [('stairs', 8, 5)])
    img = dungeon(F, sc, dim=True)
    ImageDraw.Draw(img).rounded_rectangle((60, 246, W - 60, 392), radius=18, fill=PANEL, outline=GOLD, width=3)
    F.B.draw(img, C, 258, '35F へ降りますか?', CYAN, 'c')
    pill(img, F, C - 84, 340, 152, 64, '留まる', 'n', key='B', hold=True); pill(img, F, C + 84, 340, 152, 64, '降りる', 'p', key='B')
    return img


def speech(img, F, who, text, top=252):
    """話す相手が自分より上にいるときは下に出す（相手の絵を隠さない）。出ている間は下のボタンを薄くする"""
    ws = [2 * half(top + 24 + i * 28, 214) - 44 for i in range(5)]
    lines = wrap(F.M, text, [min(ws[:4])]); hh = 20 + len(lines) * 28
    d = ImageDraw.Draw(img); w = max(F.M.width(l) for l in lines) + 28
    w = max(w, F.S.width(who) + 40)
    d.rounded_rectangle((C - w // 2, top, C + w // 2, top + hh), radius=12, fill=(14, 10, 18), outline=(138, 90, 42), width=3)
    tw = F.S.width(who) + 16; d.rounded_rectangle((C - tw // 2, top - 14, C + tw // 2, top + 8), radius=6, fill=(90, 58, 26)); F.S.draw(img, C, top - 11, who, GOLD, 'c')
    for i, l in enumerate(lines):
        F.M.draw(img, C, top + 14 + i * 28, l, (242, 234, 216), 'c')
    F.S.draw(img, C, top + hh + 6, '押すと閉じる', DIM, 'c', BLACK)


def boss_bar(img, F, name, frac, col):
    F.S.draw(img, C, 60, name, GOLD, 'c', BLACK); bar(img, C - 120, 80, 240, 12, frac, col, (30, 20, 10))


def s_talk(F):
    img = dungeon(F, D.boss_scene(), floor='10F 地下回廊', wait='話す'); toast(img, F, '鼠王がこちらを見ている'); return img


def s_speech(F):
    img = dungeon(F, D.fight_scene(), floor='10F 地下回廊', dim=True)
    speech(img, F, *D.SPEECH); boss_bar(img, F, 'トンネルの鼠王「ゴンタ」', 0.62, (168, 120, 62)); return img


def s_speech_long(F):
    img = dungeon(F, D.fight_scene(), floor='80F 天使の遺跡', dim=True); speech(img, F, *D.SPEECH_LONG); return img


def s_toast(F):
    img = dungeon(F, D.scene(floats=[(8, 5, 'LEVEL UP!', GOLD)])); toast(img, F, '見透かしメガネ: 隠し部屋の壁が見えるようになった!(金光)'); return img


def s_map(F):
    img = new(); header(img, F, '34F 溶岩洞窟')
    minimap(img, D.scene(), C - 168 + 78, C - 120 + 70, 6)
    ImageDraw.Draw(img).rectangle((C - 168, C - 120, C + 168, C + 120), outline=(50, 44, 30))
    for i, (lab, col) in enumerate((('自分', WHITE), ('降りる', CYAN), ('上る', GREEN), ('宝箱', ORANGE), ('敵', RED))):
        x = 92 + i * 62 - (10 if i > 1 else 0) + (14 if i > 2 else 0); rect(img, x, 366, 10, 10, col); F.S.draw(img, x + 14, 362, lab, DIM)
    pill(img, F, C, 410, 150, 46, '閉じる', 'n', key='B', hold=True)
    return img


def s_menu(F):
    img = new()
    nodes = [('icon_leather', '袋・装備', None), ('gate', '地図', None), ('icon_staff', '技の説明', None), ('icon_exp', '記録', None), ('icon_ring_def', '設定', None), ('icon_orb', '遊び方', None)]
    radial(img, F, nodes, r=160, d=96)
    F.Sb.draw(img, C, 176, '勇者 Lv9', GOLD, 'c'); F.S.draw(img, C, 198, '攻32 魔6 守22', INK, 'c'); F.S.draw(img, C, 216, '34F ・ 132ターン', DIM, 'c')
    bar(img, C - 60, 238, 120, 8, 0.6, (126, 200, 255), (20, 30, 40))
    pill(img, F, C, 272, 110, 40, '戻る', 'n', font=F.S, key='B', hold=True)
    return img


def s_help(F):
    img = new(); header(img, F, 'あそびかた 1/4')
    lines = [('動く・戦う', GOLD), ('画面を押すと、自分から見た', INK), ('その向きへ 1 歩。となりに敵がいれば攻撃。', INK), ('押したままで歩き続ける。敵が見えたら止まる。', INK),
             ('はじくと向きだけ変わる(ターンは進まない)。', INK), ('黄のキー = 攻撃(向いているマス)。長押しで待機。', INK), ('青のキー = 技1。長押しでメニュー。', INK),
             ('赤いマス = 敵が突進してくる道。横へよける。', INK), ('敵の弾は 1 ターンに 1 マス進む。', INK)]
    for i, (l, c) in enumerate(lines):
        F.S.draw(img, C, 72 + i * 32, l, c, 'c')
    pill(img, F, C - 62, 400, 112, 50, '戻る', 'n', key='B', hold=True); pill(img, F, C + 62, 400, 112, 50, '次へ', 'p', key='A')
    return img


def s_gameover(F):
    img = backdrop('bg_title', 0.8); shade(img, (0, 0, W, H), (60, 0, 0), 0.3)
    F.L.scaled(2).draw(img, C, 56, '倒れた…', RED, 'c', BLACK)
    for i, l in enumerate(wrap(F.M, '「' + D.GRANDMA + '」', [380])):
        F.M.draw(img, C, 150 + i * 30, l, INK, 'c')
    for i, l in enumerate(wrap(F.S, D.LOST, [400, 400, 360])):
        F.S.draw(img, C, 250 + i * 20, l, DIM, 'c')
    F.M.draw(img, C, 322, '最深記録 34F', GOLD, 'c')
    pill(img, F, C, 392, 220, 58, '町へ戻る', 'p', key='B')
    return img


def s_clear(F):
    img = backdrop('bg_clear', 0.4)
    F.L.draw(img, C, 50, '伝説の唐揚げ', GOLD, 'c', (60, 30, 0)); F.L.draw(img, C, 86, '奪還!', GOLD, 'c', (60, 30, 0))
    put_c(img, spr('icon_karaage', BOARD), C, 190)
    F.M.draw(img, C, 256, '唐揚げ魔王を倒し、', INK, 'c', BLACK); F.M.draw(img, C, 286, '黄金の唐揚げを手にした。', INK, 'c', BLACK)
    F.S.draw(img, C, 326, '最終: 勇者 Lv58 ・ クリア後も遊べる', DIM, 'c', BLACK)
    pill(img, F, C, 392, 220, 58, '町へ戻る', 'p', key='B')
    return img


SCREENS = [('01-title', s_title), ('02-job', s_job), ('03-town', s_town), ('04-shop', s_shop), ('04b-shop-long', s_shop_long), ('05-summon', s_summon), ('06-sell', s_sell), ('07-inn', s_inn),
           ('08-dungeon', s_dungeon), ('09-guide', s_guide), ('10-aim', s_aim), ('11-potion', s_potion), ('12-bag', s_bag), ('13-gate', s_gate), ('14-stairs', s_stairs),
           ('15-talk', s_talk), ('16-speech', s_speech), ('17-speech-long', s_speech_long), ('18-toast', s_toast), ('19-map', s_map), ('20-menu', s_menu), ('21-help', s_help),
           ('22-gameover', s_gameover), ('23-clear', s_clear)]
