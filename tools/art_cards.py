"""Playing card art generator: 52 faces + 4 card backs -> assets/cards.png atlas."""
from pixcanvas import Canvas, col, mix, mul
import pixelfont as pf

CARD_W, CARD_H = 36, 50
ATLAS_COLS = 12
ATLAS_ROWS = 5

INK = col('#171224')
FACE = col('#fbf5e4')
FACE_HI = col('#fffdf4')
FACE_LO = col('#e7dcc2')
FACE_EDGE = col('#d5c7a8')
RED = col('#d22f49')
RED_D = col('#9d1c35')
BLACK = col('#262137')
BLACK_D = col('#141020')
GOLD = col('#f0b83c')
GOLD_HI = col('#ffe08a')
GOLD_LO = col('#a8731f')

SUITS = ['S', 'H', 'C', 'D']  # index = suit*13 + rank ; H and D are red

PIPS5 = {
    'S': ["..#..", ".###.", "#####", "..#..", ".###."],
    'H': [".#.#.", "#####", "#####", ".###.", "..#.."],
    'D': ["..#..", ".###.", "#####", ".###.", "..#.."],
    'C': [".#.#.", "#####", ".###.", "..#..", ".###."],
}

PIPS7 = {
    'S': ["...#...", "..###..", ".#####.", "#######", ".#####.", "...#...", "..###.."],
    'H': [".##.##.", "#######", "#######", "#######", ".#####.", "..###..", "...#..."],
    'D': ["...#...", "..###..", ".#####.", "#######", ".#####.", "..###..", "...#..."],
    'C': ["...#...", "..###..", "###.###", "#######", "..#....", "...#...", "..###.."],
}
# fix club centre: three lobes + stem
PIPS7['C'] = ["...#...", "..###..", "##.#.##", "#######", "..###..", "...#...", "..###.."]


def in_card(x, y, w=CARD_W, h=CARD_H, r=3):
    if x < 0 or y < 0 or x >= w or y >= h:
        return False
    cx = min(x, w - 1 - x)
    cy = min(y, h - 1 - y)
    if cx < r and cy < r and cx + cy < r - 1:
        # pixel-art rounded corner: cut triangular corners
        return cx + cy >= r - 1
    return True


def draw_pip(cv, pattern, x, y, c):
    for gy, row in enumerate(pattern):
        for gx, bit in enumerate(row):
            if bit == '#':
                cv.set(x + gx, y + gy, c)


def text_bitmap(font, s, c, spacing=0):
    w = font.width(s, 1, spacing)
    rows = [[False] * w for _ in range(font.height)]
    cx = 0
    for ch in s:
        glyph, adv = font.glyph(ch)
        for gy, row in enumerate(glyph):
            for gx, bit in enumerate(row):
                if bit == '#' and 0 <= cx + gx < w and gy < font.height:
                    rows[gy][cx + gx] = True
        cx += adv + spacing
    return rows, w


RANKS = ['A', '2', '3', '4', '5', '6', '7', '8', '9', '10', 'J', 'Q', 'K']


