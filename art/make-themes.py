#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Draw the wallpapers of the further Lin09 themes: Dawn, Forest, Dusk, Ocean, Winter and Night.

Usage: make-themes.py OUTDIR [NAME...]
Needs numpy and Pillow. All pictures are original.
"""
import json, os, sys
import numpy as np
from PIL import Image

W, H = 3840, 2400


def rgb(h):
    return np.array([int(h[i:i + 2], 16) for i in (1, 3, 5)], np.float32) / 255


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def noise(rng, n, size, octaves=6, rough=.5):
    """A soft random line of `size` points; `n` hills in it."""
    out, x = np.zeros(size, np.float32), np.arange(size) / size
    for o in range(octaves):
        k = n * 2 ** o + 3
        p = rng.random(k + 2)
        i = x * k
        a = i.astype(int)
        f = i - a
        f = f * f * (3 - 2 * f)
        out += (p[a] * (1 - f) + p[a + 1] * f - .5) * rough ** o
    return out


class Picture:
    def __init__(self, seed):
        self.rng = np.random.default_rng(seed)
        y, x = np.mgrid[0:H, 0:W].astype(np.float32)
        self.x, self.y, self.u, self.v = x, y, x / W, y / H
        self.img = np.zeros((H, W, 3), np.float32)

    def sky(self, *stops):
        """Colours from the top (0) to the bottom (1)."""
        v = self.v[:, 0]
        c = np.array([rgb(s[1]) for s in stops])
        line = np.stack([np.interp(v, [s[0] for s in stops], c[:, i]) for i in range(3)], 1).astype(np.float32)
        self.img[:] = line[:, None, :]

    def mix(self, alpha, color):
        self.img += (rgb(color) - self.img) * alpha[..., None]

    def add(self, alpha, color):
        self.img += alpha[..., None] * rgb(color)

    def glow(self, color, cx, cy, rx, ry, power, add=False):
        d = np.sqrt(((self.u - cx) / rx) ** 2 + ((self.v - cy) / ry) ** 2)
        (self.add if add else self.mix)((1 - smooth(0, 1, d)) * power, color)

    def beam(self, cx, cy, deg, width, power, tint, reach):
        ax, ay = (self.x - cx * W) / H, (self.y - cy * H) / H
        d = (np.degrees(np.arctan2(ay, ax)) - deg + 180) % 360 - 180
        r = np.sqrt(ax * ax + ay * ay)
        self.add(np.exp(-(d / width) ** 2) * np.exp(-(r / reach) ** 2) * smooth(.02, .5, r) * power, tint)

    def hills(self, height, rise, n, top, bottom, rough=.42, depth=.35, octaves=7):
        """A row of hills; `top` is the colour at the ridge, `bottom` further down."""
        ridge = (height - noise(self.rng, n, W, octaves, rough) * rise) * H
        d = self.y - ridge[None, :]
        k = np.clip(d / (depth * H), 0, 1)[..., None]
        self.img += ((rgb(top) * (1 - k) + rgb(bottom) * k) - self.img) * np.clip(d + .5, 0, 1)[..., None]
        return ridge

    def wave(self, base, high, turns, phase, thick, color, power, lean=0):
        """A ribbon of light with a sharp lower edge that fades upwards."""
        u = self.u[0]
        line = (base + high * np.sin(u * turns * 2 * np.pi + phase) + high * .35 * np.sin(u * turns * 4.6 * np.pi + phase * 1.7) + lean * (u - .5)) * H
        d = (line[None, :] - self.y) / (thick * H)
        self.add(np.exp(np.where(d > 0, -d * 3.2, np.maximum(d, -1) * 90)) * power, color)

    def stars(self, n, low, power=.9):
        xs, ys = self.rng.random(n) * W, self.rng.random(n) ** 1.4 * low * H
        for x, y, s, b in zip(xs, ys, self.rng.random(n) ** 5 * 2.6 + .8, self.rng.random(n) * .7 + .3):
            r = int(s * 3) + 2
            x0, x1, y0, y1 = max(0, int(x) - r), min(W, int(x) + r + 1), max(0, int(y) - r), min(H, int(y) + r + 1)
            yy, xx = np.mgrid[y0:y1, x0:x1]
            self.img[y0:y1, x0:x1] += (np.exp(-((xx - x) ** 2 + (yy - y) ** 2) / (s * s)) * b * power)[..., None].astype(np.float32)

    def spots(self, n, colors, low, high, small, big, power):
        """Discs of light that are out of focus."""
        for _ in range(n):
            cx, cy, r = self.rng.random() * W, (low + self.rng.random() * (high - low)) * H, (small + self.rng.random() ** 2 * (big - small)) * H
            x0, x1, y0, y1 = max(0, int(cx - r) - 2), min(W, int(cx + r) + 3), max(0, int(cy - r) - 2), min(H, int(cy + r) + 3)
            if y1 <= y0:
                continue
            yy, xx = np.mgrid[y0:y1, x0:x1].astype(np.float32)
            d = np.sqrt((xx - cx) ** 2 + (yy - cy) ** 2) / r
            a = (1 - smooth(.86, 1.0, d)) * (.55 + .45 * d ** 3) * power * (.35 + .65 * self.rng.random())
            self.img[y0:y1, x0:x1] += a[..., None] * rgb(colors[self.rng.integers(len(colors))])

    def save(self, folder, name):
        os.makedirs(f"{folder}/contents/images", exist_ok=True)
        img = self.img
        img *= 255
        img += (self.rng.random((H, W, 1), np.float32) - .5) * 1.6  # so that slow gradients do not band
        p = Image.fromarray(np.clip(np.rint(img), 0, 255).astype(np.uint8))
        p.save(f"{folder}/contents/images/{W}x{H}.jpg", quality=91, subsampling=0)
        p.resize((400, 250), Image.LANCZOS).save(f"{folder}/contents/screenshot.jpg", quality=92)
        json.dump({"KPlugin": {"Authors": [{"Name": "Lin09"}], "Id": f"Lin09-{name}", "License": "CC-BY-SA-4.0", "Name": f"Lin09 {name}"}}, open(f"{folder}/metadata.json", "w"), indent=4)


def dawn():
    p = Picture(31)
    p.sky((0, "#274a8f"), (.28, "#5f7fbe"), (.48, "#e2a58f"), (.62, "#ffc98a"), (.75, "#ffe3b0"), (1, "#ffe9c4"))
    p.glow("#fff3cf", .66, .60, .55, .42, .85)
    p.glow("#fffdf0", .66, .585, .10, .15, 1)
    for a, w in ((-150, 5), (-128, 3), (-104, 6), (-82, 3), (-58, 5), (-34, 4)):
        p.beam(.66, .60, a, w, .13, "#ffd9a0", 1.1)
    p.hills(.66, .16, 5, "#c98d8f", "#e7b795", .46)
    p.hills(.73, .17, 4, "#9a6480", "#c68a86", .46)
    p.hills(.81, .15, 4, "#644670", "#8f5f78", .45)
    p.hills(.90, .13, 3, "#33305a", "#4b3a64", .44)
    p.glow("#ffd9a8", .66, .66, .42, .18, .34)
    return p


def forest():
    p = Picture(12)
    p.sky((0, "#1d7a3c"), (.45, "#4fae3c"), (1, "#0d4a26"))
    p.glow("#d7f58a", .30, .06, .60, .62, .92)
    p.glow("#fbffd8", .27, -.02, .22, .30, .9)
    p.glow("#08351f", .98, 1.0, .75, .62, .8)
    for a, w, s in ((28, 5, .22), (44, 3, .20), (57, 6, .24), (74, 4, .18), (96, 5, .16), (118, 6, .14)):
        p.beam(.26, -.12, a, w, s, "#e2ff9a", 1.5)
    p.spots(46, ("#c9f27a", "#8fe05a", "#f3ffc0", "#5fc46a"), .30, 1.05, .012, .085, .16)
    p.wave(.86, .035, 1.1, .4, .20, "#9be870", .32)
    p.wave(.93, .030, 1.4, 2.0, .16, "#3fbf6a", .35)
    return p


def dusk():
    p = Picture(24)
    p.sky((0, "#1b1650"), (.35, "#4b2a86"), (.60, "#a8479c"), (.76, "#f08a8c"), (1, "#ffc09a"))
    p.glow("#ffb8a0", .30, .78, .60, .34, .75)
    p.stars(520, .52, .75)
    p.wave(.46, .06, .9, .8, .26, "#c86ae0", .20)
    p.wave(.55, .05, 1.2, 2.5, .22, "#ff7ab8", .18)
    p.hills(.80, .11, 4, "#7a3a80", "#a85486", .45)
    p.hills(.87, .11, 4, "#4a2464", "#6d3474", .45)
    p.hills(.95, .09, 3, "#1f1240", "#2c1850", .44)
    return p


def ocean():
    p = Picture(5)
    p.sky((0, "#06607e"), (.5, "#0a93a5"), (1, "#04394f"))
    p.glow("#7af0e2", .22, .12, .60, .66, .75)
    p.glow("#eafffb", .20, .04, .20, .24, .7)
    p.glow("#032c44", 1.0, 1.0, .70, .60, .7)
    for i, (b, h, t, f, k, c, s) in enumerate(((.50, .10, .8, .2, .30, "#38d6d0", .30), (.60, .08, 1.0, 1.4, .26, "#20b4d8", .34), (.68, .08, .9, 2.6, .24, "#86f5dc", .26),
                                              (.78, .07, 1.2, 3.7, .24, "#1a8fd0", .36), (.88, .06, 1.0, 5.0, .22, "#4fe0c8", .24))):
        p.wave(b, h, t, f, k, c, s, .10)
    p.spots(26, ("#d8fff6", "#7af0e2"), .05, .95, .006, .032, .16)
    return p


def winter():
    p = Picture(47)
    p.sky((0, "#5f9bd8"), (.45, "#b5d6f2"), (.70, "#eef6fd"), (1, "#ffffff"))
    p.glow("#ffffff", .74, .34, .45, .45, .75)
    p.hills(.58, .24, 5, "#cfe1f2", "#eaf3fb", .52, .22)
    p.hills(.68, .24, 4, "#a7c6e4", "#e2eefa", .52, .22)
    p.hills(.80, .15, 4, "#86aed6", "#d6e7f7", .48, .22)
    p.hills(.90, .10, 3, "#e9f3fc", "#ffffff", .36, .16, 4)
    p.spots(90, ("#ffffff",), .02, .98, .002, .010, .55)
    return p


def night():
    p = Picture(8)
    p.sky((0, "#040a1f"), (.5, "#08204a"), (.85, "#0c3a62"), (1, "#0a2c4c"))
    p.stars(1500, .85)
    p.wave(.52, .07, .8, .5, .42, "#1fd08a", .34, -.10)
    p.wave(.44, .06, 1.1, 2.0, .36, "#2a8ae0", .26, -.08)
    p.wave(.60, .05, .9, 3.6, .30, "#7a4be0", .22, -.12)
    p.hills(.84, .15, 5, "#0a2238", "#0a2a44", .48)
    p.hills(.93, .11, 4, "#040d1c", "#051222", .46)
    return p


if __name__ == "__main__":
    out = sys.argv[1]
    for name in sys.argv[2:] or ("Dawn", "Forest", "Dusk", "Ocean", "Winter", "Night"):
        globals()[name.lower()]().save(f"{out}/{name}", name)
