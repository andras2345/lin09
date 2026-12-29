#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Writes the Plasma style "lin09" (desktoptheme/lin09): every frame is drawn here, piece by piece, as KSvg wants it.
import gzip, json, os, sys
out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), '../desktoptheme/lin09')

class Sheet:
    def __init__(self): self.body, self.defs, self.y, self.n = [], [], 0, 0
    def grad(self, stops, x1, y1, x2, y2, radial=None):
        self.n += 1; i = f'grad{self.n}'
        st = ''.join(f'<stop offset="{o}" stop-color="{c}" stop-opacity="{a}"/>' for o, c, a in stops)
        if radial: self.defs.append(f'<radialGradient id="{i}" gradientUnits="userSpaceOnUse" cx="{radial[0]}" cy="{radial[1]}" r="{radial[2]}">{st}</radialGradient>')
        else: self.defs.append(f'<linearGradient id="{i}" gradientUnits="userSpaceOnUse" x1="{x1}" y1="{y1}" x2="{x2}" y2="{y2}">{st}</linearGradient>')
        return f'url(#{i})'
    def el(self, name, x, y, w, h, content):
        # the clear rectangle gives the piece its exact size
        self.body.append(f'<g id="{name}"><rect x="{x}" y="{y}" width="{w}" height="{h}" fill="#000" fill-opacity="0"/>{content}</g>')
    def hint(self, name, w=1, h=1):
        self.body.append(f'<rect id="{name}" x="{300 + len(self.body) % 40 * 40}" y="-40" width="{w}" height="{h}" fill="#f0f" fill-opacity="0.01"/>')
    def margins(self, prefix, l, t, r, b, kind='margin'):
        for side, v in (('left', l), ('top', t), ('right', r), ('bottom', b)):
            if v is None: continue
            self.hint(f'{prefix}hint-{side}-{kind}', v if side in ('left', 'right') else 4, v if side in ('top', 'bottom') else 4)
    def save(self, name):
        p = os.path.join(out, name + '.svgz'); os.makedirs(os.path.dirname(p), exist_ok=True)
        s = ('<svg xmlns="http://www.w3.org/2000/svg" version="1.1" width="800" height="%d" viewBox="0 -60 2400 %d">'
             '<style id="current-color-scheme" type="text/css">.ColorScheme-Text{color:#1a1a1a}.ColorScheme-Highlight{color:#3399ff}.ColorScheme-Background{color:#fff}</style>'
             '<defs>%s</defs>%s</svg>') % (self.y + 100, self.y + 100, ''.join(self.defs), ''.join(self.body))
        with open(p, 'wb') as f, gzip.GzipFile(filename='', mode='wb', fileobj=f, mtime=0) as g: g.write(s.encode())

def col(c):  # '#rrggbb' or ('#rrggbb', alpha) or 'hl' for the system's highlight colour
    return c if isinstance(c, tuple) else (c, 1)

def paint(c):
    c, a = col(c)
    return f'class="ColorScheme-Highlight" fill="currentColor" fill-opacity="{a}"' if c == 'hl' else f'fill="{c}" fill-opacity="{a}"'

