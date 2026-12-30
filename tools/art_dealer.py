"""Dealer 'Mona' sprite sheet: 48x56, 5 expressions (neutral, blink, happy, sad, wow)."""
import math
from pixcanvas import Canvas, col, mix

DW, DH = 48, 56
EXPRESSIONS = ['neutral', 'blink', 'happy', 'sad', 'wow']

# palette
INK = '#120d1c'
HAIR = '#2c1a3a'
HAIR_HI = '#4b2c5e'
HAIR_HI2 = '#6a3f80'
HAIR_LO = '#1f1129'
STREAK = '#b22b5e'
STREAK_HI = '#e0528a'
SKIN = '#f2c39a'
SKIN_HI = '#ffdcb8'
SKIN_SH = '#d39a70'
SKIN_DEEP = '#ad7250'
BLUSH = '#e99a86'
LIP = '#b93a52'
LIP_HI = '#dd667c'
LIP_DARK = '#7d1f33'
MOUTH_IN = '#4b1020'
TEETH = '#fff6e6'
EYE_LASH = '#1c1226'
IRIS = '#2f8577'
IRIS_HI = '#5fc0ae'
PUPIL = '#132024'
SCLERA = '#fff8ee'
VEST = '#731636'
VEST_HI = '#97214a'
VEST_LO = '#4c0d23'
SHIRT = '#f4eddc'
SHIRT_SH = '#cdc1a7'
BOW = '#1d1528'
BOW_HI = '#3e2c52'
GOLD = '#f4c04c'
GOLD_HI = '#ffe596'
GOLD_LO = '#a8701f'


def pts(cv, pts_list, c):
    for x, y in pts_list:
        cv.set(x, y, c)


def face_pixels(cv, inside):
    """helper: alpha-shaded overlay within face ellipse"""
    pass


