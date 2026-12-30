"""Casino floor lobby background (480x270)."""
import math
import random
from pixcanvas import Canvas, col, mix, mul, dither_v_stops, BAYER4
import pixelfont as pf

W, H = 480, 270
HUD_H = 18
FLOOR_Y = 100


def draw_ceiling(cv):
    # dark ceiling with coffers
    cv.rect(0, HUD_H, W, 14, '#150b24')
    for x in range(0, W, 1):
        pass
    for x in range(-10, W + 40, 44):
        # coffer inset
        cv.rect(x + 4, HUD_H + 2, 34, 9, '#1f1234')
        cv.frame(x + 4, HUD_H + 2, 34, 9, '#2c1a47')
        cv.hline(x + 6, x + 36, HUD_H + 4, '#120a1e')
        # cove light
        cv.hline(x + 8, x + 34, HUD_H + 9, '#e0a04a')
        for xx in range(x + 10, x + 34, 4):
            cv.blend(xx, HUD_H + 9, (255, 224, 150, 170))
    # ceiling molding
    cv.hline(0, W - 1, HUD_H + 13, '#3a1b2c')
    cv.hline(0, W - 1, HUD_H + 14, '#c9963c')
    cv.hline(0, W - 1, HUD_H + 15, '#6a3f1c')
    cv.hline(0, W - 1, HUD_H + 16, '#200d1d')
    # tiny downlight glows under ceiling
    for x in range(22, W, 44):
        cv.glow(x, HUD_H + 17, 10, '#ffcf80', 0.30)


