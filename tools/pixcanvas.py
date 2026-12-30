"""Tiny dependency-free RGBA pixel canvas + PNG writer (Python stdlib only)."""
import math
import struct
import zlib

BAYER4 = [
    [0, 8, 2, 10],
    [12, 4, 14, 6],
    [3, 11, 1, 9],
    [15, 7, 13, 5],
]


def col(c, a=255):
    """Accept '#rrggbb', 'rrggbb', (r,g,b) or (r,g,b,a) -> (r,g,b,a)."""
    if isinstance(c, str):
        c = c.lstrip('#')
        if len(c) == 6:
            return (int(c[0:2], 16), int(c[2:4], 16), int(c[4:6], 16), a)
        if len(c) == 8:
            return (int(c[0:2], 16), int(c[2:4], 16), int(c[4:6], 16), int(c[6:8], 16))
        raise ValueError(c)
    if len(c) == 3:
        return (c[0], c[1], c[2], a)
    return (c[0], c[1], c[2], c[3] if len(c) < 4 else c[3])


def mix(c0, c1, t):
    c0 = col(c0)
    c1 = col(c1)
    return (
        int(round(c0[0] + (c1[0] - c0[0]) * t)),
        int(round(c0[1] + (c1[1] - c0[1]) * t)),
        int(round(c0[2] + (c1[2] - c0[2]) * t)),
        int(round(c0[3] + (c1[3] - c0[3]) * t)),
    )


def mul(c, f):
    c = col(c)
    r = max(0, min(255, int(round(c[0] * f))))
    g = max(0, min(255, int(round(c[1] * f))))
    b = max(0, min(255, int(round(c[2] * f))))
    return (r, g, b, c[3])


def with_alpha(c, a):
    c = col(c)
    return (c[0], c[1], c[2], max(0, min(255, int(a))))


def dither_v_stops(cv, x, y, w, h, stops):
    """Vertical gradient through multiple stops [(t, color), ...] with 4x4 Bayer dithering."""
    stops = sorted(((t, col(c)) for t, c in stops), key=lambda s: s[0])
    for yy in range(h):
        t = yy / max(1, h - 1)
        # locate segment
        a = stops[0]
        b = stops[-1]
        for i in range(len(stops) - 1):
            if stops[i][0] <= t <= stops[i + 1][0]:
                a, b = stops[i], stops[i + 1]
                break
        span = max(1e-6, b[0] - a[0])
        lt = min(1.0, max(0.0, (t - a[0]) / span))
        for xx in range(w):
            th = (BAYER4[yy & 3][xx & 3] + 0.5) / 16.0
            cc = b[1] if lt > th else a[1]
            cv.set(x + xx, y + yy, cc)