def frame(s, prefix, r=3, t=None, stops=(('#fff'),), border=None, inner=None, w=32, h=32, layers=None, sides='tlbr', lines=None):
    """One nine-piece frame. stops: colours from top to bottom, evenly spread or (offset, colour). lines: further rings (inset, colour)."""
    t = t or max(2, r + 1); p = prefix + '-' if prefix else ''
    X, Y = 10, s.y + 10; s.y += 2 * t + h + 20
    if not isinstance(stops[0], tuple) or not isinstance(stops[0][0], (int, float)):
        n = len(stops); stops = [(i / (n - 1) if n > 1 else 0, c) for i, c in enumerate(stops)]
    first, last = stops[0][1], stops[-1][1]
    rings = ([(0, border)] if border else []) + ([(1, inner)] if inner else []) + list(lines or [])
    flat = len(stops) == 1
    def gradfill():
        if flat: return paint(first)
        if any(col(c)[0] == 'hl' for _, c in stops): return paint(first)
        return f'fill="{s.grad([(o, *col(c)) for o, c in stops], 0, Y + t, 0, Y + t + h)}"'
    def corner(name, fx, fy, fill):
        # drawn for the top left corner, mirrored by fx, fy
        x0 = X + (2 * t + w if fx else 0); y0 = Y + (2 * t + h if fy else 0); sx = -1 if fx else 1; sy = -1 if fy else 1
        P = lambda x, y: f'{x0 + sx * x},{y0 + sy * y}'
        sweep = 1 if fx == fy else 0
        c = ''
        if r > 0: c += f'<path d="M{P(0, t)} L{P(0, r)} A{r} {r} 0 0 {sweep} {P(r, 0)} L{P(t, 0)} L{P(t, t)} Z" {paint(fill)}/>'
        else: c += f'<rect x="{min(x0, x0 + sx * t)}" y="{min(y0, y0 + sy * t)}" width="{t}" height="{t}" {paint(fill)}/>'
        for i, b in rings:
            a, q = max(0, r - i), max(0, r - i - 1)
            o = i  # distance from the edge
            arc1 = f'A{a} {a} 0 0 {sweep} {P(o + a, o)}' if a else f'L{P(o, o)}'
            arc2 = f'A{q} {q} 0 0 {1 - sweep} {P(o + 1, o + 1 + q)}' if q else f'L{P(o + 1, o + 1)}'
            c += f'<path d="M{P(o, t)} L{P(o, o + a)} {arc1} L{P(t, o)} L{P(t, o + 1)} L{P(o + 1 + q, o + 1)} {arc2} L{P(o + 1, t)} Z" {paint(b)}/>'
        s.el(p + name, min(x0, x0 + sx * t), min(y0, y0 + sy * t), t, t, c)
    if t:
        corner('topleft', 0, 0, first); corner('topright', 1, 0, first); corner('bottomleft', 0, 1, last); corner('bottomright', 1, 1, last)
        def rect(x, y, a, b, f): return f'<rect x="{x}" y="{y}" width="{a}" height="{b}" {f}/>'
        c = rect(X + t, Y, w, t, paint(first)) + ''.join(rect(X + t, Y + i, w, 1, paint(b)) for i, b in rings); s.el(p + 'top', X + t, Y, w, t, c)
        yb = Y + t + h; c = rect(X + t, yb, w, t, paint(last)) + ''.join(rect(X + t, yb + t - 1 - i, w, 1, paint(b)) for i, b in rings); s.el(p + 'bottom', X + t, yb, w, t, c)
        c = rect(X, Y + t, t, h, gradfill()) + ''.join(rect(X + i, Y + t, 1, h, paint(b)) for i, b in rings); s.el(p + 'left', X, Y + t, t, h, c)
        xr = X + t + w; c = rect(xr, Y + t, t, h, gradfill()) + ''.join(rect(xr + t - 1 - i, Y + t, 1, h, paint(b)) for i, b in rings); s.el(p + 'right', xr, Y + t, t, h, c)
    s.el(p + 'center', X + t, Y + t, w, h, f'<rect x="{X + t}" y="{Y + t}" width="{w}" height="{h}" {gradfill()}/>')

