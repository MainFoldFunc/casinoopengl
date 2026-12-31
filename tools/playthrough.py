#!/usr/bin/env python3
"""Drive the real HOUSE EDGE window with XTest inputs and verify F12 shots.

This is an end-to-end live test of the actual GLFW window/event path (unlike
`./build/app --selftest`, which drives App::update() directly).  It starts the
game, forces the GLFW X11/XWayland backend (unsetting WAYLAND_DISPLAY for the
child), focuses the window, injects real key/mouse events via libXtst and saves
in-game F12 screenshots at every stage.  It verifies that each stage renders a
different frame and that the whole loop works:

    title -> opening story -> night -> movement -> help -> contact menu ->
    poker (house dealer deal) -> result -> escape -> walk to doors ->
    phone-call story -> day-after -> path -> path story -> venue night

and a second short run verifies that a mouse click on the title starts the story.

Requirements: Python 3 (ctypes only), libX11.so.6, libXtst.so.6, an X11 display
(or XWayland) reachable through $DISPLAY.  Exit code 0 = all stages verified.
"""
import argparse
import ctypes
import glob
import hashlib
import os
import shutil
import subprocess
import sys
import time

X11 = ctypes.CDLL("libX11.so.6")
XTST = ctypes.CDLL("libXtst.so.6")

c_void_p = ctypes.c_void_p
c_ulong = ctypes.c_ulong
c_uint = ctypes.c_uint
c_int = ctypes.c_int
c_char_p = ctypes.c_char_p
c_ubyte = ctypes.c_ubyte

X11.XOpenDisplay.restype = c_void_p
X11.XOpenDisplay.argtypes = [c_char_p]
X11.XCloseDisplay.argtypes = [c_void_p]
X11.XDefaultRootWindow.restype = c_ulong
X11.XDefaultRootWindow.argtypes = [c_void_p]
X11.XStringToKeysym.restype = c_ulong
X11.XStringToKeysym.argtypes = [c_char_p]
X11.XKeysymToKeycode.restype = c_ubyte
X11.XKeysymToKeycode.argtypes = [c_void_p, c_ulong]
X11.XSync.argtypes = [c_void_p, c_int]
X11.XSetInputFocus.argtypes = [c_void_p, c_ulong, c_int, c_ulong]
X11.XRaiseWindow.argtypes = [c_void_p, c_ulong]
X11.XFree.argtypes = [c_void_p]
X11.XInternAtom.restype = c_ulong
X11.XInternAtom.argtypes = [c_void_p, c_char_p, c_int]

XTST.XTestFakeKeyEvent.argtypes = [c_void_p, c_uint, c_int, c_ulong]
XTST.XTestFakeButtonEvent.argtypes = [c_void_p, c_uint, c_int, c_ulong]
XTST.XTestFakeMotionEvent.argtypes = [c_void_p, c_int, c_int, c_int, c_ulong]


class XWindowAttributes(ctypes.Structure):
    _fields_ = [
        ("x", c_int), ("y", c_int), ("width", c_int), ("height", c_int),
        ("border_width", c_int), ("depth", c_int), ("visual", c_void_p),
        ("root", c_ulong), ("class_", c_int), ("bit_gravity", c_int),
        ("win_gravity", c_int), ("backing_store", c_int), ("backing_planes", c_ulong),
        ("backing_pixel", c_ulong), ("save_under", c_int), ("colormap", c_ulong),
        ("map_installed", c_int), ("map_state", c_int), ("all_event_masks", ctypes.c_long),
        ("your_event_mask", ctypes.c_long), ("do_not_propagate_mask", ctypes.c_long),
        ("override_redirect", c_int), ("screen", c_void_p),
    ]


X11.XGetWindowAttributes.argtypes = [c_void_p, c_ulong, ctypes.POINTER(XWindowAttributes)]
X11.XQueryTree.argtypes = [c_void_p, c_ulong, ctypes.POINTER(c_ulong), ctypes.POINTER(c_ulong),
                           ctypes.POINTER(ctypes.POINTER(c_ulong)), ctypes.POINTER(c_uint)]