def draw_dealer(expr):
    cv = Canvas(DW, DH)
    cx = 23.5

    # ---- hair back (bob) ----
    cv.ellipse(cx, 21.0, 15.5, 15.0, HAIR)
    # side curtains of the bob
    cv.poly([(8, 21), (13, 19), (13, 41), (9, 43), (7, 38)], HAIR)
    cv.poly([(39, 21), (34, 19), (34, 41), (38, 43), (40, 38)], HAIR)
    # soften lower hair edge
    cv.rect(9, 38, 5, 3, HAIR)
    cv.rect(34, 38, 5, 3, HAIR)
    # back hair shading (right/bottom)
    cv.poly([(32, 30), (39, 24), (40, 39), (36, 43), (32, 41)], HAIR_LO)
    cv.poly([(12, 32), (14, 34), (14, 42), (10, 42)], HAIR_LO)

    # ---- torso: neck, shirt, vest, bow tie ----
    # shoulders (vest)
    cv.poly([(17, 41), (30, 41), (45, 56), (2, 56)], VEST)
    # shade right side of vest
    cv.poly([(30, 42), (44, 55), (31, 55), (27, 46)], VEST_LO)
    # vest highlight along left lapel/shoulder
    cv.line(17, 42, 4, 55, VEST_HI)
    cv.line(16, 43, 6, 55, VEST_HI)
    # neck
    cv.rect(20, 35, 8, 8, SKIN)
    cv.rect(20, 35, 8, 3, SKIN_SH)
    cv.rect(26, 35, 2, 8, SKIN_SH)
    # shirt chest V
    cv.poly([(17, 42), (30, 42), (24, 54), (23, 54)], SHIRT)
    cv.poly([(26, 42), (29, 42), (24, 52), (24, 50)], SHIRT_SH)
    # shirt collar (two pointed flaps)
    cv.poly([(17, 41), (23, 42), (23, 47), (19, 45)], SHIRT)
    cv.poly([(30, 41), (24, 42), (24, 47), (28, 45)], SHIRT)
    cv.line(18, 42, 22, 45, SHIRT_SH)
    cv.line(29, 42, 25, 45, SHIRT_SH)
    # collar shade pixels
    pts(cv, [(23, 43), (23, 44), (23, 45)], SHIRT_SH)

    # bow tie (x 15..32, y 43..50)
    cv.poly([(15, 41), (22, 45), (22, 49), (15, 51)], BOW)
    cv.poly([(32, 41), (25, 45), (25, 49), (32, 51)], BOW)
    cv.rect(22, 45, 4, 4, BOW)
    cv.rect(22, 45, 4, 1, BOW_HI)
    cv.line(16, 42, 21, 45, BOW_HI)
    cv.line(31, 42, 26, 45, BOW_HI)
    pts(cv, [(17, 45), (18, 45), (29, 45), (30, 45)], mix(BOW_HI, '#ffffff', 0.18))

    # name tag on her left chest (viewer right)
    cv.rect(33, 49, 8, 5, GOLD)
    cv.rect(33, 49, 8, 1, GOLD_HI)
    cv.rect(33, 53, 8, 1, GOLD_LO)
    cv.rect(34, 51, 5, 1, '#6b4a16')
    cv.set(39, 51, '#6b4a16')

    # ---- face ----
    cv.ellipse(cx, 24.0, 10.5, 12.0, SKIN)
    # jaw/chin rounding refine
    cv.rect(13, 30, 21, 4, SKIN)
    # forehead light
    cv.ellipse(21.0, 20.0, 5.0, 4.0, SKIN_HI)
    # right-side shading
    for (x, y) in [(32, 22), (33, 24), (33, 25), (33, 26), (33, 27), (32, 28), (32, 29), (31, 30), (32, 30),
                   (31, 31), (30, 32), (29, 33), (28, 34), (27, 35), (26, 35), (25, 36), (24, 36), (23, 36),
                   (22, 36), (21, 36), (20, 35), (19, 35), (18, 34), (17, 33)]:
        cv.blend(x, y, col(SKIN_SH, 210))
    # cheek warmth
    for (x, y) in [(15, 30), (16, 30), (17, 30), (30, 30), (31, 30), (32, 30)]:
        cv.blend(x, y, col(BLUSH, 120))

    # ---- eye & brow drawing ----
    def draw_brows(style):
        if style == 'neutral':
            pts(cv, [(15, 22), (16, 21), (17, 21), (18, 21), (19, 22)], HAIR)
            pts(cv, [(28, 22), (29, 21), (30, 21), (31, 21), (32, 22)], HAIR)
        elif style == 'happy':
            pts(cv, [(15, 21), (16, 20), (17, 20), (18, 20), (19, 21)], HAIR)
            pts(cv, [(28, 21), (29, 20), (30, 20), (31, 20), (32, 21)], HAIR)
        elif style == 'sad':
            pts(cv, [(15, 23), (16, 22), (17, 22), (18, 21), (19, 21)], HAIR)
            pts(cv, [(28, 21), (29, 21), (30, 22), (31, 22), (32, 23)], HAIR)
        elif style == 'wow':
            pts(cv, [(15, 20), (16, 19), (17, 19), (18, 19), (19, 20)], HAIR)
            pts(cv, [(28, 20), (29, 19), (30, 19), (31, 19), (32, 20)], HAIR)

    def eye_open(x0, y0):
        # lash line
        pts(cv, [(x0 - 1, y0), (x0, y0), (x0 + 1, y0), (x0 + 2, y0), (x0 + 3, y0)], EYE_LASH)
        pts(cv, [(x0 - 1, y0 - 1)], EYE_LASH)
        # iris row
        pts(cv, [(x0, y0 + 1), (x0 + 3, y0 + 1)], IRIS)
        pts(cv, [(x0 + 1, y0 + 1)], SCLERA)
        pts(cv, [(x0 + 2, y0 + 1)], PUPIL)
        # lower row
        pts(cv, [(x0, y0 + 2), (x0 + 1, y0 + 2)], IRIS)
        pts(cv, [(x0 + 2, y0 + 2), (x0 + 3, y0 + 2)], mix(IRIS, EYE_LASH, 0.45))
        pts(cv, [(x0, y0 + 2)], IRIS_HI)

    def eye_closed(x0, y0):
        pts(cv, [(x0 - 1, y0 + 1), (x0, y0 + 2), (x0 + 1, y0 + 2), (x0 + 2, y0 + 2), (x0 + 3, y0 + 1)], EYE_LASH)
        pts(cv, [(x0 - 1, y0), (x0 - 2, y0)], EYE_LASH)  # lash flick

    def eye_smile(x0, y0):
        pts(cv, [(x0 - 1, y0 + 2), (x0, y0 + 1), (x0 + 1, y0 + 1), (x0 + 2, y0 + 1), (x0 + 3, y0 + 2)], EYE_LASH)
        pts(cv, [(x0 - 2, y0 + 2), (x0 + 4, y0 + 2)], EYE_LASH)

    def eye_half(x0, y0):
        pts(cv, [(x0 - 1, y0 + 1), (x0, y0 + 1), (x0 + 1, y0 + 1), (x0 + 2, y0 + 1), (x0 + 3, y0 + 1)], EYE_LASH)
        pts(cv, [(x0, y0 + 2)], IRIS)
        pts(cv, [(x0 + 1, y0 + 2)], IRIS_HI)
        pts(cv, [(x0 + 2, y0 + 2)], PUPIL)
        pts(cv, [(x0 + 3, y0 + 2)], mix(IRIS, EYE_LASH, 0.45))

    def eye_wide(x0, y0):
        # x0..x0+3, y0..y0+3 ; round wide eye
        pts(cv, [(x0 + 1, y0), (x0 + 2, y0)], EYE_LASH)
        pts(cv, [(x0, y0 + 1), (x0 + 3, y0 + 1)], EYE_LASH)
        pts(cv, [(x0 + 1, y0 + 1), (x0 + 2, y0 + 1)], SCLERA)
        pts(cv, [(x0, y0 + 2), (x0 + 3, y0 + 2)], EYE_LASH)
        pts(cv, [(x0 + 1, y0 + 2), (x0 + 2, y0 + 2)], PUPIL)
        pts(cv, [(x0 + 1, y0 + 3), (x0 + 2, y0 + 3)], EYE_LASH)
        # make the iris bigger: fill sclera corners
        pts(cv, [(x0, y0 + 1), (x0 + 3, y0 + 1)], mix(EYE_LASH, SCLERA, 0.25))
        pts(cv, [(x0 + 1, y0 + 1)], IRIS_HI)
        pts(cv, [(x0 + 2, y0 + 1)], PUPIL)
        pts(cv, [(x0, y0 + 2), (x0 + 3, y0 + 2)], IRIS)
        pts(cv, [(x0 + 1, y0 + 3), (x0 + 2, y0 + 3)], IRIS)

    L_X, R_X = 16, 28
    if expr == 'neutral':
        draw_brows('neutral')
        eye_open(L_X, 24)
        eye_open(R_X, 24)
    elif expr == 'blink':
        draw_brows('neutral')
        eye_closed(L_X, 24)
        eye_closed(R_X, 24)
    elif expr == 'happy':
        draw_brows('happy')
        eye_smile(L_X, 24)
        eye_smile(R_X, 24)
    elif expr == 'sad':
        draw_brows('sad')
        eye_half(L_X, 25)
        eye_half(R_X, 25)
    elif expr == 'wow':
        draw_brows('wow')
        eye_wide(L_X - 1, 22)
        eye_wide(R_X, 22)

    # nose
    pts(cv, [(24, 27), (24, 28), (24, 29)], SKIN_SH)
    pts(cv, [(25, 29), (23, 29)], SKIN_SH)
    pts(cv, [(24, 26), (24, 27)], SKIN_HI)

    # mouth
    if expr == 'neutral':
        pts(cv, [(21, 32), (22, 32), (23, 32), (24, 32), (25, 32), (26, 32)], LIP)
        pts(cv, [(22, 32), (25, 32)], LIP_HI)
        pts(cv, [(22, 33), (23, 33), (24, 33), (25, 33)], LIP_DARK)
        pts(cv, [(21, 31), (26, 31)], mix(LIP, SKIN, 0.35))
    elif expr == 'blink':
        pts(cv, [(22, 32), (23, 32), (24, 32), (25, 32)], LIP)
        pts(cv, [(23, 33), (24, 33)], LIP_DARK)
    elif expr == 'happy':
        # open joyful smile
        pts(cv, [(20, 31), (21, 32), (22, 32), (23, 32), (24, 32), (25, 32), (26, 32), (27, 31)], LIP)
        pts(cv, [(21, 33), (22, 33), (23, 33), (24, 33), (25, 33), (26, 33)], TEETH)
        pts(cv, [(21, 33)], LIP_HI)
        pts(cv, [(22, 34), (23, 34), (24, 34), (25, 34)], MOUTH_IN)
        pts(cv, [(23, 34), (24, 34)], LIP_HI)
        pts(cv, [(19, 31), (28, 31)], mix(LIP, SKIN, 0.4))
    elif expr == 'sad':
        pts(cv, [(20, 33), (21, 32), (22, 32), (23, 32), (24, 32), (25, 32), (26, 32), (27, 33)], LIP)
        pts(cv, [(22, 33), (23, 33), (24, 33), (25, 33)], LIP_DARK)
        pts(cv, [(21, 31), (26, 31)], mix(LIP, SKIN, 0.5))
    elif expr == 'wow':
        cv.ellipse(24.0, 33.0, 1.9, 2.4, MOUTH_IN)
        pts(cv, [(22, 31), (23, 31), (24, 31), (25, 31)], LIP)
        pts(cv, [(22, 35), (23, 35), (24, 35), (25, 35)], LIP)
        pts(cv, [(21, 32), (21, 33), (26, 32), (26, 33)], LIP)
        pts(cv, [(25, 31)], LIP_HI)

    # ---- hair front: bangs + side locks ----
    # top cap
    cv.poly([(9, 22), (10, 14), (15, 9), (23, 7), (32, 9), (38, 15), (39, 22), (35, 22), (34, 17), (28, 15),
             (22, 16), (16, 16), (13, 20), (13, 24), (9, 24)], HAIR)
    # side-swept fringe (sweeps from her right to left across forehead)
    cv.poly([(12, 15), (18, 13), (27, 14), (34, 16), (36, 22), (33, 21), (29, 19), (24, 18), (19, 17),
             (15, 19), (13, 23)], HAIR)
    # strand tips
    cv.poly([(13, 23), (16, 18), (17, 21), (15, 25)], HAIR)
    cv.poly([(33, 21), (36, 23), (35, 26), (33, 24)], HAIR)
    # left & right face-framing locks
    cv.poly([(8, 22), (13, 22), (13, 32), (12, 40), (9, 43), (7, 39)], HAIR)
    cv.poly([(39, 22), (34, 22), (34, 32), (35, 40), (38, 43), (40, 39)], HAIR)
    cv.poly([(12, 30), (14, 30), (13, 37), (11, 39)], HAIR_LO)
    cv.poly([(35, 30), (37, 30), (39, 38), (36, 41)], HAIR_LO)

    # hair highlights (light from top-left)
    cv.line(12, 20, 15, 12, HAIR_HI)
    cv.line(15, 12, 20, 9, HAIR_HI)
    cv.line(20, 9, 25, 8, HAIR_HI)
    pts(cv, [(16, 11), (17, 10), (21, 8), (22, 8), (26, 8)], HAIR_HI2)
    cv.line(17, 15, 22, 14, HAIR_HI)
    cv.line(22, 14, 27, 15, HAIR_HI)
    cv.line(28, 15, 32, 17, HAIR_HI)
    pts(cv, [(10, 26), (10, 27), (10, 28), (11, 25)], HAIR_HI)
    pts(cv, [(37, 28), (37, 29), (38, 30)], HAIR_HI)
    # wine streak on her left side (viewer right)
    cv.line(37, 23, 38, 30, STREAK)
    cv.line(38, 30, 38, 37, STREAK)
    pts(cv, [(37, 24), (38, 26), (38, 31), (38, 33)], STREAK_HI)
    pts(cv, [(37, 23), (38, 28)], '#ff86ad')
    # a subtle streak on the other side too
    pts(cv, [(10, 30), (10, 33), (11, 36), (11, 38)], mix(STREAK, HAIR, 0.35))

    # earrings
    for ex in (9, 38):
        pts(cv, [(ex, 35), (ex, 36), (ex, 37)], GOLD_LO)
        pts(cv, [(ex, 37), (ex + (1 if ex < 20 else -1), 37)], GOLD)
        pts(cv, [(ex, 35)], GOLD_HI)
    # earring dangle
    pts(cv, [(9, 39), (38, 39)], GOLD)
    pts(cv, [(9, 40), (38, 40)], GOLD_LO)

    # ---- finishing: overall outline ----
    cv.outline(INK)
    return cv


def build_dealer_sheet():
    sheet = Canvas(DW * len(EXPRESSIONS), DH)
    for i, expr in enumerate(EXPRESSIONS):
        c = draw_dealer(expr)
        sheet.blit(c, i * DW, 0)
    return sheet


if __name__ == '__main__':
    import sys
    out = sys.argv[1] if len(sys.argv) > 1 else '/tmp/opencode/dealer_preview.png'
    sheet = build_dealer_sheet()
    prev = Canvas(sheet.w + 8, sheet.h + 8, '#14523a')
    prev.blit(sheet, 4, 4)
    prev.scaled(6).save(out)
    print(out)