def shadow(s, S=16, strength=.42, down=2, r=6, prefix='shadow'):
    """Soft shadow around a frame"""
    X, Y = 10, s.y + 10; w = h = 32; s.y += 2 * S + h + 20
    fall = [(0, 1), (.12, .80), (.28, .54), (.45, .32), (.62, .165), (.8, .06), (1, 0)]
    st = lambda k: [(o, '#00081a', round(a * strength * k, 4)) for o, a in fall]
    rev = lambda k: [(round(1 - o, 3), '#00081a', round(a * strength * k, 4)) for o, a in reversed(fall)]
    I = S + r  # the corner piece reaches under the rounded corner
    def g(name, x, y, a, b, fill): s.el(f'{prefix}-{name}', x, y, a, b, f'<rect x="{x}" y="{y}" width="{a}" height="{b}" fill="{fill}"/>')
    k1, k2 = .55, 1.0  # weaker at the top, light comes from above
    g('topleft', X, Y, S, S, s.grad(st(k1), 0, 0, 0, 0, (X + S, Y + S, S)))
    g('topright', X + S + w, Y, S, S, s.grad(st(k1), 0, 0, 0, 0, (X + S + w, Y + S, S)))
    g('bottomleft', X, Y + S + h, S, S, s.grad(st(k2), 0, 0, 0, 0, (X + S, Y + S + h, S)))
    g('bottomright', X + S + w, Y + S + h, S, S, s.grad(st(k2), 0, 0, 0, 0, (X + S + w, Y + S + h, S)))
    g('top', X + S, Y, w, S, s.grad(rev(k1), 0, Y, 0, Y + S)); g('bottom', X + S, Y + S + h, w, S, s.grad(st(k2), 0, Y + S + h, 0, Y + 2 * S + h))
    g('left', X, Y + S, S, h, s.grad(rev(.8), X, 0, X + S, 0)); g('right', X + S + w, Y + S, S, h, s.grad(st(.8), X + S + w, 0, X + 2 * S + w, 0))
    s.margins(prefix + '-', S, S, S, S)

INK = '#08204a'
NORMAL = [(0, '#f4f4f4'), (.49, '#ebebeb'), (.5, '#dddddd'), (1, '#cfcfcf')]
HOVER = [(0, '#eaf6fd'), (.49, '#d9f0fc'), (.5, '#bee6fd'), (1, '#a7d9f5')]
PRESSED = [(0, '#e0f1fb'), (.49, '#c4e5f6'), (.5, '#98d1ef'), (1, '#78bfe2')]

# ---- taskbar: only the place for the glass, the glass itself is drawn by the taskbar (it follows the window colour)
for folder in ('', 'solid/', 'translucent/', 'opaque/'):
    s = Sheet(); frame(s, '', r=0, t=2, stops=[('#000', 0)]); frame(s, 'mask', r=0, t=2, stops=['#000'])
    frame(s, 'thick', r=0, t=2, stops=[('#000', 0)])
    s.margins('', 0, 1, 0, 0); s.margins('thick-', 0, 1, 0, 0); s.hint('hint-tile-center'); s.save(folder + 'widgets/panel-background')