X11.XFetchName.argtypes = [c_void_p, c_ulong, ctypes.POINTER(c_char_p)]
X11.XGetWindowProperty.argtypes = [
    c_void_p, c_ulong, c_ulong, ctypes.c_long, ctypes.c_long, c_int, c_ulong,
    ctypes.POINTER(c_ulong), ctypes.POINTER(c_int), ctypes.POINTER(c_ulong),
    ctypes.POINTER(c_ulong), ctypes.POINTER(ctypes.POINTER(c_ubyte)),
]
X11.XTranslateCoordinates.restype = c_int
X11.XTranslateCoordinates.argtypes = [
    c_void_p, c_ulong, c_ulong, c_int, c_int,
    ctypes.POINTER(c_int), ctypes.POINTER(c_int), ctypes.POINTER(c_ulong),
]


def win_name(d, w):
    n = c_char_p()
    if X11.XFetchName(d, w, ctypes.byref(n)):
        if n.value:
            name = n.value.decode(errors="replace")
            X11.XFree(n)
            return name
    atom = X11.XInternAtom(d, b"_NET_WM_NAME", 0)
    utf8 = X11.XInternAtom(d, b"UTF8_STRING", 0)
    actual, fmt, nitems, after = c_ulong(), c_int(), c_ulong(), c_ulong()
    data = ctypes.POINTER(c_ubyte)()
    st = X11.XGetWindowProperty(d, w, atom, 0, 256, 0, utf8,
                                ctypes.byref(actual), ctypes.byref(fmt), ctypes.byref(nitems),
                                ctypes.byref(after), ctypes.byref(data))
    if st == 0 and nitems.value and data:
        s = bytes(data[i] for i in range(nitems.value)).decode(errors="replace")
        X11.XFree(data)
        return s
    return None


def find_windows(d, root=None, depth=0):
    if root is None:
        root = X11.XDefaultRootWindow(d)
    out = []
    rr, pr = c_ulong(), c_ulong()
    ch = ctypes.POINTER(c_ulong)()
    n = c_uint()
    if not X11.XQueryTree(d, root, ctypes.byref(rr), ctypes.byref(pr), ctypes.byref(ch), ctypes.byref(n)):
        return out
    for i in range(n.value):
        w = ch[i]
        name = win_name(d, w)
        attrs = XWindowAttributes()
        if X11.XGetWindowAttributes(d, w, ctypes.byref(attrs)):
            out.append((w, name, attrs.map_state))
        if depth < 2:
            out.extend(find_windows(d, w, depth + 1))
    if ch:
        X11.XFree(ch)
    return out


class Driver:
    def __init__(self, display=None):
        self.d = X11.XOpenDisplay(display.encode() if display else None)
        if not self.d:
            raise RuntimeError("cannot open X display (set DISPLAY)")
        self.root = X11.XDefaultRootWindow(self.d)

    def close(self):
        X11.XCloseDisplay(self.d)

    def find_game(self, title="HOUSE EDGE"):
        for w, name, ms in find_windows(self.d):
            if name == title and ms == 2:
                return w
        return None

    def root_geometry(self, w):
        attrs = XWindowAttributes()
        X11.XGetWindowAttributes(self.d, w, ctypes.byref(attrs))
        rx, ry, child = c_int(), c_int(), c_ulong()
        X11.XTranslateCoordinates(self.d, w, self.root, 0, 0,
                                  ctypes.byref(rx), ctypes.byref(ry), ctypes.byref(child))
        return rx.value, ry.value, attrs.width, attrs.height

    def focus(self, w):
        X11.XRaiseWindow(self.d, w)
        X11.XSetInputFocus(self.d, w, 1, 0)
        X11.XSync(self.d, 0)
        time.sleep(0.05)

    def move(self, x, y):
        XTST.XTestFakeMotionEvent(self.d, -1, int(x), int(y), 0)
        X11.XSync(self.d, 0)

    def button(self, down=True, btn=1):
        XTST.XTestFakeButtonEvent(self.d, btn, 1 if down else 0, 0)
        X11.XSync(self.d, 0)

    def click(self, x, y, hold=0.05, after=0.1):
        self.move(x, y)
        time.sleep(0.03)
        self.button(True)
        time.sleep(hold)
        self.button(False)
        time.sleep(after)

    def keycode(self, name):
        ks = X11.XStringToKeysym(name.encode())
        kc = X11.XKeysymToKeycode(self.d, ks)
        if not kc:
            raise RuntimeError(f"no keycode for {name!r}")
        return kc

    def key_down(self, name):
        XTST.XTestFakeKeyEvent(self.d, self.keycode(name), 1, 0)
        X11.XSync(self.d, 0)

    def key_up(self, name):
        XTST.XTestFakeKeyEvent(self.d, self.keycode(name), 0, 0)
        X11.XSync(self.d, 0)

    def tap(self, name, hold=0.06, after=0.12):
        self.key_down(name)
        time.sleep(hold)
        self.key_up(name)
        time.sleep(after)

    def hold(self, name, dur, after=0.05):
        self.key_down(name)
        time.sleep(dur)
        self.key_up(name)
        time.sleep(after)