def draw_back_wall(cv):
    # wallpaper base: aubergine with vertical damask stripes
    for y in range(34, FLOOR_Y):
        for x in range(W):
            base = '#2a1136'
            stripe = (x // 12) % 2
            if stripe == 0:
                base = '#2e133b'
            if (x % 12 == 0):
                base = '#22102e'
            # fade darker toward floor
            t = (y - 34) / (FLOOR_Y - 34)
            base = mul(base, 0.92 - 0.22 * t)
            cv.set(x, y, base)
    # damask dots
    for y in range(40, FLOOR_Y, 14):
        for x in range((y // 14 % 2) * 6 + 3, W, 12):
            cv.set(x, y, '#3d1e4f')
            cv.set(x, y + 1, '#341a45')

    # ---- central marquee arch with neon palm ----
    cx = 240
    # arch body: rounded top rectangle
    ax0, ax1 = 158, 322
    ay0 = 32
    for y in range(ay0, FLOOR_Y):
        for x in range(ax0, ax1 + 1):
            # arch mask: top corners rounded (ellipse cap)
            if y < 88:
                dx = (x - cx) / ((ax1 - ax0) / 2.0)
                dy = (y - 88) / 56.0
                if dx * dx + dy * dy > 1.0:
                    continue
            # concentric rings
            r = math.hypot((x - cx) * 0.62, y - 88)
            colr = '#1c0c2c'
            if 66 < r < 70:
                colr = '#c9963c'
            elif 60 < r < 63:
                colr = '#5c2c6e'
            elif r <= 42:
                colr = '#160a28'
            # sunburst rays in the inner disc
            if r <= 42:
                ang = math.atan2(y - 88, x - cx)
                if int((ang + math.pi) / (math.pi / 16)) % 2 == 0:
                    colr = '#241040'
            cv.set(x, y, colr)
    # glowing outer rim on arch
    for y in range(ay0, FLOOR_Y):
        dx = (x - cx) / ((ax1 - ax0) / 2.0)
        for x in (ax0, ax1):
            ddx = (x - cx) / ((ax1 - ax0) / 2.0)
            ddy = (y - 88) / 56.0
            if y < 88 and ddx * ddx + ddy * ddy <= 1.0:
                cv.set(x, y, '#ffd077')
    # arch base pillars
    for px in (ax0 - 6, ax1 + 3):
        cv.rect(px, 72, 4, FLOOR_Y - 72, '#3a1c2c')
        cv.rect(px, 72, 1, FLOOR_Y - 72, '#8a5a30')
        cv.rect(px + 1, 68, 2, 5, '#f0b84c')
        cv.rect(px, 66, 4, 2, '#ffe08a')
    # neon pink outline around the arch cap
    from art_title import add_glow
    arc_pts = []
    for i in range(0, 181):
        ang = math.pi + math.pi * i / 180.0
        x = int(round(240 + math.cos(ang) * 82))
        y = int(round(88 + math.sin(ang) * 57))
        arc_pts.append((x, y))
    arc_mask = Canvas(W, H)
    for (x, y) in arc_pts:
        arc_mask.circle(x, y, 1.3, (255, 255, 255, 255))
    add_glow(cv, arc_mask, '#ff3d8a', 3, 0.65, passes=2)
    for (x, y) in arc_pts:
        if y < 88:
            cv.set(x, y, '#ffb2d2')
            cv.set(x, y + 1, '#ff3d8a')

    # neon palm tree inside arch, centered (240, 62)
    glow_layer = Canvas(W, H)
    trunk = []
    tx, ty = 240, 92
    for i in range(40):
        t = i / 39.0
        x = 240 + math.sin(t * 1.5) * 7 * (0.3 + t)
        y = 92 - t * 36
        trunk.append((x, y))
    # fronds
    fronds = [(-170, 30, 0.5), (-145, 34, 0.45), (-120, 30, 0.4), (-100, 26, 0.35), (-80, 26, 0.35),
              (-60, 30, 0.4), (-35, 34, 0.45), (-10, 30, 0.5)]
    crown_x, crown_y = trunk[-1]
    frond_pts = []
    for (ang, ln, dr) in fronds:
        a = math.radians(ang)
        pts = []
        for k in range(ln + 1):
            t = k / ln
            x = crown_x + math.cos(a) * ln * t
            y = crown_y + math.sin(a) * ln * t + dr * t * t * ln
            pts.append((x, y))
        frond_pts.append(pts)
    # draw neon on glow layer (white), then tint via additive glow and colored core
    for (x, y) in trunk:
        glow_layer.circle(x, y, 1.6, (255, 255, 255, 255))
    for pts in frond_pts:
        for (x, y) in pts:
            glow_layer.circle(x, y, 1.2, (255, 255, 255, 255))
    # cyan glow (trunk) + pink glow (fronds): approximate by drawing whole in pink, trunk overlay cyan
    from art_title import add_glow
    add_glow(cv, glow_layer, '#ff3d8a', 4, 0.85, passes=2)
    add_glow(cv, glow_layer, '#ff3d8a', 1, 0.7, passes=1)
    # core: pink fronds
    for pts in frond_pts:
        for (x, y) in pts:
            px, py = int(round(x)), int(round(y))
            cv.set(px, py, '#ffd0e4')
            cv.set(px, py + 1, '#ff4d8d')
    # core: cyan trunk
    for (x, y) in trunk:
        px, py = int(round(x)), int(round(y))
        cv.set(px, py, '#d8fbff')
        cv.set(px + 1, py, '#3fd6f2')
        cv.set(px, py + 1, '#2aa8c8')
    # pink glow hints at trunk base
    cv.glow(240, 93, 16, '#4de8ff', 0.35)
    # sparkles around arch
    for (sx, sy) in [(178, 52), (300, 48), (196, 82), (288, 84), (164, 76), (318, 60)]:
        c = '#ffe6f2' if (sx + sy) % 2 == 0 else '#8fe9fb'
        cv.set(sx, sy, c)
        cv.blend(sx - 1, sy, col(c, 110))
        cv.blend(sx + 1, sy, col(c, 110))
        cv.blend(sx, sy - 1, col(c, 110))
        cv.blend(sx, sy + 1, col(c, 110))

    # ---- left: lounge bar ----
    bx0, bx1 = 4, 128
    # warm niche
    for y in range(40, FLOOR_Y):
        for x in range(bx0, bx1):
            t = (y - 40) / (FLOOR_Y - 40)
            # arch top
            if y < 66:
                dx = (x - 66) / 62.0
                dy = (y - 66) / 26.0
                if dx * dx + dy * dy > 1.0:
                    continue
            c = mix('#7a2e1c', '#e08a3a', 0.25 + 0.55 * (1 - abs(x - 66) / 70.0) * (0.6 + 0.4 * (1 - t)))
            cv.set(x, y, c)
    # back bar shelves with bottles
    for shelf_y in (58, 72):
        cv.rect(bx0 + 4, shelf_y, bx1 - bx0 - 8, 2, '#3a1a1a')
        cv.hline(bx0 + 4, bx1 - 5, shelf_y, '#a05a2c')
        rng = random.Random(shelf_y)
        x = bx0 + 9
        while x < bx1 - 12:
            bh = rng.randint(6, 10)
            bw = rng.choice([3, 3, 4])
            bcol = rng.choice(['#3fb7a0', '#c9324e', '#e0a53a', '#5a7fe0', '#7a3fd4', '#d8d0c0'])
            cv.rect(x, shelf_y - bh, bw, bh, bcol)
            cv.rect(x + 1, shelf_y - bh - 2, max(1, bw - 2), 2, bcol)
            cv.vline(x, shelf_y - bh, shelf_y - 1, mix(bcol, '#ffffff', 0.4))
            cv.set(x + 1, shelf_y - bh + 1, '#fff0c0')
            x += bw + rng.randint(2, 5)
    # pendant lamps above bar
    for lx in (26, 66, 106):
        cv.vline(lx, 34, 46, '#2a1620')
        cv.poly([(lx - 6, 54), (lx - 2, 46), (lx + 2, 46), (lx + 6, 54)], '#e0a53a')
        cv.hline(lx - 6, lx + 6, 54, '#ffe08a')
        cv.rect(lx - 2, 55, 5, 2, '#fff0c0')
        cv.glow(lx, 57, 18, '#ffc060', 0.55)
    # bar counter
    cv.rect(bx0, 86, bx1 - bx0, 6, '#3d1a22')
    cv.rect(bx0, 86, bx1 - bx0, 1, '#c9863c')
    cv.rect(bx0, 87, bx1 - bx0, 1, '#8a4a2a')
    cv.rect(bx0 + 2, 92, bx1 - bx0 - 4, FLOOR_Y - 92, '#2a121c')
    cv.rect(bx0 + 2, 92, bx1 - bx0 - 4, 1, '#6a3326')
    # brass foot rail
    cv.rect(bx0 + 4, 96, bx1 - bx0 - 8, 1, '#b47a34')
    for gx in range(bx0 + 8, bx1 - 6, 18):
        cv.set(gx, 96, '#ffe49a')
    # cocktail glasses on bar
    for (gx, gc) in [(30, '#ff6a9a'), (58, '#5fe3f5'), (92, '#ffd866')]:
        cv.rect(gx, 80, 1, 5, '#f0dfc0')
        cv.poly([(gx - 2, 79), (gx + 3, 79), (gx + 1, 84), (gx, 84)], gc)
        cv.set(gx, 78, '#ffffff')

    # ---- right: row of slot machines ----
    bodies = [('#7c1a3e', '#ff5c9a', ['7', '7', '7']),
              ('#183a66', '#5fe3ff', ['D', '7', 'D']),
              ('#4a1f70', '#ffb347', ['C', 'C', '7']),
              ('#14523f', '#7dff9a', ['B', '7', 'B'])]
    for i, (bcol, acc, syms) in enumerate(bodies):
        draw_slot(cv, 353 + i * 31, 46, bcol, acc, syms)

    # wainscot / baseboard separating wall and floor
    cv.rect(0, FLOOR_Y - 5, W, 5, '#2a1220')
    cv.hline(0, W - 1, FLOOR_Y - 5, '#8a5a30')
    cv.hline(0, W - 1, FLOOR_Y - 4, '#4a2620')
    cv.hline(0, W - 1, FLOOR_Y - 1, '#120812')


def draw_bar_chair_hint(cv):
    pass


def draw_slot(cv, x, y, body, accent, syms):
    body = col(body)
    accent = col(accent)
    w, h = 27, 52
    # drop shadow
    cv.rect(x + 3, y + 2, w, h, (5, 2, 10, 120))
    # cabinet
    cv.round_rect(x, y, w, h, 3, '#120a1c')
    cv.round_rect(x + 1, y + 1, w - 2, h - 2, 2, body)
    cv.vline(x + 2, y + 3, y + h - 4, mix(body, '#ffffff', 0.30))
    cv.vline(x + w - 3, y + 3, y + h - 4, mix(body, '#000000', 0.35))
    # marquee
    cv.rect(x + 3, y + 2, w - 6, 10, mix(accent, '#1a0c24', 0.60))
    cv.frame(x + 3, y + 2, w - 6, 10, accent, 1)
    # marquee bulbs
    for bx in range(x + 4, x + w - 4, 3):
        cv.set(bx, y + 3, '#fff2c0' if (bx // 3) % 2 == 0 else accent)
        cv.set(bx, y + 11, accent if (bx // 3) % 2 == 0 else '#fff2c0')
    pf.draw_text(cv, pf.FONT3, "777", x + (w - 11) // 2, y + 5, '#fff3c4', shadow='#5a1a2a')
    # screen
    sx0, sy0, sw, sh = x + 3, y + 14, w - 6, 20
    cv.rect(sx0, sy0, sw, sh, '#0b0616')
    cv.frame(sx0, sy0, sw, sh, '#3a2b4e')
    # reels: 3 reels 5px wide
    reel_cols = [mix(accent, '#ffffff', 0.15), '#ffe6a0', '#8ff2ff']
    for r in range(3):
        rx = sx0 + 1 + r * 7
        cv.rect(rx, sy0 + 2, 5, 16, '#f6ecd8')
        cv.rect(rx, sy0 + 2, 5, 1, '#b9a98c')
        cv.rect(rx, sy0 + 17, 5, 1, '#b9a98c')
        sym = syms[r]
        sc = {'7': '#d62a4a', 'D': '#c92a4a', 'C': '#d62a4a', 'B': '#b8862a'}[sym]
        if sym == '7':
            pf.draw_text(cv, pf.FONT3, "7", rx + 1, sy0 + 8, sc)
        elif sym == 'D':
            # diamond pip 5x5
            for (dx, dy) in [(2, 4), (1, 5), (2, 5), (3, 5), (0, 6), (1, 6), (2, 6), (3, 6), (4, 6),
                             (1, 7), (2, 7), (3, 7), (2, 8), (2, 9), (2, 10)]:
                cv.set(rx + dx, sy0 + dy, '#2aa8c8')
                if dy == 6:
                    cv.set(rx + dx, sy0 + dy, '#1b7fa0')
        elif sym == 'C':
            # cherries
            cv.circle(rx + 1.5, sy0 + 10, 1.4, '#d62a4a')
            cv.circle(rx + 3.5, sy0 + 8, 1.4, '#d62a4a')
            cv.set(rx + 2, sy0 + 5, '#2a8a4a')
            cv.set(rx + 3, sy0 + 6, '#2a8a4a')
            cv.set(rx + 1, sy0 + 9, '#ff9ab0')
        elif sym == 'B':
            cv.rect(rx + 0, sy0 + 8, 5, 4, '#c9963c')
            cv.hline(rx, rx + 4, sy0 + 8, '#ffe49a')
    # screen glare
    cv.line(sx0 + 1, sy0 + 2, sx0 + 4, sy0 + 5, (255, 255, 255, 40))
    # button deck
    cv.rect(x + 3, y + 36, w - 6, 7, '#1d1229')
    cv.frame(x + 3, y + 36, w - 6, 7, mix(body, '#ffffff', 0.2))
    for bi, bc in enumerate(['#e04858', '#48b8e0', '#e0b048']):
        bx = x + 6 + bi * 6
        cv.rect(bx, y + 38, 4, 3, bc)
        cv.set(bx, y + 38, mix(bc, '#ffffff', 0.5))
    # coin tray
    cv.rect(x + 6, y + 45, w - 12, 4, '#0d0716')
    cv.hline(x + 6, x + w - 7, y + 45, '#c9963c')
    cv.hline(x + 7, x + w - 8, y + 47, '#ffd866')
    # glow halo around screen
    cv.glow(x + w / 2, y + 24, 19, accent, 0.22)


def draw_floor(cv):
    diamond_a = col('#48163c')
    diamond_b = col('#2c0d25')
    gold = col('#8a5a2c')
    gold_hi = col('#d0a04a')
    teal = col('#1f8f7a')
    teal_hi = col('#3cc0a2')
    for y in range(FLOOR_Y, H):
        dy = y - FLOOR_Y
        row = dy // 28
        xo = 18 if row % 2 else 0
        cy = dy % 28 - 14
        for x in range(W):
            xx = x + xo
            cx = xx % 36 - 18
            cellx = xx // 36
            parity = (cellx + row) & 1
            d = abs(cx) / 18.0 + abs(cy) / 14.0
            if d > 0.82:
                c = col('#220920') if parity else col('#2a0c24')
            elif d > 0.70:
                c = gold_hi if parity else gold
            elif d > 0.30:
                c = diamond_a if parity else diamond_b
                if d > 0.62:
                    c = mul(c, 0.82)
            elif d > 0.19:
                c = gold_hi if parity else gold
            else:
                c = teal_hi if parity else teal
            # darken toward the bottom for UI contrast
            t = dy / (H - FLOOR_Y)
            c = mul(c, 1.0 - 0.36 * t)
            cv.set(x, y, c)
    # warm light pools spilling on floor just below wall
    cv.glow(240, FLOOR_Y + 4, 90, '#ffb060', 0.20)
    cv.glow(66, FLOOR_Y + 4, 60, '#ffb060', 0.22)
    for i in range(4):
        cv.glow(366 + i * 31, FLOOR_Y + 3, 26, col(['#ff5c9a', '#5fe3ff', '#ffb347', '#7dff9a'][i]), 0.24)
    # floor edge shadow under wall
    for x in range(W):
        cv.blend(x, FLOOR_Y, (4, 2, 8, 160))
        cv.blend(x, FLOOR_Y + 1, (4, 2, 8, 80))


def build_lobby_bg():
    cv = Canvas(W, H, '#0a0714')
    draw_back_wall(cv)
    draw_ceiling(cv)
    draw_floor(cv)
    # bake HUD strip
    cv.rect(0, 0, W, HUD_H, '#130c1f')
    for y in range(HUD_H):
        for x in range(W):
            if ((x & 3) + (y & 3)) & 1 == 0:
                cv.blend(x, y, (255, 255, 255, 5))
    cv.hline(0, W - 1, HUD_H - 2, '#33203f')
    cv.hline(0, W - 1, HUD_H - 1, '#b98a36')
    cv.hline(0, W - 1, HUD_H, '#3a2412')
    return cv


def _panel(cv, x, y, w, h, fill='#180f29', border='#c9963c'):
    cv.round_rect(x, y, w, h, 3, '#08050f')
    cv.round_rect(x + 1, y + 1, w - 2, h - 2, 2, border)
    cv.round_rect(x + 2, y + 2, w - 4, h - 4, 2, fill)
    # subtle top highlight + corner studs
    cv.hline(x + 4, x + w - 5, y + 2, '#3b2a55')
    cv.set(x + 3, y + 3, '#f6d47a')
    cv.set(x + w - 4, y + 3, '#f6d47a')
    cv.set(x + 3, y + h - 4, '#f6d47a')
    cv.set(x + w - 4, y + h - 4, '#f6d47a')


def build_lobby_mock():
    from art_cards import build_atlas, CARD_W, CARD_H
    from art_chips import build_chips
    cv = build_lobby_bg()
    cards = build_atlas()
    chips = build_chips()

    def card(idx, x, y, shadow=True):
        if shadow:
            cv.rect(x + 2, y + 2, CARD_W, CARD_H, (5, 2, 10, 110))
        cv.blit_region(cards, (idx % 12) * CARD_W, (idx // 12) * CARD_H, CARD_W, CARD_H, x, y)

    def chip(i, x, y):
        cv.blit_region(chips, i * 16, 0, 16, 16, x, y)

    # HUD
    pf.draw_text(cv, pf.FONT3, "BANKROLL", 26, 2, '#9d8bb5')
    chip(1, 5, 1)
    pf.draw_text(cv, pf.FONT5, "$1,250", 26, 8, '#ffd866', shadow='#7a4a12')
    pf.draw_text(cv, pf.FONT5, "VELVET PALMS", 240, 5, '#f2c14e', shadow='#6a3f1c', align='center')

    # hero blackjack card
    _panel(cv, 22, 102, 232, 94)
    pf.draw_text(cv, pf.FONT3, "TABLE 01  -  OPEN NOW", 32, 110, '#7ee2a8')
    pf.draw_text(cv, pf.FONT5, "BLACKJACK", 32, 119, '#fff3d6', scale=2, shadow='#8a5a1b', shadow_off=(1, 1))
    pf.draw_text(cv, pf.FONT3, "SIX-DECK SHOE  -  PAYS 3 TO 2", 32, 139, '#c9b8a0')
    pf.draw_text(cv, pf.FONT3, "DEALER STANDS ON ALL 17  -  SPLIT & DOUBLE", 32, 146, '#8f7fa8')
    # play button
    cv.round_rect(32, 160, 84, 20, 2, '#5a360f')
    cv.round_rect(33, 161, 82, 17, 2, '#f0b83c')
    cv.hline(36, 112, 162, '#ffe596')
    cv.hline(36, 112, 176, '#c9862a')
    pf.draw_text(cv, pf.FONT5, "PLAY >", 74, 166, '#2a1408', align='center')
    pf.draw_text(cv, pf.FONT3, "PRESS ENTER", 124, 167, '#9d8bb5')
    # card art
    card(0 * 13 + 0, 164, 114)   # A spades
    card(1 * 13 + 12, 186, 123)  # K hearts
    chip(4, 224, 145)
    chip(3, 224, 147)
    chip(2, 222, 149)
    chip(1, 224, 151)
    chip(1, 223, 153)
    chip(2, 206, 176)
    chip(3, 207, 178)

    # coming soon rows
    rows = [("SLOTS", "7 7 7"), ("ROULETTE", "WHEEL"), ("VIDEO POKER", "HOLD'EM")]
    for i, (name, sub) in enumerate(rows):
        y = 102 + i * 33
        _panel(cv, 262, y, 196, 28, fill='#140d22', border='#5a466e')
        # icon box
        cv.round_rect(268, y + 4, 20, 20, 2, '#0d0817')
        cv.frame(268, y + 4, 20, 20, '#5a466e')
        pf.draw_text(cv, pf.FONT3, sub[:3] if i == 0 else ('RLT' if i == 1 else 'VP'), 278, y + 11, '#9d8bb5', align='center')
        pf.draw_text(cv, pf.FONT5, name, 294, y + 7, '#bfaed0', shadow='#0a0612')
        pf.draw_text(cv, pf.FONT3, "SOON", 452, y + 11, '#ffd866', align='right')
        pf.draw_text(cv, pf.FONT3, "COMING SOON", 294, y + 17, '#6f5f86')

    # club panel
    _panel(cv, 22, 202, 434, 52)
    pf.draw_text(cv, pf.FONT5, "CLUB VELVET", 32, 208, '#f2c14e', shadow='#6a3f1c')
    cv.round_rect(104, 207, 40, 11, 2, '#3a2a55')
    pf.draw_text(cv, pf.FONT3, "SILVER", 124, 210, '#d8c8f0', align='center')
    # progress bar
    cv.rect(32, 222, 190, 8, '#0b0614')
    cv.frame(32, 222, 190, 8, '#4a3a64')
    cv.rect(33, 223, 120, 6, '#ff5c9a')
    cv.rect(33, 223, 120, 2, '#ff9ac2')
    cv.rect(33, 227, 120, 2, '#c9317a')
    pf.draw_text(cv, pf.FONT3, "COMP 320/500", 228, 224, '#c9b8a0')
    pf.draw_text(cv, pf.FONT3, "NEXT PERK: MIDNIGHT DECO BACK", 32, 235, '#8f7fa8')
    pf.draw_text(cv, pf.FONT3, "HANDS 128  -  BLACKJACKS 9  -  BEST WIN $450", 32, 243, '#7a6a92')
    cv.vline(300, 208, 248, '#3b2a55')
    # card back swatch
    card(52, 310, 203, shadow=False)
    pf.draw_text(cv, pf.FONT3, "CARD BACK", 356, 208, '#9d8bb5')
    pf.draw_text(cv, pf.FONT5, "CRIMSON", 356, 216, '#f2c14e')
    pf.draw_text(cv, pf.FONT5, "CLASSIC", 356, 226, '#fff3d6')
    pf.draw_text(cv, pf.FONT3, "[CLICK] CHANGE", 356, 238, '#7ee2a8')
    pf.draw_text(cv, pf.FONT3, "1 OF 4 UNLOCKED", 356, 245, '#7a6a92')

    pf.draw_text(cv, pf.FONT3, "ENTER TABLE  -  TAB CARD BACK  -  M MUSIC  -  F1 HELP", 240, 260, '#8f7fa8',
                 shadow='#0a0612', align='center')
    return cv


if __name__ == '__main__':
    import sys
    out = sys.argv[1] if len(sys.argv) > 1 else '/tmp/opencode/lobby_preview.png'
    mock = build_lobby_mock()
    mock.scaled(3).save(out)
    print(out)