# ---- popups: a white sheet in a glass frame
GL = 6
def popup(name, solid):
    s = Sheet(); a = 1 if solid else .46
    glass = '#b5d3f2' if solid else 'hl'
    t = GL + 3; X, Y, w, h = 10, s.y + 10, 40, 40
    frame(s, '', r=7, t=t, stops=[(glass, a)], border=(INK, .78), inner=('#fff', .72), w=w, h=h)
    body = '#ffffff'
    # white part and the line around it, added to each piece
    def add(piece, extra):
        for i, e in enumerate(s.body):
            if e.startswith(f'<g id="{piece}">'): s.body[i] = e.replace('</g>', extra + '</g>'); return
    R = lambda x, y, a, b, c, o=1: f'<rect x="{x}" y="{y}" width="{a}" height="{b}" fill="{c}" fill-opacity="{o}"/>'
    x2, y2 = X + t + w, Y + t + h
    light = lambda x, y, a, b: R(x, y, a, b, '#fff', .30)
    add('center', R(X + t, Y + t, w, h, body))
    add('top', R(X + t, Y + 2, w, 3, '#fff', .28) + R(X + t, Y + GL, w, 1, '#fff', .6) + R(X + t, Y + GL + 1, w, 1, INK, .55) + R(X + t, Y + GL + 2, w, 1, body))
    add('bottom', R(X + t, y2, w, 1, body) + R(X + t, y2 + 1, w, 1, INK, .55) + R(X + t, y2 + 2, w, 1, '#fff', .6))
    add('left', R(X + GL, Y + t, 1, h, '#fff', .6) + R(X + GL + 1, Y + t, 1, h, INK, .55) + R(X + GL + 2, Y + t, 1, h, body))
    add('right', R(x2, Y + t, 1, h, body) + R(x2 + 1, Y + t, 1, h, INK, .55) + R(x2 + 2, Y + t, 1, h, '#fff', .6))
    add('topleft', R(X + GL, Y + GL, 3, 1, '#fff', .6) + R(X + GL, Y + GL + 1, 1, 2, '#fff', .6) + R(X + GL + 1, Y + GL + 1, 2, 1, INK, .55) + R(X + GL + 1, Y + GL + 2, 1, 1, INK, .55) + R(X + GL + 2, Y + GL + 2, 1, 1, body))
    add('topright', R(x2, Y + GL, 3, 1, '#fff', .6) + R(x2 + 2, Y + GL + 1, 1, 2, '#fff', .6) + R(x2, Y + GL + 1, 2, 1, INK, .55) + R(x2 + 1, Y + GL + 2, 1, 1, INK, .55) + R(x2, Y + GL + 2, 1, 1, body))
    add('bottomleft', R(X + GL, y2 + 2, 3, 1, '#fff', .6) + R(X + GL, y2, 1, 2, '#fff', .6) + R(X + GL + 1, y2 + 1, 2, 1, INK, .55) + R(X + GL + 1, y2, 1, 1, INK, .55) + R(X + GL + 2, y2, 1, 1, body))
    add('bottomright', R(x2, y2 + 2, 3, 1, '#fff', .6) + R(x2 + 2, y2, 1, 2, '#fff', .6) + R(x2, y2 + 1, 2, 1, INK, .55) + R(x2 + 1, y2, 1, 1, INK, .55) + R(x2, y2, 1, 1, body))
    frame(s, 'mask', r=7, t=t, stops=['#000'], w=w, h=h); shadow(s, 18, .5)
    m = t + 1; s.margins('', m, m, m, m); s.hint('hint-tile-center'); s.save(name)
for folder in ('', 'translucent/'): popup(folder + 'dialogs/background', False)
for folder in ('solid/', 'opaque/'): popup(folder + 'dialogs/background', True)

# ---- tooltips
for folder in ('', 'solid/', 'translucent/', 'opaque/'):
    s = Sheet(); frame(s, '', r=3, stops=['#ffffff', '#e4e5f0'], border='#767676'); frame(s, 'mask', r=3, stops=['#000']); shadow(s, 7, .30)
    s.margins('', 7, 5, 7, 5); s.save(folder + 'widgets/tooltip')

# ---- buttons
s = Sheet()
frame(s, 'normal', 3, stops=NORMAL, border='#8a8a8a', inner=('#fff', .85)); frame(s, 'hover', 3, stops=HOVER, border='#3c7fb1', inner=('#fff', .85))
frame(s, 'pressed', 3, stops=PRESSED, border='#2c628b', inner=('#2c628b', .28)); frame(s, 'focus', 3, stops=[('#fff', 0)], border='#3c7fb1', inner=('#48c8f8', .75))
frame(s, 'shadow', 3, stops=[('#000', 0)]); frame(s, 'mask-normal', 3, stops=['#000'])
frame(s, 'toolbutton-hover', 3, stops=[(0, '#fafdff'), (.49, '#e7f2fd'), (.5, '#d2e6fa'), (1, '#dcedfd')], border='#9dc1e6', inner=('#fff', .8))
frame(s, 'toolbutton-pressed', 3, stops=[(0, '#d6e6f7'), (.49, '#c4daf2'), (.5, '#aeccec'), (1, '#bed8f4')], border='#7aa4d0', inner=('#5a86b8', .2))
frame(s, 'toolbutton-focus', 3, stops=[('#fff', 0)], border='#9dc1e6')
for p in ('normal', 'hover', 'pressed', 'focus'): s.margins(p + '-', 8, 4, 8, 4)
for p in ('toolbutton-hover', 'toolbutton-pressed', 'toolbutton-focus'): s.margins(p + '-', 6, 4, 6, 4)
s.margins('shadow-', 0, 0, 0, 0); s.hint('normal-hint-compose-over-border'); s.hint('pressed-hint-compose-over-border'); s.save('widgets/button')

