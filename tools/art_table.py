"""Blackjack table background (480x270) with velvet wall, art-deco sunburst, curved rail, felt."""
import math
import random
from pixcanvas import Canvas, col, mix, mul, dither_v_stops
import pixelfont as pf

W, H = 480, 270
HUD_H = 18


def table_edge(x):
    """y of the outer top edge of the table rail at column x."""
    u = (x - 240.0) / 318.0
    if abs(u) >= 1.0:
        return 190.0
    return 184.0 - 116.0 * math.sqrt(1.0 - u * u)


def draw_wall(cv):
    rng = random.Random(7)
    # base curtains
    for y in range(HUD_H, 128):
        for x in range(W):
            # vertical fold pattern
            fold = 0.5 + 0.32 * math.sin(x * 0.19 + 0.7) + 0.18 * math.sin(x * 0.07 + 1.3)
            base = mix('#1c0a1e', '#4c1838', fold)
            # darker at top, subtle
            t = (y - HUD_H) / 110.0
            base = mul(base, 0.82 + 0.18 * (1 - t))
            cv.set(x, y, base)
    # curtain fold highlight / shadow streaks
    for x in range(0, W, 1):
        c = 0.5 + 0.5 * math.sin(x * 0.19 + 0.7)
        if c > 0.94:
            for y in range(HUD_H, 110):
                cv.blend(x, y, col('#8a3a64', 60))
        elif c < 0.06:
            for y in range(HUD_H, 110):
                cv.blend(x, y, col('#0c0510', 90))

    # art-deco sunburst behind dealer, centered at (240, 78)
    cx, cy = 240.0, 78.0
    n_rays = 24
    for i in range(n_rays):
        a0 = math.pi + (i / n_rays) * math.pi
        a1 = math.pi + ((i + 0.5) / n_rays) * math.pi
        if i % 2 == 0:
            pts = [(cx, cy)]
            for k in range(13):
                a = a0 + (a1 - a0) * k / 12.0
                pts.append((cx + math.cos(a) * 190, cy + math.sin(a) * 190))
            # clip polygon manually to y <= 130 region via drawing then masking later (we redraw rail over)
            cv.poly(pts, col('#5f2646', 150))
    # thin gold rays
    for i in range(n_rays * 2 + 1):
        a = math.pi + (i / (n_rays * 2)) * math.pi
        for r in range(30, 150, 2):
            x = int(cx + math.cos(a) * r)
            y = int(cy + math.sin(a) * r)
            if 0 <= x < W and HUD_H <= y < 130:
                fade = max(0.0, 1.0 - (r - 30) / 125.0)
                cv.blend(x, y, col('#e0a04a', int(26 + 120 * fade)))
    # concentric arcs above dealer
    for r in (52, 60):
        for i in range(0, 360):
            a = math.radians(180 + i * 0.25)
            x = int(cx + math.cos(a) * r)
            y = int(cy + math.sin(a) * r * 0.62)
            if HUD_H <= y < 128:
                cv.blend(x, y, col('#e8b055', 120))

    # warm spotlight glow behind dealer
    cv.glow(240, 46, 78, '#ff9d4d', 0.42)
    cv.glow(240, 40, 36, '#ffd08a', 0.25)

    # wall sconces left and right
    for sx in (52, 428):
        # bracket
        cv.rect(sx - 2, 50, 4, 12, '#3a1c1a')
        cv.rect(sx - 5, 49, 10, 3, '#c8923a')
        cv.rect(sx - 5, 49, 10, 1, '#ffe193')
        # frosted shade
        cv.rect(sx - 5, 38, 10, 12, '#ffd995')
        cv.rect(sx - 4, 37, 8, 1, '#fff0c2')
        cv.rect(sx - 3, 50, 6, 2, '#f0b45c')
        cv.rect(sx - 5, 39, 2, 9, '#fff3cf')
        cv.rect(sx + 3, 40, 2, 9, '#e09a45')
        # vertical deco lines on shade
        cv.vline(sx, 38, 50, '#e8a64e')
        cv.glow(sx, 44, 30, '#ffb45e', 0.55)
        cv.glow(sx, 44, 12, '#fff0c0', 0.35)

    # crown molding at top of wall / bottom of HUD
    cv.rect(0, HUD_H, W, 2, '#3d1b30')
    cv.rect(0, HUD_H, W, 1, '#6b3350')
    cv.hline(0, W - 1, HUD_H + 2, '#150a16')


