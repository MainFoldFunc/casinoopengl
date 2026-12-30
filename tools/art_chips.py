"""Casino chips (16x16, 5 denominations) -> assets/chips.png + icons atlas."""
import math
from pixcanvas import Canvas, col, mix
import pixelfont as pf

CHIP_SIZE = 16

CHIP_STYLES = [
    # value, base, accent (edge inserts), inner, text, ink
    (1,   '#e6dfcc', '#3f5fa8', '#f4eede', '#2a3a68', '#2a2636'),
    (5,   '#cf3247', '#f7ecd6', '#e0465a', '#fff6e4', '#3a0d16'),
    (25,  '#1f9160', '#f2e8cf', '#28ab71', '#fff6e4', '#0b3320'),
    (100, '#2e2a3c', '#f0b83c', '#3c374e', '#ffd866', '#12101c'),
    (500, '#6b3bd1', '#ff9cc2', '#7d4ce2', '#ffe6f2', '#241040'),
]

COMPACT3 = ["###", "#.#", "#.#", "#.#", "###"]  # unused


def draw_chip(cv, ox, oy, style_idx):
    value, base, accent, inner, text_c, ink = CHIP_STYLES[style_idx]
    base = col(base)
    accent = col(accent)
    inner = col(inner)
    ink = col(ink)
    text_c = col(text_c)
    cx = cy = 7.5
    for y in range(CHIP_SIZE):
        for x in range(CHIP_SIZE):
            dx = x - cx
            dy = y - cy
            r = math.sqrt(dx * dx + dy * dy)
            if r > 7.9:
                continue
            if r > 7.05:
                c = ink
            elif r > 5.35:
                ang = math.atan2(dy, dx)
                seg = math.cos(ang * 6.0)
                c = accent if seg > 0.45 else base
                # lighting: top-left lighter, bottom-right darker
                if c == base:
                    if dx + dy < -4.5:
                        c = mix(base, '#ffffff', 0.25)
                    elif dx + dy > 4.5:
                        c = mix(base, ink, 0.35)
            elif r > 4.65:
                c = mix(base, ink, 0.45)
            else:
                c = inner
                if dx + dy < -4.0:
                    c = mix(inner, '#ffffff', 0.18)
                elif dx + dy > 4.0:
                    c = mix(inner, ink, 0.22)
            cv.set(ox + x, oy + y, c)
    # text
    s = str(value)
    if len(s) == 1:
        draw_chip_text(cv, ox + 6, oy + 5, [s], text_c, step=4)
    elif len(s) == 2:
        draw_chip_text(cv, ox + 4, oy + 5, list(s), text_c, step=4)
    else:
        # 3 digits compressed: 3 px per glyph, 1 px gap => 11 px? use 3px step => 9px wide x=3..11
        draw_chip_text(cv, ox + 3, oy + 5, list(s), text_c, step=3)
    # glint
    cv.set(ox + 3, oy + 3, col('#ffffff'))
    cv.set(ox + 4, oy + 2, mix(base, '#ffffff', 0.5))


def draw_chip_text(cv, x, y, chars, c, step=4):
    cx = x
    for ch in chars:
        glyph, _ = pf.FONT3.glyph(ch)
        for gy, row in enumerate(glyph):
            for gx, bit in enumerate(row):
                if bit == '#':
                    cv.set(cx + gx, y + gy, c)
        cx += step


def build_chips():
    cv = Canvas(CHIP_SIZE * len(CHIP_STYLES), CHIP_SIZE)
    for i in range(len(CHIP_STYLES)):
        draw_chip(cv, i * CHIP_SIZE, 0, i)
    return cv


if __name__ == '__main__':
    import sys
    out = sys.argv[1] if len(sys.argv) > 1 else '/tmp/opencode/chips_preview.png'
    chips = build_chips()
    prev = Canvas(chips.w + 8, chips.h + 8, '#14523a')
    prev.blit(chips, 4, 4)
    prev.scaled(8).save(out)
    print(out)