def draw_face(cv, ox, oy, suit_idx, rank_idx):
    suit = SUITS[suit_idx]
    suit_col = RED if suit in ('H', 'D') else BLACK
    suit_dark = RED_D if suit in ('H', 'D') else BLACK_D
    rname = RANKS[rank_idx]

    # body
    for y in range(CARD_H):
        for x in range(CARD_W):
            if not in_card(x, y):
                continue
            cx = min(x, CARD_W - 1 - x)
            cy = min(y, CARD_H - 1 - y)
            if cx == 0 or cy == 0:
                cv.set(ox + x, oy + y, INK)
                continue
            # inner area
            c = FACE
            if cx == 1 and cy == 1:
                c = FACE_EDGE  # rounded inner corner
            elif y >= CARD_H - 3 and x > 2 and x < CARD_W - 3:
                c = FACE_LO
            elif x == 1 or y == 1:
                c = FACE_HI
            elif y == CARD_H - 2 or x == CARD_W - 2:
                c = FACE_EDGE
            cv.set(ox + x, oy + y, c)
    # subtle inner frame line for face cards / number cards
    for x in range(3, CARD_W - 3):
        cv.set(ox + x, oy + 2, FACE_EDGE)
    for y in range(3, CARD_H - 3):
        cv.set(ox + 2, oy + y, FACE_EDGE)

    # corner indices
    shadow_col = mix(suit_col, FACE, 0.55)
    if rank_idx == 9:
        tx = 2
        bmp, tw = text_bitmap(pf.FONT5, rname, suit_col, spacing=0)
    else:
        tx = 3
        bmp, tw = text_bitmap(pf.FONT5, rname, suit_col)
    for gy, row in enumerate(bmp):
        for gx, on in enumerate(row):
            if on:
                cv.set(ox + tx + gx, oy + 3 + gy, suit_col)
    draw_pip(cv, PIPS5[suit], ox + 3, oy + 11, suit_col)
    # bottom right (rotated 180)
    bx = CARD_W - 1 - (tx + tw - 1)
    for gy, row in enumerate(bmp):
        for gx, on in enumerate(row):
            if on:
                cv.set(ox + bx + (tw - 1 - gx), oy + (CARD_H - 4 - gy), suit_col)
    draw_pip(cv, [r[::-1] for r in reversed(PIPS5[suit])], ox + CARD_W - 8, oy + CARD_H - 16, suit_col)

    # center art
    pip_c = suit_col
    pip_hi = mix(suit_col, FACE, 0.22)
    if rank_idx == 0:  # Ace: big pip with soft shadow
        big = PIPS7[suit]
        # scale 2x -> 14x14, centered at (11, 18)
        sh = col('#d8ccb2')
        for gy, row in enumerate(big):
            for gx, bit in enumerate(row):
                if bit == '#':
                    cv.rect(ox + 12 + gx * 2, oy + 19 + gy * 2, 2, 2, sh)
        for gy, row in enumerate(big):
            for gx, bit in enumerate(row):
                if bit == '#':
                    cv.rect(ox + 11 + gx * 2, oy + 18 + gy * 2, 2, 2, pip_c)
        # little sparkle at top right of pip
        cv.set(ox + 26, oy + 15, GOLD)
        cv.set(ox + 27, oy + 16, GOLD)
        cv.set(ox + 25, oy + 16, GOLD)
        cv.set(ox + 26, oy + 17, GOLD)
    elif rank_idx in (10, 11, 12):  # J Q K court cards
        fx0, fy0, fw, fh = 8, 8, 20, 34
        panel = mix(suit_col, FACE, 0.87)
        panel_lo = mix(suit_col, FACE, 0.79)
        for y in range(fy0, fy0 + fh):
            for x in range(fx0, fx0 + fw):
                # subtle horizontal banding inside the panel
                c = panel if (y - fy0) % 6 not in (4, 5) else panel_lo
                cv.set(ox + x, oy + y, c)
        cv.frame(ox + fx0, oy + fy0, fw, fh, suit_col, 1)
        cv.frame(ox + fx0 + 1, oy + fy0 + 1, fw - 2, fh - 2, FACE_HI, 1)
        # inner corner accents
        for i in range(2):
            cv.set(ox + fx0 + 2 + i, oy + fy0 + 2, suit_col)
            cv.set(ox + fx0 + fw - 3 - i, oy + fy0 + 2, suit_col)
            cv.set(ox + fx0 + 2 + i, oy + fy0 + fh - 3, suit_col)
            cv.set(ox + fx0 + fw - 3 - i, oy + fy0 + fh - 3, suit_col)
        # crown icon (7x6) above letter
        cx0, cy0 = ox + 14, oy + 11
        crown = ["#..#..#", "##.#.##", "#######", "#######", ".#####.", "..###.."]
        for gy, row in enumerate(crown):
            for gx, bit in enumerate(row):
                if bit == '#':
                    cv.set(cx0 + gx, cy0 + gy, GOLD if gy not in (4, 5) else GOLD_LO)
        cv.set(cx0, cy0 - 1, GOLD_HI)
        cv.set(cx0 + 3, cy0 - 1, GOLD_HI)
        cv.set(cx0 + 6, cy0 - 1, GOLD_HI)
        # big letter 10x14 at x=13, y=18
        bmp, tw = text_bitmap(pf.FONT5, rname, suit_col)
        for gy, row in enumerate(bmp):
            for gx, on in enumerate(row):
                if on:
                    for sy in range(2):
                        for sx in range(2):
                            cv.set(ox + 13 + gx * 2 + sx + 1, oy + 18 + gy * 2 + sy + 1, col('#b9a888'))
        for gy, row in enumerate(bmp):
            for gx, on in enumerate(row):
                if on:
                    for sy in range(2):
                        for sx in range(2):
                            cv.set(ox + 13 + gx * 2 + sx, oy + 18 + gy * 2 + sy, suit_col)
        # small pip under letter
        draw_pip(cv, PIPS5[suit], ox + 16, oy + 34, suit_col)
    else:  # number cards 2..10
        n = rank_idx + 1  # 2..10
        small = PIPS5[suit]
        big = PIPS7[suit]
        rows3 = [11, 22, 33]
        rows4 = [9, 18, 27, 36]
        lx, rx = 8, 21
        if n == 2:
            draw_pip(cv, big, ox + 15, oy + 13, pip_c)
            draw_pip(cv, big, ox + 15, oy + 30, pip_c)
        elif n == 3:
            draw_pip(cv, big, ox + 15, oy + 10, pip_c)
            draw_pip(cv, big, ox + 15, oy + 22, pip_c)
            draw_pip(cv, big, ox + 15, oy + 33, pip_c)
        elif n == 4:
            for yy in (rows3[0], rows3[2]):
                draw_pip(cv, big, ox + lx, oy + yy, pip_c)
                draw_pip(cv, big, ox + rx, oy + yy, pip_c)
        elif n == 5:
            for yy in (rows3[0], rows3[2]):
                draw_pip(cv, big, ox + lx, oy + yy, pip_c)
                draw_pip(cv, big, ox + rx, oy + yy, pip_c)
            draw_pip(cv, small, ox + 16, oy + 23, pip_c)
        elif n == 6:
            for yy in rows3:
                draw_pip(cv, big, ox + lx, oy + yy, pip_c)
                draw_pip(cv, big, ox + rx, oy + yy, pip_c)
        elif n == 7:
            for yy in rows3:
                draw_pip(cv, big, ox + lx, oy + yy, pip_c)
                draw_pip(cv, big, ox + rx, oy + yy, pip_c)
            draw_pip(cv, small, ox + 16, oy + 18, pip_c)
        elif n == 8:
            for yy in rows3:
                draw_pip(cv, big, ox + lx, oy + yy, pip_c)
                draw_pip(cv, big, ox + rx, oy + yy, pip_c)
            draw_pip(cv, small, ox + 16, oy + 16, pip_c)
            draw_pip(cv, small, ox + 16, oy + 28, pip_c)
        elif n == 9:
            for yy in rows4:
                draw_pip(cv, big, ox + lx, oy + yy, pip_c)
                draw_pip(cv, big, ox + rx, oy + yy, pip_c)
            draw_pip(cv, small, ox + 16, oy + 23, pip_c)
        elif n == 10:
            rows10 = [10, 18, 26, 34]
            for yy in rows10:
                draw_pip(cv, small, ox + 9, oy + yy, pip_c)
                draw_pip(cv, small, ox + 22, oy + yy, pip_c)
            draw_pip(cv, small, ox + 16, oy + 14, pip_c)
            draw_pip(cv, small, ox + 16, oy + 29, pip_c)