# ---- text fields
s = Sheet(); frame(s, 'base', 0, 2, stops=['#ffffff'], border='#abadb3'); frame(s, 'hover', 0, 2, stops=[('#fff', 0)], border='#7eb4ea'); frame(s, 'focus', 0, 2, stops=[('#fff', 0)], border='#3d7bad')
frame(s, 'focusframe', 0, 2, stops=[('#fff', 0)], border='#3d7bad')
for p in ('base', 'hover', 'focus', 'focusframe'): s.margins(p + '-', 5, 3, 5, 3)
s.hint('hint-tile-center'); s.save('widgets/lineedit')

# ---- entries in lists
SEL = ['#dcebfc', '#c1dbfc']; HOV = ['#fafbfd', '#ebf3fd']
s = Sheet(); frame(s, 'normal', 3, stops=[('#fff', 0)]); frame(s, 'hover', 3, stops=HOV, border='#b8d6fb', inner=('#fff', .75)); frame(s, 'selected', 3, stops=SEL, border='#84acdd', inner=('#fff', .55))
frame(s, 'selected+hover', 3, stops=['#d2e5fc', '#b2d2fa'], border='#7da2ce', inner=('#fff', .6)); s.hint('hint-tile-center'); s.save('widgets/viewitem')
s = Sheet(); frame(s, 'normal', 3, stops=[('#fff', 0)]); frame(s, 'hover', 3, stops=HOV, border='#b8d6fb', inner=('#fff', .75)); frame(s, 'pressed', 3, stops=SEL, border='#84acdd', inner=('#fff', .55))
frame(s, 'section', 0, 2, stops=[('#fff', 0)]); s.y += 10; s.el('separator', 10, s.y, 40, 1, f'<rect x="10" y="{s.y}" width="40" height="1" fill="#d6e3f1"/>'); s.y += 10
for p in ('normal', 'hover', 'pressed', 'section'): s.margins(p + '-', 6, 4, 6, 4)
s.hint('hint-tile-center'); s.save('widgets/listitem')

# ---- head and foot of popups
# They reach to the edge of the popup, so their own edge is empty: the glass frame has to stay visible there.
s = Sheet(); X, w, h, T = 10, 32, 32, GL + 2
def heading(name, stops, line, foot):
    Y = s.y + 10; s.y += T + h + 2 + 20
    top, bottom = (2, T) if foot else (T, 2)
    empty = lambda x, y, a, b: f'<rect x="{x}" y="{y}" width="{a}" height="{b}" fill="#fff" fill-opacity="0"/>'
    full = lambda x, y, a, b, c: f'<rect x="{x}" y="{y}" width="{a}" height="{b}" fill="{c}"/>'
    y1, y2 = Y + top, Y + top + h
    for side, x, a in (('left', X, T), ('right', X + T + w, T)):
        s.el(f'{name}-top{side}', x, Y, a, top, empty(x, Y, a, top)); s.el(f'{name}-{side}', x, y1, a, h, empty(x, y1, a, h)); s.el(f'{name}-bottom{side}', x, y2, a, bottom, empty(x, y2, a, bottom))
    x = X + T
    s.el(f'{name}-center', x, y1, w, h, f'<rect x="{x}" y="{y1}" width="{w}" height="{h}" fill="{s.grad([(0, stops[0], 1), (1, stops[1], 1)], 0, y1, 0, y2)}"/>')
    if foot: s.el(f'{name}-top', x, Y, w, 2, full(x, Y, w, 1, line) + full(x, Y + 1, w, 1, '#ffffff')); s.el(f'{name}-bottom', x, y2, w, T, empty(x, y2, w, T))
    else: s.el(f'{name}-top', x, Y, w, T, empty(x, Y, w, T)); s.el(f'{name}-bottom', x, y2, w, 2, full(x, y2, w, 1, stops[1]) + full(x, y2 + 1, w, 1, line))
