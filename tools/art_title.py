"""Title screen background (480x270) + neon logo lockup (assets/title_logo.png)."""
import math
import random
from pixcanvas import Canvas, col, mix, mul, dither_v_stops, BAYER4
import pixelfont as pf
from art_cards import build_atlas, CARD_W, CARD_H
from art_chips import build_chips

W, H = 480, 270
HORIZON = 212


def rounded_mask(w, h, r):
    m = [[False] * w for _ in range(h)]
    for y in range(h):
        for x in range(w):
            cx = min(x, w - 1 - x)
            cy = min(y, h - 1 - y)
            m[y][x] = not (cx < r and cy < r and cx + cy < r - 1)
    return m


def alpha_blur(cv, radius=2, passes=2):
    w, h = cv.w, cv.h
    a = [[cv.get(x, y)[3] / 255.0 for x in range(w)] for y in range(h)]
    for _ in range(passes):
        # horizontal
        b = [[0.0] * w for _ in range(h)]
        for y in range(h):
            row = a[y]
            for x in range(w):
                s = 0.0
                cnt = 0
                for d in range(-radius, radius + 1):
                    xx = x + d
                    if 0 <= xx < w:
                        s += row[xx]
                        cnt += 1
                b[y][x] = s / cnt
        # vertical
        c = [[0.0] * w for _ in range(h)]
        for y in range(h):
            for x in range(w):
                s = 0.0
                cnt = 0
                for d in range(-radius, radius + 1):
                    yy = y + d
                    if 0 <= yy < h:
                        s += b[yy][x]
                        cnt += 1
                c[y][x] = s / cnt
        a = c
    return a


def add_glow(base, mask_canvas, color, radius, strength, passes=2, threshold=0.04):
    w, h = base.w, base.h
    a = alpha_blur(mask_canvas, radius, passes)
    c = col(color)
    for y in range(h):
        for x in range(w):
            v = a[y][x]
            if v > threshold:
                alpha = min(255, int(v * strength))
                base.blend(x, y, (c[0], c[1], c[2], alpha))


def text_mask(font, s, scale, spacing=0):
    w = font.width(s, 1, spacing)
    c = Canvas(w * scale, font.height * scale)
    cx = 0
    for ch in s:
        glyph, adv = font.glyph(ch)
        for gy, row in enumerate(glyph):
            for gx, bit in enumerate(row):
                if bit == '#':
                    c.rect(cx + gx * scale, gy * scale, scale, scale, (255, 255, 255, 255))
        cx += (adv + spacing) * scale
    return c


def ramp_color(stops, t):
    """stops [(t, hex)] -> color at t (no dithering)."""
    if t <= stops[0][0]:
        return col(stops[0][1])
    for i in range(len(stops) - 1):
        if stops[i][0] <= t <= stops[i + 1][0]:
            tt = (t - stops[i][0]) / max(1e-6, stops[i + 1][0] - stops[i][0])
            return mix(stops[i][1], stops[i + 1][1], tt)
    return col(stops[-1][1])