class Canvas:
    def __init__(self, w, h, fill=None):
        self.w = w
        self.h = h
        self.px = bytearray(w * h * 4)
        if fill is not None:
            self.rect(0, 0, w, h, col(fill))

    # ---- low level -------------------------------------------------------
    def inside(self, x, y):
        return 0 <= x < self.w and 0 <= y < self.h

    def get(self, x, y):
        if not self.inside(x, y):
            return (0, 0, 0, 0)
        i = (y * self.w + x) * 4
        p = self.px
        return (p[i], p[i + 1], p[i + 2], p[i + 3])

    def set(self, x, y, c):
        """Opaque overwrite (ignores alpha of existing pixel)."""
        if not self.inside(x, y):
            return
        c = col(c)
        i = (y * self.w + x) * 4
        p = self.px
        p[i] = c[0]
        p[i + 1] = c[1]
        p[i + 2] = c[2]
        p[i + 3] = c[3]

    def blend(self, x, y, c):
        """Alpha-composite c over the existing pixel."""
        if not self.inside(x, y):
            return
        c = col(c)
        a = c[3]
        if a <= 0:
            return
        i = (y * self.w + x) * 4
        p = self.px
        if a >= 255:
            p[i] = c[0]
            p[i + 1] = c[1]
            p[i + 2] = c[2]
            p[i + 3] = 255
            return
        ia = 255 - a
        da = p[i + 3]
        # composite over Straight alpha
        oa = a + (da * ia) // 255
        if oa == 0:
            return
        p[i] = (c[0] * a + p[i] * da * ia // 255) // oa
        p[i + 1] = (c[1] * a + p[i + 1] * da * ia // 255) // oa
        p[i + 2] = (c[2] * a + p[i + 2] * da * ia // 255) // oa
        p[i + 3] = oa

    def add(self, x, y, c, k=1.0):
        """Additive light (for glows)."""
        if not self.inside(x, y):
            return
        c = col(c)
        i = (y * self.w + x) * 4
        p = self.px
        p[i] = min(255, int(p[i] + c[0] * k))
        p[i + 1] = min(255, int(p[i + 1] + c[1] * k))
        p[i + 2] = min(255, int(p[i + 2] + c[2] * k))

    def clear(self, x, y, w, h):
        """Set region fully transparent."""
        for yy in range(max(0, y), min(self.h, y + h)):
            for xx in range(max(0, x), min(self.w, x + w)):
                i = (yy * self.w + xx) * 4
                self.px[i:i + 4] = b'\x00\x00\x00\x00'

    # ---- primitives ------------------------------------------------------
    def rect(self, x, y, w, h, c):
        c = col(c)
        x0 = max(0, int(math.floor(x)))
        y0 = max(0, int(math.floor(y)))
        x1 = min(self.w, int(math.ceil(x + w)))
        y1 = min(self.h, int(math.ceil(y + h)))
        if c[3] == 0:
            return
        for yy in range(y0, y1):
            for xx in range(x0, x1):
                self.blend(xx, yy, c)

    def frame(self, x, y, w, h, c, t=1):
        c = col(c)
        self.rect(x, y, w, t, c)
        self.rect(x, y + h - t, w, t, c)
        self.rect(x, y + t, t, h - 2 * t, c)
        self.rect(x + w - t, y + t, t, h - 2 * t, c)

    def hline(self, x0, x1, y, c):
        if x1 < x0:
            x0, x1 = x1, x0
        self.rect(x0, y, x1 - x0 + 1, 1, c)

    def vline(self, x, y0, y1, c):
        if y1 < y0:
            y0, y1 = y1, y0
        self.rect(x, y0, 1, y1 - y0 + 1, c)

    def line(self, x0, y0, x1, y1, c):
        x0, y0, x1, y1 = int(x0), int(y0), int(x1), int(y1)
        dx = abs(x1 - x0)
        dy = -abs(y1 - y0)
        sx = 1 if x0 < x1 else -1
        sy = 1 if y0 < y1 else -1
        err = dx + dy
        while True:
            self.blend(x0, y0, c)
            if x0 == x1 and y0 == y1:
                break
            e2 = 2 * err
            if e2 >= dy:
                err += dy
                x0 += sx
            if e2 <= dx:
                err += dx
                y0 += sy

    def ellipse(self, cx, cy, rx, ry, c, fill=True, width=1):
        c = col(c)
        if rx <= 0 or ry <= 0:
            return
        for yy in range(int(math.floor(cy - ry - 1)), int(math.ceil(cy + ry + 1))):
            for xx in range(int(math.floor(cx - rx - 1)), int(math.ceil(cx + rx + 1))):
                nx = (xx + 0.5 - cx) / rx
                ny = (yy + 0.5 - cy) / ry
                d = nx * nx + ny * ny
                if fill:
                    if d <= 1.0:
                        self.blend(xx, yy, c)
                else:
                    # ring: inside outer ellipse and outside inner ellipse
                    irx = max(0.01, rx - width)
                    iry = max(0.01, ry - width)
                    d2 = ((xx + 0.5 - cx) / irx) ** 2 + ((yy + 0.5 - cy) / iry) ** 2
                    if d <= 1.0 and d2 >= 1.0:
                        self.blend(xx, yy, c)

    def circle(self, cx, cy, r, c, fill=True, width=1):
        self.ellipse(cx, cy, r, r, c, fill, width)

    def poly(self, pts, c):
        c = col(c)
        ys = [p[1] for p in pts]
        y_min = max(0, int(math.floor(min(ys))))
        y_max = min(self.h - 1, int(math.ceil(max(ys))))
        n = len(pts)
        for y in range(y_min, y_max + 1):
            yc = y + 0.5
            xs = []
            for i in range(n):
                x0, y0 = pts[i]
                x1, y1 = pts[(i + 1) % n]
                if (y0 <= yc < y1) or (y1 <= yc < y0):
                    t = (yc - y0) / (y1 - y0)
                    xs.append(x0 + t * (x1 - x0))
            xs.sort()
            for i in range(0, len(xs) - 1, 2):
                xa = int(math.ceil(xs[i] - 0.5))
                xb = int(math.floor(xs[i + 1] - 0.5))
                for x in range(xa, xb + 1):
                    self.blend(x, y, c)

    def round_rect(self, x, y, w, h, r, c):
        """Filled rectangle with pixel-rounded corners."""
        c = col(c)
        for yy in range(h):
            for xx in range(w):
                if xx == 0 or yy == 0 or xx == w - 1 or yy == h - 1:
                    # corner cut-outs
                    if (xx < r and yy < r and (r - 1 - xx) + (r - 1 - yy) >= r + (1 if r > 2 else 0)) or \
                       (xx >= w - r and yy < r and (xx - (w - r)) + (r - 1 - yy) >= r + (1 if r > 2 else 0)) or \
                       (xx < r and yy >= h - r and (r - 1 - xx) + (yy - (h - r)) >= r + (1 if r > 2 else 0)) or \
                       (xx >= w - r and yy >= h - r and (xx - (w - r)) + (yy - (h - r)) >= r + (1 if r > 2 else 0)):
                        continue
                self.blend(x + xx, y + yy, c)

    # ---- compositing -----------------------------------------------------
    def blit(self, src, dx, dy, opacity=1.0):
        for sy in range(src.h):
            ty = dy + sy
            if ty < 0 or ty >= self.h:
                continue
            for sx in range(src.w):
                tx = dx + sx
                if tx < 0 or tx >= self.w:
                    continue
                p = src.get(sx, sy)
                if p[3] == 0:
                    continue
                if opacity < 1.0:
                    p = (p[0], p[1], p[2], int(p[3] * opacity))
                self.blend(tx, ty, p)

    def blit_region(self, src, sx, sy, sw, sh, dx, dy, opacity=1.0):
        for yy in range(sh):
            for xx in range(sw):
                p = src.get(sx + xx, sy + yy)
                if p[3] == 0:
                    continue
                if opacity < 1.0:
                    p = (p[0], p[1], p[2], int(p[3] * opacity))
                self.blend(dx + xx, dy + yy, p)

    def copy(self):
        c = Canvas(self.w, self.h)
        c.px[:] = self.px
        return c

    def scaled(self, n):
        c = Canvas(self.w * n, self.h * n)
        for y in range(self.h):
            for x in range(self.w):
                p = self.get(x, y)
                if p[3] == 0:
                    continue
                for yy in range(n):
                    for xx in range(n):
                        c.set(x * n + xx, y * n + yy, p)
        return c

    # ---- effects ---------------------------------------------------------
    def dim(self, x, y, w, h, k):
        """Multiply region by k (k<1 darkens, k>1 brightens) preserving alpha."""
        for yy in range(max(0, y), min(self.h, y + h)):
            for xx in range(max(0, x), min(self.w, x + w)):
                i = (yy * self.w + xx) * 4
                p = self.px
                p[i] = min(255, int(p[i] * k))
                p[i + 1] = min(255, int(p[i + 1] * k))
                p[i + 2] = min(255, int(p[i + 2] * k))

    def dither_v(self, x, y, w, h, c0, c1):
        """Vertical dithered gradient c0 (top) -> c1 (bottom)."""
        c0 = col(c0)
        c1 = col(c1)
        for yy in range(h):
            t = yy / max(1, h - 1)
            for xx in range(w):
                th = (BAYER4[yy & 3][xx & 3] + 0.5) / 16.0
                cc = c0 if t > th else c1
                self.set(x + xx, y + yy, cc)

    def dither_h(self, x, y, w, h, c0, c1):
        c0 = col(c0)
        c1 = col(c1)
        for yy in range(h):
            for xx in range(w):
                t = xx / max(1, w - 1)
                th = (BAYER4[yy & 3][xx & 3] + 0.5) / 16.0
                cc = c0 if t > th else c1
                self.set(x + xx, y + yy, cc)

    def glow(self, cx, cy, r, c, k=0.5):
        """Soft additive radial glow approximated with dithered rings."""
        c = col(c)
        for yy in range(int(cy - r), int(cy + r) + 1):
            for xx in range(int(cx - r), int(cx + r) + 1):
                dx = xx - cx
                dy = yy - cy
                d = math.sqrt(dx * dx + dy * dy) / r
                if d >= 1.0:
                    continue
                f = (1.0 - d)
                f = f * f * k
                self.add(xx, yy, c, f)

    def outline(self, c, diagonal=False):
        """Add a 1px outline around opaque pixels (in place)."""
        c = col(c)
        src = self.copy()
        offs = [(-1, 0), (1, 0), (0, -1), (0, 1)]
        if diagonal:
            offs += [(-1, -1), (1, -1), (-1, 1), (1, 1)]
        for y in range(self.h):
            for x in range(self.w):
                if src.get(x, y)[3] != 0:
                    continue
                for ox, oy in offs:
                    if src.get(x + ox, y + oy)[3] > 128:
                        self.set(x, y, c)
                        break

    def shadow(self, dx, dy, c=(0, 0, 0, 110)):
        """Return a copy with an offset silhouette shadow underneath."""
        out = Canvas(self.w, self.h)
        sil = Canvas(self.w, self.h)
        for y in range(self.h):
            for x in range(self.w):
                if self.get(x, y)[3] > 40:
                    sil.set(x, y, col(c))
        out.blit(sil, dx, dy)
        out.blit(self, 0, 0)
        return out

    def paste(self, src, x, y):
        self.blit(src, x, y)

    # ---- io --------------------------------------------------------------
    def save(self, path):
        write_png(path, self.w, self.h, bytes(self.px))


def write_png(path, w, h, rgba):
    """Write RGBA8 byte buffer to PNG using zlib (no external deps)."""
    def chunk(tag, data):
        return struct.pack('>I', len(data)) + tag + data + struct.pack('>I', zlib.crc32(tag + data) & 0xffffffff)

    raw = bytearray()
    stride = w * 4
    for y in range(h):
        raw.append(0)
        raw += rgba[y * stride:(y + 1) * stride]
    sig = b'\x89PNG\r\n\x1a\n'
    ihdr = struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0)
    out = sig + chunk(b'IHDR', ihdr) + chunk(b'IDAT', zlib.compress(bytes(raw), 9)) + chunk(b'IEND', b'')
    with open(path, 'wb') as f:
        f.write(out)
