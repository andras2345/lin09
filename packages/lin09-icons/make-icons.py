#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Draw the icon theme "lin09".

Usage: make-icons.py OUTDIR [--sheet FILE.png]
Needs rsvg-convert and Pillow.
"""
import concurrent.futures, io, os, re, shutil, subprocess, sys, tempfile
from PIL import Image

here = os.path.dirname(os.path.abspath(__file__))
sys.dont_write_bytecode = True
sys.path.insert(0, here)
from drawings import D, DEFS
from names import NAMES
import tray

SIZES = [(16, 1), (22, 1), (24, 1), (32, 1), (48, 1), (64, 1), (96, 1), (128, 1), (256, 1), (16, 2), (22, 2), (24, 2), (32, 2), (48, 2), (64, 2), (96, 2), (128, 2)]


def leaves():
    """The Lin09 logo for a 100 x 100 box, as in make-art.py of lin09-artwork."""
    leaf, shine = "M0-6C-6-26 6-44 30-42 34-22 22-6 0-6z", "M2-12C0-26 10-38 27-39 16-34 8-24 2-12z"
    colors = {"blue": ("#8fd8ff", "#2a86e6", "#0d47a8"), "green": ("#c8f79a", "#4fc23a", "#1f8a2a"), "orange": ("#ffe08a", "#f7b54e", "#f08a12")}
    s = "<defs>"
    for n, c in colors.items():
        s += f'<linearGradient id="leaf-{n}" x1="0" y1="0" x2="0" y2="1">' + "".join(f'<stop offset="{o}" stop-color="{v}"/>' for o, v in zip((0, .5, 1), c)) + "</linearGradient>"
    s += '</defs><g transform="translate(50 52)">'
    for i, n in enumerate(colors):
        s += f'<g transform="rotate({i * 120})"><path d="{leaf}" fill="url(#leaf-{n})"/><path d="{shine}" fill="#fff" opacity=".5"/></g>'
    return s + '<circle r="4.5" fill="#fff"/></g>'


LEAVES = leaves()


def sprite(names, px, folder):
    """Draws all icons of one size in one go (much faster than one by one) and cuts the picture up."""
    cols, cell = 16, px + 2
    rows = (len(names) + cols - 1) // cols
    body = "".join(f'<svg x="{i % cols * cell + 1}" y="{i // cols * cell + 1}" width="{px}" height="{px}" viewBox="0 0 48 48" overflow="hidden">{D[n]}</svg>' for i, n in enumerate(names))
    # numbers like 12.500 come from the first drawings
    body = re.sub(r"(\d\.\d*?)0+(?=\D)", lambda m: m[1].rstrip("."), body).replace("@LEAVES@", LEAVES)
    w, h = cols * cell, rows * cell
    text = f'<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" width="{w}" height="{h}"><defs>{DEFS}</defs>{body}</svg>'
    data = subprocess.run(["rsvg-convert", "--unlimited"], input=text.encode(), check=True, capture_output=True).stdout
    big = Image.open(io.BytesIO(data)).convert("RGBA")
    os.makedirs(folder, exist_ok=True)
    for i, n in enumerate(names):
        x, y = i % cols * cell + 1, i // cols * cell + 1
        big.crop((x, y, x + px, y + px)).save(f"{folder}/{n}.png")


def pool(jobs):
    with concurrent.futures.ThreadPoolExecutor(os.cpu_count()) as ex:
        list(ex.map(lambda j: sprite(*j), jobs))


if sys.argv[1] == "--sheet":
    from PIL import ImageDraw
    only = sys.argv[3:] or list(D)
    with tempfile.TemporaryDirectory() as t:
        pool([(only, px, f"{t}/{px}") for px in (96, 32)])
        cols = 12
        w = Image.new("RGB", (cols * 112, (len(only) + cols - 1) // cols * 150), "#f4f7fb")
        d = ImageDraw.Draw(w)
        for i, n in enumerate(only):
            x, y = i % cols * 112, i // cols * 150
            for px, dx, dy in ((96, 8, 2), (32, 40, 98)):
                im = Image.open(f"{t}/{px}/{n}.png").convert("RGBA")
                w.paste(im, (x + dx, y + dy), im)
            d.text((x + 6, y + 134), n[:18], fill="#334")
        w.save(sys.argv[2])
    raise SystemExit

out = sys.argv[1]
names, dirs, first = {}, set(), {}
for line in NAMES.strip().splitlines():
    context, drawing, *rest = line.split()
    assert drawing in D, drawing
    for n in rest:
        assert n not in names, f"{n} is there twice"
        names[n] = (context, drawing)
used = sorted({d for _, d in names.values()})
with tempfile.TemporaryDirectory() as t:
    pool([(used, px, f"{t}/{px}") for px in sorted({a * b for a, b in SIZES}, reverse=True)])
    for n, (context, drawing) in names.items():
        for size, scale in SIZES:
            sub = f"{context}/{size}" + (f"@{scale}x" if scale > 1 else "")
            dirs.add((sub, context, size, scale))
            os.makedirs(f"{out}/{sub}", exist_ok=True)
            f = f"{out}/{sub}/{n}.png"
            if os.path.lexists(f):
                os.remove(f)
            # every picture is there once, the other names and sizes point to it
            if (drawing, size * scale) in first:
                os.symlink(os.path.relpath(f"{out}/{first[drawing, size * scale]}", f"{out}/{sub}"), f)
            else:
                first[drawing, size * scale] = f"{sub}/{n}.png"
                shutil.move(f"{t}/{size * scale}/{drawing}.png", f)
trays = tray.write(out)
contexts = {"apps": "Applications", "places": "Places", "devices": "Devices", "categories": "Categories", "mimetypes": "MimeTypes", "status": "Status", "actions": "Actions"}
order = sorted(dirs)
plain = [d[0] for d in order if d[3] == 1]
scaled = [d[0] for d in order if d[3] > 1]
with open(f"{out}/index.theme", "w") as f:
    f.write(f"""[Icon Theme]
Name=Lin09
Comment=Glossy icons, drawn for Lin09
Inherits=oxygen,breeze,hicolor
Example=folder
DisplayDepth=32
LinkOverlay=emblem-symbolic-link
FollowsColorScheme=true
DesktopDefault=48
DesktopSizes=16,22,32,48,64,128,256
ToolbarDefault=22
ToolbarSizes=16,22,32,48
MainToolbarDefault=22
MainToolbarSizes=16,22,32,48
SmallDefault=16
SmallSizes=16,22,32,48
PanelDefault=32
PanelSizes=16,22,32,48,64,128,256
DialogDefault=32
DialogSizes=16,22,32,48,64,128,256
KDE-Extensions=.png,.svg

Directories={",".join(["tray/22"] + plain)}
ScaledDirectories={",".join(scaled)}

[tray/22]
Size=22
MinSize=16
MaxSize=64
Type=Scalable
Context=Status
""")
    for sub, context, size, scale in order:
        f.write(f"\n[{sub}]\nSize={size}\nContext={contexts[context]}\nType=Fixed\n" + (f"Scale={scale}\n" if scale > 1 else ""))
print(len(names), "names,", len({v[1] for v in names.values()}), "drawings,", trays, "tray signs")