def neon_word(cv, text, scale, cx, y, ramp, outline_col, glow_col, glow_strength=1.1):
    mask = text_mask(pf.FONT5, text, scale)
    mw, mh = mask.w, mask.h
    ox = cx - mw // 2
    # glow layers
    full = Canvas(cv.w, cv.h)
    full.blit(mask, ox, y)
    add_glow(cv, full, glow_col, 3, glow_strength, passes=2)
    add_glow(cv, full, glow_col, 1, glow_strength * 0.8, passes=1)
    # outline shape (2px)
    outl = Canvas(mw + 8, mh + 8)
    outl.blit(mask, 4, 4)
    outl2 = outl.copy()
    outl2.outline(col(outline_col))
    outl3 = outl2.copy()
    outl3.outline(col(outline_col))
    cv.blit(outl3, ox - 4, y - 4)
    # gradient fill
    for yy in range(mh):
        t = yy / max(1, mh - 1)
        base_c = ramp_color(ramp, t)
        for xx in range(mw):
            if mask.get(xx, yy)[3] > 128:
                # subtle inner tube highlight: brighter near top third and left side
                cc = base_c
                if yy < max(1, mh // 5) and t < 0.5:
                    cc = mix(base_c, '#ffffff', 0.35)
                cv.set(ox + xx, y + yy, cc)
    return ox, y, mw, mh


def build_logo():
    LW, LH = 202, 122
    cv = Canvas(LW, LH)
    cx = LW // 2
    # VELVET (neon pink)
    neon_word(cv, "VELVET", 4, cx, 8, [(0.0, '#ffe9f3'), (0.45, '#ff86b8'), (1.0, '#ff3d8a')],
              '#360d2a', '#ff2d85', 1.15)
    # PALMS (neon gold, bigger)
    neon_word(cv, "PALMS", 5, cx, 42, [(0.0, '#fff6c7'), (0.45, '#ffd35c'), (1.0, '#ff9d2e')],
              '#3a1a05', '#ff9d2e', 1.05)
    # ribbon subtitle
    sub = "PIXEL CASINO"
    sw = pf.FONT3.width(sub, 2)  # 4px fixed adv, scale 2 -> 95
    rw = sw + 26
    rx0 = cx - rw // 2
    ry0 = 88
    rh = 17
    # soft shadow/glow ribbon
    for y in range(ry0, ry0 + rh):
        for x in range(rx0, rx0 + rw):
            cx_ = min(x - rx0, rx0 + rw - 1 - x)
            cy_ = min(y - ry0, ry0 + rh - 1 - y)
            if cx_ + cy_ < 2:
                continue
            c = '#1c0b2c'
            if y == ry0 or y == ry0 + rh - 1 or x == rx0 or x == rx0 + rw - 1:
                c = '#c9963c'
            elif y == ry0 + 1 or x == rx0 + 1 or x == rx0 + rw - 2:
                c = '#f6d47a'
            cv.set(x, y, c)
    # side diamonds on ribbon
    for dx in (rx0 - 6, rx0 + rw + 5):
        y = ry0 + rh // 2
        for (px, py, cc) in [(dx, y - 2, '#f6d47a'), (dx - 1, y - 1, '#c9963c'), (dx + 1, y - 1, '#c9963c'),
                             (dx - 2, y, '#f6d47a'), (dx + 2, y, '#f6d47a'), (dx, y, '#fff3c4'),
                             (dx - 1, y + 1, '#c9963c'), (dx + 1, y + 1, '#c9963c'), (dx, y + 2, '#8a5a1b')]:
            cv.set(px, py, cc)
    # subtitle text with cyan glow
    submask = text_mask(pf.FONT3, sub, 2)
    full = Canvas(LW, LH)
    sx = cx - submask.w // 2
    sy = ry0 + (rh - submask.h) // 2
    full.blit(submask, sx, sy)
    add_glow(cv, full, '#4de8ff', 2, 0.55, passes=1)
    for yy in range(submask.h):
        for xx in range(submask.w):
            if submask.get(xx, yy)[3] > 128:
                cv.set(sx + xx, sy + yy, '#e9fbff' if yy < 3 else '#8fe9fb')
    # sparkles
    for (sx, sy, cc) in [(14, 16, '#ffe6f2'), (187, 22, '#fff3c4'), (26, 84, '#8fe9fb'), (176, 74, '#ffe6f2'),
                          (8, 52, '#f6d47a'), (193, 56, '#ffe6f2')]:
        for (dx, dy) in [(0, -1), (0, 0), (0, 1), (-1, 0), (1, 0)]:
            cv.blend(sx + dx, sy + dy, col(cc, 180))
        cv.set(sx, sy, '#ffffff')
    return cv


def draw_star(cv, x, y, rng):
    b = rng.random()
    if b < 0.72:
        cv.set(x, y, (255, 235, 245, int(70 + 120 * rng.random())))
    elif b < 0.93:
        cv.set(x, y, '#ffe9f6')
        for dx, dy in [(-1, 0), (1, 0), (0, -1), (0, 1)]:
            cv.blend(x + dx, y + dy, (255, 200, 235, 80))
    else:
        cv.set(x, y, '#ffffff')
        for d in (-1, 1):
            cv.blend(x + d, y, (255, 220, 245, 150))
            cv.blend(x, y + d, (255, 220, 245, 150))
        for dx, dy in [(-2, 0), (2, 0), (0, -2), (0, 2)]:
            cv.blend(x + dx, y + dy, (255, 200, 240, 60))


def draw_sun(cv):
    cx, cy, r = 240.0, 177.0, 77.0
    # outer glows
    cv.glow(cx, cy - 10, 150, '#ff3d7a', 0.34)
    cv.glow(cx, cy - 6, 105, '#ffa53d', 0.32)
    stops = [(0.0, '#fff5a8'), (0.28, '#ffd45c'), (0.52, '#ff9a40'), (0.76, '#ff5c52'), (1.0, '#e8367a')]
    gaps = [(162, 2), (170, 3), (178, 4), (186, 5), (194, 6), (202, 8)]
    top, bot = 96, 214
    for y in range(top, bot):
        # gap stripes
        skip = False
        for gs, gh in gaps:
            if gs <= y < gs + gh:
                skip = True
                break
        if skip:
            continue
        dy = y - cy
        if abs(dy) >= r:
            continue
        half = math.sqrt(r * r - dy * dy)
        x0 = int(round(cx - half))
        x1 = int(round(cx + half))
        t = (y - (cy - r)) / (2 * r)
        for x in range(x0, x1 + 1):
            # ordered dither between adjacent ramp stops
            th = (BAYER4[y & 3][x & 3] + 0.5) / 16.0
            base = ramp_color(stops, min(1.0, max(0.0, t)))
            # add subtle horizontal glow toward center
            dx = (x - cx) / r
            base = mix(base, '#fff0b0' if t < 0.5 else '#ffb060', max(0.0, 0.18 * (1 - abs(dx)) * (1 - th)))
            cv.set(x, y, base)
    # bright rim top
    for i in range(-60, 61):
        ang = math.radians(-90 + i * 0.55)
        x = int(cx + math.cos(ang) * (r + 0.5))
        y = int(cy + math.sin(ang) * (r + 0.5))
        if y < 164:
            cv.blend(x, y, (255, 246, 190, 90))


def draw_skyline(cv):
    rng = random.Random(99)
    base_y = HORIZON + 2
    x = -4
    while x < W + 4:
        w = rng.randint(8, 26)
        h = rng.randint(8, 34)
        # occasionally taller tower
        if rng.random() < 0.16:
            h = rng.randint(30, 52)
        # keep the central skyline low so the sun stripes stay visible
        if 138 < x + w // 2 < 342:
            h = min(h, rng.randint(10, 24))
        y0 = base_y - h
        col_body = '#190c2c' if rng.random() < 0.55 else '#22103a'
        for yy in range(y0, base_y):
            for xx in range(x, x + w):
                if 0 <= xx < W:
                    cv.set(xx, yy, col_body)
        # pink sunset rim light on top edge
        for xx in range(x, x + w):
            if 0 <= xx < W:
                cv.blend(xx, y0, (255, 118, 150, 70))
        # rooftop antenna / pyramid
        if rng.random() < 0.3 and w > 10:
            ax = x + w // 2
            for i in range(4):
                cv.set(ax, y0 - 1 - i, '#190c2c')
            cv.set(ax, y0 - 5, '#ff5c8a')
        if rng.random() < 0.22:
            # pyramid roof
            for i in range(min(w // 2, 8)):
                for xx in range(x + i, x + w - i):
                    if 0 <= xx < W:
                        cv.set(xx, y0 - 1 - i, '#1d0e33' if (xx - x) % 3 else '#2a1445')
        # windows
        for wy in range(y0 + 3, base_y - 2, 4):
            for wx in range(x + 2, x + w - 2, 3):
                if rng.random() < 0.36:
                    wc = rng.choice(['#ffd866', '#ffd866', '#ff8fb8', '#4de8ff', '#ffb347'])
                    if 0 <= wx < W:
                        cv.blend(wx, wy, col(wc, 210))
                        cv.blend(wx + 1, wy, col(wc, 110))
        x += w + rng.randint(0, 2)
    # ground fill below horizon
    for y in range(HORIZON, H):
        for x in range(W):
            t = (y - HORIZON) / (H - HORIZON)
            c = mix('#1c0c30', '#06040f', t ** 0.7)
            cv.set(x, y, c)
    # horizon neon line
    for x in range(W):
        cv.blend(x, HORIZON, (255, 110, 160, 140))
        cv.blend(x, HORIZON + 1, (255, 80, 140, 70))


def draw_ground(cv):
    # sun reflection on ground (center x=240)
    rng = random.Random(5)
    for y in range(HORIZON + 2, 270):
        t = (y - HORIZON) / 58.0
        half = int(30 + 66 * t)
        gap = 1 + int(t * 2.6)
        if (y - HORIZON) % (gap + 1) == 0:
            continue
        for x in range(240 - half, 240 + half):
            if x < 0 or x >= W:
                continue
            d = abs(x - 240) / max(1, half)
            if rng.random() < 0.25 + 0.55 * (1 - d) * (1 - t * 0.6):
                if d > 0.82 and rng.random() < 0.5:
                    continue
                c = mix('#ff9a5c', '#ff3d7a', min(1.0, t + rng.random() * 0.35))
                cv.blend(x, y, col(c, int(200 * (1 - t * 0.55) * (1 - d * 0.35))))
    # perspective grid lines
    vx, vy = 240.0, float(HORIZON)
    # vertical converging lines
    for i in range(-9, 10):
        bx = 240 + i * 46
        for k in range(60):
            t = k / 59.0
            y = vy + (t ** 1.5) * (H - vy)
            x = vx + (bx - vx) * (t ** 1.1)
            xi, yi = int(round(x)), int(round(y))
            if 0 <= xi < W and HORIZON + 2 <= yi < H:
                cv.blend(xi, yi, (255, 70, 150, int(16 + 42 * t)))
    # horizontal lines with growing spacing
    yy = HORIZON + 3.0
    step = 2.0
    while yy < H:
        yi = int(round(yy))
        for x in range(W):
            cv.blend(x, yi, (255, 70, 150, 30))
        yy += step
        step *= 1.28


def draw_frond(cv, x0, y0, length, ang_deg, droop, color, rim=None):
    pts = []
    a = math.radians(ang_deg)
    steps = int(length * 1.6)
    for i in range(steps + 1):
        t = i / steps
        # curve: initial direction ang, gravity pulls down
        x = x0 + math.cos(a) * length * t + math.cos(a) * 6 * t * t
        y = y0 + math.sin(a) * length * t + droop * t * t * length
        pts.append((x, y, t))
    for (x, y, t) in pts:
        rad = (4.1 * (1 - t) ** 0.7 + 0.7)
        rr = int(math.ceil(rad))
        for dy in range(-rr, rr + 1):
            for dx in range(-rr, rr + 1):
                if dx * dx + dy * dy <= rad * rad:
                    px, py = int(round(x)) + dx, int(round(y)) + dy
                    if 0 <= px < cv.w and 0 <= py < cv.h:
                        cv.set(px, py, color)
    # leaflets: little tapered teeth along the frond
    for idx in range(7, len(pts) - 3, 6):
        x, y, t = pts[idx]
        # perpendicular
        nx = -(pts[idx + 2][1] - pts[idx - 2][1])
        ny = (pts[idx + 2][0] - pts[idx - 2][0])
        nl = math.hypot(nx, ny) or 1
        nx, ny = nx / nl, ny / nl
        for sgn in (-1, 1):
            ll = 2 + 2.5 * (1 - t)
            for k in range(1, int(ll) + 1):
                px = int(round(x + sgn * nx * k))
                py = int(round(y + sgn * ny * k))
                if 0 <= px < cv.w and 0 <= py < cv.h:
                    cv.set(px, py, color)
    # rim light on top edge toward sun
    if rim:
        for (x, y, t) in pts:
            px, py = int(round(x)), int(round(y)) - int(round(2.6 * (1 - t) + 1))
            if 0 <= px < cv.w and 0 <= py < cv.h and t < 0.55:
                cv.blend(px, py, col(rim, int(110 * (1 - t))))


def draw_palm(cv, base_x, base_y, crown_x, crown_y, lean, scale=1.0, seed=0, flip=1):
    rng = random.Random(seed)
    trunk = '#0c0718'
    rim = '#ff6a9a'
    # trunk: quadratic bezier from base to crown, thick at base
    ctrl_x = base_x + lean
    ctrl_y = (base_y + crown_y) / 2 + 8
    steps = 90
    prev = None
    for i in range(steps + 1):
        t = i / steps
        x = (1 - t) ** 2 * base_x + 2 * (1 - t) * t * ctrl_x + t * t * crown_x
        y = (1 - t) ** 2 * base_y + 2 * (1 - t) * t * ctrl_y + t * t * crown_y
        w = (1 - t) * 8.5 * scale + 2.4 * scale
        seg = int(w / 2)
        for dy in range(-seg, seg + 1):
            for dx in range(-seg, seg + 1):
                if dx * dx + dy * dy <= (w / 2) ** 2:
                    px, py = int(round(x)) + dx, int(round(y)) + dy
                    if 0 <= px < cv.w and 0 <= py < cv.h:
                        cv.set(px, py, trunk)
        # trunk ring notches every ~7 steps
        if i % 7 == 3:
            for dx in range(-seg, seg + 1):
                px, py = int(round(x)) + dx, int(round(y))
                if 0 <= px < cv.w and 0 <= py < cv.h:
                    cv.set(px, py, '#1c0f2c')
        # rim light on sun-facing side (toward center 240)
        if prev is not None and i % 2 == 0:
            side = 1 if crown_x < 240 else -1
            px = int(round(x)) + side * (seg + 1)
            if 0 <= px < cv.w and 0 <= int(round(y)) < cv.h:
                cv.blend(px, int(round(y)), col(rim, 90))
        prev = (x, y)
    # crown
    cv.circle(crown_x, crown_y, 6 * scale, trunk)
    # fronds: angles spread over top half, drooping
    fronds = [
        (-178, 66, 0.55), (-158, 74, 0.50), (-138, 70, 0.45), (-120, 62, 0.40),
        (-100, 58, 0.36), (-80, 58, 0.36), (-60, 62, 0.42), (-42, 70, 0.48),
        (-22, 74, 0.52), (-2, 66, 0.58), (-90, 46, 0.55), (-125, 40, 0.5), (-55, 40, 0.5),
    ]
    for (ang, ln, dr) in fronds:
        a2 = ang + rng.uniform(-4, 4)
        l2 = ln * scale * rng.uniform(0.9, 1.08)
        draw_frond(cv, crown_x, crown_y, l2, a2, dr, trunk, rim)
    # coconuts
    for (dx, dy) in [(-4, 4), (4, 5), (0, 7)]:
        cv.circle(crown_x + dx * scale, crown_y + dy * scale, 2.6 * scale, '#140a22')
        cv.blend(int(crown_x + dx * scale) + (1 if crown_x < 240 else -1), int(crown_y + dy * scale) - 2, col('#3a2040', 160))


def draw_frame(cv):
    # art-deco poster border
    ink = '#0a0614'
    gold = '#c9963c'
    gold_hi = '#f6d47a'
    # top/bottom trimmed to avoid HUD (title has no HUD, full frame)
    m = 4
    for inset, c in [(m, '#3a2412'), (m + 1, gold), (m + 2, '#7a5220')]:
        cv.hline(inset + 4, W - 1 - inset - 4, inset, c)
        cv.hline(inset + 4, W - 1 - inset - 4, H - 1 - inset, c)
        cv.vline(inset, inset + 4, H - 1 - inset - 4, c)
        cv.vline(W - 1 - inset, inset + 4, H - 1 - inset - 4, c)
    # corner squares with diamonds
    for (cx, cy) in [(m + 3, m + 3), (W - 1 - m - 3, m + 3), (m + 3, H - 1 - m - 3), (W - 1 - m - 3, H - 1 - m - 3)]:
        cv.rect(cx - 3, cy - 3, 7, 7, ink)
        cv.frame(cx - 3, cy - 3, 7, 7, gold, 1)
        cv.set(cx, cy, gold_hi)
        for (dx, dy) in [(-1, 0), (1, 0), (0, -1), (0, 1)]:
            cv.set(cx + dx, cy + dy, gold)


def build_title_bg():
    rng = random.Random(1234)
    cv = Canvas(W, H)
    # sky gradient
    stops_px = [(0, '#05030f'), (60, '#100827'), (120, '#241040'), (165, '#4b1657'), (195, '#8a2463'),
                (HORIZON, '#cf3f68'), (HORIZON + 1, '#1c0c30'), (270, '#06040f')]
    stops = [(y / (H - 1), c) for y, c in stops_px]
    dither_v_stops(cv, 0, 0, W, H, stops)
    # stars
    for _ in range(190):
        x = rng.randint(8, W - 9)
        y = rng.randint(8, 170)
        # fade near horizon
        if y > 150 and rng.random() < 0.6:
            continue
        draw_star(cv, x, y, rng)
    # sun
    draw_sun(cv)
    # skyline + ground
    draw_skyline(cv)
    draw_ground(cv)
    # palms
    draw_palm(cv, 62, 262, 84, 118, lean=16, scale=1.0, seed=3)   # left
    draw_palm(cv, 424, 264, 398, 108, lean=-18, scale=1.05, seed=8)  # right
    # small distant palm silhouettes at horizon
    for (bx, by, cx_, cy_, ln) in [(198, HORIZON + 2, 200, 186, 10), (304, HORIZON + 2, 302, 190, 8)]:
        for i in range(12):
            t = i / 11.0
            x = bx + (cx_ - bx) * t
            y = by + (cy_ - by) * t
            cv.circle(x, y, 1.3, '#150a26')
        for ang in (-160, -130, -100, -70, -40, -15):
            a = math.radians(ang)
            for k in range(2, ln):
                px = int(cx_ + math.cos(a) * k)
                py = int(cy_ + math.sin(a) * k + 0.045 * k * k)
                cv.set(px, py, '#150a26')

    # foreground props: cards and chips at bottom corners
    cards = build_atlas()
    chips = build_chips()

    def card_back(idx, x, y, shadow=True):
        if shadow:
            cv.ellipse(x + 18, y + 49, 17, 4, (0, 0, 0, 120))
        cv.blit_region(cards, (idx % 12) * CARD_W, (idx // 12) * CARD_H, CARD_W, CARD_H, x, y)

    # left: K hearts behind, A spades front
    card_back(1 * 13 + 12, 98, 204)
    card_back(0 * 13 + 0, 85, 210)
    # chips stack left
    for i, ci in enumerate([2, 2, 1, 3]):
        cv.blit_region(chips, ci * 16, 0, 16, 16, 58 + (i % 2) * 2, 250 - i * 3)
    # right: chips
    for i, ci in enumerate([4, 1, 1, 2, 0]):
        cv.blit_region(chips, ci * 16, 0, 16, 16, 408 + (i % 2) * 2, 252 - i * 3)
    # discard card back prop right (small, peeking)
    # (kept clean for the CTA text)

    draw_frame(cv)
    return cv


if __name__ == '__main__':
    import sys
    out = sys.argv[1] if len(sys.argv) > 1 else '/tmp/opencode/title_preview.png'
    bg = build_title_bg()
    logo = build_logo()
    # composite mock with runtime-like text
    comp = bg.copy()
    comp.blit(logo, (W - logo.w) // 2, 16)
    pf.draw_text(comp, pf.FONT5, "PRESS ENTER TO PLAY", 240, 236, '#fff3d6', scale=2, outline='#2a0f1e',
                 shadow='#7a2d4e', shadow_off=(0, 1), align='center')
    # Blink hint bar behind text for legibility
    comp.scaled(3).save(out)
    bg.save('/tmp/opencode/title_bg.png')
    logo.save('/tmp/opencode/title_logo.png')
    print(out)