heading('header', ('#ffffff', '#f2f7fd'), '#ccdbeb', False); heading('footer', ('#f1f5fb', '#e9f0f9'), '#ccd9ea', True)
s.margins('', 2, 2, 2, 2); s.hint('hint-stretch-borders'); s.save('widgets/plasmoidheading')

# ---- tabs
s = Sheet()
for side in ('north', 'south', 'east', 'west'):
    if side == 'north': frame(s, f'{side}-active-tab', 3, stops=['#ffffff', '#e6f0fb'], border='#a3bcd8', inner=('#fff', .8))
    else: frame(s, f'{side}-active-tab', 3, stops=[(0, ('#eaf5ff', .55)), (.49, ('#d5e9fb', .30)), (.5, ('#b9d8f4', .20)), (1, ('#d5ecff', .42))], border=('#e8f4ff', .75), inner=('#fff', .28)) # on the taskbar, so glass
    s.margins(f'{side}-active-tab-', 6, 4, 6, 4)
s.hint('hint-tile-center'); s.save('widgets/tabbar')

# ---- progress and meters: green like Windows 7
s = Sheet(); frame(s, 'bar-inactive', 2, 3, stops=[(0, '#f6f6f6'), (.49, '#e4e4e4'), (.5, '#cfcfcf'), (1, '#dcdcdc')], border='#b2b2b2', inner=('#fff', .7), h=10)
frame(s, 'bar-active', 2, 3, stops=[(0, '#cdf3cf'), (.49, '#73dc7a'), (.5, '#1fbf2c'), (1, '#4fd659')], border='#0f9a1c', inner=('#fff', .35), h=10)
s.hint('hint-bar-size', 13, 13); s.hint('hint-tile-center'); s.save('widgets/bar_meter_horizontal')
s = Sheet(); frame(s, 'bar-inactive', 2, 3, stops=['#e6e6e6', '#d6d6d6'], border='#b2b2b2'); frame(s, 'bar-active', 2, 3, stops=['#7fe086', '#28c236'], border='#0f9a1c')
s.hint('hint-bar-size', 13, 13); s.hint('hint-tile-center'); s.save('widgets/bar_meter_vertical')

# ---- sliders: thin groove, pointed thumb
s = Sheet(); frame(s, 'groove', 1, 2, stops=['#dfe5ec', '#f4f7fa'], border='#a4abb4', w=16, h=1); frame(s, 'groove-highlight', 1, 2, stops=['#4aa8ee', '#86ccff'], border='#3079b4', w=16, h=1)
def thumb(name, y, st, line, vertical):
    x = 10; w, h = 11, 20
    d = 'M1.5,.5 H9.5 L10.5,1.5 V13.5 L5.5,19.5 L.5,13.5 V1.5 Z'
    g = s.grad(st, 0, y, 0, y + h)
    gi = f'<g transform="translate({x},{y})"><path d="M1,0 H10 L11,1 V13.7 L5.5,20 L0,13.7 V1 Z" fill="{line}"/><path d="M1.4,1 H9.6 L10,1.4 V13.3 L5.5,18.5 L1,13.3 V1.4 Z" fill="#fff"/></g><path transform="translate({x},{y})" d="M2,2 H9 V12.9 L5.5,17 L2,12.9 Z" fill="{g}"/>'
    if vertical: gi = f'<g transform="translate({x},{y + 11}) rotate(-90) translate({-x},{-y})">{gi}</g>'; s.el(name, x, y, 20, 11, gi)
    else: s.el(name, x, y, w, h, gi)