BACK_STYLES = [
    # (name, base, pattern_dark, pattern_light, accent, accent_hi, emblem_suit)
    ('Crimson Classic', '#7c1738', '#5a0f28', '#96224a', '#f0bf4c', '#ffe49a', 'S'),
    ('Midnight Deco', '#14294f', '#0d1b38', '#1d3a6b', '#6fe0ff', '#d8f7ff', 'D'),
    ('Jade Empress', '#0f4d3c', '#0a352a', '#176450', '#f3d488', '#fff2c2', 'H'),
    ('Obsidian Gold', '#1c1724', '#100d17', '#2a2236', '#ffcb58', '#ffefb0', 'C'),
]


def draw_back(cv, ox, oy, style_idx):
    _, base, pat_d, pat_l, accent, accent_hi, para = BACK_STYLES[style_idx]
    base = col(base)
    pat_d = col(pat_d)
    pat_l = col(pat_l)
    accent = col(accent)
    accent_hi = col(accent_hi)
    for y in range(CARD_H):
        for x in range(CARD_W):
            if not in_card(x, y):
                continue
            cx = min(x, CARD_W - 1 - x)
            cy = min(y, CARD_H - 1 - y)
            if cx == 0 or cy == 0:
                cv.set(ox + x, oy + y, INK)
                continue
            if cx == 1 and cy == 1:
                cv.set(ox + x, oy + y, col('#0b0812'))
                continue
            # inner decorative border
            if cx == 2 or cy == 2:
                c = accent if (cx == 2 and cy == 2) else mix(accent, base, 0.15)
                # rounded inner corner
                if cx == 2 and cy == 2:
                    cv.set(ox + x, oy + y, mix(accent, base, 0.45))
                else:
                    cv.set(ox + x, oy + y, c)
                continue
            if cx == 3 or cy == 3:
                cv.set(ox + x, oy + y, pat_d)
                continue
            # field lattice
            u = x - 4
            v = y - 4
            if u < 0 or v < 0 or u >= CARD_W - 8 or v >= CARD_H - 8:
                cv.set(ox + x, oy + y, base)
                continue
            d1 = (u + v) % 6
            d2 = (u - v) % 6
            c = base
            if d1 == 0 or d2 == 0:
                c = pat_l if (d1 == 0 and d2 == 0) else pat_d
            cv.set(ox + x, oy + y, c)

    # central diamond medallion
    mcx, mcy = 18, 25
    for y in range(6, 44):
        for x in range(5, 31):
            d = abs(x - mcx) / 11.0 + abs(y - mcy) / 16.0
            if d <= 1.0:
                c = base
                if d >= 0.86:
                    c = accent
                elif d >= 0.78:
                    c = mix(accent, base, 0.25)
                elif d >= 0.72:
                    c = pat_d
                else:
                    # inner sunburst lines
                    c = pat_l if ((x - mcx) % 4 == 0 or (y - mcy) % 4 == 0) else base
                cv.set(ox + x, oy + y, c)
    # corner ornaments
    for (ax, ay) in [(6, 7), (29, 7), (6, 42), (29, 42)]:
        cv.set(ox + ax, oy + ay, accent)
    # center emblem pip (7x7) on a small golden diamond
    for y in range(18, 32):
        for x in range(12, 25):
            if abs(x - 17.5) / 6.5 + abs(y - 24.5) / 7.5 <= 1.0:
                cv.set(ox + x, oy + y, col('#1a1226') if style_idx != 1 else col('#0d1730'))
    draw_pip(cv, PIPS7[para], ox + 15, oy + 22, accent_hi)