class LiveTest:
    def __init__(self, root, binary, outbase, seconds):
        self.root = root
        self.binary = binary
        self.outbase = outbase
        self.seconds = seconds

    def launch(self, shotdir):
        shutil.rmtree(shotdir, ignore_errors=True)
        os.makedirs(shotdir, exist_ok=True)
        env = dict(os.environ)
        env.setdefault("DISPLAY", ":0")
        # Force GLFW onto X11/XWayland so XTest events reach the game window
        # even when the session itself is Wayland/Hyprland.
        env.pop("WAYLAND_DISPLAY", None)
        return subprocess.Popen(
            [self.binary, "--nosave", "--fresh", "--mute", "--seed", "4242",
             "--shotdir", shotdir, "--seconds", str(self.seconds)],
            cwd=self.root, env=env, stdin=subprocess.DEVNULL,
            stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
        )

    @staticmethod
    def wait_for_window(drv, timeout=10.0):
        t0 = time.time()
        while time.time() - t0 < timeout:
            w = drv.find_game()
            if w:
                return w
            time.sleep(0.1)
        raise RuntimeError("game window 'HOUSE EDGE' did not appear")

    @staticmethod
    def wait_for_shot(path, timeout=3.0):
        t0 = time.time()
        while time.time() - t0 < timeout:
            if os.path.exists(path) and os.path.getsize(path) > 1000:
                return True
            time.sleep(0.05)
        return False

    def shot(self, drv, shotdir, idx, after=0.25):
        drv.tap("F12", after=after)
        path = os.path.join(shotdir, f"shot_{idx:04d}.png")
        if not self.wait_for_shot(path):
            raise RuntimeError(f"missing screenshot {path}")
        return path

    @staticmethod
    def digest(path):
        return hashlib.sha256(open(path, "rb").read()).hexdigest()

    def finish(self, proc, drv, label):
        out, err = "", ""
        try:
            drv.close()
            proc.terminate()
            try:
                out, err = proc.communicate(timeout=5)
            except subprocess.TimeoutExpired:
                proc.kill()
                out, err = proc.communicate()
        finally:
            if out.strip():
                print(f"[{label}] stdout: {out.strip()}")
            if err.strip():
                print(f"[{label}] stderr: {err.strip()}")
        return err.strip()

    def scenario_full(self):
        shotdir = os.path.join(self.outbase, "full")
        label = "live-full"
        proc = self.launch(shotdir)
        drv = Driver()
        checks = []
        try:
            w = self.wait_for_window(drv)
            x, y, ww, hh = drv.root_geometry(w)
            print(f"[{label}] window {w} at {x},{y} {ww}x{hh}")
            drv.focus(w)
            time.sleep(1.1)  # let the boot fade finish

            names = ["title", "story", "night", "moved", "help", "interact", "mini",
                     "poker_result", "escape", "call", "dayafter", "dayafter_path",
                     "path_story", "night2"]
            paths = []
            n = 0

            def snap(name):
                nonlocal n
                p = self.shot(drv, shotdir, n)
                paths.append(p)
                n += 1
                return p

            snap("title")
            drv.tap("Return")
            time.sleep(0.35)
            snap("story")
            drv.tap("Escape")
            time.sleep(0.25)
            snap("night")

            drv.hold("d", 0.35)
            snap("moved")
            drv.hold("a", 0.35)

            drv.tap("F1")
            snap("help")
            drv.tap("Escape")
            time.sleep(0.1)

            drv.tap("e")
            snap("interact")
            drv.tap("2")  # start poker from the contact menu
            time.sleep(0.15)
            for key in ("1", "2", "1", "2", "b", "3"):  # hole cards + burn + flop
                drv.tap(key, hold=0.05, after=0.10)
            snap("mini")
            for key in ("b", "3", "b", "3"):  # burn/turn, burn/river
                drv.tap(key, hold=0.05, after=0.10)
            time.sleep(0.15)
            snap("poker_result")
            drv.tap("Return")
            time.sleep(0.15)
            drv.tap("x")
            time.sleep(0.15)
            snap("escape")

            drv.hold("d", 4.6)
            drv.hold("s", 1.0, after=0.25)
            snap("call")
            drv.tap("Escape")
            time.sleep(0.2)
            snap("dayafter")
            drv.tap("1")
            time.sleep(0.15)
            snap("dayafter_path")
            drv.tap("Return")
            time.sleep(0.35)
            snap("path_story")
            drv.tap("Escape")
            time.sleep(0.25)
            snap("night2")
            drv.tap("m")
            time.sleep(0.1)

            hashes = [self.digest(p) for p in paths]
            for name, path, h in zip(names, paths, hashes):
                print(f"[{label}] {name:14s} {os.path.basename(path)} sha={h[:10]}")
            adjacent_pairs = [
                ("title", "story"), ("story", "night"), ("night", "moved"),
                ("moved", "help"), ("help", "interact"), ("interact", "mini"),
                ("mini", "poker_result"), ("poker_result", "escape"),
                ("escape", "call"), ("call", "dayafter"),
                ("dayafter", "dayafter_path"), ("dayafter_path", "path_story"),
                ("path_story", "night2"),
            ]
            names_hashes = dict(zip(names, hashes))
            for a, b in adjacent_pairs:
                checks.append((f"{a} != {b}", names_hashes[a] != names_hashes[b]))
        finally:
            err = self.finish(proc, drv, label)
        if err:
            checks.append(("no stderr warnings/errors", False))
        else:
            checks.append(("no stderr warnings/errors", True))
        return shotdir, checks

    def scenario_mouse(self):
        shotdir = os.path.join(self.outbase, "mouse")
        label = "live-mouse"
        proc = self.launch(shotdir)
        drv = Driver()
        checks = []
        try:
            w = self.wait_for_window(drv)
            x, y, ww, hh = drv.root_geometry(w)
            print(f"[{label}] window {w} at {x},{y} {ww}x{hh}")
            drv.focus(w)
            time.sleep(1.1)
            p0 = self.shot(drv, shotdir, 0)
            drv.click(x + ww // 2, y + hh // 2, after=0.35)
            p1 = self.shot(drv, shotdir, 1)
            checks.append(("mouse click starts opening story (frame changes)",
                           self.digest(p0) != self.digest(p1)))
        finally:
            err = self.finish(proc, drv, label)
        if err:
            checks.append(("no stderr warnings/errors", False))
        else:
            checks.append(("no stderr warnings/errors", True))
        return shotdir, checks


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--binary", default=None, help="path to build/app")
    ap.add_argument("--out", default=None, help="output directory for screenshots")
    ap.add_argument("--seconds", type=int, default=35, help="auto-quit safety timeout")
    args = ap.parse_args()

    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    binary = args.binary or os.path.join(root, "build", "app")
    if not os.path.exists(binary):
        print(f"error: binary not found: {binary} (run make first)", file=sys.stderr)
        return 2
    out = args.out or os.path.join(root, "build", "live")
    os.makedirs(out, exist_ok=True)

    test = LiveTest(root, binary, out, args.seconds)
    failures = 0
    total = 0
    for fn in (test.scenario_full, test.scenario_mouse):
        try:
            shotdir, checks = fn()
            print(f"[playthrough] screenshots: {shotdir}")
            for desc, ok in checks:
                total += 1
                if ok:
                    print(f"[playthrough] ok:   {desc}")
                else:
                    failures += 1
                    print(f"[playthrough] FAIL: {desc}", file=sys.stderr)
        except Exception as e:
            failures += 1
            total += 1
            print(f"[playthrough] FAIL: {fn.__name__}: {e}", file=sys.stderr)
    print(f"[playthrough] {total} checks, {failures} failures")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