yy = s.y + 10
N = [(0, '#f4f6f8', 1), (.5, '#e6e9ed', 1), (.52, '#d4d8de', 1), (1, '#c3c9d1', 1)]; H = [(0, '#e6f6ff', 1), (.5, '#c6ebfd', 1), (.52, '#9bdcf9', 1), (1, '#6cc6ee', 1)]
for v in ('horizontal', 'vertical'):
    thumb(f'{v}-slider-handle', yy, N, '#707a86', v == 'vertical'); yy += 26; thumb(f'{v}-slider-hover', yy, H, '#3c7fb1', v == 'vertical'); yy += 26; thumb(f'{v}-slider-focus', yy, H, '#3c7fb1', v == 'vertical'); yy += 26
    s.el(f'{v}-slider-shadow', 60, yy, 11, 20, ''); yy += 26
s.y = yy; s.hint('hint-handle-size', 20, 20); s.hint('hint-tile-center'); s.save('widgets/slider')

# ---- scroll bars
s = Sheet(); SB = 17
for o in ('vertical', 'horizontal'):
    frame(s, f'background-{o}', 0, 2, stops=['#f0f0f0']); s.margins(f'background-{o}-', 0, 0, 0, 0, 'inset')
    ST = [(0, '#f5f5f5'), (.49, '#e9e9ea'), (.5, '#d9dadb'), (1, '#c4c5c7')]
frame(s, 'slider', 2, 3, stops=ST, border='#979797', inner=('#fff', .8)); frame(s, 'mouseover-slider', 2, 3, stops=HOVER, border='#3c7fb1', inner=('#fff', .8)); frame(s, 'sunken-slider', 2, 3, stops=PRESSED, border='#2c628b')
for p in ('slider', 'mouseover-slider', 'sunken-slider'): s.margins(p + '-', 1, 1, 1, 1, 'inset')
s.hint('hint-scrollbar-size', 13, 13); s.hint('hint-tile-center'); s.save('widgets/scrollbar')

# ---- check marks, radio buttons, switches
s = Sheet(); y = 10
s.el('checkbox', 10, y, 13, 13, f'<path transform="translate(10,{y})" d="M2.6,6.2 L4.2,4.7 L5.7,7.4 L9.6,1.8 L11.2,2.6 L6.2,11.2 L5.2,11.2 Z" fill="#21439c"/>')
s.el('radiobutton', 40, y, 13, 13, f'<circle cx="46.5" cy="{y + 6.5}" r="3.2" fill="{s.grad([(0, "#8fd8f8", 1), (1, "#0f63a8", 1)], 0, y + 3, 0, y + 10)}"/>'); s.y = 40; s.save('widgets/checkmarks')
s = Sheet(); y = 10
def radio(name, x, line, st): s.el(name, x, y, 13, 13, f'<circle cx="{x + 6.5}" cy="{y + 6.5}" r="6.5" fill="{line}"/><circle cx="{x + 6.5}" cy="{y + 6.5}" r="5.5" fill="{s.grad(st, 0, y, 0, y + 13)}"/>')
radio('normal', 10, '#8e8f8f', [(0, '#cfd3d8', 1), (1, '#f8f8f8', 1)]); radio('hover', 40, '#3c7fb1', [(0, '#a9dcf8', 1), (1, '#f2faff', 1)]); radio('focus', 70, '#3c7fb1', [(0, '#cfe9f8', 1), (1, '#f8fcff', 1)])
radio('checked', 100, '#8e8f8f', [(0, '#cfd3d8', 1), (1, '#f8f8f8', 1)]); s.el('shadow', 130, y, 13, 13, '')
s.el('symbol', 160, y, 13, 13, f'<circle cx="166.5" cy="{y + 6.5}" r="3.2" fill="{s.grad([(0, "#8fd8f8", 1), (1, "#0f63a8", 1)], 0, y + 3, 0, y + 10)}"/>'); s.hint('hint-size', 13, 13); s.y = 40; s.save('widgets/radiobutton')
s = Sheet(); frame(s, 'inactive', 3, 4, stops=['#cfd3d8', '#eceef0'], border='#8e969e', w=24, h=10); frame(s, 'active', 3, 4, stops=['#3f97dc', '#7cc6fa'], border='#2f6da0', w=24, h=10)
y = s.y + 10
def knob(name, x, st, line): s.el(name, x, y, 18, 18, f'<rect x="{x}" y="{y}" width="18" height="18" rx="3" fill="{line}"/><rect x="{x + 1}" y="{y + 1}" width="16" height="16" rx="2" fill="#fff"/><rect x="{x + 2}" y="{y + 2}" width="14" height="14" rx="1" fill="{s.grad([(o, *col(c)) for o, c in st], 0, y, 0, y + 18)}"/>')
knob('handle', 10, NORMAL, '#707070'); knob('handle-hover', 40, HOVER, '#3c7fb1'); knob('handle-pressed', 70, PRESSED, '#2c628b'); knob('handle-focus', 100, HOVER, '#3c7fb1'); s.el('handle-shadow', 130, y, 18, 18, '')
s.y = y + 20; s.hint('hint-bar-size', 18, 18); s.hint('hint-stretch-borders'); s.save('widgets/switch')