def build_atlas():
    atlas = Canvas(ATLAS_COLS * CARD_W, ATLAS_ROWS * CARD_H)
    for suit_idx in range(4):
        for rank_idx in range(13):
            idx = suit_idx * 13 + rank_idx
            ox = (idx % ATLAS_COLS) * CARD_W
            oy = (idx // ATLAS_COLS) * CARD_H
            draw_face(atlas, ox, oy, suit_idx, rank_idx)
    for s in range(4):
        idx = 52 + s
        ox = (idx % ATLAS_COLS) * CARD_W
        oy = (idx // ATLAS_COLS) * CARD_H
        draw_back(atlas, ox, oy, s)
    return atlas


if __name__ == '__main__':
    import sys
    atlas = build_atlas()
    out = sys.argv[1] if len(sys.argv) > 1 else '/tmp/opencode/cards_preview.png'
    # zoomed preview: selected cards + backs at 5x
    picks = [(1, 0), (0, 9), (3, 8), (0, 7), (3, 6), (1, 4), (0, 10), (2, 12)]  # (suit, rank)
    backs = [52, 53, 54, 55]
    cols = 6
    cell_w, cell_h = 42, 56
    prev = Canvas(cols * cell_w + 10, 2 * cell_h + 10, '#1c1230')
    for i, (su, ra) in enumerate(picks):
        idx = su * 13 + ra
        sx, sy = (idx % ATLAS_COLS) * CARD_W, (idx // ATLAS_COLS) * CARD_H
        prev.blit_region(atlas, sx, sy, CARD_W, CARD_H, 6 + (i % cols) * cell_w, 6 + (i // cols) * cell_h)
    for i, idx in enumerate(backs):
        sx, sy = (idx % ATLAS_COLS) * CARD_W, (idx // ATLAS_COLS) * CARD_H
        prev.blit_region(atlas, sx, sy, CARD_W, CARD_H, 6 + (2 + i) * cell_w, 6 + cell_h)
    prev.scaled(5).save(out)
    print(out)