def draw_rail(cv):
    # rail drawn along curve
    for x in range(W):
        ey = int(round(table_edge(x)))
        # ink outline
        for t, c in [(0, '#170c12'), (1, '#e7b354'), (2, '#b47a2c'), (3, '#9a4f42'), (4, '#73333a'), (5, '#4a1e2a'),
                     (6, '#1d0c14'), (7, '#082a1e')]:
            y = ey + t
            if 0 <= y < H:
                cv.set(x, y, c)
        # wooden highlight flecks along rail
        if (x * 7 + 3) % 23 < 7:
            cv.set(x, ey + 3, '#b3614f')
        if (x * 5) % 31 < 5:
            cv.set(x, ey + 4, '#84403f')
    # brass studs
    for x in range(18, W, 37):
        ey = int(round(table_edge(x)))
        cv.set(x, ey + 1, '#fff0b4')
        cv.set(x, ey + 2, '#7a4a1e')
        cv.set(x, ey + 3, '#4a2a14')


def draw_felt(cv):
    rng = random.Random(21)
    # felt gradient
    for y in range(60, H):
        t = (y - 60) / 210.0
        # darker toward bottom & edges
        for x in range(W):
            # radial light pool center
            dx = (x - 240) / 270.0
            dy = (y - 132) / 140.0
            d = dx * dx + dy * dy
            light = max(0.0, 1.0 - d * 0.85)
            base = mix('#0a3d2c', '#15805a', light * 0.85)
            # ordered dither for cloth feel
            b4 = ((x & 3) * 4 + (y & 3)) / 16.0
            if b4 < 0.25:
                base = mul(base, 0.955)
            elif b4 > 0.8:
                base = mix(base, '#1f9a6c', 0.07)
            # subtle weave
            if (x + y) % 2 == 0:
                base = mul(base, 0.985)
            n = rng.random()
            if n < 0.035:
                base = mul(base, 0.94)
            elif n > 0.97:
                base = mix(base, '#2fb07c', 0.12)
            cv.set(x, y, base)
    # shadow under rail (soft falloff inside felt)
    for x in range(W):
        ey = int(round(table_edge(x))) + 8
        for d, a in [(0, 130), (1, 100), (2, 70), (3, 46), (4, 26), (5, 12)]:
            y = ey + d
            if 0 <= y < H:
                cv.blit_px = None
                cv.blend(x, y, (4, 16, 12, a))
    # smooth bottom-corner vignette (dithered, no seams)
    for y in range(100, H):
        for x in range(W):
            dx = (x - 240) / 240.0
            dy = (y - 170) / 105.0
            d = math.sqrt(dx * dx + max(0.0, dy) ** 2)
            if d > 0.86:
                f = min(1.0, (d - 0.86) / 0.5)
                a = int(f * f * 140)
                if (x + y) & 1:
                    a = a * 2 // 3
                if a > 0:
                    cv.blend(x, y, (2, 10, 8, a))


def draw_felt_text(cv):
    gold = '#f4c95c'
    gold_d = '#8a5f20'
    # main line
    pf.draw_text(cv, pf.FONT5, "BLACKJACK PAYS 3 TO 2", 240, 130, gold, shadow=gold_d, shadow_off=(1, 1), align='center')
    # flanking ornaments
    for side in (-1, 1):
        y = 133
        if side < 0:
            x0, x1 = 86, 134
        else:
            x0, x1 = 346, 394
        cv.hline(x0, x1, y, col(gold, 190))
        cv.hline(x0 + 2, x1 - 2, y + 1, col(gold_d, 110))
        # diamond endpoints
        dcol = '#f4c95c'
        dx = x0 - 5 if side < 0 else x1 + 5
        for (px, py) in [(dx, y - 2), (dx - 1, y - 1), (dx + 1, y - 1), (dx - 2, y), (dx + 2, y), (dx - 1, y + 1),
                         (dx + 1, y + 1), (dx, y + 2), (dx, y)]:
            cv.set(px, py, dcol)
    # second line micro
    pf.draw_text(cv, pf.FONT3, "DEALER STANDS ON ALL 17  -  MIN $1  -  MAX $2,000", 240, 140, '#8fd3ae',
                 shadow='#06301f', align='center')