# ---- lines
s = Sheet(); s.el('horizontal-line', 10, 10, 60, 1, '<rect x="10" y="10" width="60" height="1" fill="#d3dfec"/>'); s.el('vertical-line', 80, 10, 1, 60, '<rect x="80" y="10" width="1" height="60" fill="#d3dfec"/>'); s.y = 80; s.save('widgets/line')

# ---- widgets on the desktop: a dark sheet of glass
for n in ('widgets/background', 'widgets/translucentbackground', 'translucent/widgets/background', 'solid/widgets/background', 'opaque/widgets/background'):
    s = Sheet(); frame(s, '', r=6, t=8, stops=[('#ffffff', .86), ('#f3f7fc', .86)], border=(INK, .55), inner=('#fff', .9)); shadow(s, 12, .36); frame(s, 'mask', r=6, t=8, stops=['#000'])
    s.margins('', 8, 8, 8, 8); s.hint('hint-stretch-borders'); s.save(n)

# ---- round light under small buttons
s = Sheet(); y = 10
for i, (n, a) in enumerate((('normal', 0), ('hover', .8), ('pressed', 1), ('focus', .6))):
    for j, z in enumerate((16, 22, 24)):
        x = 10 + j * 40; c = '' if not a else f'<circle cx="{x + z / 2}" cy="{y + z / 2}" r="{z / 2}" fill="#9dc1e6" fill-opacity="{a}"/><circle cx="{x + z / 2}" cy="{y + z / 2}" r="{z / 2 - 1}" fill="#eaf5ff" fill-opacity="{a}"/>'
        s.el(f'{z}-{z}-{n}', x, y, z, z, c)
        if z == 22: s.el(n, x + 100, y, z, z, c.replace(f'cx="{x + z / 2}"', f'cx="{x + 100 + z / 2}"'))
    y += 40
s.y = y; s.save('widgets/actionbutton')

with open(os.path.join(out, 'metadata.json'), 'w') as f:
    json.dump({"KPlugin": {"Authors": [{"Name": "Lin09"}], "Category": "", "Description": "Glass taskbar and popups", "EnabledByDefault": True, "Id": "lin09", "License": "GPL", "Name": "Lin09 Aero", "Version": "1.0"}, "X-Plasma-API-Minimum-Version": "6.0"}, f, indent=4)
with open(os.path.join(out, 'plasmarc'), 'w') as f:
    f.write('[Wallpaper]\ndefaultWallpaperTheme=Lin09\ndefaultFileSuffix=.png\ndefaultWidth=1920\ndefaultHeight=1080\n\n[ContrastEffect]\nenabled=false\n\n[BlurBehindEffect]\nenabled=true\n\n[AdaptiveTransparency]\nenabled=true\n')
