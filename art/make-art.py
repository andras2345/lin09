#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Draw every Lin09 picture: logo, icons, wallpaper, boot screen, installer images.

Usage: make-art.py OUTDIR
Needs rsvg-convert, numpy and Pillow. All artwork is original.
"""
import math, os, subprocess, sys
import numpy as np
from PIL import Image

OUT = sys.argv[1]
LEAF = "M0-6C-6-26 6-44 30-42 34-22 22-6 0-6z"
SHINE = "M2-12C0-26 10-38 27-39 16-34 8-24 2-12z"
FULL = {"blue": ("#8fd8ff", "#2a86e6", "#0d47a8"), "green": ("#c8f79a", "#4fc23a", "#1f8a2a"), "orange": ("#ffe08a", "#f7b54e", "#f08a12")}
LIGHT = {"blue": ("#e4f7ff", "#b9e3ff", "#8fd0ff"), "green": ("#e6ffc4", "#b3f090", "#7fe05a"), "orange": ("#fff3c2", "#ffd47e", "#ffb53a")}
# "Lin" (light) and "09" (semibold), 100 units high, set in Inter (OFL) and stored as outlines
LIN = "M9.62 0H51.17V-6.2H16.6V-72.75H9.62ZM64.79 0H71.44V-54.59H64.79ZM68.12 -64.7C70.8 -64.7 73 -66.75 73 -69.34C73 -71.92 70.8 -73.97 68.12 -73.97C65.48 -73.97 63.28 -71.92 63.28 -69.34C63.28 -66.75 65.48 -64.7 68.12 -64.7ZM94.78 -34.03C94.78 -43.41 101.22 -49.27 109.86 -49.27C118.26 -49.27 123.68 -43.75 123.68 -34.81V0H130.27V-35.3C130.27 -48.24 122.71 -55.32 111.62 -55.32C104.15 -55.32 97.9 -52.1 94.58 -44.53L94.53 -54.59H88.13V0H94.78Z"
NINE = "M171.63 0.98C189.31 0.98 199.56 -12.7 199.56 -36.33C199.56 -59.86 189.21 -73.73 171.63 -73.73C154 -73.73 143.65 -59.91 143.65 -36.33C143.65 -12.7 153.96 0.98 171.63 0.98ZM171.63 -9.96C162.06 -9.96 156.79 -19.53 156.79 -36.33C156.79 -53.12 162.11 -62.84 171.63 -62.84C181.1 -62.84 186.43 -53.17 186.43 -36.33C186.43 -19.53 181.1 -9.96 171.63 -9.96ZM235.11 1.03C252.49 1.03 263.53 -13.57 263.53 -38.53C263.53 -65.19 249.71 -73.68 235.94 -73.78C220.17 -73.97 209.62 -63.09 209.62 -48.73C209.62 -35.01 219.43 -25.05 232.23 -25.05C240.09 -25.05 246.88 -28.91 250.39 -35.11H250.88C250.88 -19.58 245.17 -10.25 235.11 -10.25C228.71 -10.25 224.46 -14.06 223.19 -19.68H210.3C211.87 -7.76 221.44 1.03 235.11 1.03ZM235.69 -35.06C227.98 -35.06 222.31 -41.16 222.31 -49.02C222.31 -56.93 228.17 -63.13 235.89 -63.13C243.7 -63.13 249.46 -56.64 249.46 -49.17C249.46 -41.55 243.46 -35.06 235.69 -35.06Z"
WORD_W = 268.55


def path(*p):
    f = os.path.join(OUT, *p)
    os.makedirs(os.path.dirname(f), exist_ok=True)
    return f


def leaves(colors=FULL, centre=4.5, only=None):
    """The logo mark as SVG content for a 100x100 box."""
    s = "<defs>"
    for n, c in colors.items():
        s += f'<linearGradient id="{n}" x1="0" y1="0" x2="0" y2="1">' + "".join(
            f'<stop offset="{o}" stop-color="{v}"/>' for o, v in zip((0, .5, 1), c)) + "</linearGradient>"
    s += '</defs><g transform="translate(50 52)">'
    for i, n in enumerate(colors):
        if only and n != only:
            continue
        s += (f'<g transform="rotate({i * 120})"><path d="{LEAF}" fill="url(#{n})"/>'
              f'<path d="{SHINE}" fill="#fff" opacity=".5"/></g>')
    if centre:
        s += f'<circle r="{centre}" fill="#fff"/>'
    return s + "</g>"


# the box that holds the whole mark, centred by its outline
BOX, BOX_X, BOX_Y = 92, -5.7, 8.5
MARK = f"{BOX_X} {BOX_Y} {BOX} {BOX}"


def mark_at(x, y, size, colors=FULL):
    return f'<g transform="translate({x} {y}) scale({size / BOX}) translate({-BOX_X} {-BOX_Y})">{leaves(colors)}</g>'


def svg(content, box="0 0 100 100", w=None, h=None):
    size = f' width="{w}" height="{h}"' if w else ""
    return f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="{box}"{size}>{content}</svg>\n'


def save_svg(content, *p):
    f = path(*p)
    open(f, "w").write(content)
    return f


def render(content, w, h, *p):
    f = path(*p)
    subprocess.run(["rsvg-convert", "-w", str(w), "-h", str(h), "-o", f, "/dev/stdin"], input=content.encode(), check=True)
    return f


def word(fill, y=100):
    return f'<g fill="{fill}" transform="translate(0 {y})"><path d="{LIN}"/><path d="{NINE}"/></g>'


def lockup(fill, colors=FULL):
    """Mark and name side by side, 400x100."""
    return svg(mark_at(0, 0, 100, colors) +
               f'<g transform="translate(118 86) scale(1.02)"><path d="{LIN}" fill="{fill}"/><path d="{NINE}" fill="{fill}"/></g>', "0 0 400 100")


# ---------------------------------------------------------------- icons
def icons():
    mark = svg(leaves(), MARK, 100, 100)
    save_svg(mark, "logo", "lin09-logo.svg")
    save_svg(lockup("#1b2a44"), "logo", "lin09-wordmark.svg")
    save_svg(lockup("#ffffff"), "logo", "lin09-wordmark-white.svg")
    for s in (16, 22, 24, 32, 36, 48, 64, 96, 128, 256):
        render(mark, s, s, "icons", f"{s}x{s}", "lin09-logo-icon.png")
    render(mark, 252, 252, "pixmaps", "system-logo.png")
    render(mark, 256, 256, "pixmaps", "favicon.png")
    render(lockup("#ffffff"), 480, 120, "pixmaps", "wordmark-white.png")
    render(lockup("#1b2a44"), 480, 120, "pixmaps", "wordmark.png")
    render(lockup("#1b2a44"), 160, 40, "pixmaps", "wordmark-small.png")

    # the installer icon: a drive with the mark in front of it
    drive = ('<defs><linearGradient id="m" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#f6f9fc"/><stop offset=".5" stop-color="#cfd8e3"/>'
             '<stop offset="1" stop-color="#9aa8b8"/></linearGradient><linearGradient id="f" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#7d8b9c"/>'
             '<stop offset="1" stop-color="#46525f"/></linearGradient></defs>'
             '<ellipse cx="50" cy="91" rx="42" ry="4" fill="#000" opacity=".18"/>'
             '<path d="M18 56h64l12 18v12a4 4 0 0 1-4 4H10a4 4 0 0 1-4-4V74z" fill="url(#m)" stroke="#5f6d7c" stroke-width="1.2"/>'
             '<path d="M6 74h88v12a4 4 0 0 1-4 4H10a4 4 0 0 1-4-4z" fill="url(#f)"/><path d="M7 75h86v2H7z" fill="#fff" opacity=".35"/>'
             '<circle cx="84" cy="83" r="2.6" fill="#8dff6a"/><path d="M14 81h34v4H14z" fill="#2c3640"/>')
    save_svg(svg(drive + mark_at(20, 0, 62), "0 0 100 100", 100, 100), "logo", "lin09-installer.svg")


# ---------------------------------------------------------------- wallpaper
def hexrgb(h):
    return np.array([int(h[i:i + 2], 16) for i in (1, 3, 5)], float) / 255


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def wallpaper(w, h, *p, dither=True):
    """Blue sky light falling to a sea-green glow, with soft light beams."""
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    u, v = x / w, y / h
    ang = math.radians(160)
    dx, dy = math.sin(ang), -math.cos(ang)
    ln = abs(w * dx) + abs(h * dy)
    t = ((x - w / 2) * dx + (y - h / 2) * dy) / ln + .5
    a, b, c = hexrgb("#1f7ad6"), hexrgb("#0b3f96"), hexrgb("#0a2f78")
    k1 = np.clip(t / .55, 0, 1)[..., None]
    k2 = np.clip((t - .55) / .45, 0, 1)[..., None]
    img = (a * (1 - k1) + b * k1) * (1 - k2) + c * k2

    def glow(col, cx, cy, rx, ry, power):
        nonlocal img
        d = np.sqrt(((u - cx) / rx) ** 2 + ((v - cy) / ry) ** 2)
        al = (1 - smooth(0, 1, d))[..., None] * power
        img = img * (1 - al) + hexrgb(col) * al

    glow("#49a8f0", .16, -.05, .42, .50, .95)
    glow("#17a58a", .80, 1.05, .50, .42, 1.0)
    glow("#5fe0b8", .84, 1.12, .24, .26, .55)

    def beam(cx, cy, deg, width, power, tint, reach):
        """A soft ray leaving (cx, cy) at an angle, fading with distance."""
        nonlocal img
        ax, ay = (x - cx * w) / h, (y - cy * h) / h
        th = np.degrees(np.arctan2(ay, ax))
        d = (th - deg + 180) % 360 - 180
        r = np.sqrt(ax * ax + ay * ay)
        al = np.exp(-(d / width) ** 2) * np.exp(-(r / reach) ** 2) * smooth(.02, .5, r) * power
        img = img + al[..., None] * hexrgb(tint)

    beam(.30, 1.20, -112, 4.6, .26, "#2f86d8", 1.35)
    beam(.30, 1.20, -84, 6.0, .20, "#2f86d8", 1.35)
    beam(.30, 1.20, -61, 3.4, .20, "#2aa6c8", 1.5)
    beam(.86, -.22, 128, 5.4, .24, "#3a92e4", 1.5)
    beam(.86, -.22, 98, 3.6, .18, "#2ab4b4", 1.4)
    beam(.86, -.22, 150, 3.2, .16, "#3a92e4", 1.6)

    img = img * 255
    if dither:                                             # so the slow gradients do not band
        rng = np.random.default_rng(9)
        img = img + (rng.random((h, w, 1)) - rng.random((h, w, 1))) * .9
    Image.fromarray(np.clip(np.rint(img), 0, 255).astype(np.uint8)).save(path(*p), quality=95, subsampling=0)


# ---------------------------------------------------------------- boot screen
def radial(size, fn):
    c = (size - 1) / 2
    y, x = np.mgrid[0:size, 0:size]
    return fn(np.sqrt((x - c) ** 2 + (y - c) ** 2) / (size / 2))


def rgba(rgb, alpha, *p):
    a = np.dstack([np.clip(rgb, 0, 1) * 255, np.clip(alpha, 0, 1) * 255])
    Image.fromarray(np.rint(a).astype(np.uint8), "RGBA").save(path(*p))


def boot():
    """Two sizes: for monitors with 1080 lines, and twice as large. The script scales the large ones for all other sizes."""
    for name, k in (("small", 1), ("large", 2)):
        unit = .56 * k
        px = lambda n: int(round(n * unit / 2)) * 2
        for col, hexv in (("blue", "#3aa0ff"), ("green", "#5fdc3e"), ("orange", "#ffa42a")):
            n = px(230)
            core = radial(n, lambda d: np.exp(-(d / .13) ** 2))
            halo = radial(n, lambda d: (np.exp(-(d / .30) ** 2) * .75 + np.exp(-(d / .55) ** 2) * .30) * (1 - smooth(.75, 1, d)))
            rgb = hexrgb(hexv)[None, None] * (1 - core[..., None]) + core[..., None]
            rgba(rgb, core + halo * (1 - core), "plymouth", name, f"orb-{col}.png")
        n = px(780)
        g = radial(n, lambda d: (np.exp(-(d / .34) ** 2) * .55 + np.exp(-(d / .6) ** 2) * .18) * (1 - smooth(.7, 1, d)))
        rgba(np.broadcast_to(hexrgb("#9fd4ff"), (n, n, 3)), g, "plymouth", name, "glow.png")
        n = px(380)
        render(svg(leaves(), MARK), n, n, "plymouth", name, "logo.png")
        # sign-in box for encrypted drives
        w, h = px(620), px(76)
        r = h * .12
        render(svg(f'<defs><linearGradient id="e" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#dfe7ee"/><stop offset=".12" stop-color="#fff"/><stop offset="1" stop-color="#fff"/></linearGradient></defs>'
                   f'<rect x="1.5" y="1.5" width="{w - 3}" height="{h - 3}" rx="{r}" fill="url(#e)" stroke="#6fa8dc" stroke-width="2"/>', f"0 0 {w} {h}"), w, h, "plymouth", name, "entry.png")
        n = px(26)
        render(svg('<circle cx="50" cy="50" r="30" fill="#1b2a44"/>'), n, n, "plymouth", name, "bullet.png")
        # for updates and for shutting down: as large as on the sign-in screen (Working.qml, Wordmark.qml)
        ring(30 * k, "plymouth", name, "ring.png")
        render(lockup("#ffffff"), 156 * k, 39 * k, "plymouth", name, "wordmark.png")


# colours once around the ring, as in the busy pointer: the bright spot, light, deep turquoise, a shine at the far side
AROUND = ((0, "#ffffff"), (.08, "#e2feff"), (.17, "#7ff1f3"), (.27, "#1fbdb2"), (.4, "#0c9c90"), (.5, "#4fd6c8"), (.6, "#0c9c90"),
          (.7, "#15a89d"), (.8, "#5fd5d3"), (.9, "#d3f8fa"), (1, "#ffffff"))


def ring(n, *p):
    """The turning ring of the Welcome and the update screen: turquoise glass with a bright spot."""
    k = n * 4
    c = (k - 1) / 2
    y, x = np.mgrid[0:k, 0:k]
    r = np.sqrt((x - c) ** 2 + (y - c) ** 2) / (k / 2)
    turn = (np.degrees(np.arctan2(y - c, x - c)) + 360) % 360 / 360
    places = [place for place, _ in AROUND]
    rgb = np.dstack([np.interp(turn, places, [hexrgb(colour)[i] for _, colour in AROUND]) for i in range(3)])
    shine = np.exp(-((r - .79) / .045) ** 2) * (.12 + .75 * abs(np.cos(math.pi * turn)) ** 3)
    edge = np.clip(np.abs(r - .75) / .2, 0, 1) ** 4 * .4               # the glass is darker at its edges
    rgb = rgb * (1 - edge[..., None]) + hexrgb("#04625c") * edge[..., None]
    rgb = rgb * (1 - shine[..., None]) + shine[..., None]
    f = path(*p)
    im = Image.fromarray(np.rint(np.dstack([rgb, smooth(.53, .56, r) * (1 - smooth(.95, .98, r))]) * 255).astype(np.uint8), "RGBA")
    im.resize((n, n), Image.LANCZOS).save(f)


# ---------------------------------------------------------------- installer
def installer():
    render(lockup("#ffffff"), 320, 80, "anaconda", "webui-header-logo.png")
    render(lockup("#ffffff"), 144, 36, "anaconda", "anaconda_header.png")
    render(lockup("#ffffff"), 160, 40, "anaconda", "sidebar-logo.png")
    for name, w, h in (("sidebar-bg.png", 406, 767), ("topbar-bg.png", 1040, 132)):
        render(svg('<defs><linearGradient id="a" x1="0" y1="0" x2=".3" y2="1"><stop offset="0" stop-color="#1f7ad6"/><stop offset=".6" stop-color="#0b3f96"/>'
                   f'<stop offset="1" stop-color="#0a2f78"/></linearGradient></defs><rect width="{w}" height="{h}" fill="url(#a)"/>', f"0 0 {w} {h}"), w, h, "anaconda", name)


icons()
ring(160, "signin", "ring.png")
boot()
installer()
wallpaper(1280, 853, "plymouth", "background.png", dither=False)     # goes into every start file, so it is small; 3:2 as on the sign-in screen
wallpaper(3840, 2560, "wallpaper", "3840x2560.jpg")
wallpaper(3840, 2160, "wallpaper", "3840x2160.jpg")
im = Image.open(path("wallpaper", "3840x2560.jpg"))
im.resize((600, 400), Image.LANCZOS).save(path("wallpaper", "screenshot.jpg"), quality=92)