def draw_shoe(cv, x, y):
    """Top-right card shoe (42x26)."""
    # shadow
    cv.ellipse(x + 21, y + 21, 23, 7, (0, 0, 0, 90))
    # base wedge
    cv.poly([(x + 0, y + 3), (x + 35, y + 0), (x + 42, y + 15), (x + 8, y + 24)], '#3a1a22')
    cv.poly([(x + 2, y + 4), (x + 34, y + 2), (x + 39, y + 13), (x + 9, y + 21)], '#73302e')
    # gold trim
    cv.line(x + 2, y + 4, x + 34, y + 2, '#d9a544')
    cv.line(x + 34, y + 2, x + 39, y + 13, '#f0c766')
    # stack of card backs visible in the open top
    for i in range(5):
        cv.line(x + 6 + i, y + 6 + i, x + 30 + i, y + 4 + i, '#8f1d3c' if i % 2 == 0 else '#c9a24e')
    # front lip
    cv.poly([(x + 9, y + 13), (x + 39, y + 8), (x + 40, y + 15), (x + 10, y + 21)], '#2a121a')
    cv.line(x + 10, y + 14, x + 38, y + 9, '#f6ecda')
    cv.line(x + 10, y + 16, x + 38, y + 12, '#cbbfa6')
    # little card peeking out with crimson back
    cv.poly([(x + 12, y + 18), (x + 22, y + 16), (x + 25, y + 22), (x + 15, y + 24)], '#f6ecda')
    cv.poly([(x + 14, y + 19), (x + 21, y + 17), (x + 23, y + 21), (x + 16, y + 23)], '#8f1d3c')
    # gold clasp
    cv.rect(x + 30, y + 10, 5, 3, '#f0c766')
    cv.set(x + 32, y + 11, '#7a4a1e')


def draw_tray(cv, x, y):
    """Top-left discard tray (44x26)."""
    cv.ellipse(x + 22, y + 19, 24, 7, (0, 0, 0, 90))
    cv.poly([(x + 2, y + 8), (x + 38, y + 5), (x + 44, y + 16), (x + 8, y + 22)], '#2a121a')
    cv.poly([(x + 3, y + 9), (x + 37, y + 6), (x + 41, y + 15), (x + 9, y + 20)], '#5c2a2e')
    cv.line(x + 3, y + 9, x + 37, y + 6, '#b87f3c')
    # stack of discards (card backs striped edges)
    for i in range(4):
        dx = 8 + i * 1
        cv.line(x + dx, y + 10 + i * 2, x + 32 + dx // 2, y + 8 + i * 2, '#f0e6d2')
        cv.line(x + dx, y + 11 + i * 2, x + 32 + dx // 2, y + 9 + i * 2, '#8f1d3c')
    # top card back
    cv.poly([(x + 9, y + 8), (x + 29, y + 6), (x + 33, y + 13), (x + 13, y + 16)], '#8f1d3c')
    cv.line(x + 10, y + 9, x + 28, y + 7, '#d9a544')
    cv.line(x + 13, y + 15, x + 32, y + 12, '#5c0f28')
    # rim highlight front
    cv.line(x + 9, y + 20, x + 41, y + 15, '#1a0a10')


def build_table_bg():
    cv = Canvas(W, H, '#0a0714')
    draw_wall(cv)
    draw_felt(cv)
    draw_rail(cv)
    # blend a thin shadow just under HUD over wall
    c = Canvas(W, H)
    c.px[:] = cv.px
    draw_felt_text(cv)
    draw_shoe(cv, 420, 102)
    draw_tray(cv, 20, 103)
    # HUD strip baked background
    cv.rect(0, 0, W, HUD_H, '#130c1f')
    for y in range(HUD_H):
        for x in range(W):
            b = ((x & 3) + (y & 3)) & 1
            if b == 0:
                cv.blend(x, y, (255, 255, 255, 5))
    cv.hline(0, W - 1, HUD_H - 2, '#33203f')
    cv.hline(0, W - 1, HUD_H - 1, '#b98a36')
    cv.hline(0, W - 1, HUD_H, '#3a2412')
    return cv


if __name__ == '__main__':
    import sys
    from art_dealer import build_dealer_sheet
    from art_cards import build_atlas
    from art_chips import build_chips

    out = sys.argv[1] if len(sys.argv) > 1 else '/tmp/opencode/table_preview.png'
    bg = build_table_bg()
    # quick composite mock of gameplay
    bg.blit_region(build_dealer_sheet(), 0, 0, 48, 56, 216, 17)
    cards = build_atlas()
    chips = build_chips()
    # dealer cards: 10c? and 7d
    def card(idx, x, y):
        bg.blit_region(cards, (idx % 12) * 36, (idx // 12) * 50, 36, 50, x, y)
    card(0 * 13 + 9, 220, 78)   # 10 spades
    card(3 * 13 + 6, 241, 78)   # 7 diamonds
    card(1 * 13 + 0, 207, 148)  # A hearts
    card(0 * 13 + 12, 224, 148) # K spades
    # chips stack
    def chip(i, x, y):
        bg.blit_region(chips, i * 16, 0, 16, 16, x, y)
    chip(4, 232, 197)
    chip(3, 232, 199)
    chip(2, 232, 201)
    chip(1, 232, 203)
    chip(1, 232, 205)
    bg.scaled(3).save(out)
    print(out)
