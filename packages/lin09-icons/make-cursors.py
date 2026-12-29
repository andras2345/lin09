#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Draw the pointer theme "lin09-aero".

Usage: make-cursors.py OUTDIR [--sheet FILE.png]
Needs rsvg-convert, xcursorgen and Pillow.
"""
import io, math, os, subprocess, sys, tempfile
from PIL import Image

SIZES = (24, 32, 48, 64, 96)  # nominal; the picture is a third larger so that the ring fits
BOX = 32                      # units of the drawings; 24 units = nominal size
FRAMES, MS = 24, 50
DEFS = ('<defs><linearGradient id="w" x1="0" y1="0" x2=".5" y2="1"><stop offset=".45" stop-color="#fff"/><stop offset="1" stop-color="#d9dbe0"/></linearGradient>'
        '<linearGradient id="t" x1="1" y1=".35" x2=".25" y2=".62"><stop offset="0" stop-color="#2fd08a" stop-opacity=".85"/><stop offset=".55" stop-color="#6fe6cc" stop-opacity=".4"/><stop offset="1" stop-color="#9ff" stop-opacity="0"/></linearGradient>'
        '<linearGradient id="r" x1=".3" y1="0" x2=".5" y2="1"><stop offset="0" stop-color="#d9a5a3"/><stop offset=".3" stop-color="#d8716e"/><stop offset=".55" stop-color="#cf1410"/><stop offset="1" stop-color="#ee0a06"/></linearGradient>'
        '<filter id="s" x="-30%" y="-30%" width="170%" height="170%"><feGaussianBlur in="SourceAlpha" stdDeviation=".75"/><feOffset dx=".9" dy="1.1"/><feComponentTransfer><feFuncA type="linear" slope=".42"/></feComponentTransfer><feMerge><feMergeNode/><feMergeNode in="SourceGraphic"/></feMerge></filter></defs>')
INK = "#0b1020"
P = f'fill="url(#w)" stroke="{INK}" stroke-width="1" stroke-linejoin="round"'
C = {}      # name -> (frames, hot x, hot y, names)


def add(drawing, x, y, *names):
    C[names[0]] = (drawing if isinstance(drawing, list) else [drawing], x, y, names)


def shape(d, more=""):
    """White with a dark line around it. The line stays outside, so thin parts keep their width."""
    return f'<path d="{d}" fill="{INK}" stroke="{INK}" stroke-width="2" stroke-linejoin="round" {more}/><path d="{d}" fill="url(#w)" {more}/>'


def blend(stops, t):
    for (a, x), (b, y) in zip(stops, stops[1:]):
        if t <= b:
            f = (t - a) / (b - a)
            return "#" + "".join(f"{round(int(x[i:i + 2], 16) * (1 - f) + int(y[i:i + 2], 16) * f):02x}" for i in (0, 2, 4))


# colours once around the ring: the bright spot, light, deep turquoise, a shine at the far side, grey turquoise
AROUND = [(0, "ffffff"), (.08, "e2feff"), (.17, "7ff1f3"), (.27, "1fbdb2"), (.4, "0c9c90"), (.5, "4fd6c8"), (.6, "0c9c90"), (.7, "15a89d"), (.8, "5fd5d3"), (.9, "d3f8fa"), (1, "ffffff")]


def ring(cx, cy, r, w, angle, steps=40):
    def arc(k, rr, ww, colour, opacity=1):
        a, b = (math.tau * v / steps for v in (k - .06, k + 1.06))
        return (f'<path d="M{cx + rr * math.cos(a):.2f} {cy + rr * math.sin(a):.2f}A{rr} {rr} 0 0 1 {cx + rr * math.cos(b):.2f} {cy + rr * math.sin(b):.2f}" fill="none" stroke="{colour}" stroke-width="{ww:.2f}"' + (f' opacity="{opacity:.2f}"' if opacity < 1 else "") + "/>")
    out = f'<circle cx="{cx}" cy="{cy}" r="{r}" fill="none" stroke="#06605a" stroke-width="{w + .6:.2f}" opacity=".7"/>'
    out += "".join(arc(k, r, w, blend(AROUND, k / steps)) for k in range(steps))
    # the glass: a light line in the middle, darker towards the edges
    out += "".join(arc(k, r + w * .1, w * .34, "#ffffff", .12 + .75 * abs(math.cos(math.pi * k / steps)) ** 3) for k in range(steps))
    out += f'<circle cx="{cx}" cy="{cy}" r="{r + w * .42:.2f}" fill="none" stroke="#04625c" stroke-width="{w * .16:.2f}" opacity=".35"/><circle cx="{cx}" cy="{cy}" r="{r - w * .42:.2f}" fill="none" stroke="#04625c" stroke-width="{w * .16:.2f}" opacity=".45"/>'
    return f'<g transform="rotate({angle - 35:.1f} {cx} {cy})">{out}</g>'


ARROW = f'<path d="M4.500 3.500v17l4-3.700 2.700 6.200 2.900-1.200-2.700-6.100h5.300z" {P}/>'
add(ARROW, 4.5, 3.5, "default", "left_ptr", "arrow", "top_left_arrow", "center_ptr", "wayland-cursor", "x-cursor", "context-menu",
    "move", "dnd-move")  # Windows keeps the arrow while something is dragged
add([ring(15, 14, 7.4, 3.9, i * 360 / FRAMES) for i in range(FRAMES)], 15, 14, "wait", "watch", "0426c94ea35c87780ff01dc239897213")
WORKING = f'<g transform="translate(0 6)">{ARROW}<path d="M5 4.700v14.600l3.600-3.400 2.900 6.500 1.900-.8-2.900-6.500h4.800z" fill="url(#t)"/></g>'
SMALL_RING = [ring(17.6, 9, 5.3, 2.1, i * 360 / FRAMES, 28) for i in range(FRAMES)]
add(SMALL_RING, 4.5, 9.5, "lin09-ring")     # KWin's effect "lin09-busy" shows it beside any pointer
add([WORKING + r for r in SMALL_RING], 4.5, 9.5, "progress", "left_ptr_watch", "half-busy", "3ecb610c1bf2410f44200f48c40d3599", "08e8e1c95fe2fc01f976f1e063a24ccd", "00000000000000020006000e7e9ffc3f")
Q = '<path d="M19.300 17.900c0-3 4.600-3 4.600 0 0 1.700-2.300 1.900-2.300 3.600" fill="none" stroke="{0}" stroke-width="{1}" stroke-linecap="butt"/><path d="M{2} {3}h{4}v{4}h-{4}z" fill="{0}"/>'
QUESTION = Q.format(INK, 3.5, 19.8, 21.9, 3.6) + '<path d="M17.550 18h3.500" stroke="#0b1020" stroke-width="2"/>' + Q.format("#fff", 1.7, 20.75, 22.85, 1.7)
add(ARROW + QUESTION, 4.5, 3.5, "help", "question_arrow", "whats_this", "left_ptr_help", "5c6cd98b3f3ebcb1f9c7f1c204630408", "d9ce0ab605698f320427677b458ad60b")
HAND = f'<path d="M11.500 4.300c1.300 0 2 .8 2 2v6l.2-2c.1-1.300 3.300-1.300 3.300.2v1.700c.2-1.300 3.200-1.200 3.200.3v1.500c.3-1 2.800-1 2.800.6v5.400c0 2.500-1.500 3.500-1.700 5.500h-8.600c-.3-1.500-1.300-2.500-2.500-4L6.500 17c-1-1.400.6-3 2-2l1.200 1.200V6.300c0-1.200.7-2 1.800-2z" {P}/><path d="M13.500 14v-2M17 14.500v-2M20.200 15v-1.500" stroke="#000" stroke-width=".9" stroke-linecap="round"/>'
add(HAND, 11.5, 4.5, "pointer", "hand1", "hand2", "pointing_hand", "9d800788f1b08800ae810202380a0822", "e29285e634086352946a0e7090d73106")
GRAB = f'<path d="M8.500 11.500c-.5-1.500 2-2.300 2.600-.8l.7 1.500-.8-4.200c-.3-1.700 2.300-2 2.600-.5l.7 4-.1-4.800c0-1.600 2.600-1.600 2.600 0l.2 4.800.7-3.800c.3-1.500 2.700-1.200 2.500.4l-.6 4.500.8-1.700c.7-1.300 2.600-.5 2.200.9l-2 6.700c-.4 1.500-1.300 2-1.500 4.500h-7.500c-.4-2-2.600-3.500-3.800-5.600L6 15.300c-.7-1.300 1.200-2.300 2.100-1.200l1.400 1.700z" {P}/>'
add(GRAB, 14.5, 14, "grab", "openhand", "5aca4d189052212118709018842178c0")
FIST = f'<path d="M9 13c-.3-1.800 2-2 2.500-.9.200-1.700 2.800-1.900 3-.3.300-1.400 2.700-1.400 2.900.2.400-1.100 2.500-1 2.700.6.500-.9 2.200-.5 2.200 1v3.400c0 2.300-1.300 3.200-1.500 6h-7.800c-.3-1.800-2-2.800-3-4.600L8.500 16c-.7-1.400.6-2.300 1.700-1.200z" {P}/>'
add(FIST, 14.5, 15, "grabbing", "closedhand", "fcf21c00b30f7e3f83fe0dfd12e71cff", "4498f0e0c1937ffe01fd06f973665830", "9081237383d90e509aa00f00170e968f")
IBEAM = shape("M12.300 7h2.100l.6.500.6-.5h2.100v1.200h-2.100v13.600h2.100V23h-2.100l-.6-.5-.6.500h-2.100v-1.200h2.100V8.200h-2.100z")
add(IBEAM, 15, 15, "text", "xterm", "ibeam")
add(f'<g transform="rotate(90 15 15)">{IBEAM}</g>', 15, 15, "vertical-text", "048008013003cff3c00c801001200000")
PLUS = shape("M13 9.500h4V13h3.500v4H17v3.500h-4V17H9.500v-4H13z") + '<path d="M13.500 20h3v-3.500H20v-3" fill="none" stroke="#000" stroke-opacity=".16" stroke-width="1"/>'
add(PLUS, 15, 15, "crosshair", "cross", "tcross", "cross_reverse", "diamond_cross", "draft_small", "cell", "plus")
NO = '<circle cx="15" cy="15" r="7.700" fill="#fff" stroke="#7a1512" stroke-opacity=".35" stroke-width="1.200"/><path d="M10 10l10 10" stroke="url(#r)" stroke-width="2.700"/><circle cx="15" cy="15" r="6.700" fill="none" stroke="url(#r)" stroke-width="2.200"/>'
add(NO, 15, 15, "not-allowed", "crossed_circle", "forbidden", "circle", "03b6e0fcb3499374a867c041f52298f0", "pirate")
add(ARROW + f'<g transform="translate(10.500 10.500) scale(.72)">{NO}</g>', 4.5, 3.5, "no-drop", "dnd-no-drop", "dnd-none", "03b6e0fcb3499374a867d041f52298f0")


def double(a):
    return f'<g transform="rotate({a} 15 15)">' + shape("M15 4.200l4 4.200h-3.400v13.200h3.400L15 25.800l-4-4.200h3.400V8.400H11z") + "</g>"


add(double(0), 15, 15, "ns-resize", "size_ver", "size-ver", "n-resize", "s-resize", "top_side", "bottom_side", "sb_v_double_arrow", "v_double_arrow", "00008160000006810000408080010102")
add(double(90), 15, 15, "ew-resize", "size_hor", "size-hor", "e-resize", "w-resize", "left_side", "right_side", "sb_h_double_arrow", "h_double_arrow", "028006030e0e7ebffc7f7070c0600140")
add(double(-45), 15, 15, "nwse-resize", "size_fdiag", "size-fdiag", "nw-resize", "se-resize", "top_left_corner", "bottom_right_corner", "c7088f0f3e6c8088236ef8e1e3e70000")
add(double(45), 15, 15, "nesw-resize", "size_bdiag", "size-bdiag", "ne-resize", "sw-resize", "top_right_corner", "bottom_left_corner", "fcf1c3c7cd4491d801f1e1c78f100000")
SPLIT = lambda a: f'<g transform="rotate({a} 15 15)">' + shape("M15 4.500l3.800 4h-3.050v4.200h6.250v1.300H8v-1.300h6.250V8.500H11.200zM15 25.500l-3.800-4h3.050v-4.200H8V16h14v1.300h-6.250v4.200h3.050z") + "</g>"
add(SPLIT(0), 15, 15, "row-resize", "split_v", "2870a09082c103050810ffdffffe0204")
add(SPLIT(90), 15, 15, "col-resize", "split_h", "14fef782d02440884392942c11205230")
add(shape("M15 4.200l4 4.200h-3.400v6h6V11l4.200 4-4.200 4v-3.400h-6v6H19l-4 4.200-4-4.200h3.400v-6h-6V19l-4.200-4 4.200-4v3.400h6v-6H11z"), 15, 15, "all-scroll", "size_all", "fleur", "all-resize")
UP = "M15 5l4 4.200h-3.400v13.800h-1.200V9.200H11z"
add(shape(UP), 15, 5, "up-arrow", "up_arrow", "sb_up_arrow")
for turn, x, y, *names in ((180, 15, 25, "down-arrow", "sb_down_arrow"), (270, 5, 15, "left-arrow", "sb_left_arrow"), (90, 25, 15, "right-arrow", "sb_right_arrow")):
    add(f'<g transform="rotate({turn} 15 15)">{shape(UP)}</g>', x, y, *names)
add('<g transform="scale(-1 1) translate(-30 0)">' + ARROW + '</g>', 25.5, 3.5, "right_ptr", "draft")
BOXED = '<rect x="15.500" y="15" width="11" height="11" rx="2" fill="#fff" stroke="#33597f" stroke-width="1"/>'
add(ARROW + BOXED + '<path d="M21 17.300v6.400M17.800 20.500h6.400" stroke="#1464c8" stroke-width="1.900"/>', 4.5, 3.5, "copy", "dnd-copy", "1081e37283d90000800003c07f3ef6bf", "6407b0e94181790501fd1e167b474872", "b66166c04f8c3109214a4fbd64a50fc8")
add(ARROW + BOXED + '<path d="M18 24c0-3.500 1.200-5 4-5v-1.800l3 3-3 3V21.300c-1.800 0-3 .7-4 2.700z" fill="#1464c8"/>', 4.5, 3.5, "alias", "link", "dnd-link", "3085a0e285430894940527032f8b26df", "640fb0e74195791501fd1ed57b41487f", "a2a266d0498c3104214a47bd64ab0fc8")
add(ARROW + BOXED + '<path d="M19 19.500c0-3 4-3 4 0 0 1.500-2 1.500-2 2.800M21 24v.3" fill="none" stroke="#1464c8" stroke-width="1.600" stroke-linecap="round"/>', 4.5, 3.5, "dnd-ask")
LENS = '<path d="M17.500 17.500l7 7" stroke="#000" stroke-width="4.600" stroke-linecap="round"/><path d="M17.800 17.800l6.500 6.500" stroke="#fff" stroke-width="2.400" stroke-linecap="round"/><circle cx="12.500" cy="12.500" r="7" fill="#fff" fill-opacity=".85" stroke="#000" stroke-width="1.400"/>'
add(LENS + '<path d="M12.500 9v7M9 12.500h7" stroke="#1464c8" stroke-width="1.800"/>', 12.5, 12.5, "zoom-in", "zoom_in")
add(LENS + '<path d="M9 12.500h7" stroke="#1464c8" stroke-width="1.800"/>', 12.5, 12.5, "zoom-out", "zoom_out")
PEN = shape("M0 0l5-1.500 10-.900h7.500l2.200 1v2.800l-2.200 1H15l-10-.900z") + '<path d="M14.500-2.700h6.500l2.500 1.200v-1.800l-3-1.300h-6z" fill="#fff" stroke="#0b1020" stroke-width=".9"/><path d="M15.500-1.200h8.500M15 1.300h9" stroke="#8d929c" stroke-width=".9"/>'
add(f'<g transform="translate(5.500 5) rotate(43)">{PEN}</g>', 5, 4.5, "pencil", "pen")
add('<g transform="translate(4 26) rotate(45)"><path d="M0 0l-1.600-3v-10h3.200v10z" fill="#cfeaff" stroke="#000" stroke-width="1"/><path d="M-3-13h6v-2h-1v-6c0-2.500-4-2.500-4 0v6h-1z" fill="#3a414c" stroke="#000" stroke-width="1"/></g>', 4, 26, "color-picker")


def pictures(px):
    """All frames of all pointers in one size, drawn as one picture."""
    flat = [f for d in C.values() for f in d[0]]
    cols = 12
    body = "".join(f'<svg x="{i % cols * px}" y="{i // cols * px}" width="{px}" height="{px}" viewBox="0 0 {BOX} {BOX}"><g filter="url(#s)">{f}</g></svg>' for i, f in enumerate(flat))
    svg = f'<svg xmlns="http://www.w3.org/2000/svg" width="{cols * px}" height="{-(-len(flat) // cols) * px}">{DEFS}{body}</svg>'
    big = Image.open(io.BytesIO(subprocess.run(["rsvg-convert", "--unlimited"], input=svg.encode(), check=True, capture_output=True).stdout)).convert("RGBA")
    return [big.crop((i % cols * px, i // cols * px, (i % cols + 1) * px, (i // cols + 1) * px)) for i in range(len(flat))]


if sys.argv[1] == "--sheet":
    pics = pictures(64)
    w = Image.new("RGB", (12 * 72, -(-len(C) // 12) * 72), "#5b9bd8")
    i = 0
    for n, d in enumerate(C.values()):
        w.paste(pics[i], (n % 12 * 72 + 4, n // 12 * 72 + 4), pics[i])
        i += len(d[0])
    w.save(sys.argv[2])
    raise SystemExit

out = sys.argv[1]
os.makedirs(f"{out}/cursors", exist_ok=True)
with tempfile.TemporaryDirectory() as t:
    lists = {n: [] for n in C}
    for size in SIZES:
        px = size * BOX // 24
        pics, i = pictures(px), 0
        for n, (frames, hx, hy, _) in C.items():
            for k in range(len(frames)):
                pics[i].save(f"{t}/{n}-{size}-{k}.png")
                lists[n].append(f"{size} {int(hx * px / BOX)} {int(hy * px / BOX)} {n}-{size}-{k}.png" + (f" {MS}" if len(frames) > 1 else ""))
                i += 1
    for n, (_, _, _, names) in C.items():
        subprocess.run(["xcursorgen", "-p", t, "-", f"{out}/cursors/{n}"], input="\n".join(lists[n]).encode() + b"\n", check=True)
        for a in names[1:]:
            if os.path.lexists(f"{out}/cursors/{a}"):
                os.remove(f"{out}/cursors/{a}")
            os.symlink(n, f"{out}/cursors/{a}")
open(f"{out}/index.theme", "w").write("[Icon Theme]\nName=Lin09 Aero\nComment=Pointers drawn for Lin09\nInherits=breeze_cursors\n")
print(len(C), "pointers")
