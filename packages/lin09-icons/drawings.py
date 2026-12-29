# SPDX-License-Identifier: GPL-2.0-or-later
"""The Lin09 icons as SVG, drawn on a 48 x 48 grid. All of them are our own drawings."""
import json, math, os, re

BASE = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "first-drawings.json")))
D = {}  # name -> drawing


def lg(i, a, b, x2=0, y2=1, mid=""):
    return (f'<linearGradient id="{i}" x1="0" y1="0" x2="{x2}" y2="{y2}"><stop offset="0" stop-color="{a}"/>{mid}'
            f'<stop offset="1" stop-color="{b}"/></linearGradient>')


DEFS = BASE["DEFS"] + "".join([
    lg("paper", "#ffffff", "#dfe7f1", 1, 1), lg("pur", "#dcc4ff", "#6a2fb8"), lg("teal", "#b8f2ee", "#0f8a8a"), lg("pink", "#ffd0e4", "#c82a78"),
    lg("sky", "#4a9fe8", "#d8f0fb"), lg("grass", "#a8dc5a", "#3f8f1e"), lg("felt", "#3fa85a", "#0f5a2c"), lg("ink", "#4d6fa8", "#132c5c"),
    lg("sun", "#ffe89a", "#ff8a1e"), lg("orgV", "#ffc65a", "#d9480a"), lg("keys", "#f7f9fb", "#c3ccd6"), lg("brick", "#f0a07a", "#a83a1c"),
    lg("blk", "#7a828e", "#1a1e26", 0, 1, '<stop offset=".5" stop-color="#3a414c"/><stop offset=".51" stop-color="#22272f"/>'),
    lg("wall", "#2aa7e8", "#0d4fa6", 1, 1, '<stop offset=".7" stop-color="#12907c"/>'), lg("disc", "#ffffff", "#a9b4c0", 1, 1),
    lg("cream", "#fff3da", "#ecc78c", 1, 1), lg("cream2", "#f3d9a8", "#c99a58", 0, 1), lg("tile", "#e8593a", "#a82410", 1, 1), lg("slate", "#8d9ca8", "#4a5a66", 1, 1), lg("membrane", "#aab5bf", "#e9eef2", 1, 1),
    lg("plugS", "#c9c9de", "#6f7092", 1, 0), lg("cellG", "#f2f4f6", "#b4bac1", 1, 0, '<stop offset=".6" stop-color="#dfe3e7"/>'), lg("bin", "#ffffff", "#9aa5b1", 1, 0, '<stop offset=".5" stop-color="#e9edf1"/>'),
    lg("band", "#ff9a1c", "#ff9a1c", 1, 0, '<stop offset=".35" stop-color="#f58211"/><stop offset=".68" stop-color="#ffe9bd"/><stop offset=".85" stop-color="#ffb040"/>'),
    lg("cash", "#d8cf5a", "#8f8118", 1, 1, '<stop offset=".5" stop-color="#b5a52a"/>'), lg("night", "#39424f", "#10141b", 0, 1), lg("sunny", "#ffb52e", "#ffe44a", 0, 1, '<stop offset=".45" stop-color="#ffd21f"/>'),
    '<radialGradient id="spark"><stop offset="0" stop-color="#fff"/><stop offset=".4" stop-color="#fff" stop-opacity=".75"/><stop offset="1" stop-color="#fff" stop-opacity="0"/></radialGradient>',
    '<radialGradient id="rbg" cx=".5" cy=".5" r=".5"><stop offset="0" stop-color="#fff"/><stop offset=".8" stop-color="#cfd8e2"/><stop offset="1" stop-color="#8f9ba8"/></radialGradient>',
])


def sh(cx, cy, rx, ry=2.4):
    return f'<ellipse cx="{cx}" cy="{cy}" rx="{rx}" ry="{ry}" fill="#000" opacity=".2"/>'


def at(s, x, y, k, more=""):
    return f'<g transform="translate({x} {y}) scale({k}) {more}">{s}</g>'


def gloss(d, o=.45):
    return f'<path d="{d}" fill="#fff" opacity="{o}"/>'


def page(x=11, y=4, w=26, h=39, f=8, fill="paper"):
    """A sheet with a folded corner."""
    return (sh(x + w / 2 + .5, y + h + .6, w / 2 + 1, 2) + f'<path d="M{x} {y}h{w - f}l{f} {f}v{h - f}h-{w}z" fill="url(#{fill})" stroke="#8a97a8" stroke-width=".9"/>'
            f'<path d="M{x + w - f} {y}v{f}h{f}z" fill="#c3cfdd" stroke="#8a97a8" stroke-width=".7" stroke-linejoin="round"/>')


def lines(x, y, w, n, step=3.6, c="#8fa9c8", sw=1.1, last=.6):
    return "".join(f'<path d="M{x} {y + i * step:.1f}h{w if i < n - 1 else w * last:.1f}" stroke="{c}" stroke-width="{sw}"/>' for i in range(n))


def folder(content="", f="yF", b="yB", sk="#a87f24", front=""):
    """The approved folder, with something in it (between back and front) or on it."""
    return (sh(27, 44.5, 15) + f'<path d="M8 8l12-2 3 4 17 1v29L8 43z" fill="url(#{b})" stroke="{sk}" stroke-width=".8"/>'
            + (content or '<path d="M12 12.500l25 1v24l-25 2.500z" fill="#fff" stroke="#c4c4c4" stroke-width=".5"/>')
            + f'<path d="M8 14l24 3.500 3 27.500-25-2z" fill="url(#{f})" stroke="{sk}" stroke-width=".8"/>' + gloss("M9 15l22 3.300.8 7C22 24 14 26 9.800 30z", .4) + front)


def bust(cx, cy, k=1.0, shirt="bl", line="#1c4f94", hair="#8a5a2c"):
    return (f'<g transform="translate({cx} {cy}) scale({k})"><path d="M-12 19c0-9 5-12 12-12s12 3 12 12z" fill="url(#{shirt})" stroke="{line}" stroke-width=".9"/>'
            f'<path d="M-10 17c.5-6 4-8 10-8s9.500 2 10 8q-10-5-20 0z" fill="#fff" opacity=".35"/><path d="M-4 5h8v5q-4 4-8 0z" fill="#e8b88a"/>'
            f'<ellipse cx="0" cy="-1" rx="7.200" ry="8.600" fill="#f7d2ac" stroke="#b57a45" stroke-width=".8"/><path d="M-7.500 0c-1-8 3-11 7.500-11s8.500 3 7.500 11c-2-5-4-6-7.500-6s-5.500 1-7.500 6z" fill="{hair}"/>'
            f'<ellipse cx="-2" cy="-8" rx="3.500" ry="1.600" fill="#fff" opacity=".35"/></g>')


# Every monitor is seen a little from the left. Its corners: top left, top right, bottom right, bottom left.
CORNERS = (8.4, 2.4), (42.6, 6.2), (38.8, 33.2), (4.4, 26.8)


def spot(u, v):
    """A place on the front of the monitor: 0, 0 is the top left corner, 1, 1 the bottom right one."""
    k = (1 - u) * (1 - v), u * (1 - v), u * v, (1 - u) * v
    return tuple(sum(w * c[i] for w, c in zip(k, CORNERS)) for i in (0, 1))


def quad(*spots):
    return "M" + "L".join(f"{x:.2f} {y:.2f}" for x, y in (spot(*s) for s in spots)) + "z"


FRONT = quad((.052, .062), (.948, .062), (.948, .872), (.052, .872))  # the screen inside the frame
DEFS += (lg("frm", "#ffffff", "#aeb7c0", 1, 1, '<stop offset=".55" stop-color="#dde2e7"/>') + lg("frmS", "#cfd5db", "#7f8a95") + f'<clipPath id="pane"><path d="{FRONT}"/></clipPath>'
         + lg("cob", "#1c35ea", "#04086e", .12, 1, '<stop offset=".5" stop-color="#0d1cc4"/>')
         + '<linearGradient id="swp" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#fff" stop-opacity=".95"/><stop offset=".45" stop-color="#c3d3ff" stop-opacity=".75"/><stop offset="1" stop-color="#5a74ff" stop-opacity="0"/></linearGradient>')


def matrix():
    """Puts what is drawn for the rectangle 7, 8 to 41, 32 on the screen."""
    (ax, ay), (bx, by), (cx, cy), (dx, dy) = (spot(u, v) for u, v in ((.052, .062), (.948, .062), (.948, .872), (.052, .872)))
    m = [(bx - ax + cx - dx) / 68, (by - ay + cy - dy) / 68, (dx - ax + cx - bx) / 48, (dy - ay + cy - by) / 48]
    return "matrix({:.4f} {:.4f} {:.4f} {:.4f} {:.3f} {:.3f})".format(*m, (ax + bx + cx + dx) / 4 - m[0] * 24 - m[2] * 20, (ay + by + cy + dy) / 4 - m[1] * 24 - m[3] * 20)


def monitor(inner="", stand=True):
    """A flat monitor with a silver frame and a shining blue screen. A picture can stand on the blue or bring its own ground."""
    side = [spot(1, 0), spot(1, 1)]
    ground = re.match(r'<rect x="7" y="8" width="34" height="24" fill="([^"]+)"/>', inner)
    out = ""
    if stand:
        out += ('<ellipse cx="25" cy="40.300" rx="12.600" ry="4.100" fill="url(#sil)" stroke="#75808b" stroke-width=".7"/><ellipse cx="24.500" cy="39.500" rx="10.200" ry="2.700" fill="#fff" opacity=".5"/>'
                '<path d="M20 29h9.500l.8 9.800q-5.500 2-11.300 0z" fill="url(#silD)" stroke="#75808b" stroke-width=".6"/>')
    out += (f'<path d="M{side[0][0]} {side[0][1]}l1.700 .9L{side[1][0] + 1.500} {side[1][1] + 1.100}L{side[1][0]} {side[1][1]}z" fill="url(#frmS)" stroke="#75808b" stroke-width=".6" stroke-linejoin="round"/>'
            f'<path d="{quad((0, 0), (1, 0), (1, 1), (0, 1))}" fill="url(#frm)" stroke="#75808b" stroke-width=".8" stroke-linejoin="round"/>'
            f'<path d="{FRONT}" fill="{ground[1] if ground else "url(#cob)"}" stroke="#141a4a" stroke-width=".5"/>')
    if ground:
        return out + (f'<g clip-path="url(#pane)"><g transform="{matrix()}">{inner}</g></g>'
                      f'<path d="{quad((.40, .062), (.948, .062), (.948, .872), (.55, .872))}" fill="url(#swp)" opacity=".28"/>')
    out += (f'<path d="{quad((.47, .062), (.948, .062), (.948, .872), (.60, .872))}" fill="url(#swp)"/>'
            f'<path d="{quad((.052, .40), (.21, .872), (.052, .872))}" fill="#fff" opacity=".16"/>')
    if inner:
        out += f'<g clip-path="url(#pane)"><g transform="{matrix()}">{inner}</g></g>'
    return out


PC = monitor()


def screen(inner, stand=True):
    """A monitor that shows something: a picture drawn for the rectangle 7, 8 to 41, 32"""
    return sh(27, 43.2, 15) + monitor(inner, stand)


def plane(*corners):
    """A flat thing seen at an angle: top left, top right, bottom right, bottom left. Gives paths for places on it."""
    def path(*spots):
        found = []
        for u, v in spots:
            k = (1 - u) * (1 - v), u * (1 - v), u * v, (1 - u) * v
            found.append("{:.2f} {:.2f}".format(*(sum(w * c[i] for w, c in zip(k, corners)) for i in (0, 1))))
        return "M" + "L".join(found) + "z"
    return path


def patch(flat, u1, v1, u2, v2):
    return flat((u1, v1), (u2, v1), (u2, v2), (u1, v2))


def photo(x, y, w, h, rot=0):
    m = 1.8
    return (f'<g transform="rotate({rot} {x + w / 2} {y + h / 2})"><rect x="{x}" y="{y}" width="{w}" height="{h}" fill="#fff" stroke="#93a0b0" stroke-width=".7"/>'
            f'<rect x="{x + m}" y="{y + m}" width="{w - 2 * m}" height="{h - 2 * m}" fill="url(#sky)"/>'
            f'<circle cx="{x + w * .72}" cy="{y + h * .34}" r="{h * .1}" fill="#fff3b0"/>'
            f'<path d="M{x + m} {y + h * .72}q{w * .22} {-h * .28} {w * .42} {-h * .06}t{w - 2 * m - w * .42} {-h * .08}V{y + h - m}H{x + m}z" fill="url(#grass)"/>'
            f'<path d="M{x + m} {y + h * .84}q{w * .3} {-h * .16} {w - 2 * m} {h * .02}V{y + h - m}H{x + m}z" fill="#2f7f1c" opacity=".7"/></g>')


def disc(cx, cy, r):
    return (f'<circle cx="{cx}" cy="{cy}" r="{r}" fill="url(#disc)" stroke="#6b7480" stroke-width=".8"/>'
            f'<path d="M{cx} {cy}L{cx + r * .3:.1f} {cy - r * .95:.1f}A{r} {r} 0 0 1 {cx + r * .9:.1f} {cy - r * .42:.1f}z" fill="#bff0c8" opacity=".85"/>'
            f'<path d="M{cx} {cy}L{cx - r * .3:.1f} {cy + r * .95:.1f}A{r} {r} 0 0 1 {cx - r * .9:.1f} {cy + r * .42:.1f}z" fill="#f6c8ec" opacity=".8"/>'
            f'<path d="M{cx} {cy}L{cx + r * .9:.1f} {cy - r * .42:.1f}A{r} {r} 0 0 1 {cx + r * .99:.1f} {cy + r * .1:.1f}z" fill="#bfe0ff" opacity=".85"/>'
            f'<circle cx="{cx}" cy="{cy}" r="{r * .3:.1f}" fill="#e6ecf3" stroke="#6b7480" stroke-width=".6"/><circle cx="{cx}" cy="{cy}" r="{r * .12:.1f}" fill="#fff" stroke="#6b7480" stroke-width=".5"/>')


def note(x, y, k, g="bl", st="#0b469a"):
    return at(f'<path d="M9 4.500l11-2.300v13.300a3 3 0 1 1-2-2.830V7l-7 1.500V18a3 3 0 1 1-2-2.830z" fill="url(#{g})" stroke="{st}" stroke-width=".6"/>', x, y, k)


def globe(cx, cy, r):
    k = r / 15
    return (f'<circle cx="{cx}" cy="{cy}" r="{r}" fill="url(#glb)" stroke="#0a3a94" stroke-width=".7"/><g transform="translate({cx - r} {cy - r}) scale({k:.3f})" fill="url(#grn)" stroke="#1d7a12" stroke-width=".4">'
            '<path d="M5 8c3-4 9-5 11-2s-1 5-4 6-3 6-6 5-4-5-1-9z"/><path d="M18 17c3-2 8-1 9 2s-2 8-5 8-6-7-4-10z"/><path d="M20 4c2-1 5 0 6 2s-3 3-5 2-2-3-1-4z"/></g>'
            f'<ellipse cx="{cx - r * .15}" cy="{cy - r * .45}" rx="{r * .7}" ry="{r * .42}" fill="url(#gls)"/>')


def ball(g, line, mark, cx=24, cy=23, r=19):
    """Round sign with a mark on it."""
    return (sh(cx, cy + r + 1.6, r * .75) + f'<circle cx="{cx}" cy="{cy}" r="{r}" fill="url(#{g})" stroke="{line}" stroke-width="1"/><circle cx="{cx}" cy="{cy}" r="{r - 1.4}" fill="none" stroke="#fff" stroke-width="1" opacity=".55"/>'
            + mark + f'<path d="M{cx - r * .86:.1f} {cy - r * .1:.1f}A{r * .87:.1f} {r * .87:.1f} 0 0 1 {cx + r * .86:.1f} {cy - r * .1:.1f}Q{cx} {cy - r * .42:.1f} {cx - r * .86:.1f} {cy - r * .1:.1f}z" fill="#fff" opacity=".42"/>')


def shield(l, r, line, mark=""):
    return (sh(24, 45, 11) + '<path d="M24 3c5 3.500 11 5 17 5 .5 17-4 29-17 36C11 37 6.500 25 7 8c6 0 12-1.500 17-5z" fill="url(#sil)" stroke="#5f6976" stroke-width=".9"/>'
            f'<path d="M24 6.500V41C13.500 35 9.700 24.500 10 11c5-.3 10-1.800 14-4.500z" fill="url(#{l})"/><path d="M24 6.500c4 2.700 9 4.200 14 4.500.3 13.500-3.500 24-14 30z" fill="url(#{r})"/>'
            f'<path d="M24 6.500c4 2.700 9 4.200 14 4.500.3 13.500-3.500 24-14 30C13.500 35 9.700 24.500 10 11c5-.3 10-1.800 14-4.500z" fill="none" stroke="{line}" stroke-width=".8"/>'
            + mark + gloss("M24 6.500c4 2.700 9 4.200 14 4.500q.1 5-.6 9Q24 17 10.600 20q-.7-4-.6-9c5-.3 10-1.800 14-4.500z", .38))


CHECK = '<path d="M15 24l6.500 7.500L34 15.500" fill="none" stroke="#fff" stroke-width="5" stroke-linecap="round" stroke-linejoin="round"/>'
CROSS = '<path d="M17 16l14 14M31 16L17 30" fill="none" stroke="#fff" stroke-width="5" stroke-linecap="round"/>'
QUEST = '<path d="M18 17.500c0-8 12.500-8 12.500 0 0 5-6.300 5-6.300 10" fill="none" stroke="#fff" stroke-width="4.400" stroke-linecap="round"/><circle cx="24.200" cy="34" r="2.700" fill="#fff"/>'
INFO = '<circle cx="24" cy="13.500" r="3" fill="#fff"/><path d="M20 20h6v12.500M19.500 33.500h10" fill="none" stroke="#fff" stroke-width="4.200"/>'
WARN = '<path d="M24 16v11.500" stroke="#3a2a00" stroke-width="4.600" stroke-linecap="round"/><circle cx="24" cy="34.500" r="2.700" fill="#3a2a00"/>'
ARROW = '<path d="M-6-8h6v-7l11 11-11 11v-7h-6z" fill="url(#grn)" stroke="#1d7a12" stroke-width=".9"/>'


def tri(mark):
    return (sh(24, 44, 17) + '<path d="M24 4q2 0 3 2l17 32q2 4-2.500 4h-35Q2 42 4 38L21 6q1-2 3-2z" fill="url(#gold)" stroke="#a86a00" stroke-width="1.100"/>'
            '<path d="M24 6.500q.8 0 1.400 1.200l16 30.500q.8 1.800-1 1.800H7.600q-1.800 0-1-1.800l16-30.500Q23.200 6.500 24 6.500z" fill="none" stroke="#fff" stroke-width=".9" opacity=".7"/>' + mark
            + gloss("M24 6.500q.8 0 1.400 1.200l9 17.500Q24 21 13.600 25.200l9-17.500Q23.200 6.500 24 6.500z", .4))


# ---- folders and places --------------------------------------------------------------------------------------------
D["folder"] = BASE["W_fold"]
D["folder-open"] = (sh(25, 44.5, 17) + '<path d="M7 9l12-2 3 4 17 1v28L8 43z" fill="url(#yB)" stroke="#a87f24" stroke-width=".8"/><path d="M11 13.500l25 1v24l-25 2.500z" fill="#fff" stroke="#c4c4c4" stroke-width=".5"/>'
                    '<path d="M14 21h32l-7 22.500-31-1z" fill="url(#yF)" stroke="#a87f24" stroke-width=".8"/>' + gloss("M15 22h29.500l-2 6.500Q28 26 11.500 33z", .4))
SHEET = '<path d="M13 6l19 1.500 5 5v26l-24 1.500z" fill="#fff" stroke="#9fb0c4" stroke-width=".6"/>'
D["folder-documents"] = folder(SHEET + '<path d="M16 10.500l15 1M16 14l18 1.200" stroke="#7fa6d6" stroke-width="1.300"/>')
D["folder-pictures"] = folder(at(photo(12, 4, 27, 22, 3), 0, 0, 1))
D["folder-music"] = folder(front=note(20, 14, 1.25))
FILM = ('<g transform="rotate(-6 31 29)"><rect x="21" y="19" width="21" height="22" rx="1" fill="url(#dark)" stroke="#0a0d12" stroke-width=".6"/><rect x="25" y="21" width="13" height="8" fill="url(#sky)"/><rect x="25" y="31" width="13" height="8" fill="url(#sun)"/>'
        + "".join(f'<rect x="{x}" y="{20.5 + i * 4}" width="2" height="2.200" rx=".4" fill="#e8edf3"/>' for x in (22, 39) for i in range(5)) + "</g>")
D["folder-videos"] = folder(front=FILM)
D["folder-download"] = BASE["W_dlf"]
D["user-home"] = folder(front=bust(32, 28, .92))
D["folder-remote"] = folder(front=globe(32, 32, 10.5))
D["folder-favorites"] = folder(front=at(BASE["W_star"], 18, 17, .58))
CLOCK = ('<circle cx="32" cy="31" r="11" fill="url(#rbg)" stroke="#51606f" stroke-width="1"/><circle cx="32" cy="31" r="8.600" fill="#fff" stroke="#9fb0c4" stroke-width=".6"/><path d="M32 25v6l4.500 3" fill="none" stroke="#1c3f7a" stroke-width="1.700" stroke-linecap="round"/>')
D["folder-recent"] = folder(front=CLOCK)
D["folder-public"] = folder(front=bust(27, 30, .7, "grn", "#1d7a12", "#4a3a2a") + bust(37, 31, .75))
D["folder-library"] = BASE["W_lib"]
D["folder-games"] = folder(front='<g transform="translate(17 21) scale(.6)">@PAD@</g>')
D["folder-zip"] = folder(front='<path d="M25 17.500l.5 26" stroke="#6b5520" stroke-width="3.600"/><path d="M25 18l.5 25" stroke="#ffe9a8" stroke-width="2.600" stroke-dasharray="1.300 1.300"/><path d="M23 28l5-.2.500 7-5.500.2z" fill="url(#silD)" stroke="#525c68" stroke-width=".6"/>')
# a bin of glass with a silver rim and foot, three arrows on its front
DEFS += (lg("bin", "#ffffff", "#ffffff", 1, 0, '<stop offset=".16" stop-color="#d6eafc" stop-opacity=".62"/><stop offset=".5" stop-color="#a9cdee" stop-opacity=".42"/><stop offset=".86" stop-color="#d9ecfd" stop-opacity=".62"/>')
         + lg("rim", "#ffffff", "#8a959f", 1, 0, '<stop offset=".3" stop-color="#9aa5af"/><stop offset=".55" stop-color="#f7f9fa"/><stop offset=".8" stop-color="#6c7781"/>')
         + lg("foot", "#ffffff", "#7c8790", 1, 0, '<stop offset=".35" stop-color="#c4ccd3"/><stop offset=".6" stop-color="#eef1f3"/><stop offset=".85" stop-color="#59636c"/>'))
ROUND = '<g fill="none" stroke="#1f62c4" stroke-width="3.100">' + "".join(f'<g transform="rotate({r})"><path d="M-5.600-1.600A5.800 5.800 0 0 1 .8-5.700"/><path d="M.3-9.300L4.600-5.100.4-2.300z" fill="#1f62c4" stroke="none"/></g>' for r in (0, 120, 240)) + "</g>"
PAPER = ('<path d="M9.500 13l4.500-9.500 7 2.500 4.500-5 7.500 3.500 1.500 4 4 4-3 21q-11 4-22 0z" fill="#fff" stroke="#6f87a3" stroke-width=".8" stroke-linejoin="round"/>'
         '<path d="M14 3.500l4.500 9-9 .5zM25.500 1l1.500 9.500 6-6zM18.500 12.500l5-5.500 3.500 3.500-3 10zM12 25l8-4-1.500-8.500zM20 21l5 7-8 4zM34.500 8.500l-2 9-5.500-7zM33 24l2-10 3 0-2 17z" fill="#b9cde3" stroke="#8ba1bb" stroke-width=".5" stroke-linejoin="round"/>')


def trash(content=""):
    """The bin: its back, what is in it, then the glass in front"""
    return (sh(24, 44.600, 13) + '<ellipse cx="24" cy="8.700" rx="16.500" ry="3.500" fill="#7fa9d4" opacity=".55"/>' + content
            + '<path d="M7.500 9.500q16.500 6.500 33 0L35.400 42.500q-11.400 4-22.800 0z" fill="url(#bin)" stroke="#7f9dbb" stroke-width=".8" stroke-opacity=".8"/>'
            + '<g transform="translate(21.500 25) scale(.98) skewY(3)" opacity=".8">' + ROUND + "</g>"
            + '<path d="M11.900 36.800q12.100 4.200 24.200 0l-.8 5.900q-11.300 4-22.600 0z" fill="url(#foot)" stroke="#6f7a85" stroke-width=".6"/><path d="M12 37.300q12 4 24 0" fill="none" stroke="#fff" stroke-width=".7" opacity=".9"/>'
            + '<path d="M10.300 13.500l3.500 22.600 2.300.6-3-22.200z" fill="#fff" opacity=".75"/><path d="M37.600 13.700l-3 21.500-1.500.5 2.600-21.400z" fill="#fff" opacity=".6"/>'
            + '<ellipse cx="24" cy="8.700" rx="16.700" ry="3.600" fill="none" stroke="url(#rim)" stroke-width="2.100"/><path d="M7.200 8.600Q24 1.400 40.800 8.600" fill="none" stroke="#fff" stroke-width=".7" opacity=".8"/>')


D["user-trash"] = trash()
D["user-trash-full"] = trash(PAPER)
TOWER = ('<path d="M9.500 12.300l11 2.300V39l-11-2.700z" fill="url(#sil)" stroke="#75808b" stroke-width=".7" stroke-linejoin="round"/><path d="M4 13.600l5.500-1.300v24l-5.500-1.200z" fill="url(#blk)" stroke="#2a2f38" stroke-width=".7" stroke-linejoin="round"/>'
         '<path d="M4 13.600l5.500-1.300 11 2.300-5.500 1.300z" fill="#f4f6f8" stroke="#75808b" stroke-width=".6" stroke-linejoin="round"/><path d="M5 16.700l3.500-.7M5 18.800l3.500-.6" stroke="#c9d1d9" stroke-width=".9"/><circle cx="6.700" cy="31.500" r=".9" fill="#6fe04e"/>')
D["computer"] = sh(24, 42.6, 19) + TOWER + at(PC, 9.2, 4.2, .87)
D["network"] = sh(24, 44, 17) + globe(18, 17, 14.5) + at(PC, 15.5, 15, .72)
D["bookmarks"] = BASE["W_star"]
D["library"] = (sh(24, 44, 17) + '<path d="M4 34l3 8h34l3-8z" fill="url(#bF)" stroke="#5a86b8" stroke-width=".8"/>' + at(BASE["W_fold"], 1, 4, .62) + at(D["folder-pictures"], 17, 2, .62) + '<path d="M4 33h40l-3 9H7z" fill="url(#bF)" stroke="#5a86b8" stroke-width=".8" opacity=".88"/>' + gloss("M5 33.500h38l-1 3Q24 35 6 37z", .55))

# ---- devices -------------------------------------------------------------------------------------------------------
D["drive"] = BASE["W_drive"]
D["drive-plain"] = BASE["W_sd"]
D["drive-system"] = BASE["W_drive"] + '<g transform="translate(26 1) scale(.2)">@LEAVES@</g>'
D["disc"] = sh(24, 44.5, 14) + disc(24, 24, 19)
D["drive-optical"] = BASE["W_sd"] + disc(29, 15, 12)
D["usb-stick"] = (sh(25, 43, 15) + '<g transform="rotate(-38 24 24)"><rect x="34" y="18.500" width="10" height="11" fill="url(#sil)" stroke="#5f6976" stroke-width=".8"/><path d="M37 21.500h3v2h-3zM37 25h3v2h-3z" fill="#5f6976"/><rect x="5" y="16" width="30" height="16" rx="3.500" fill="url(#bl)" stroke="#0b469a" stroke-width=".9"/><rect x="6.500" y="17" width="27" height="6" rx="2.500" fill="#fff" opacity=".4"/><circle cx="11" cy="24" r="1.600" fill="#0b469a"/></g>')
D["sd-card"] = (sh(24, 44, 13) + '<path d="M12 5h18l6 6v31a1.500 1.500 0 0 1-1.500 1.500h-21A1.500 1.500 0 0 1 12 42z" fill="url(#blk)" stroke="#0a0d12" stroke-width=".9"/>' + "".join(f'<rect x="{14.5 + i * 3.4}" y="7" width="2.200" height="6.500" rx=".5" fill="url(#gold)"/>' for i in range(5))
                + '<rect x="14.500" y="19" width="19" height="20" rx="1" fill="url(#bF)" stroke="#5a86b8" stroke-width=".5"/>' + lines(17, 24, 14, 4, 3.6, "#5a86b8"))
D["printer"] = (sh(24, 42.5, 19) + '<path d="M13 4h22l1.500 15h-25z" fill="url(#paper)" stroke="#93a0b0" stroke-width=".8"/>' + lines(17, 8, 14, 3, 3) + '<path d="M7 18h34q3 0 3 3v13q0 2-2 2H6q-2 0-2-2V21q0-3 3-3z" fill="url(#sil)" stroke="#5f6976" stroke-width=".9"/>'
                '<path d="M4.500 27h39v7q0 1.500-1.500 1.500H6q-1.500 0-1.500-1.500z" fill="#7e8791" opacity=".4"/><rect x="9" y="28" width="30" height="3" rx="1" fill="#2b323c"/><path d="M11 30h26l3 11.500H8z" fill="url(#paper)" stroke="#93a0b0" stroke-width=".8"/><circle cx="38.500" cy="22.500" r="1.500" fill="#57e04a" stroke="#1d7a12" stroke-width=".4"/>' + gloss("M6 19h36q1.500 0 1.500 2v2H4.500v-2q0-2 1.500-2z", .6))
DEFS += (lg("cone", "#a9b5c2", "#eef2f6", 1, 0, '<stop offset=".5" stop-color="#c2ccd7"/>') + lg("rim", "#eef5fc", "#7f98b4", 1, 1, '<stop offset=".45" stop-color="#b9cbe0"/>') + lg("rod", "#7c8895", "#6f7b88", 0, 1, '<stop offset=".3" stop-color="#eef2f5"/><stop offset=".75" stop-color="#aab5c0"/>')
         + lg("cell", "#1f9a22", "#0f7a18", 1, 0, '<stop offset=".28" stop-color="#a6f29a"/><stop offset=".6" stop-color="#3dc03a"/>') + lg("brs", "#fbe6b8", "#b07a34", 0, 1) + lg("tl", "#d6f3f8", "#2b93b0", .4, 1, '<stop offset=".5" stop-color="#7fd0e0"/>') + lg("gld", "#f7e6b0", "#b98a2c", 1, 1, '<stop offset=".5" stop-color="#dcb95c"/>')
         + '<radialGradient id="cap" cx=".4" cy=".35" r=".7"><stop offset="0" stop-color="#fff"/><stop offset=".5" stop-color="#b3b8be"/><stop offset="1" stop-color="#666c74"/></radialGradient>')
D["speaker"] = (sh(27, 45, 14, 1.900) + '<path d="M31 7l8.500-1.500q6.500 2 6.500 11.500t-5 12.500L31 33z" fill="url(#rod)" stroke="#59636e" stroke-width=".8"/><path d="M37 6.200q4.500 3 4.300 11.500T37.300 30.800" fill="none" stroke="#3a4552" stroke-width="2"/>'
                '<ellipse cx="19.500" cy="23.500" rx="17.500" ry="21.200" fill="url(#rim)" stroke="#5f7690" stroke-width=".8"/><ellipse cx="18.800" cy="23.500" rx="15" ry="18.600" fill="#fdfdfd" stroke="#4c5866" stroke-width="1"/>'
                '<ellipse cx="18.300" cy="23.500" rx="12.700" ry="16.200" fill="url(#cone)" stroke="#8a96a3" stroke-width=".6"/><path d="M26 20L6 19q-.8 5 .3 9z" fill="#fff" opacity=".45"/><path d="M26 21L15 39.200q4.500 1.300 8.500-1.500z" fill="#fff" opacity=".4"/><path d="M26 19L13 8.500q-3 2-4.700 5.500z" fill="#5d6a78" opacity=".18"/>'
                '<ellipse cx="25.800" cy="20.300" rx="4.500" ry="6.200" fill="url(#cap)" stroke="#7a838d" stroke-width=".5"/>')
KEYBED = plane((15, 11), (46.500, 19.500), (32, 35), (1.500, 23.500))
D["keyboard"] = ('<path d="M3 30l30 11 14-15-3-3z" fill="#000" opacity=".16"/><path d="M1.500 23.500L32 35l14.500-15.500v3L32.300 39 1.500 27z" fill="url(#blk)" stroke="#14181e" stroke-width=".7" stroke-linejoin="round"/>'
                 f'<path d="{patch(KEYBED, 0, 0, 1, 1)}" fill="url(#frm)" stroke="#59636e" stroke-width=".8" stroke-linejoin="round"/>'
                 + "".join(f'<path d="{patch(KEYBED, .035 + c * .0665, .07 + r * .225, .035 + c * .0665 + .054, .07 + r * .225 + .175)}" fill="#fff" stroke="#8a97a8" stroke-width=".45"/>' for r in range(3) for c in range(14))
                 + f'<path d="{patch(KEYBED, .035, .745, .2, .93)}{patch(KEYBED, .235, .745, .7, .93)}{patch(KEYBED, .735, .745, .955, .93)}" fill="#fff" stroke="#8a97a8" stroke-width=".45"/>')
D["mouse"] = ('<path d="M10 39q12 6 24-6l12-19-6 0z" fill="#000" opacity=".16"/><path d="M36 5.500c7 0 11 2.500 9 7.500C42 20 33.500 23 31 32c-3 2-5 0-4-5 1-9 3-17 9-21.500z" fill="url(#blk)" stroke="#14181e" stroke-width=".8" stroke-linejoin="round"/>'
              '<path d="M3 30.500C2 22 10 17.500 18 13.500 25 10 29 5 37 5.500c-5 6-4 13-6 20.500C28.500 35.500 22 41 14.500 40.300 8 39.700 3.600 36 3 30.500z" fill="url(#frm)" stroke="#6b7683" stroke-width=".9"/><path d="M5 30c0-7 7-11 14-14.500 4-2 7-4 10-5.700C21 17 11 20 5 30z" fill="#fff" opacity=".85"/>'
              '<path d="M17.500 13.800q8 1.500 14.700 6.200" fill="none" stroke="#8a96a3" stroke-width="1"/><path d="M27.500 8.500l5-3.800q2.500-.6 2.500 1.300l-5.500 5q-2.500.2-2-2.500z" fill="url(#blk)" stroke="#14181e" stroke-width=".7"/>')
D["camera"] = BASE["W_cam"]
D["webcam"] = (sh(24, 44, 12) + '<path d="M19 33h10l3 9q-8 3.500-16 0z" fill="url(#silD)" stroke="#5f6976" stroke-width=".8"/><circle cx="24" cy="20" r="16" fill="url(#sil)" stroke="#5f6976" stroke-width=".9"/><circle cx="24" cy="20" r="10.500" fill="url(#dark)" stroke="#2a2f38" stroke-width=".8"/><circle cx="24" cy="20" r="6.500" fill="url(#lens)"/><ellipse cx="21.500" cy="17" rx="3" ry="1.800" fill="#fff" opacity=".6"/><circle cx="24" cy="7" r="1.300" fill="#57e04a"/>')
D["headphones"] = (sh(24, 43.5, 15) + '<path d="M8 28C6 -2 42 -2 40 28" fill="none" stroke="#3a414c" stroke-width="4.200"/><path d="M9.500 26C8 1.500 40 1.500 38.500 26" fill="none" stroke="#aeb7c2" stroke-width="1.200"/><rect x="5" y="25" width="9" height="16" rx="4" fill="url(#blk)" stroke="#0a0d12" stroke-width=".8"/><rect x="34" y="25" width="9" height="16" rx="4" fill="url(#blk)" stroke="#0a0d12" stroke-width=".8"/>')
CONE = '<circle cx="{0}" cy="{1}" r="{2}" fill="url(#silD)" stroke="#2a2f38" stroke-width=".8"/><circle cx="{0}" cy="{1}" r="{3}" fill="url(#dark)"/><circle cx="{0}" cy="{1}" r="{4}" fill="url(#sil)"/>'
D["phone"] = sh(24, 44.5, 9) + '<rect x="13" y="3" width="22" height="41" rx="3.500" fill="url(#blk)" stroke="#0a0d12" stroke-width=".9"/><rect x="15" y="8" width="18" height="30" fill="url(#wall)"/><circle cx="24" cy="41" r="1.700" fill="#aeb7c2"/>' + gloss("M15 8h18v9Q22 18 15 26z", .25)
D["battery"] = (sh(24, 44, 12) + '<rect x="19" y="3" width="10" height="5" rx="1.500" fill="url(#sil)" stroke="#5f6976" stroke-width=".8"/><rect x="12" y="7" width="24" height="36" rx="3" fill="url(#sil)" stroke="#5f6976" stroke-width=".9"/><rect x="14.500" y="15" width="19" height="25.500" rx="1.500" fill="url(#grn)" stroke="#1d7a12" stroke-width=".7"/><rect x="14.500" y="10" width="19" height="4" rx="1" fill="#dfe6ee"/>' + gloss("M15.500 10.500h6v29h-6z", .5) + '<path d="M26 18l-7 11h5l-2 9 8-12h-5l3-8z" fill="#fff" stroke="#1d7a12" stroke-width=".6"/>')


def cell(body, charge=""):
    """An upright battery of glass, as in the window of the battery beside the clock."""
    return (sh(29, 45, 13, 2) + f'<path d="M14.500 9.500q0-3 7-3.600V4.700q0-2 5-2t5 2v1.200q7 .6 7 3.600v31q0 4-12 4t-12-4z" fill="url(#{body})" stroke="#4d5563" stroke-width="1.300" stroke-linejoin="round"/>'
            f'<ellipse cx="26.500" cy="9.700" rx="10.500" ry="2.700" fill="#fff" opacity=".75"/><ellipse cx="26.500" cy="5" rx="4" ry="1.500" fill="#fff" stroke="#8a93a0" stroke-width=".6"/>{charge}'
            '<path d="M17 12.500q2 1 5 1.300v28.200q-3.500-.3-5-1.600z" fill="#fff" opacity=".5"/>')


CHARGE = '<path d="M17.300 15.300q9.200 3.200 18.400 0v24.200q0 2.700-9.200 2.700t-9.200-2.700z" fill="url(#cell)" stroke="#0b5c14" stroke-width=".6"/><ellipse cx="26.500" cy="15.600" rx="9.200" ry="2.100" fill="#8af07a" stroke="#2a9a24" stroke-width=".4"/>'
PLUG = ('<path d="M7.200 9.300V3.500q0-1.400 1.400-1.400T10 3.500v5.800M14 9.300V3.500q0-1.400 1.400-1.400t1.400 1.400v5.800" fill="#f4e3b4" stroke="#8a6d32" stroke-width=".9"/>'
        '<path d="M9.900 27.500h4.700V46H9.900z" fill="url(#plugS)" stroke="#3f3f58" stroke-width=".9"/>'
        '<path d="M2.800 9.300h18.800q1 0 1 1v3.900q0 1-1 1h-.700v3.600q0 5.500-4.600 7.500l-1 2.200H9l-1-2.200q-4.600-2-4.600-7.500v-3.600h-.6q-1 0-1-1v-3.900q0-1 1-1z" fill="url(#plugS)" stroke="#3f3f58" stroke-width="1" stroke-linejoin="round"/>'
        '<path d="M3.800 10.300h16.800" stroke="#fff" stroke-width=".9" opacity=".6"/><path d="M5.200 16.200q-.2 6 3.600 8.800V16.200z" fill="#fff" opacity=".45"/>')
D["battery-full"] = cell("bin", CHARGE)
D["battery-plug"] = cell("bin", CHARGE) + PLUG
D["battery-worn"] = cell("cellG") + PLUG + '<path d="M17.500 24l16 14.500M33.500 24l-16 14.500" stroke="#8a0f08" stroke-width="6" stroke-linecap="round"/><path d="M17.500 24l16 14.500M33.500 24l-16 14.500" stroke="#e0281c" stroke-width="4" stroke-linecap="round"/>'
# the loudspeaker as a box, for the window of the volume
D["speaker-box"] = (sh(31, 44.500, 14, 2.200) + '<path d="M33.500 8.500l9 3.500v26l-9 8z" fill="url(#frm)" stroke="#8d99a5" stroke-width=".8" stroke-linejoin="round"/><path d="M4.500 4.500l29 4V46L4.500 39z" fill="url(#slate)" stroke="#33434f" stroke-width=".9" stroke-linejoin="round"/>'
                    '<ellipse cx="18.300" cy="25" rx="12.400" ry="14.200" transform="rotate(-4 18.300 25)" fill="#4b5c69" opacity=".8"/><ellipse cx="17.700" cy="24.500" rx="11.800" ry="13.600" transform="rotate(-4 17.700 24.500)" fill="url(#sil)" stroke="#5c6b78" stroke-width=".8"/>'
                    '<ellipse cx="17.700" cy="24.500" rx="9.700" ry="11.400" transform="rotate(-4 17.700 24.500)" fill="url(#membrane)" stroke="#8a97a3" stroke-width=".7"/><path d="M17.700 24.500L9.200 18.500q3-6.500 9-5.500z" fill="#fff" opacity=".5"/><path d="M17.700 24.500l8 5.500q-2.500 5.500-7.500 5.600z" fill="#fff" opacity=".3"/>'
                    '<ellipse cx="20.800" cy="22.500" rx="3.300" ry="3.900" fill="url(#rbg)" stroke="#77848f" stroke-width=".6"/><path d="M5.500 5.700l27 3.700" stroke="#fff" stroke-width=".8" opacity=".5"/>')
# the two arrows that look for networks again
D["look-again"] = ('<path d="M23.500 4.500c-7 0-11.500 4.500-11.500 11.500v3.500H4.500l11 12 11-12h-7.300V16q0-4 4.300-5.500z" fill="url(#bl)" stroke="#0b469a" stroke-width="1.700" stroke-linejoin="round"/>'
                   '<path d="M24.500 43.500c7 0 11.500-4.500 11.500-11.500v-3.500h7.500l-11-12-11 12h7.300V32q0 4-4.300 5.500z" fill="url(#bl)" stroke="#0b469a" stroke-width="1.700" stroke-linejoin="round"/>')
PAD = '<path d="M13 13h22c9 0 12 14 11 23-.6 5-7 5.500-10 0l-3-5H15l-3 5c-3 5.500-9.400 5-10 0C1 27 4 13 13 13z" fill="url(#sil)" stroke="#5f6976" stroke-width="1"/><path d="M11.500 18h4v4h4v4h-4v4h-4v-4h-4v-4h4z" fill="url(#dark)"/><circle cx="35" cy="18.500" r="2.300" fill="#f5c400"/><circle cx="35" cy="28.500" r="2.300" fill="#2fa81e"/><circle cx="30" cy="23.500" r="2.300" fill="#1e6fe0"/><circle cx="40" cy="23.500" r="2.300" fill="#e02a1c"/>' + gloss("M13 14h22c6 0 9 7 9.600 12Q24 17 3.400 26C4 21 7 14 13 14z", .4)
D["gamepad"] = sh(24, 41, 17) + PAD
D["folder-games"] = D["folder-games"].replace("@PAD@", PAD)
D["mic"] = (sh(24, 44, 11) + '<path d="M11 22c0 17 26 17 26 0" fill="none" stroke="#7a8491" stroke-width="2.600"/><path d="M22.500 34h3v6h-3z" fill="url(#silD)" stroke="#5f6976" stroke-width=".5"/><ellipse cx="24" cy="41" rx="9" ry="2.700" fill="url(#sil)" stroke="#5f6976" stroke-width=".8"/>'
            '<rect x="16" y="3" width="16" height="28" rx="8" fill="url(#sil)" stroke="#5f6976" stroke-width=".9"/>' + "".join(f'<path d="M17 {8 + i * 2.6:.1f}h14" stroke="#7a8491" stroke-width=".8"/>' for i in range(5)) + '<path d="M16 20h16v4H16z" fill="url(#bl)" stroke="#0b469a" stroke-width=".6"/>' + gloss("M18 7q1-3 5-3v26q-5-1-5-6z", .5))
D["router"] = (sh(24, 41, 19) + '<path d="M11 26L7 8M37 26l4-18" stroke="#3a414c" stroke-width="2.600" stroke-linecap="round"/><path d="M6 26h36l2 12q0 2-2 2H6q-2 0-2-2z" fill="url(#sil)" stroke="#5f6976" stroke-width=".9"/><path d="M4.500 34h39l.3 4q0 1.500-1.800 1.500H6q-1.800 0-1.800-1.500z" fill="#7e8791" opacity=".4"/>'
               + "".join(f'<circle cx="{11 + i * 5}" cy="33" r="1.500" fill="{c}" stroke="#1d5a12" stroke-width=".3"/>' for i, c in enumerate(["#57e04a", "#57e04a", "#f5c400", "#57e04a"])) + '<path d="M17 18q7-6 14 0M20 22q4-3 8 0" fill="none" stroke="#2a86e6" stroke-width="2" stroke-linecap="round"/>')

# ---- programs ------------------------------------------------------------------------------------------------------
# three folders with labels on their tabs, in front of them a stand of blue glass
DEFS += lg("exF", "#fff8cd", "#f0b944", 1, 1, '<stop offset=".5" stop-color="#fde694"/>') + lg("exS", "#f2fbff", "#4f9ed8", 0, 1, '<stop offset=".3" stop-color="#b9e0f8"/><stop offset=".55" stop-color="#8ccaf0"/>')
D["app-explorer"] = (sh(24, 45.2, 19)
                     + '<path d="M5.500 30V9q0-1.500 1.500-1.500h12q1 0 1.500.8l1.400 2.200h19.600q1.500 0 1.500 1.500v18z" fill="#f1cf6b" stroke="#b5852f" stroke-width=".7"/>'
                     '<path d="M5.500 32V13.600h9l1.500-2.300q.5-.8 1.500-.8h11.500q1 0 1.500.8l1.500 2.300h11V32z" fill="#f8dc84" stroke="#b5852f" stroke-width=".7"/>'
                     '<path d="M4.500 18.300q0-1.600 1.600-1.600h19l1.900-2.500q.6-.8 1.600-.8h13.300q1.600 0 1.600 1.600v25q0 1.600-1.600 1.600H6.100q-1.600 0-1.600-1.600z" fill="url(#exF)" stroke="#b07c26" stroke-width=".8"/>'
                     '<path d="M5.500 40V18.400q0-.7.700-.7h19.400l1.900-2.500q.4-.8 1.200-.8h13q.8 0 .8.800" fill="none" stroke="#fffbe0" stroke-width=".8" opacity=".9"/>'
                     '<rect x="8.500" y="9.300" width="6" height="2.700" rx=".5" fill="#35a522"/><rect x="18.700" y="12" width="6" height="2.700" rx=".5" fill="#d23b22"/><rect x="31" y="14.900" width="7" height="2.700" rx=".5" fill="#2f86d6"/>'
                     '<path d="M9.500 44.700V30.500q0-3.500 3.500-3.500h22q3.500 0 3.500 3.500v14.200q0 .8-.8.800h-6.400q-.8 0-.8-.8v-6.900q0-1.400-1.400-1.400H18.900q-1.400 0-1.400 1.400v6.900q0 .8-.8.800h-6.400q-.8 0-.8-.8z" fill="url(#exS)" stroke="#3b80ba" stroke-width=".8"/>'
                     '<path d="M10.600 43.500V31q0-2.900 2.900-2.900h21q2.900 0 2.900 2.900v12.500" fill="none" stroke="#fff" stroke-width=".9" opacity=".85"/>'
                     + gloss("M11 28.500h26q.5.800.5 2V33Q24 31.500 10.500 34v-3.500q0-1.200.5-2z", .55))
# three sheets of glass, seen a little from the left, and a round play sign on the first one
DEFS += (lg("mpP", "#f0faff", "#7fc6f4", 0, 1, '<stop offset=".46" stop-color="#cdeafc"/><stop offset=".47" stop-color="#abdbf8"/>') + lg("mpE", "#a6d3f1", "#2c7cba")
         + lg("mpO", "#ffbd70", "#dd650a", 0, 1, '<stop offset=".5" stop-color="#fb9430"/><stop offset=".56" stop-color="#f5821c"/>'))
PANE = ('<path d="M35 5.700h.4q1.500 0 1.500 1.700v34.900q0 1.700-1.500 1.700H35z" fill="url(#mpE)" stroke="#2a74b0" stroke-width=".4"/><path d="M35.700 26.500l1.100-1v4.500l-1.100 1z" fill="#fff" opacity=".75"/>'
        '<path d="M6.300 6.500L34 5.700q1.600 0 1.600 1.700v34.800q0 1.800-1.700 1.600L6.200 40.200q-1.700-.2-1.700-1.900V8.200q0-1.700 1.800-1.700z" fill="url(#mpP)" fill-opacity=".9" stroke="#4f9dd6" stroke-width=".6"/>'
        '<path d="M5.500 38.300V8.400q0-.9.900-.9l27.700-.8" fill="none" stroke="#fff" stroke-width=".9" opacity=".95"/>')
PLAY = '<path d="M14.400 17.200q0-2.600 2.200-1.300l12 7.100q1.900 1.200 0 2.400l-12 7.100q-2.200 1.300-2.200-1.300z"'
D["app-mediaplayer"] = ('<path d="M12 40.500L43 45.300 47.500 42.600 24 38z" fill="#000" opacity=".2"/>' + at(PANE, 9.8, 1.6, .94) + at(PANE, 5.2, .8, .97) + at(PANE, 0, 0, 1)
                        + '<ellipse cx="21" cy="24.300" rx="13.600" ry="14.800" fill="#8d4708"/><ellipse cx="20" cy="24.200" rx="13.600" ry="14.800" fill="url(#mpO)" stroke="#fff1da" stroke-width=".7"/>'
                        + gloss("M6.800 22A13.200 14.400 0 0 1 33.200 23Q21 14.500 6.800 22z", .36) + PLAY + ' transform="translate(1 .3)" fill="#a84c04" opacity=".5"/>' + PLAY + ' fill="#fff"/>')
PEN = '<g transform="translate(26 25) rotate(45)"><path d="M-3-19h6V12L0 19l-3-7z" fill="url(#bl)" stroke="#0b469a" stroke-width=".7"/><path d="M-3 12h6L0 19z" fill="#f4d19a" stroke="#7d5119" stroke-width=".5"/><path d="M-1 16.700h2L0 19z" fill="#222"/><path d="M-3-19h6v4h-6z" fill="url(#gold)" stroke="#a86a00" stroke-width=".5"/><path d="M-2-14h1.500V11H-2z" fill="#fff" opacity=".55"/></g>'
D["app-wordpad"] = page(7, 4, 29, 39) + '<path d="M12 21l5-13h3.600l5 13h-3.400l-1-3h-4.900l-1 3zM17.200 15.300h3.100l-1.500-4.700z" fill="url(#ink)"/>' + lines(12, 26, 19, 4, 3.8) + at(PEN, 5, -1, 1)
D["app-paint"] = BASE["W_paint"]
# light blue with an orange line above the number
DEFS += lg("clc", "#f4fbff", "#a5d0ef") + lg("clD", "#ffffff", "#cfe3f4")
D["app-calculator"] = (sh(24, 44.8, 14) + '<rect x="9.500" y="2.500" width="29" height="41" rx="3" fill="url(#clc)" stroke="#2f78b4" stroke-width="1.200"/><rect x="11" y="4" width="26" height="38" rx="1.900" fill="none" stroke="#fff" stroke-width="1" opacity=".9"/>'
                       '<rect x="13" y="6.200" width="22" height="13.300" rx="1.200" fill="url(#clD)" stroke="#2f78b4" stroke-width=".9"/><path d="M13.500 7.300q0-.6.700-.6h19.600q.7 0 .7.600v2.300h-21z" fill="url(#org)"/>'
                       '<ellipse cx="30.200" cy="14.400" rx="1.900" ry="2.900" fill="none" stroke="#2b6ca6" stroke-width="1.500"/>'
                       + "".join(f'<rect x="{13 + c * 3.8:.1f}" y="{22.7 + r * 4.7:.1f}" width="2.900" height="3.100" rx=".5" fill="{"#fff" if c < 3 and r else "#3f8ac6"}" stroke="{"#7fb0d8" if c < 3 and r else "#2b6ca6"}" stroke-width=".5"/>'
                                 for r in range(4) for c in range(6) if (r, c) not in ((2, 5), (3, 5)))
                       + '<rect x="32" y="32.100" width="2.900" height="7.800" rx=".5" fill="url(#org)" stroke="#b8500a" stroke-width=".5"/>')
DEFS += lg("ntG", "#eef9d6", "#a8d86a") + lg("ntB", "#e3f3ff", "#8cc6f0") + lg("ntY", "#fff9b8", "#f7d33a")
D["app-stickynotes"] = ('<path d="M4 38l36 6 5-4-10-6z" fill="#000" opacity=".13"/><path d="M10.500 6L30 11.800 23 33 3.500 27z" fill="url(#ntG)" stroke="#6fa23a" stroke-width=".8" stroke-linejoin="round"/>'
                        '<path d="M12.500 11.500h22v25h-22z" fill="url(#ntB)" stroke="#4f94c8" stroke-width=".8"/>'
                        '<path d="M19 17.500L40 10.500 46 33.500 25.500 41z" fill="url(#ntY)" stroke="#c39a14" stroke-width=".9" stroke-linejoin="round"/><path d="M19.900 18.200l20-6.600.9 3.300-20 6.800z" fill="#f2cf38" opacity=".6"/>'
                        '<path d="M23.500 25.300l15.500-5.200M24.700 29.500l15.500-5.200M25.900 33.700l10-3.400" stroke="#a8862a" stroke-width="1.200" opacity=".55"/>')
DEFS += lg("snp", "#ff8a4a", "#dd3410")
D["app-snippingtool"] = ('<ellipse cx="16" cy="22" rx="13" ry="8" transform="rotate(-8 16 22)" fill="none" stroke="#f0b48a" stroke-width="1.200" stroke-dasharray="2.200 2"/><ellipse cx="21.500" cy="14" rx="16" ry="10.800" transform="rotate(-9 21.500 14)" fill="#fff" fill-opacity=".9" stroke="url(#snp)" stroke-width="2.900"/>'
                         '<g stroke-linejoin="round" stroke-width=".7"><path d="M11.200 10.500q3.600.3 7.600 4.400l11.700 12.600-3.200 2.600z" fill="url(#sil)" stroke="#55606c"/><path d="M18.700 4.600q3 1.700 5.100 7.400l7.500 17.200-4.300.8z" fill="url(#silD)" stroke="#55606c"/></g>'
                         '<g fill="none" stroke="#0f5aa8" stroke-width="4.900"><ellipse cx="38.300" cy="32.300" rx="6.400" ry="3.900" transform="rotate(38 38.300 32.300)"/><ellipse cx="27.300" cy="38.600" rx="6.200" ry="3.800" transform="rotate(100 27.300 38.600)"/></g>'
                         '<g fill="none" stroke="#3fa4ec" stroke-width="3.500"><ellipse cx="38.300" cy="32.300" rx="6.400" ry="3.900" transform="rotate(38 38.300 32.300)"/><ellipse cx="27.300" cy="38.600" rx="6.200" ry="3.800" transform="rotate(100 27.300 38.600)"/></g>'
                         '<circle cx="28.700" cy="26.800" r="1.500" fill="#e8edf2" stroke="#3a414c" stroke-width=".7"/>')
D["app-controlpanel"] = (sh(24, 44, 18) + '<rect x="4" y="6" width="40" height="35" rx="3" fill="url(#bl)" stroke="#0b469a" stroke-width="1"/><rect x="6" y="8" width="36" height="31" rx="1.800" fill="none" stroke="#fff" stroke-width=".8" opacity=".6"/>'
                         '<circle cx="15.500" cy="18.500" r="7" fill="url(#sil)" stroke="#33597f" stroke-width=".7"/><path d="M15.500 18.500v-7a7 7 0 0 1 6.600 9.300z" fill="url(#org)" stroke="#9c3a05" stroke-width=".5"/><path d="M15.500 18.500l6.600 2.300a7 7 0 0 1-9.900 3.800z" fill="url(#grn)" stroke="#1d7a12" stroke-width=".5"/>'
                         + "".join(f'<rect x="26" y="{13 + i * 5}" width="13" height="2" rx="1" fill="#0a3a80" opacity=".55"/><rect x="{27 + o}" y="{11.6 + i * 5}" width="3.400" height="4.800" rx="1" fill="url(#sil)" stroke="#33597f" stroke-width=".5"/>' for i, o in enumerate((7, 2, 5)))
                         + '<path d="M9 35.500V31h4v4.500zM15 35.500V28h4v7.500zM21 35.500V30h4v5.500z" fill="#fff" opacity=".92"/><rect x="28" y="29" width="11" height="6.500" rx="1.500" fill="url(#gold)" stroke="#a86a00" stroke-width=".6"/>' + gloss("M6 8.500q0-1 1.500-1h33q1.500 0 1.500 1v9Q24 17 6 25z", .28))
D["app-commandprompt"] = BASE["W_term"]
D["app-photoviewer"] = sh(24, 44, 17) + photo(4, 7, 31, 24, -9) + photo(11, 13, 32, 26, 5)
GRAPH = '<rect x="7" y="8" width="34" height="24" fill="#04240c"/><path d="M7 14h34M7 20h34M7 26h34M14 8v24M21 8v24M28 8v24M35 8v24" stroke="#1d7a32" stroke-width=".6"/><path d="M7 27l5-2 4 2 4-10 4 7 4-3 4-9 4 12 5-5" fill="none" stroke="#5dff7a" stroke-width="1.900" stroke-linejoin="round"/>'
D["app-taskmanager"] = screen(GRAPH)
# a round instrument with a red needle
D["app-resourcemonitor"] = (sh(24, 45, 17) + '<circle cx="24" cy="23.500" r="20.500" fill="url(#rbg)" stroke="#59636e" stroke-width="1.200"/><circle cx="24" cy="23.500" r="16.800" fill="url(#paper)" stroke="#8a94a0" stroke-width="1"/>'
                            '<path d="M12.300 30.300A13.500 13.500 0 0 1 31 12" fill="none" stroke="#3aa51e" stroke-width="3.200"/><path d="M31 12a13.500 13.500 0 0 1 4.700 18.300" fill="none" stroke="#d8331c" stroke-width="3.200"/>'
                            + "".join(f'<path d="M{24 + 15.600 * math.cos(a):.1f} {23.500 + 15.600 * math.sin(a):.1f}L{24 + 11 * math.cos(a):.1f} {23.500 + 11 * math.sin(a):.1f}" stroke="#2a2f38" stroke-width="1.100"/>' for a in (math.radians(150 + 30 * i) for i in range(9)))
                            + '<path d="M20.800 27.300L33.500 11.500 26 25.800z" fill="url(#red)" stroke="#8a1206" stroke-width=".6" stroke-linejoin="round"/><circle cx="23.500" cy="24.500" r="3.400" fill="url(#dark)" stroke="#1a1f28" stroke-width=".6"/>'
                            '<rect x="17.500" y="32.500" width="13" height="4.800" rx="1" fill="#1a1f28"/><path d="M19 35h2l1.500-1.800 2 2.600 1.500-1.600 1.200.8H29" fill="none" stroke="#48e03a" stroke-width=".9"/>' + gloss("M8.500 21a15.600 15.600 0 0 1 31 0Q24 13 8.500 21z", .5))
HEART = '<path d="M0 6C-9 0-7-7-3.500-7-1.500-7-.5-5.500 0-4 .5-5.500 1.500-7 3.500-7 7-7 9 0 0 6z" fill="url(#red)" stroke="#a01408" stroke-width=".4"/>'
SPADE = '<path d="M0-8C2-4 7-2 7 2.500 7 6 2.500 6.500 1 4c0 2 .5 3.500 2 4.500h-6c1.500-1 2-2.500 2-4.500-1.500 2.500-6 2-6-1.500C-7-2-2-4 0-8z" fill="url(#dark)"/>'


def card(suit, x, y, rot, k=1.0):
    return f'<g transform="translate({x} {y}) rotate({rot}) scale({k})"><rect x="-10.500" y="-15" width="21" height="30" rx="2" fill="url(#paper)" stroke="#6b7480" stroke-width=".8"/>{suit}<g transform="translate(-7.300 -11) scale(.32)">{suit}</g><g transform="translate(7.300 11) rotate(180) scale(.32)">{suit}</g></g>'


CLUB = '<circle cy="-4" r="3.300" fill="url(#dark)"/><circle cx="-3.600" cy="1.400" r="3.300" fill="url(#dark)"/><circle cx="3.600" cy="1.400" r="3.300" fill="url(#dark)"/><path d="M-1-1h2c0 4 .5 6 2 7.500h-6c1.500-1.500 2-3.500 2-7.500z" fill="url(#dark)"/>'
DIAMOND = '<path d="M0-8C1.800-4.500 4-2 6 0 4 2 1.800 4.500 0 8-1.800 4.500-4 2-6 0-4-2-1.800-4.500 0-8z" fill="url(#red)" stroke="#a01408" stroke-width=".4"/>'
D["app-freecell"] = sh(24, 44.5, 19) + card(CLUB, 13, 24.500, -15, .8) + card(DIAMOND, 20.500, 22.500, -5, .8) + card(SPADE, 28, 23, 5, .8) + card(HEART, 35, 25, 15, .8)
D["app-spider"] = (sh(24, 44.5, 15) + card(SPADE, 24, 23, 0, 1.180)
                   + "".join(f'<path d="M{24 + s * 3} {y0}Q{24 + s * a} {y1} {24 + s * b} {y2}" fill="none" stroke="#1a1f28" stroke-width="1.900" stroke-linecap="round"/>' for s in (-1, 1) for y0, a, y1, b, y2 in ((21, 10, 12, 14, 18), (22.500, 13, 18, 17, 25), (24, 13, 25, 16, 33), (25.500, 9, 30, 10, 38)))
                   + '<ellipse cx="24" cy="26" rx="6" ry="7" fill="url(#blk)" stroke="#0a0d12" stroke-width=".8"/><circle cx="24" cy="17.500" r="4" fill="url(#blk)" stroke="#0a0d12" stroke-width=".8"/><ellipse cx="22" cy="23" rx="2.200" ry="1.600" fill="#fff" opacity=".55"/><circle cx="22.500" cy="16.500" r=".9" fill="#ff5a4a"/><circle cx="25.500" cy="16.500" r=".9" fill="#ff5a4a"/>')
D["app-solitaire"] = sh(24, 44.5, 17) + card(SPADE, 16, 23, -14) + card(HEART, 30, 25, 10)
D["app-minesweeper"] = (sh(24, 44.5, 13) + "".join(f'<path d="M24 24L{24 + 21 * math.cos(i * math.pi / 4):.1f} {24 + 21 * math.sin(i * math.pi / 4):.1f}" stroke="#2a2f38" stroke-width="3.600" stroke-linecap="round"/>' for i in range(8))
                        + '<circle cx="24" cy="24" r="14.500" fill="url(#blk)" stroke="#0a0d12" stroke-width="1"/><ellipse cx="19.500" cy="17.500" rx="5.500" ry="3.600" transform="rotate(-30 19.500 17.500)" fill="#fff" opacity=".7"/>')
D["app-programs"] = BASE["W_software"]
D["app-remotedesktop"] = (sh(27, 43.2, 15) + PC + '<circle cx="35.500" cy="34.500" r="11" fill="url(#rbg)" stroke="#59636e" stroke-width="1.500"/><circle cx="35.500" cy="34.500" r="9.500" fill="#fff" opacity=".6"/>'
                          '<path d="M29.300 33.200l4.900 3.300-3.300 4.900M41.700 35.300l-4.900-3.300 3.300-4.900" fill="none" stroke="#2c7d14" stroke-width="2.700"/>')
D["app-soundrecorder"] = D["mic"]
OMEGA = '<path d="M-7 8h5V5.500C-9-1-6-9 0-9S9-1 2 5.500V8h5" fill="none" stroke="#1c4f94" stroke-width="2.600"/>'
D["app-charmap"] = (sh(24, 44, 17) + '<rect x="4" y="5" width="40" height="38" rx="2.500" fill="url(#paper)" stroke="#6b7480" stroke-width=".9"/><path d="M4 7.500Q4 5 6.500 5h35Q44 5 44 7.500V11H4z" fill="url(#bl)"/><path d="M4 27h40M24 11v32" stroke="#9fb0c4" stroke-width=".9"/>'
                    '<path d="M9 25l4-11h2.600l4 11h-2.700l-.8-2.500h-3.700l-.8 2.500zM12.800 20.300h2.900l-1.400-4.400z" fill="#1c4f94"/>' + at(OMEGA, 34, 19.5, .62) + '<path d="M18.500 39.500c-6 1.500-8.500-1.500-8.500-4.500 0-4 3-5 5-5 4 0 4.500 4 4 5.500h-7M13.500 28l3-3" fill="none" stroke="#c4281a" stroke-width="2"/><path d="M29 33q2.500-4 5 0t5 0M29 38q2.500-4 5 0t5 0" fill="none" stroke="#2a9618" stroke-width="2.200" stroke-linecap="round"/>')
D["app-magnifier"] = (sh(27, 43.2, 15) + PC + '<path d="M23.500 31.500l9.300 10.200" stroke="#3a2412" stroke-width="6.600" stroke-linecap="round"/><path d="M24.500 32.500l8.200 9" stroke="#c07c36" stroke-width="4.400" stroke-linecap="round"/><path d="M25 32l7.700 8.500" stroke="#ffe0b8" stroke-width="1.100" opacity=".7"/>'
                      '<circle cx="15.500" cy="23.500" r="11.200" fill="#c9e2fb" opacity=".88"/><circle cx="15.500" cy="23.500" r="11.200" fill="none" stroke="#5f6976" stroke-width="3.600"/><circle cx="15.500" cy="23.500" r="11.200" fill="none" stroke="#e3e8ed" stroke-width="2"/>'
                      + gloss("M6.200 22a9.500 9.500 0 0 1 18.600 0Q15.500 17 6.200 22z", .75))
D["app-store"] = (sh(24, 44.5, 16) + '<path d="M16 17V13c0-11 16-11 16 0v4" fill="none" stroke="#33597f" stroke-width="2.600"/><path d="M8 15h32l3 27q.2 2-2 2H7q-2.200 0-2-2z" fill="url(#bl)" stroke="#0b469a" stroke-width="1"/><path d="M20.500 21h7v9h6L24 40l-9.500-10h6z" fill="#fff" stroke="#0b469a" stroke-width=".5"/>' + gloss("M9 16.500h30l1.200 9Q24 22 7 30z", .35))
D["app-settings"] = BASE["W_gear"]
D["app-help"] = ball("bl", "#0b469a", QUEST)
# The glass software box, a little turned to the left. Its front and its rounded side.
DEFS += (lg("bok", "#f1faff", "#6fb0de", 1, 1, '<stop offset=".45" stop-color="#bfe1f7"/>')
         + lg("bokS", "#eaf6fe", "#4a8dc0", 1, 1, '<stop offset=".5" stop-color="#9ccbea"/>'))
BOX = ('<path d="M9 42l21 3.800 9-6-8-4z" fill="#000" opacity=".18"/>'
       '<path d="M7 9.200L9.800 7.700 25 3.400q10.300.6 10.800 11.400V39.400L29.500 44.800 20 30z" fill="url(#bokS)" stroke="#4a87b6" stroke-width=".7" stroke-linejoin="round"/>'
       '<path d="M7 9.200L22.800 5.500q6.500 2.500 6.700 12.500V44.800L7 41z" fill="url(#bok)" stroke="#4a87b6" stroke-width=".7" stroke-linejoin="round"/>'
       '<path d="M8.100 39.900V10.100L22.500 6.700q5.700 2.300 5.900 11.300V43.400" fill="none" stroke="#fff" stroke-width=".9" opacity=".8"/>'
       '<path d="M30.300 43V18q-.2-8.500-4.300-13.500 8.800 1.500 9 10.500" fill="none" stroke="#fff" stroke-width=".7" opacity=".6"/>'
       '<g transform="translate(10.400 10.600) scale(.15) skewY(-9)">@LEAVES@</g>')


def band(y1, y2, sweep):
    """One half of a band of light around the box. Its outer edge reaches down (or up) by y1, its inner edge by y2."""
    d = f"M-19 0A19 {y1} 0 0 {sweep} 19 0L17.400 0A17.400 {y2} 0 0 {1 - sweep} -17.400 0z"
    return (f'<path d="{d}" fill="none" stroke="#ffa63a" stroke-width="2.200" opacity=".25" stroke-linejoin="round"/><path d="{d}" fill="url(#band)" stroke="#ec7a0c" stroke-width=".35" stroke-linejoin="round"/>'
            f'<path d="M-18.200 0A18.200 {(y1 + y2) / 2} 0 0 {sweep} 18.200 0" fill="none" stroke="#ffdc9a" stroke-width=".8" stroke-linecap="round" opacity=".9"/>')


def tilt(s):
    return f'<g transform="translate(22.600 21.200) rotate(-19)">{s}</g>'


D["app-update"] = (tilt(band(7.6, 6.6, 1)) + BOX + tilt(band(8.8, 6.2, 0))
                   + '<circle cx="29.500" cy="25.400" r="7" fill="url(#spark)"/><path d="M29.500 17.400l.8 6 5-3.300-3.600 4.700 6.300.6-6.300.7 3.600 4.700-5-3.300-.8 6-.8-6-5 3.300 3.600-4.700-6.300-.7 6.300-.6-3.600-4.700 5 3.300z" fill="#fff"/>')
D["app-welcome"] = (sh(24, 44, 17) + '<rect x="4" y="6" width="40" height="36" rx="3" fill="url(#paper)" stroke="#6b7480" stroke-width=".9"/><path d="M4 9q0-3 3-3h34q3 0 3 3v3H4z" fill="url(#bl)"/><g transform="translate(9.500 12) scale(.29)">@LEAVES@</g>')
D["app-mixer"] = (sh(24, 44, 17) + '<rect x="4" y="5" width="40" height="38" rx="3" fill="url(#sil)" stroke="#5f6976" stroke-width=".9"/>' + "".join(f'<rect x="{11 + i * 11.5}" y="10" width="3" height="28" rx="1.500" fill="#2b323c"/><rect x="{11 + i * 11.5}" y="{t}" width="3" height="{38 - t}" rx="1.500" fill="#57c84a"/><rect x="{8 + i * 11.5}" y="{t - 2.5}" width="9" height="5" rx="1.500" fill="url(#bl)" stroke="#0b469a" stroke-width=".7"/>' for i, t in enumerate((17, 28, 21))))
D["app-screenkeyboard"] = D["keyboard"]

# ---- Getting Started -----------------------------------------------------------------------------------------------
D["started-transfer"] = at(PC, -2, -0.8, .72) + at(BASE["W_drive"], 18, 20, .6) + at(ARROW, 31, 11, .62, "rotate(90)")

# ---- setup and first start -----------------------------------------------------------------------------------------
PLUS = '<path d="M-3.200-9.500h6.400v6.300h6.300v6.400H3.200v6.300h-6.400V3.200h-6.300v-6.400h6.300z" fill="url(#grn)" stroke="#1d7a12" stroke-width="1.100" stroke-linejoin="round"/><path d="M-2-8.300h4v6.300h6.300v1.600h-16.600V-2H-2z" fill="#fff" opacity=".4"/>'
D["setup-new"] = ("".join(f'<path d="M0-22L5.200-8h-10.400z" transform="translate(24 24) rotate({i * 45}) scale({1 if i % 2 == 0 else .82})" fill="url(#org)" stroke="#c8500a" stroke-width=".9" stroke-linejoin="round"/>' for i in range(8))
                  + '<circle cx="24" cy="24" r="10" fill="url(#sun)" stroke="#c8500a" stroke-width="1"/><circle cx="24" cy="24" r="5" fill="#fff8d8" opacity=".8"/>')
D["setup-extend"] = (at(BASE["W_drive"], 0, -5, .62) + at(BASE["W_drive"], 0, 20, .62)
                     + '<path d="M32 11h5q5.500 0 5.500 5.500V29H47l-7.500 9L32 29h4.500V17H32z" fill="url(#bl)" stroke="#0b469a" stroke-width="1" stroke-linejoin="round"/>')
D["setup-refresh"] = ('<path d="M5 20C7 8 24 1 36 11l5-5v17H24l5.500-5.500C22 12 14 13 13 20z" fill="url(#bl)" stroke="#0b469a" stroke-width="1.100" stroke-linejoin="round"/>'
                      '<path d="M43 28C41 40 24 47 12 37l-5 5V25h17l-5.500 5.500C26 36 34 35 35 28z" fill="url(#bl)" stroke="#0b469a" stroke-width="1.100" stroke-linejoin="round"/>')
D["setup-done"] = ('<path d="M4 26l8-7 8 9L38 4l7 5L21 44z" fill="url(#grn)" stroke="#1d7a12" stroke-width="1.300" stroke-linejoin="round"/>'
                   '<path d="M6.500 26l5.300-4.700L20 30.500 38.500 6.700l3 2.200Q30 20 20.500 36z" fill="#fff" opacity=".38"/>')
D["net-work"] = (sh(23, 44, 20) + '<path d="M5 9l13-5 9 4v33l-9 3L5 40z" fill="url(#bl)" stroke="#0b469a" stroke-width="1" stroke-linejoin="round"/><path d="M18 4l9 4v33l-9 3z" fill="#0b469a" opacity=".45"/>'
                 + "".join(f'<path d="M7.500 {14 + i * 5.4:.1f}l8.500-1.800v3L7.500 {17 + i * 5.4:.1f}z" fill="#e8f6ff" opacity=".85"/><path d="M20 {12.2 + i * 5.4:.1f}l5 1.700v3l-5-1.700z" fill="#bfe2fb" opacity=".7"/>' for i in range(5))
                 + '<path d="M26 25l10-2.500 9 3V39l-9 3-10-2z" fill="url(#teal)" stroke="#0b5f7a" stroke-width="1" stroke-linejoin="round"/><path d="M36 22.500l9 3V39l-9 3z" fill="#0b5f7a" opacity=".45"/>'
                 + "".join(f'<path d="M28 {29.3 + i * 4.6:.1f}l6-1.100v2.500l-6 1z" fill="#e8f6ff" opacity=".85"/><path d="M38 {28.4 + i * 4.6:.1f}l5 1.400v2.400l-5-1.400z" fill="#d2f4f2" opacity=".7"/>' for i in range(3)) + gloss("M6 9.700l12-4.500v12Q12 21 6 28z", .3))
D["net-public"] = (sh(24, 43.500, 20) + '<path d="M9 28v13M38 31v12M15 26v11M43 29v10" stroke="#8b97a6" stroke-width="3.200" stroke-linecap="round"/><path d="M8 12l1.500 17M41 14l1.500 16" stroke="#8b97a6" stroke-width="2.800" stroke-linecap="round"/>'
                   + "".join(f'<path d="M4.500 {8 + i * 6.2:.1f}l40 2.600v4.400l-40-2.600z" fill="url(#wood)" stroke="#6b4a1c" stroke-width=".9" stroke-linejoin="round"/><path d="M5.500 {8.9 + i * 6.2:.1f}l38 2.500" stroke="#fff" stroke-width=".8" opacity=".5"/>' for i in range(3))
                   + '<path d="M4 29.500l8-4 34 2.500-6 5z" fill="url(#wood)" stroke="#6b4a1c" stroke-width=".9" stroke-linejoin="round"/><path d="M4 29.500l36 3.500v3L4 32.500z" fill="#8a5a22" stroke="#6b4a1c" stroke-width=".9" stroke-linejoin="round"/><path d="M8 27.800l35 2.600" stroke="#6b4a1c" stroke-width=".7" opacity=".6"/>')

D["help-browse"] = (sh(25, 45, 17) + '<path d="M9 8q0-5 5-5h25v35H14q-5 0-5 4z" fill="url(#bl)" stroke="#0b469a" stroke-width=".9"/><path d="M9 41.500Q9 37 14 37h25v7H14q-5 0-5-2.500z" fill="#fbfdff" stroke="#7d8da2" stroke-width=".8"/>'
                    '<path d="M13 39.500h25M13 41.800h25" stroke="#b9c6d6" stroke-width=".7"/><path d="M14 3v34" stroke="#0b469a" stroke-width=".8" opacity=".6"/><path d="M10 9q0-5 4.500-5H38v13Q22 18 10 25z" fill="#fff" opacity=".3"/>' + at(QUEST, 14, 3, .7))
D["help-people"] = (sh(24, 45, 16) + bust(18, 25, 1.05, "grn", "#1d7a12") + '<path d="M26 3h17q2 0 2 2v13q0 2-2 2h-8l-6 6v-6h-3q-2 0-2-2V5q0-2 2-2z" fill="url(#bl)" stroke="#0b469a" stroke-width=".9"/><path d="M26 4h17q1 0 1 1v5q-10 0-19 3V5q0-1 1-1z" fill="#fff" opacity=".35"/>'
                    + at(QUEST, 24.500, 1.500, .42))

# ---- files ---------------------------------------------------------------------------------------------------------
D["file"] = page()
D["file-text"] = page() + lines(15, 15, 18, 7, 3.7)
D["file-document"] = page() + '<path d="M15 18l3.200-8.500h2.600L24 18h-2.500l-.6-2h-2.800l-.6 2zM18.700 14.200h1.600l-.8-2.700z" fill="url(#ink)"/>' + lines(15, 23, 18, 5, 3.7)
D["file-sheet"] = page() + '<rect x="14.500" y="15" width="19" height="22" fill="#fff" stroke="#2a9618" stroke-width="1"/><path d="M14.500 15h19v4.400h-19z" fill="url(#grn)"/><path d="M14.500 23.800h19M14.500 28.200h19M14.500 32.600h19M20.800 15v22M27.200 15v22" stroke="#5fb84a" stroke-width=".8"/>'
D["file-slides"] = page() + '<rect x="14" y="15" width="20" height="14" fill="#fff" stroke="#c8500a" stroke-width="1"/><path d="M17 27v-4h3v4zM21.500 27v-7h3v7zM26 27v-9.500h3V27z" fill="url(#org)"/>' + lines(15, 33, 18, 2, 3.6)
D["file-pdf"] = page() + '<path d="M7 24h26v11H7z" fill="url(#red)" stroke="#8a1408" stroke-width=".8"/><path d="M7 24h26v5H7z" fill="#fff" opacity=".25"/><path d="M11 33v-6.500h2.700q2 0 2 2t-2 2H11M18 26.500V33h1.500q3 0 3-3.200t-3-3.300zM25.500 33v-6.500h4M25.500 29.600h3.200" fill="none" stroke="#fff" stroke-width="1.500"/>' + lines(15, 14, 13, 2, 3.6)
D["file-image"] = page(9, 4, 30, 39) + photo(12.5, 13.5, 23, 20)
D["file-audio"] = page() + note(12.5, 13, 1.05)
D["file-video"] = page() + '<rect x="14" y="16" width="20" height="17" rx="1" fill="url(#dark)" stroke="#0a0d12" stroke-width=".6"/>' + "".join(f'<rect x="{15.5 + i * 3.7:.1f}" y="{y}" width="2.200" height="1.800" rx=".4" fill="#e8edf3"/>' for i in range(5) for y in (17, 30.3)) + '<path d="M21 20.500v7.500l7-3.700z" fill="#fff"/>'
D["file-archive"] = D["folder-zip"]
D["file-html"] = page() + globe(24, 27, 9.5)
D["file-script"] = page() + '<path d="M20 20l-5 5 5 5M28 20l5 5-5 5M25.500 18l-3 14" fill="none" stroke="#1c4f94" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"/>'
D["file-config"] = page() + at(BASE["W_gear"], 13, 15, .5)
D["file-font"] = page() + '<path d="M14.500 36l7-20h5l7 20h-4.800l-1.500-4.500h-6.700L19 36zM21.600 28h4.800L24 20.500z" fill="url(#ink)"/>'
D["file-disc"] = page() + disc(26, 29, 11)
D["file-package"] = (sh(24, 44, 17) + '<path d="M5 16l19-7 19 7v20l-19 8-19-8z" fill="url(#wood)" stroke="#7d5119" stroke-width="1"/><path d="M5 16l19 7 19-7M24 23v21" fill="none" stroke="#7d5119" stroke-width=".9"/><path d="M13 13l19 7v9l4-1.500v-9L17 11.500z" fill="#fff3d8" opacity=".85"/>' + gloss("M6 17.500l17 6.300v19L6 35.500z", .22))
D["file-exe"] = (sh(24, 43, 18) + '<rect x="4" y="7" width="40" height="34" rx="2.500" fill="url(#sil)" stroke="#5f6976" stroke-width=".9"/><path d="M4 9.500Q4 7 6.500 7h35Q44 7 44 9.500V15H4z" fill="url(#bl)"/><rect x="7" y="17" width="34" height="21" fill="#fff" stroke="#9fb0c4" stroke-width=".6"/><circle cx="40" cy="11" r="1.600" fill="#ffb0a0"/><circle cx="35.500" cy="11" r="1.600" fill="#fff" opacity=".8"/>' + at(BASE["W_gear"], 14, 18, .42))
D["file-mail"] = (sh(24, 41, 19) + '<rect x="4" y="10" width="40" height="28" rx="2" fill="url(#paper)" stroke="#6b7f98" stroke-width="1"/><path d="M5 37L20 23M43 37L28 23" stroke="#a9b9cc" stroke-width="1"/><path d="M4.500 11l19.500 16 19.500-16" fill="url(#bF)" stroke="#5a86b8" stroke-width="1" stroke-linejoin="round"/>')
D["file-contact"] = sh(24, 41, 19) + '<rect x="4" y="9" width="40" height="30" rx="2.500" fill="url(#paper)" stroke="#6b7f98" stroke-width="1"/><path d="M4 11.500Q4 9 6.500 9h35Q44 9 44 11.500V14H4z" fill="url(#bl)"/>' + bust(16, 23, .62) + lines(27, 21, 13, 4, 4)
D["file-calendar"] = (sh(24, 44, 17) + '<rect x="6" y="7" width="36" height="35" rx="2.500" fill="url(#paper)" stroke="#6b7480" stroke-width=".9"/><path d="M6 9.500Q6 7 8.500 7h31Q42 7 42 9.500V16H6z" fill="url(#red)" stroke="#8a1408" stroke-width=".7"/><path d="M15 4v7M33 4v7" stroke="#5f6976" stroke-width="2.400" stroke-linecap="round"/>'
                      + "".join(f'<rect x="{10.5 + c * 5.8:.1f}" y="{20 + r * 5.4:.1f}" width="3.800" height="3.400" rx=".5" fill="{"#2a86e6" if (r, c) == (2, 3) else "#b9c7d6"}"/>' for r in range(4) for c in range(5)))
D["file-lib"] = page() + at(BASE["W_gear"], 10, 18, .4) + at(BASE["W_gear"], 21, 22, .28)

# ---- signs ---------------------------------------------------------------------------------------------------------
D["info"] = ball("bl", "#0b469a", INFO)
D["question"] = ball("bl", "#0b469a", QUEST)
D["error"] = ball("red", "#8a1408", CROSS)
D["ok"] = ball("grn", "#1d7a12", CHECK)
D["warning"] = tri(WARN)
D["shield"] = shield("bl", "gold", "#33597f")
D["shield-ask"] = shield("bl", "bl", "#1c4f94", at(QUEST, 7.200, 6.600, .7))
D["shield-ok"] = shield("grn", "grn", "#1d7a12", '<path d="M15.500 23.500l6.500 7.500 11-14" fill="none" stroke="#fff" stroke-width="4.600" stroke-linecap="round" stroke-linejoin="round"/>')
D["shield-warn"] = shield("gold", "gold", "#a86a00", '<path d="M24 14v12" stroke="#3a2a00" stroke-width="4.400" stroke-linecap="round"/><circle cx="24" cy="32.500" r="2.600" fill="#3a2a00"/>')
D["shield-bad"] = shield("red", "red", "#8a1408", '<path d="M18 17l12 13M30 17L18 30" stroke="#fff" stroke-width="4.600" stroke-linecap="round"/>')
D["key"] = (sh(24, 43, 15) + '<g transform="rotate(-42 24 24)"><path d="M20 21h25v4l-3 3-3-3-3 3-3-3H20z" fill="url(#gold)" stroke="#a86a00" stroke-width=".9"/><circle cx="12.500" cy="23.500" r="10" fill="url(#gold)" stroke="#a86a00" stroke-width="1"/><circle cx="9" cy="23.500" r="3" fill="#fff" stroke="#a86a00" stroke-width=".9"/><path d="M5 18.500q7-7 15 0-7-2-15 0z" fill="#fff" opacity=".7"/></g>')
D["lock"] = (sh(24, 44, 14) + '<path d="M15 23v-8c0-13 18-13 18 0v8" fill="none" stroke="#7a8491" stroke-width="4.600"/><path d="M14 23v-8C14 .5 34 .5 34 15v8" fill="none" stroke="#e6ebf1" stroke-width="1.200"/><rect x="9" y="21" width="30" height="22" rx="3" fill="url(#gold)" stroke="#a86a00" stroke-width="1"/><circle cx="24" cy="30" r="3.400" fill="#5a3a00"/><path d="M22.500 31h3l1.200 7h-5.400z" fill="#5a3a00"/>' + gloss("M10.500 24q0-1.500 1.500-1.500h24q1.500 0 1.500 1.500v5Q24 27 10.500 32z", .45))
D["power"] = ball("red", "#8a1408", '<path d="M17 16.500a10 10 0 1 0 14 0M24 11.500v11" fill="none" stroke="#fff" stroke-width="3.800" stroke-linecap="round"/>')
D["restart"] = ball("grn", "#1d7a12", '<path d="M32.500 18a10 10 0 1 0 1 7.500" fill="none" stroke="#fff" stroke-width="3.800" stroke-linecap="round"/><path d="M34.500 11v9.500H25z" fill="#fff"/>')
D["sleep"] = ball("bl", "#0b469a", '<path d="M29 12a11.500 11.500 0 1 0 5.500 16.500A10.500 10.500 0 0 1 29 12z" fill="#fff"/>')
D["logoff"] = ball("gold", "#a86a00", '<path d="M12 23h15M21 15.500l8 7.500-8 7.500M33 13v20" fill="none" stroke="#5a3a00" stroke-width="3.800" stroke-linecap="round" stroke-linejoin="round"/>')
D["user"] = sh(24, 44, 16) + bust(24, 23, 1.18)
D["users"] = sh(24, 44, 19) + bust(15, 21, .95, "grn", "#1d7a12", "#4a3a2a") + bust(31, 24, 1.1)
D["leaves"] = '<g transform="translate(4 1) scale(.44)">@LEAVES@</g>'
D["plus"] = ball("grn", "#1d7a12", '<path d="M24 13v20M14 23h20" stroke="#fff" stroke-width="5" stroke-linecap="round"/>')
D["clock"] = (sh(24, 44.5, 14) + '<circle cx="24" cy="23.500" r="19.500" fill="url(#rbg)" stroke="#51606f" stroke-width="1"/><circle cx="24" cy="23.500" r="16" fill="#fff" stroke="#8a97a8" stroke-width=".8"/>'
              + "".join(f'<path d="M{24 + 14 * math.sin(i * math.pi / 6):.1f} {23.5 - 14 * math.cos(i * math.pi / 6):.1f}L{24 + 12 * math.sin(i * math.pi / 6):.1f} {23.5 - 12 * math.cos(i * math.pi / 6):.1f}" stroke="#3a4d68" stroke-width="1.300"/>' for i in range(12))
              + '<path d="M24 13v10.500l8 4.500" fill="none" stroke="#1c3f7a" stroke-width="2.400" stroke-linecap="round" stroke-linejoin="round"/><circle cx="24" cy="23.500" r="1.800" fill="#c4281a"/>')

# ---- the library of the Media Player ---------------------------------------------------------------------------------
D["media-artist"] = sh(22, 44, 14) + bust(19, 23, 1.02) + note(25, 18, 1.02)
D["media-album"] = (sh(24, 43, 18) + disc(31, 24, 14.5) + '<rect x="3" y="8" width="31" height="31" rx="1.500" fill="url(#wall)" stroke="#12406f" stroke-width=".9"/>' + note(7, 12, .95, "sil", "#8fa3b8")
                    + '<path d="M4 9h29v5Q20 17 4 28z" fill="#fff" opacity=".28"/>')
D["media-genre"] = (sh(20, 44.5, 14) + '<g transform="rotate(42 24 24)"><rect x="22.200" y="-3" width="3.600" height="26" fill="#4a2f14" stroke="#2c1a08" stroke-width=".5"/><rect x="20.800" y="-7.500" width="6.400" height="6.500" rx="1.200" fill="#6b431a" stroke="#2c1a08" stroke-width=".6"/>'
                    '<path d="M24 17.500c4.800 0 7 2.600 7 5.700 0 2.500-1.700 3.300-1.700 5s4.200 3.600 4.200 9c0 5.500-4.200 8.800-9.500 8.800s-9.500-3.300-9.500-8.800c0-5.400 4.200-7.300 4.200-9s-1.700-2.500-1.700-5c0-3.100 2.200-5.700 7-5.700z" fill="url(#sun)" stroke="#8a4a0c" stroke-width="1"/>'
                    '<circle cx="24" cy="30.500" r="3.300" fill="#3a220c"/><rect x="20.400" y="38.300" width="7.200" height="1.800" rx=".6" fill="#4a2f14"/><path d="M22.900-2v41M25.100-2v41" stroke="#f4f0e2" stroke-width=".45"/>'
                    '<path d="M18 24c.3-3.500 2.600-5 6-5s5.600 1.300 5.900 3.800q-6 1-11.300 6.200Q18 27 18 24z" fill="#fff" opacity=".35"/></g>')
LIST = page() + "".join(f'<path d="M14 {y}h{w}" stroke="#7fa6d6" stroke-width="1.700"/>' for y, w in ((14, 17), (19, 20), (24, 14), (29, 9), (34, 8)))
D["media-list"] = LIST + note(21, 20, 1.05)
D["media-list-auto"] = LIST + at(BASE["W_gear"], 20, 20, .56)

# ---- Control Panel -------------------------------------------------------------------------------------------------
D["cp-security"] = at(PC, -3, -1.2, .92) + at(D["shield"], 20, 17, .6)
# two monitors on a green joint between glass pipes
DEFS += (lg("pip", "#ffffff", "#9fd0f2", 0, 1, '<stop offset=".5" stop-color="#d8eefc"/>') + lg("jnt", "#8ff0a0", "#066b22", 0, 1, '<stop offset=".35" stop-color="#1fb648"/><stop offset=".7" stop-color="#0a8f31"/>'))
PIPE = ('<g transform="rotate(12 24 39)"><rect x="1" y="35.700" width="46" height="7" rx="1.500" fill="url(#pip)" fill-opacity=".8" stroke="#5f93bd" stroke-width=".7"/><ellipse cx="46.300" cy="39.200" rx="1.500" ry="3.500" fill="#cfe8fa" stroke="#5f93bd" stroke-width=".7"/><path d="M2 37.300h43" stroke="#fff" stroke-width="1.100" opacity=".9"/>'
        '<path d="M20 36l7-5.500h6.500L28 37z" fill="url(#jnt)" stroke="#07561c" stroke-width=".6"/><rect x="11.500" y="34.500" width="20" height="9.400" rx="1.700" fill="url(#jnt)" stroke="#07561c" stroke-width=".7"/><path d="M13 36.600h17" stroke="#fff" stroke-width="1.300" opacity=".55"/></g>')
D["cp-hardware"] = at(D["printer"], -2, 6, .82) + at(D["speaker"], 20, 5, .58)
D["cp-programs"] = at(BASE["W_software"], -3, 0, .95) + disc(35, 33, 11)
D["cp-users"] = D["users"]
# a fan of colors in front of the monitor
FAN = "".join(f'<path d="M-3-20.500h6.600V0H-1.500z" transform="translate(29 43) scale(.93) rotate({-50 + i * 16})" fill="{c}" stroke="#fff" stroke-width=".5"/>'
              for i, c in enumerate(("#2a3fd0", "#8a35c8", "#e0308a", "#e8321c", "#f58a14", "#f7d21e", "#58b82a")))
D["cp-appearance"] = sh(27, 43.2, 15) + PC + FAN + '<circle cx="29" cy="42.500" r="1.500" fill="#f4f6f8" stroke="#59636e" stroke-width=".7"/>'
D["cp-region"] = globe(19, 19, 15) + at(D["clock"], 20, 19, .6)
D["cp-access"] = ball("bl", "#0b469a", '<circle cx="24" cy="12.500" r="3" fill="#fff"/><path d="M14 18l7 1.500h6L34 18M21 19.500v7l-3 9M27 19.500v7l3 9M21 26.500h6" fill="none" stroke="#fff" stroke-width="2.800" stroke-linecap="round" stroke-linejoin="round"/>')
D["cp-devices"] = at(D["printer"], -3, 8, .84) + at(BASE["W_cam"], 20, -4, .6)
D["cp-personalize"] = D["cp-appearance"]
D["cp-sound"] = D["speaker"]
D["cp-firewall"] = ('<g transform="translate(-1 6)">' + "".join(f'<rect x="{3 + c * 10 - (r % 2) * 5}" y="{4 + r * 6.8:.1f}" width="9.200" height="6" fill="url(#brick)" stroke="#6b2410" stroke-width=".6"/>' for r in range(5) for c in range(4)) + "</g>" + globe(33, 15, 11))
D["cp-backup"] = BASE["W_drive"] + '<g transform="translate(27 3)"><path d="M0 8a9 9 0 1 1 3 8" fill="none" stroke="#1d7a12" stroke-width="5"/><path d="M0 8a9 9 0 1 1 3 8" fill="none" stroke="#6fd04f" stroke-width="3"/><path d="M-5 5l5.500 8 6-7z" fill="#6fd04f" stroke="#1d7a12" stroke-width=".9"/></g>'
D["cp-defaults"] = at(D["file-exe"], -1, -2, .88) + at(D["ok"], 22, 21, .56)
D["cp-bluetooth"] = sh(24, 44.5, 10) + '<ellipse cx="24" cy="23.500" rx="14" ry="20" fill="url(#glb)" stroke="#0a3a94" stroke-width="1"/><path d="M16.500 16L31 30l-7.500 6.500V10L31 17 16.500 31" fill="none" stroke="#fff" stroke-width="2.700" stroke-linejoin="round"/>' + gloss("M11.500 20c1-10 6-15 12.500-15s11.500 5 12.500 15q-12.500-5-25 0z", .4)
D["cp-wifi"] = at(PC, -2, 6, .85) + '<path d="M28 18q7-6 14 0M25 13q10-9 20 0M31.500 22.500q3.500-3 7 0" fill="none" stroke="#1d7a12" stroke-width="4" stroke-linecap="round"/><path d="M28 18q7-6 14 0M25 13q10-9 20 0M31.500 22.500q3.500-3 7 0" fill="none" stroke="#8ae86a" stroke-width="2.200" stroke-linecap="round"/>'

# ---- more pages of the Control Panel --------------------------------------------------------------------------------
WINDOW = ('<rect x="{0}" y="{1}" width="{2}" height="{3}" rx="1.800" fill="url(#sil)" stroke="#33597f" stroke-width="1"/><path d="M{0} {4}q0-1.800 1.800-1.800h{5}q1.800 0 1.800 1.800V{6}H{0}z" fill="url(#bl)"/>'
          '<rect x="{7}" y="{6}" width="{8}" height="{9}" fill="#fff" stroke="#9fb0c4" stroke-width=".6"/><circle cx="{10}" cy="{11}" r="1.300" fill="#ffb0a0"/>')


def window(x, y, w, h):
    return WINDOW.format(x, y, w, h, y + 1.8, w - 3.6, y + 6.5, x + 1.8, w - 3.6, h - 8.4, x + w - 3.6, y + 3.3)


DEFS += lg("glass", "#e8f5ff", "#7fb8ec", 1, 1, '<stop offset=".45" stop-color="#b9dcf8"/><stop offset=".46" stop-color="#8cc3f0"/>') + lg("gold2", "#fff0a8", "#d98a0e")
D["cp-features"] = (sh(24, 44, 17) + window(4, 6, 34, 32) + "".join(f'<rect x="9" y="{16 + i * 7}" width="4.600" height="4.600" fill="#fff" stroke="#4a6a92" stroke-width=".9"/><path d="M16.500 {18.4 + i * 7}h15" stroke="#8fa9c8" stroke-width="1.600"/>' for i in range(3))
                    + "".join(f'<path d="M10 {18 + i * 7}l1.300 1.600 2.700-4" fill="none" stroke="#1d7a12" stroke-width="1.300"/>' for i in (0, 2)) + at(BASE["W_gear"], 22, 22, .55))
# a program made for Windows, and the wine that runs it
DEFS += lg("wine", "#c8324a", "#6e0a1e") + lg("bowl", "#ffffff", "#b9d2ea", 1, 0, '<stop offset=".5" stop-color="#e4f0fb"/>')
WINEGLASS = ('<path d="M27.500 17.500h16q1.600 14.500-6.400 17v5.800q4.600.5 5.300 3.200H28.600q.7-2.700 5.300-3.200v-5.800q-8-2.500-6.400-17z" fill="url(#bowl)" fill-opacity=".82" stroke="#5b7896" stroke-width="1" stroke-linejoin="round"/>'
             '<path d="M28.300 24.200q7.200 1.500 14.400 0-.2 7.400-7.200 9.300-7-1.900-7.200-9.300z" fill="url(#wine)"/><path d="M28.300 24.200q7.200-1.500 14.400 0-7.200 1.500-14.400 0z" fill="#e0607a"/><path d="M30.300 19.500q-.6 7.500 2.300 11" fill="none" stroke="#fff" stroke-width="1.300" stroke-linecap="round" opacity=".75"/>')
D["cp-windowsprograms"] = sh(23, 44, 18) + window(3, 6, 35, 31) + lines(9, 18, 15, 4, 4) + WINEGLASS
D["file-msi"] = at(BASE["W_software"], -3, 0, .95) + at(WINEGLASS, 6.4, 5.7, .86)
D["cp-permissions"] = at(window(4, 6, 36, 32), 0, -2, .95) + at(D["key"], 14, 15, .7)
D["cp-windowcolor"] = (sh(23, 43.5, 18) + '<rect x="3" y="5" width="35" height="30" rx="3" fill="url(#glass)" stroke="#33597f" stroke-width="1"/><rect x="6.500" y="12" width="28" height="19.500" fill="#fff" stroke="#6d93ba" stroke-width=".8"/><circle cx="33.500" cy="8.500" r="1.500" fill="#e0452f"/>'
                       + at(BASE["W_paint"], 19, 18, .6))
D["cp-background"] = (sh(24, 44, 18) + '<rect x="3" y="6" width="42" height="34" rx="1.500" fill="url(#wood)" stroke="#6b4a1c" stroke-width="1"/><rect x="7" y="10" width="34" height="26" fill="#fff" stroke="#8a6a34" stroke-width=".6"/>' + photo(7.2, 10.2, 33.6, 25.6))
D["cp-startup"] = sh(24, 44, 16) + window(4, 5, 36, 31) + at(ARROW, 33, 32, 1.05)
D["cp-windows"] = sh(24, 44, 17) + window(4, 4, 29, 24) + window(14, 16, 30, 26)
STAR = '<path d="M0-10l2.300 7.700L10 0 2.300 2.300 0 10-2.300 2.300-10 0-2.300-2.300z" fill="url(#gold2)" stroke="#a86a00" stroke-width=".7" stroke-linejoin="round"/>'
D["cp-effects"] = at(window(4, 6, 34, 30), 0, 0, 1) + at(STAR, 34, 32, 1.15) + at(STAR, 14, 26, .62) + at(STAR, 24, 15, .42)
D["cp-other"] = (sh(24, 43, 18) + '<path d="M16 15v-4q0-4 4-4h8q4 0 4 4v4" fill="none" stroke="#5f6976" stroke-width="3.200"/><rect x="4" y="14" width="40" height="27" rx="3" fill="url(#red)" stroke="#8a1408" stroke-width="1"/><path d="M4 25h40v3H4z" fill="#5a0c04" opacity=".55"/>'
                 '<rect x="20" y="22.500" width="8" height="8" rx="1.500" fill="url(#gold)" stroke="#a86a00" stroke-width=".8"/>' + gloss("M5.500 17q0-1.500 1.500-1.500h34q1.500 0 1.500 1.500v6Q24 20 5.500 24z", .35))
CLOUD = '<path d="M11 36Q2 36 2 28.500T10.500 21Q12 9 23 9t13.500 9.500Q46 18.500 46 27.500T37 36z" fill="url(#paper)" stroke="#6d84a3" stroke-width="1.100"/>' + gloss("M12 23Q14 11 23 11t12 9.500q6 0 8 4Q30 21 12 23z", .8)
D["cp-accounts"] = sh(24, 44, 16) + at(CLOUD, 0, -4, 1) + bust(24, 27, .85)
D["cp-bell"] = (sh(24, 44.5, 12) + '<circle cx="24" cy="38.500" r="4.200" fill="url(#gold)" stroke="#a86a00" stroke-width=".9"/><path d="M24 4q3 0 3 3c7 1.500 9.500 8 9.500 15 0 7 2.500 9.500 5.500 13H6c3-3.500 5.500-6 5.500-13 0-7 2.500-13.500 9.500-15q0-3 3-3z" fill="url(#gold)" stroke="#a86a00" stroke-width="1.100" stroke-linejoin="round"/>'
                + gloss("M14 23c0-8 3-13 8-14 1.500 0 1.500 2 0 3-3.500 2.500-4 8-4.500 13-1.500 1-3.500 0-3.500-2z", .7))
D["cp-thunderbolt"] = sh(24, 45, 11) + '<path d="M29 2L9 27h12l-4 19 22-27H26z" fill="url(#gold2)" stroke="#a86a00" stroke-width="1.300" stroke-linejoin="round"/>' + gloss("M27 6L13 24.500h9z", .65)
D["house"] = (sh(28, 43, 17, 3) + '<path d="M30 26L44 18v18.500L29 44.500z" fill="url(#cream2)" stroke="#8a6a3c" stroke-width=".7" stroke-linejoin="round"/><path d="M15.500 11.500L5 20v14.500l24 10L30.500 26z" fill="url(#cream)" stroke="#8a6a3c" stroke-width=".7" stroke-linejoin="round"/>'
              '<path d="M17.700 28.500l6.600 2.800v11.300l-6.600-2.750z" fill="url(#ink)" stroke="#14264a" stroke-width=".8" stroke-linejoin="round"/><path d="M18.700 30.200l4.600 1.950v3.200l-4.600-1.950z" fill="#fff" opacity=".22"/><circle cx="22.900" cy="37.600" r=".9" fill="#ffd45a"/><path d="M16.700 39.500l8.600 3.600-1.900 1.500-8.800-3.700z" fill="#ffcf3f" stroke="#a87f24" stroke-width=".5"/>'
              '<path d="M8.300 24.200l5.900 2.500v5.400l-5.900-2.500z" fill="#3b4a63" stroke="#f8efdc" stroke-width="1.100" stroke-linejoin="round"/><path d="M8.900 25.100l2.500 1.050v3.700l-2.500-1.050z" fill="#9fc0e4" opacity=".7"/><path d="M34.300 27.400l5.700-3.200v5.800l-5.700 3.100z" fill="#3b4a63" stroke="#f1e2c4" stroke-width="1" stroke-linejoin="round"/>'
              '<path d="M15.300 10.200L27 2.700l20 14.800L31.700 26z" fill="url(#tile)" stroke="#7a1a08" stroke-width=".8" stroke-linejoin="round"/><path d="M19.200 7.800l16.700 15.900M23.100 5.300l17.500 15.800" stroke="#7a1a08" stroke-width=".5" opacity=".45"/>'
              '<path d="M23.600 5.600V1.200l3.300-1 3.300 1.400v6.900z" fill="url(#brick)" stroke="#6b2410" stroke-width=".7" stroke-linejoin="round"/><path d="M26.900 .2v6.600l3.300 1.700V1.600z" fill="#6b2410" opacity=".35"/>'
              '<path d="M15.300 9.800L31.900 25.700l-1.600 1.900L15.300 13.100 3 22.500l-1.700-2.200z" fill="#fffaf0" stroke="#a08a64" stroke-width=".7" stroke-linejoin="round"/>')
D["internet"] = sh(24, 45, 13) + globe(24, 23.5, 19.5)
D["lan"] = (sh(24, 44.5, 13) + '<path d="M24 30v10q0 4-6 4" fill="none" stroke="#2f6fc0" stroke-width="5"/><path d="M12 9h5V5h14v4h5v19q0 3-3 3H15q-3 0-3-3z" fill="url(#glass)" stroke="#33597f" stroke-width="1.100" stroke-linejoin="round"/>'
            + "".join(f'<path d="M{16.2 + i * 2.6:.1f} 11v8" stroke="#c98a1c" stroke-width="1.300"/>' for i in range(7)) + '<path d="M18 31h12v4H18z" fill="url(#bl)" stroke="#0b469a" stroke-width=".8"/>' + gloss("M13.500 10.500h5v-4h11v4h5v7Q24 16 13.500 22z", .4))
D["narrator"] = at(D["speaker"], 0, 6, .8) + '<path d="M22 5h20q3 0 3 3v12q0 3-3 3H32l-7 7v-7h-3q-3 0-3-3V8q0-3 3-3z" fill="url(#paper)" stroke="#6d84a3" stroke-width="1.100" stroke-linejoin="round"/>' + lines(23.5, 10.5, 17, 3, 3.6, "#2a6fc8", 1.6)
D["chip"] = ("".join(f'<path d="M{13 + i * 5.5} 4v40M4 {13 + i * 5.5}h40" stroke="#c98a1c" stroke-width="2"/>' for i in range(5)) + '<rect x="8" y="8" width="32" height="32" rx="2" fill="url(#grn)" stroke="#1d5a12" stroke-width="1"/><rect x="13" y="13" width="22" height="22" rx="2" fill="url(#sil)" stroke="#5f6976" stroke-width="1"/>'
             + gloss("M14.500 14.500h19v8Q24 21 14.500 28z", .6))
D["event-log"] = page(6, 4, 30, 39) + "".join(at(D[n], 9.5, 9 + i * 9.4, .17) + f'<path d="M20 {13.2 + i * 9.4:.1f}h12" stroke="#8fa9c8" stroke-width="1.500"/>' for i, n in enumerate(("info", "warning", "error"))) + at(D["clock"], 23, 22, .5)
D["disk-chart"] = at(BASE["W_drive"], 0, 4, .95) + '<circle cx="32" cy="16" r="13" fill="url(#bl)" stroke="#0b469a" stroke-width="1"/><path d="M32 16V3a13 13 0 0 1 11.300 19.500z" fill="url(#pink)" stroke="#8a1a58" stroke-width=".8"/>' + gloss("M21 13a11.500 11.500 0 0 1 22 0Q32 9 21 13z", .5)
D["menu-edit"] = sh(22, 44, 15) + '<rect x="5" y="5" width="30" height="36" rx="2" fill="url(#paper)" stroke="#33597f" stroke-width="1"/><path d="M24 6h9q1 0 1 1v32q0 1-1 1h-9z" fill="url(#bl)"/>' + "".join(f'<rect x="8" y="{9 + i * 6}" width="4" height="4" rx=".8" fill="url(#{c})"/><path d="M14 {11 + i * 6}h7" stroke="#8fa9c8" stroke-width="1.500"/>' for i, c in enumerate(("org", "grn", "bl", "pur", "teal"))) + at(PEN, 14, 6, .85)
D["bug"] = (sh(24, 44, 14) + '<path d="M12 18L5 13M11 26H3M12 33l-7 6M36 18l7-5M37 26h8M36 33l7 6M19 9l-4-5M29 9l4-5" fill="none" stroke="#2a2f38" stroke-width="2.200" stroke-linecap="round"/><path d="M16 14q0-7 8-7t8 7z" fill="url(#blk)" stroke="#0a0d12" stroke-width=".9"/>'
            '<path d="M24 12c9 0 13 7 13 15s-5 15-13 15-13-7-13-15 4-15 13-15z" fill="url(#red)" stroke="#6b0c04" stroke-width="1.100"/><path d="M24 12v30" stroke="#6b0c04" stroke-width="1.400"/><circle cx="17.500" cy="21" r="2.600" fill="#2a0804"/><circle cx="30.500" cy="21" r="2.600" fill="#2a0804"/><circle cx="17" cy="31" r="2.800" fill="#2a0804"/><circle cx="31" cy="31" r="2.800" fill="#2a0804"/>' + gloss("M13 24c0-7 4-11 11-11s11 4 11 11Q24 18 13 24z", .35))
D["history"] = page(6, 4, 30, 39) + lines(11, 14, 20, 6, 3.8) + at(D["clock"], 21, 21, .54)

# ---- signs of the ribbons and tool bars
PENCIL = '<path d="M-4-20h8V11L0 20l-4-9z" fill="url(#gold)" stroke="#8a5a0c" stroke-width=".9"/><path d="M-1.300-17v27M1.700-17v27" stroke="#c98a1c" stroke-width=".9" opacity=".7"/><path d="M-4 11h8L0 20z" fill="#f6dcb4" stroke="#7d5119" stroke-width=".8"/><path d="M-1.500 16.500h3L0 20z" fill="#222"/><path d="M-4-20h8v-3a2 2 0 0 0-2-2h-4a2 2 0 0 0-2 2z" fill="#ef8b8b" stroke="#a83a3a" stroke-width=".9"/><path d="M-4-20h8v2.500h-8z" fill="#c9d3df" stroke="#66768a" stroke-width=".7"/>'
DASH = '<rect x="{0}" y="{1}" width="{2}" height="{3}" fill="{4}" stroke="#2f6fc0" stroke-width="2" stroke-dasharray="4 3"/>'
CURSOR = '<path d="M0 0v19l4.600-4.200 3.200 7.300 3.300-1.400-3.200-7.200h6.100z" fill="#fff" stroke="#111" stroke-width="1.400" stroke-linejoin="round"/>'
SMALLPIC = '<rect x="{0}" y="{1}" width="{2}" height="{3}" fill="#fff" stroke="#6d7f96" stroke-width="1"/><rect x="{4}" y="{5}" width="{6}" height="{7}" fill="url(#wall)"/>'


def small_picture(x, y, w, h):
    return SMALLPIC.format(x, y, w, h, x + 2, y + 2, w - 4, h - 4) + f'<path d="M{x + 2} {y + h - 2}l{w * .28:.1f}-{h * .36:.1f} {w * .2:.1f} {h * .2:.1f} {w * .18:.1f}-{h * .16:.1f} {w * .34 - 4 + w * 0:.1f} {h * .32:.1f}z" fill="#57b04a"/>'


def turn_arrow(left):
    a = '<path d="M9 31C9 17 20 11 30 13V6.500L43 18 30 29.500V23c-8-2-14 1-15 8z" fill="url(#bl)" stroke="#0b469a" stroke-width="1.200" stroke-linejoin="round"/><path d="M11.500 27C13 18 21 13.500 31.500 15.500v-5l8 7.300" fill="none" stroke="#fff" stroke-width="1.600" opacity=".6"/>'
    return f'<g transform="translate(48 0) scale(-1 1)">{a}</g>' if left else a


D["act-paste"] = (sh(24, 45, 15) + '<rect x="8" y="6" width="29" height="37" rx="2.500" fill="url(#wood)" stroke="#6b4a1c" stroke-width="1"/><rect x="11" y="10" width="23" height="30" fill="#fff" stroke="#b7a27c" stroke-width=".7"/>'
                  '<path d="M16 9.500V7h4c0-4 5-4 5 0h4v2.500a1.500 1.500 0 0 1-1.500 1.500h-10A1.500 1.500 0 0 1 16 9.500z" fill="url(#silD)" stroke="#51606f" stroke-width=".9"/>' + '<g transform="translate(20 18)">' + '<path d="M0 0h16l7 7v20H0z" fill="#fff" stroke="#7d90a8" stroke-width="1"/><path d="M16 0v7h7z" fill="#dbe6f2" stroke="#7d90a8" stroke-width="1"/></g>' + lines(24, 29, 15, 4, 3.6))
D["act-copy"] = "".join(f'<g transform="translate({x} {y})"><path d="M0 0h16l7 7v23H0z" fill="#fff" stroke="#6d84a3" stroke-width="1.100"/><path d="M16 0v7h7z" fill="#cfdff0" stroke="#6d84a3" stroke-width="1.100"/><path d="M4 8h9M4 12h15M4 16h15M4 20h15M4 24h10" stroke="#5b8fd0" stroke-width="1.300"/></g>' for x, y in ((6, 4), (19, 14)))
D["act-cut"] = ('<path d="M19 27L33 4c2 3 1 7-1 11l-9 15zM29 27L15 4c-2 3-1 7 1 11l9 15z" fill="url(#sil)" stroke="#51606f" stroke-width="1"/><circle cx="24" cy="26" r="1.500" fill="#51606f"/>'
                '<circle cx="15" cy="36" r="6" fill="none" stroke="#0b3f94" stroke-width="5"/><circle cx="15" cy="36" r="6" fill="none" stroke="#2f7fe0" stroke-width="3"/><circle cx="33" cy="36" r="6" fill="none" stroke="#0b3f94" stroke-width="5"/><circle cx="33" cy="36" r="6" fill="none" stroke="#2f7fe0" stroke-width="3"/>')
D["act-select"] = DASH.format(6, 8, 34, 28, "#dcebfb") + f'<g transform="translate(25 20)">{CURSOR}</g>'
D["act-lasso"] = '<path d="M8 20C6 8 22 4 33 9s12 19 0 24S10 34 8 20z" fill="#dcebfb" stroke="#2f6fc0" stroke-width="2" stroke-dasharray="4 3"/>' + f'<g transform="translate(24 22)">{CURSOR}</g>'
D["act-crop"] = small_picture(12, 13, 24, 22) + '<path d="M14 3v31h31M34 45V14H3" fill="none" stroke="#fff" stroke-width="6.500"/><path d="M14 3v31h31M34 45V14H3" fill="none" stroke="#2b3a4e" stroke-width="3.600"/>'
D["act-resize"] = DASH.format(4, 5, 39, 36, "#eef5fd") + small_picture(4, 19, 24, 22) + '<path d="M28 18l8-8m0 7v-7h-7" fill="none" stroke="#1d57b0" stroke-width="2.800"/>'
D["act-rotate"] = small_picture(5, 22, 23, 20) + '<path d="M20 15c3-8 13-10 19-3" fill="none" stroke="#0b3f94" stroke-width="5.500"/><path d="M20 15c3-8 13-10 19-3" fill="none" stroke="#3a8be8" stroke-width="3.300"/><path d="M34 17h12V5z" fill="#3a8be8" stroke="#0b3f94" stroke-width="1.100"/>' + '<path d="M31 24h12v18H31z" fill="#eef5fd" stroke="#7d90a8" stroke-dasharray="2.500 2"/>'
D["act-rotate-left"] = f'<g transform="translate(48 0) scale(-1 1)">{D["act-rotate"]}</g>'
D["act-flip-h"] = '<path d="M20 8v32H4z" fill="url(#bl)" stroke="#0b469a" stroke-width="1"/><path d="M28 8v32h16z" fill="#e2ecf7" stroke="#6d84a3" stroke-width="1"/><path d="M24 4v40" stroke="#444" stroke-width="1.600" stroke-dasharray="3 2.500"/>'
D["act-flip-v"] = f'<g transform="rotate(90 24 24)">{D["act-flip-h"]}</g>'
D["act-bucket"] = (sh(24, 44.5, 14) + '<path d="M9 21L25 6l17 17-17 17z" fill="url(#sil)" stroke="#51606f" stroke-width="1.200"/><path d="M25 6l17 17-6 6-17-17z" fill="#fff" opacity=".45"/><path d="M12.500 24L33 24.500l6 1L25 40z" fill="url(#bl)" opacity=".85"/>'
                   '<path d="M17 14C15 2 28 0 29 11" fill="none" stroke="#51606f" stroke-width="2"/><path d="M9 21c-5 5-6 10-5.500 14 .3 3 5 3 5.300 0 .3-4 .2-9 .2-14z" fill="url(#bl)" stroke="#0b469a" stroke-width="1"/>')
D["act-eraser"] = sh(24, 43, 16) + '<g transform="rotate(-35 24 24)"><rect x="5" y="16" width="38" height="16" rx="3" fill="#fff" stroke="#7a4650" stroke-width="1.100"/><path d="M5 19a3 3 0 0 1 3-3h12v16H8a3 3 0 0 1-3-3z" fill="#f4a9b4" stroke="#a84a5c" stroke-width="1.100"/><path d="M20 16h20a3 3 0 0 1 3 3v10a3 3 0 0 1-3 3H20z" fill="url(#bl)" stroke="#0b469a" stroke-width="1.100"/><path d="M8 19h32" stroke="#fff" stroke-width="1.800" opacity=".6"/></g>'
D["act-picker"] = '<g transform="translate(24 24) rotate(45)"><path d="M-3.500-6h7V14L1 21h-2l-2.500-7z" fill="#e9f3fc" stroke="#51606f" stroke-width="1.100"/><path d="M-2.300 5h4.600v8.500L.6 19h-1.200l-1.700-5.500z" fill="#e23a28"/><rect x="-7" y="-10" width="14" height="5" rx="1.500" fill="url(#dark)" stroke="#0a0d12"/><path d="M-4-10v-7a4 4 0 0 1 8 0v7z" fill="url(#dark)" stroke="#0a0d12"/><path d="M-2-17v6" stroke="#fff" stroke-width="1.300" opacity=".6"/></g><path d="M8 40c-2 3-1.500 5 .5 5s2.500-2 .5-5z" fill="#e23a28"/>'
D["act-text"] = '<path d="M5 41L20 6h8l15 35h-8.500l-3-7.500h-15L13.500 41zM19 26.500h10l-5-12.500z" fill="url(#bl)" stroke="#0b3f94" stroke-width="1.300" stroke-linejoin="round"/><path d="M21.500 8.500h5" stroke="#fff" stroke-width="1.500" opacity=".6"/>'
D["act-pencil"] = sh(20, 44, 11) + f'<g transform="translate(25 24) rotate(42)">{PENCIL}</g>'
# a glass on its own: large with a handle to the right for zooming, small with a handle to the left for searching
LENS = ('<path d="M17.500 21.500L8.500 31.500" stroke="#4c5866" stroke-width="6.400" stroke-linecap="round"/><path d="M17.500 21.500L8.500 31.500" stroke="#c9d1d9" stroke-width="4.400" stroke-linecap="round"/><path d="M16 21.600l-8 9" stroke="#fff" stroke-width="1.200" stroke-linecap="round" opacity=".8"/>'
        '<circle cx="25" cy="13.500" r="10.300" fill="#d8ecfb" fill-opacity=".82" stroke="#59687a" stroke-width="3.400"/><circle cx="25" cy="13.500" r="10.300" fill="none" stroke="#c3cdd8" stroke-width="1.700"/><path d="M17.500 13a8 8 0 0 1 14.500-3.500Q24 9 17.500 13z" fill="#fff" opacity=".85"/>')
ZOOM = (sh(26, 45, 13) + '<path d="M30 28l11 12" stroke="#3a2412" stroke-width="7.400" stroke-linecap="round"/><path d="M31 29.200l9.700 10.600" stroke="#c07c36" stroke-width="5" stroke-linecap="round"/><path d="M31.800 28.800l9 9.800" stroke="#ffe0b8" stroke-width="1.200" opacity=".7"/>'
        '<circle cx="20" cy="18" r="14" fill="#d8ecfb" stroke="#59687a" stroke-width="4"/><circle cx="20" cy="18" r="14" fill="none" stroke="#dfe5ea" stroke-width="2.200"/>' + gloss("M8.500 16a11.700 11.700 0 0 1 23 0Q20 10 8.500 16z", .85))
D["act-zoom"] = ZOOM
for n, m, k in (("in", "M20 11v14M13 18h14", 1), ("out", "M13 18h14", 1), ("one", "M12 12l3.500-2.500v17M21 14.500v.1M21 21.500v.1M27 12l2.500-2.500v17", .82)):
    d = f'd="{m}" transform="translate(20 18) scale({k}) translate(-20 -18)" fill="none" stroke-linecap="round" stroke-linejoin="round"'
    D["act-zoom-" + n] = ZOOM + f'<path {d} stroke="#fff" stroke-width="6" opacity=".8"/><path {d} stroke="#1257b4" stroke-width="3.400"/>'
D["act-save"] = sh(24, 44, 17) + '<path d="M6 8a3 3 0 0 1 3-3h27l6 6v28a3 3 0 0 1-3 3H9a3 3 0 0 1-3-3z" fill="url(#flop)" stroke="#2a3a7c" stroke-width="1.200"/><rect x="12" y="5.500" width="21" height="14" fill="#fff" stroke="#8a97b8" stroke-width=".7"/><path d="M15 10h15M15 14h15" stroke="#9db0d8" stroke-width="1.500"/><rect x="13" y="26" width="22" height="16" fill="url(#silD)" stroke="#51606f" stroke-width=".8"/><rect x="26" y="29" width="5" height="10" fill="#39498f"/><path d="M7.500 9v28" stroke="#fff" stroke-width="1.300" opacity=".45"/>'
DEFS += lg("flop", "#8fa0e6", "#4557ae")
D["act-saveas"] = at(D["act-save"], -2, -2, .9) + f'<g transform="translate(34 33) rotate(42) scale(.6)">{PENCIL}</g>'
D["act-undo"], D["act-redo"] = turn_arrow(True), turn_arrow(False)
D["act-delete"] = '<path d="M9 13l5-5 10 10L34 8l5 5-10 10 10 10-5 5-10-10-10 10-5-5 10-10z" fill="url(#red)" stroke="#8a140a" stroke-width="1.300" stroke-linejoin="round"/><path d="M11 13l3-2.500 10 10 10-10 2.500 2.500" fill="none" stroke="#fff" stroke-width="1.500" opacity=".55"/>'
D["act-find"] = (sh(24, 43, 17) + '<path d="M9 17l3-10h7l2 10zM39 17L36 7h-7l-2 10z" fill="url(#dark)" stroke="#0a0d12"/><path d="M7 17h14v14a7 7 0 0 1-14 0zM27 17h14v14a7 7 0 0 1-14 0z" fill="url(#dark)" stroke="#0a0d12"/><rect x="21" y="15" width="6" height="9" fill="#3a4454" stroke="#0a0d12"/>'
                 '<circle cx="14" cy="32" r="5" fill="url(#glb)" stroke="#7fa8d8"/><circle cx="34" cy="32" r="5" fill="url(#glb)" stroke="#7fa8d8"/><path d="M12 10v6M31 10v6" stroke="#fff" stroke-width="1.500" opacity=".45"/>')
# the glass of every search box
D["act-search"] = ('<path d="M19.500 27.500L8.500 38.500" fill="none" stroke="#0f3246" stroke-width="8.500" stroke-linecap="round"/><path d="M17.500 27.300L8.300 36.500" fill="none" stroke="#6fa3bd" stroke-width="1.800" stroke-linecap="round" opacity=".75"/>'
                   '<circle cx="29.500" cy="17.500" r="11.500" fill="url(#seekin)" stroke="url(#seek)" stroke-width="6.400"/><path d="M20 13a10.500 10.500 0 0 1 12-6" fill="none" stroke="#fff" stroke-width="1.600" stroke-linecap="round" opacity=".6"/>')
DEFS += lg("seek", "#3cbcc4", "#1a5c9a") + lg("seekin", "#ffffff", "#d3ebf6")
D["act-replace"] = '<path d="M3 22L9 5h4l6 17h-4l-1-3.600H8L7 22zM9 15h4l-2-6.500z" fill="#1d57b0"/><path d="M28 24h7c6 0 7 7 3 8.500 5 1.500 4 10.500-4 10.500h-6zM32 27.500v4h3c3 0 3-4 0-4zM32 34.500v5h3c4 0 4-5 0-5z" fill="#c8321e"/><path d="M24 11c9-2 14 2 14 9M34 16l4.500 5L43 15.500" fill="none" stroke="#4a5a70" stroke-width="2.600"/><path d="M22 38c-7 1-11-2-12-9M6 33l4-5 4.500 4.500" fill="none" stroke="#4a5a70" stroke-width="2.600"/>'
D["act-picture"] = at(photo(5, 8, 38, 32, 0), 0, 0, 1)
D["act-new"] = page()
D["act-open"] = D["folder-open"]
D["cp-datetime"] = (sh(21, 45, 17, 1.900) + '<rect x="3" y="12.500" width="34" height="31" rx="1.500" fill="url(#paper)" stroke="#6f7c8b" stroke-width="1.100"/><path d="M5 14.500h30v5H5z" fill="url(#teal)"/>'
                    + "".join(f'<rect x="{6.2 + c * 4.9:.1f}" y="{22 + r * 5.2:.1f}" width="3.300" height="3.500" fill="{"#e0452f" if (r, c) == (2, 3) else "#2a9fae"}"/>' for r in range(4) for c in range(6) if not (r == 0 and c < 2) and not (r == 3 and c > 3))
                    + at(D["clock"], 21.500, -.5, .55))
D["act-date"] = D["cp-datetime"]
D["act-properties"] = page(8, 4, 27, 39) + lines(13, 15, 17, 6) + at(D["ok"], 23, 23, .52)


# ---- everything with a computer ------------------------------------------------------------------------------------
def shine(flat, u1, v1, u2, v2):
    """The blue screen of a laptop or tablet, with the same shine as on the monitors"""
    return (f'<path d="{patch(flat, u1, v1, u2, v2)}" fill="url(#cob)" stroke="#141a4a" stroke-width=".5"/><path d="{flat((.45, v1), (u2, v1), (u2, v2), (.6, v2))}" fill="url(#swp)"/>'
            f'<path d="{flat((u1, .4), (.22, v2), (u1, v2))}" fill="#fff" opacity=".16"/>')


LID, DECK = plane((17.5, 3.5), (45, 6.4), (41, 29.8), (14, 25.6)), plane((14, 26), (41, 30.2), (31, 42.6), (3, 36.8))
D["laptop"] = ('<path d="M5 40.500l27 5.500 13-15-8-3z" fill="#000" opacity=".18"/><path d="M3 36.800l28 5.800L41 30.200v1.600L31.200 44.500 3 38.600z" fill="url(#silD)" stroke="#5f6976" stroke-width=".6" stroke-linejoin="round"/>'
               f'<path d="{patch(DECK, 0, 0, 1, 1)}" fill="url(#frm)" stroke="#75808b" stroke-width=".7" stroke-linejoin="round"/><path d="{patch(DECK, .07, .09, .93, .6)}" fill="url(#blk)" stroke="#1a1e26" stroke-width=".5"/>'
               + "".join(f'<path d="{patch(DECK, .09, .13 + i * .118, .91, .13 + i * .118 + .07)}" fill="#8793a1" opacity=".8"/>' for i in range(4))
               + "".join(f'<path d="{patch(DECK, .155 + i * .082, .1, .165 + i * .082, .59)}" fill="#20262e"/>' for i in range(10))
               + f'<path d="{patch(DECK, .36, .68, .64, .93)}" fill="#c3cbd3" stroke="#8a96a2" stroke-width=".5"/>'
               f'<path d="{patch(LID, 0, 0, 1, 1)}" fill="url(#frm)" stroke="#75808b" stroke-width=".8" stroke-linejoin="round"/>' + shine(LID, .045, .06, .955, .9))
SLATE = plane((8.5, 5), (43, 8.4), (40.5, 39.5), (5, 34.5))
D["tablet"] = ('<path d="M7 38l33 5 5-4-3-4z" fill="#000" opacity=".18"/><path d="M5 34.500l35.500 5L43 8.400l1.500 1L42 41.300 6 36.200z" fill="url(#silD)" stroke="#5f6976" stroke-width=".6" stroke-linejoin="round"/>'
               f'<path d="{patch(SLATE, 0, 0, 1, 1)}" fill="url(#frm)" stroke="#75808b" stroke-width=".9" stroke-linejoin="round"/>' + shine(SLATE, .08, .09, .92, .91)
               + f'<path d="{patch(SLATE, .46, .94, .54, .97)}" fill="#75808b"/>')


def computer(inner=""):
    """The computer itself: a tower and a monitor"""
    return sh(24, 42.6, 19) + TOWER + at(monitor(inner), 9.2, 4.2, .87)


def checks(x, y, w, h, n=3):
    """A small window with a list of ticked lines"""
    step = (h - 6) / n
    return (f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="1.200" fill="url(#paper)" stroke="#6f7c8b" stroke-width="1"/><path d="M{x + 1} {y + 2.6}h{w - 2}" stroke="#c4cdd7" stroke-width="2"/>'
            + "".join(f'<path d="M{x + 2.8} {y + 5.6 + i * step + step * .35:.2f}l1.900 2.200 3.500-4.800" fill="none" stroke="#0f8a96" stroke-width="1.800"/><path d="M{x + 10.5} {y + 5.6 + i * step + step * .4:.2f}h{w - 14}" stroke="#8b97a5" stroke-width="1.200"/>' for i in range(n)))


GLOW = '<circle cx="24" cy="20" r="15" fill="url(#spark)" opacity=".9"/>'
LEAFSCREEN = GLOW + '<g transform="translate(13.800 9) scale(.205)">@LEAVES@</g>'
WRENCH = '<g transform="translate(34 33) rotate(-45)"><path d="M-3.500-9a6.500 6.500 0 0 0 0 11V14q3.500 3.500 7 0V2a6.500 6.500 0 0 0 0-11v6h-7z" fill="url(#sil)" stroke="#5f6976" stroke-width=".9"/></g>'
D["display"] = screen("".join(f'<path d="M7 {12 + i * 5}h34v2.400H7z" fill="#4f8cff" opacity=".5"/>' for i in range(4)) + '<path d="M10 27.500L13.500 14l3.200 3.800L33 10.500l3.800 5.800L21.500 24l3 3.600z" fill="url(#grn)" stroke="#1d6b12" stroke-width=".9" stroke-linejoin="round"/>')
D["cp-system"] = computer('<path d="M14.500 20.500l6 6.500 12-15" fill="none" stroke="#fff" stroke-width="4"/>')
D["cp-info"] = at(PC, -3, -1.2, .92) + at(D["info"], 21, 20, .57)
D["cp-signin"] = at(screen(""), -2, -1.3, .95) + bust(21, 17, .72) + at(D["key"], 21, 21, .56)
# the desktop: a flat blue screen with the taskbar
DEFS += (lg("dsk", "#1f6fd8", "#8fd0fa", 1, 1, '<stop offset=".45" stop-color="#2f8fe8"/>') + lg("dskB", "#5fa3dc", "#0b3a74", 0, 1, '<stop offset=".5" stop-color="#1d5a9e"/>')
         + lg("gad", "#0e4a78", "#a9d6e6", 1, 1, '<stop offset=".48" stop-color="#3c83ad"/><stop offset=".5" stop-color="#6aa9c6"/>') + lg("gadF", "#e4f3fa", "#5f93b2", 1, 1)
         + lg("aqu", "#f2ffff", "#6fc3c6", 1, 1, '<stop offset=".45" stop-color="#bfecec"/>') + lg("aquS", "#e6fbfb", "#3f9fa4", 1, 1, '<stop offset=".5" stop-color="#96d8da"/>')
         + lg("flg", "#a6cdfb", "#0f3a9c", 1, 1, '<stop offset=".5" stop-color="#3a74dc"/>') + lg("box1", "#dfe7ee", "#8b9dae", 1, 1) + lg("box2", "#9fb0bf", "#5a6d80") + lg("box3", "#7b8fa2", "#3f5164")
         + lg("cl1", "#3be84f", "#1fa8ff") + lg("cl2", "#ff3fd4", "#ff3a14") + lg("cl3", "#ffffff", "#ffe52e", 1, 0, '<stop offset=".5" stop-color="#9dff5a"/>') + lg("menu", "#c9c9c9", "#626262"))
D["user-desktop"] = (sh(24, 41.5, 20) + '<rect x="2.500" y="8" width="43" height="32" rx="1.500" fill="url(#dsk)" stroke="#173f73" stroke-width="1.100"/><path d="M3.300 25C14 10 28 14 44.700 9v-.2H3.300z" fill="#fff" opacity=".2"/>'
                     '<rect x="3.500" y="9" width="41" height="30" fill="none" stroke="#fff" stroke-width=".9" opacity=".45"/><rect x="3" y="33.500" width="42" height="6" fill="url(#dskB)"/><path d="M3 34h42" stroke="#d6ecff" stroke-width=".7" opacity=".8"/>'
                     '<circle cx="7" cy="36.500" r="2.500" fill="url(#glb)" stroke="#d6ecff" stroke-width=".6"/><path d="M12 35.300h6v2.600h-6zM19.500 35.300h6v2.600h-6z" fill="#bfe0ff" opacity=".6"/><path d="M36 36.600h6.500" stroke="#fff" stroke-width="1.300" opacity=".85"/>')
D["cp-gadgets"] = (sh(24, 43.500, 15) + '<path d="M20 34h8l1 7h-10z" fill="url(#gadF)" stroke="#5f8aa5" stroke-width=".7"/><path d="M12 43.200q0-2.700 3-2.900h18q3 .2 3 2.900z" fill="url(#gadF)" stroke="#5f8aa5" stroke-width=".7"/>'
                   '<path d="M2 6.500l43 1.500-1 27.500L3 36z" fill="url(#gadF)" stroke="#5f8aa5" stroke-width=".9" stroke-linejoin="round"/><path d="M4 8.500l39 1.400-.9 23.600L4.900 34z" fill="url(#gad)" stroke="#12405f" stroke-width=".6"/>'
                   '<path d="M32.500 9.500l10.500.4-.9 23.600-9.600.1z" fill="#fff" opacity=".28"/>'
                   '<g transform="rotate(8 39 9)"><rect x="33.500" y="3.500" width="11" height="10.500" fill="url(#gold2)" stroke="#a87608" stroke-width=".7"/><path d="M35.500 6.500h7M35.500 9h7M35.500 11.500h4" stroke="#8a6410" stroke-width=".9" opacity=".7"/></g>'
                   '<path d="M34 17h3.500q-1-3.500 1.700-3.500T41 17h4.500v4q-3-1-3 1.600t3 1.500V28.500H34v-3.700q3.300 1 3.300-1.600T34 21.500z" fill="url(#orgV)" stroke="#9c3a05" stroke-width=".8" stroke-linejoin="round"/>'
                   '<circle cx="30.500" cy="29" r="6.300" fill="url(#red)" stroke="#8a1408" stroke-width=".8"/><circle cx="30.500" cy="29" r="4.300" fill="#fff"/><path d="M30.500 26v3.200l2.200 1.300" fill="none" stroke="#26334a" stroke-width="1.200" stroke-linecap="round"/>')
D["cp-devicemanager"] = (sh(25, 43, 18) + '<path d="M17 4L29.500 2.500V38L17 35.500z" fill="url(#paper)" stroke="#75808b" stroke-width=".8" stroke-linejoin="round"/><path d="M29.500 2.500L43 5.500V35L29.500 38z" fill="url(#silD)" stroke="#5f6976" stroke-width=".8" stroke-linejoin="round"/>'
                         '<path d="M19 6.500l8.500-.9M19 9l8.500-.8" stroke="#a7b1bb" stroke-width="1.100"/><circle cx="23.200" cy="14.500" r="2.900" fill="#e8fbe6" stroke="#2c8a28" stroke-width="1.300"/><circle cx="23.200" cy="14.500" r="1" fill="#37b52e"/>'
                         '<path d="M33 8.500l7.500 1.600M33 11.500l7.500 1.500M33 14.500l7.500 1.400" stroke="#5f6976" stroke-width=".9" opacity=".6"/>'
                         '<path d="M12 24.500v-4q0-2.600 2.600-2.300l8.800 1q2.600.3 2.600 2.900v4" fill="none" stroke="#2f3a46" stroke-width="2.600"/>'
                         '<path d="M2.500 27l8-4 26 3.200-8 4.800z" fill="url(#box1)" stroke="#46596b" stroke-width=".8" stroke-linejoin="round"/><path d="M2.500 27l26 4v13.500l-26-4.500z" fill="url(#box2)" stroke="#46596b" stroke-width=".8" stroke-linejoin="round"/>'
                         '<path d="M28.500 31l8-4.800v12.600l-8 5.700z" fill="url(#box3)" stroke="#36485a" stroke-width=".8" stroke-linejoin="round"/><path d="M2.700 31.500l25.800 4.200 7.800-4.700" fill="none" stroke="#33454f" stroke-width=".8"/>'
                         '<rect x="7.500" y="30.300" width="3.600" height="4.600" rx=".7" fill="#e6edf3" stroke="#36485a" stroke-width=".7"/><rect x="19.500" y="32.200" width="3.600" height="4.600" rx=".7" fill="#e6edf3" stroke="#36485a" stroke-width=".7"/>')
D["cp-recovery"] = (at(computer(), -2, 6.500, .9) + '<circle cx="35" cy="13" r="10" fill="url(#rbg)" stroke="#6b7480" stroke-width=".9"/><circle cx="35" cy="13" r="7.600" fill="#fff"/><path d="M35 7.500V13l3.800 2.200" fill="none" stroke="#3a4654" stroke-width="1.700" stroke-linecap="round"/>'
                    '<path d="M37 3a10.200 10.200 0 0 0-12 10" fill="none" stroke="#1d7a12" stroke-width="5"/><path d="M37 3a10.200 10.200 0 0 0-12 10" fill="none" stroke="#5fd14a" stroke-width="3.200"/><path d="M19.500 11.500h11l-5.700 7.500z" fill="#5fd14a" stroke="#1d7a12" stroke-width=".9" stroke-linejoin="round"/>')
D["cp-troubleshoot"] = (sh(24, 42.500, 20) + '<rect x="2.500" y="5" width="43" height="36.500" rx="1.500" fill="url(#paper)" stroke="#6f7c8b" stroke-width="1.100"/><path d="M3.500 8h41" stroke="#c4cdd7" stroke-width="4.400"/><path d="M33 7.800h2.500M37 7.800h2.500M41 7.800h2" stroke="#6f7c8b" stroke-width="1.500"/>'
                        + at(computer(), 8.500, 9.500, .74))
D["cp-color"] = (at(screen('<path d="M16 12l10-3 10 3-2 14-9 4-8-4z" fill="url(#cl1)"/><path d="M26 16l10-4-2 14-9 4z" fill="url(#cl2)"/><path d="M16 12l10-3 10 3-10 4z" fill="url(#cl3)"/>'), 6, -1, .9)
                 + at(page(6, 3, 32, 40, 8), -3.500, 14.500, .73) + '<path d="M5 26l7-2.800 7 2.800-1 10-6.200 3.500L5.800 36z" fill="url(#cl1)"/><path d="M12 29l7-3-1 10-6.200 3.500z" fill="url(#cl2)"/><path d="M5 26l7-2.800 7 2.800-7 3z" fill="url(#cl3)"/>')
D["cp-systemsounds"] = PC + note(17, 3, 1.500, "bl", "#0b2f7a")
# Notification Area Icons: a window of glass over the end of the taskbar
D["cp-tray"] = (sh(24, 43.500, 20, 1.700) + '<rect x="6.500" y="6" width="35" height="22" rx="2.500" fill="url(#steel)" stroke="#4f6076" stroke-width="1.200"/><rect x="7.600" y="7.100" width="32.800" height="19.800" rx="1.600" fill="none" stroke="#fff" stroke-width=".9" opacity=".75"/>'
                '<rect x="10.500" y="10" width="27" height="14" fill="#fff" stroke="#7d90a8" stroke-width=".8"/><path d="M15 14.200h18" stroke="#8b8f96" stroke-width="1.800"/><path d="M14 18.800h20" stroke="#3f78c4" stroke-width="2.600"/><path d="M13.500 20.300h21" stroke="#8ec2f2" stroke-width="1.300"/>'
                '<path d="M2.500 30.500h43v11.500h-43z" fill="url(#blk)" stroke="#0c0e12" stroke-width=".9"/><path d="M3 31h42v4.500H3z" fill="#fff" opacity=".22"/><circle cx="9.800" cy="36.300" r="2.900" fill="#fff"/><circle cx="18.300" cy="36.300" r="2.900" fill="#fff"/>'
                '<path d="M27 33.500h4.500v5.500H27zM35.500 33.500h1v1.400h-1zM35.500 37.500h1v1.400h-1zM33 33.500h1.500v5.500H33zM38 33.500h4.500v5.500H38z" fill="#fff"/>')
D["cp-taskbar"] = (sh(24, 45.300, 20, 1.900) + '<path d="M4 4.500q0-2 2-2h25q2 0 2 2V37H4z" fill="url(#menu)" stroke="#4a4a4a" stroke-width=".9"/><rect x="6.500" y="5" width="14.500" height="30" fill="#fff" stroke="#8d8d8d" stroke-width=".5"/>' + lines(8.500, 9, 10, 6, 4.300, "#9aa3ad", 1.300)
                   + "".join(f'<rect x="23" y="{5.5 + i * 5.2}" width="8" height="3.800" rx=".6" fill="#f0f0f0" opacity=".55"/>' for i in range(5))
                   + '<rect x="3" y="35" width="42" height="9.500" rx=".8" fill="url(#blk)" stroke="#16191e" stroke-width=".8"/><path d="M18 37.300h9v5h-9zM29 37.300h9v5h-9z" fill="#aeb9c6" opacity=".45"/>'
                   '<circle cx="10" cy="38" r="7.200" fill="url(#glb)" stroke="#0a2a66" stroke-width=".9"/><g transform="translate(5.200 32.500) scale(.098)">@LEAVES@</g>' + gloss("M4 36a6.200 6.200 0 0 1 12 0q-6-2.500-12 0z", .4))
# networks: the green joint between glass pipes, the computers above it
D["cp-connections"] = at(monitor(stand=False), 16.500, -.8, .7) + at(monitor(stand=False), 1.500, 1.500, .86) + PIPE
D["cp-network"] = globe(15, 16.500, 14) + at(monitor(stand=False), 25.500, 3.500, .5) + at(monitor(stand=False), 14, 6.500, .64) + at(PIPE, 2.500, 4, .9)
D["cp-netcenter"] = "".join(at(monitor(stand=False), x, y, .45) for x, y in ((8.500, -.8), (26, .8), (6.500, 14), (24, 15.600))) + at(PIPE, 2.500, 3.500, .9)
D["app-mobilitycenter"] = checks(3, 3, 31, 30) + at(D["laptop"], 12, 13, .75)
D["cp-pen"] = D["tablet"] + '<path d="M12 29c4-14 9-14 8-6s4 8 7-1 5-4 5 0" fill="none" stroke="#fff" stroke-width="1.700" stroke-linecap="round"/>' + at(PEN, 17, 5, .78)
MAP = plane((5, 9), (41, 12), (43.5, 38), (4, 32.5))
D["sensor"] = ('<path d="M6 36l36 6 4-3-3-3z" fill="#000" opacity=".18"/><path d="M7.500 7.500L39 10.200q3 .4 3.300 3.300l1.600 23q.1 3.400-3 3L6 35q-3-.6-2.900-3.600l1.300-21Q4.700 7.300 7.500 7.500z" fill="url(#frm)" stroke="#75808b" stroke-width="1"/>'
               f'<path d="{patch(MAP, .13, .08, .84, .92)}" fill="#cfe3a8" stroke="#4a5a44" stroke-width=".9"/><path d="{MAP((.13, .5), (.45, .42), (.84, .08), (.84, .26), (.6, .47), (.42, .92), (.24, .92), (.41, .56), (.13, .66))}" fill="#ffd62e" stroke="#c4940c" stroke-width=".7" stroke-linejoin="round"/>'
               f'<path d="{MAP((.66, .6), (.84, .5), (.84, .92), (.7, .92))}" fill="#7fb9ec"/><circle cx="8" cy="20" r="1.200" fill="#75808b"/><circle cx="39.700" cy="26" r="1.600" fill="#aeb7c0" stroke="#75808b" stroke-width=".6"/>')
D["act-fullscreen"] = screen('<path d="M10 11h8l-8 8zM38 11h-8l8 8zM10 29h8l-8-8zM38 29h-8l8-8z" fill="#fff"/>')

# Getting Started, setup and the Mobility Center show the same computer
D["started-new"] = screen(LEAFSCREEN)
D["started-windows"] = at(screen(""), -2, -1.200, .9) + '<g transform="translate(20 17)"><path d="M12.500 4v23" stroke="#6b4a1c" stroke-width="2.600" stroke-linecap="round"/><path d="M4 5h15l5 3.800-5 3.800H4z" fill="url(#grn)" stroke="#1d6b12" stroke-width=".9" stroke-linejoin="round"/><path d="M21 15H7l-5 3.600 5 3.600h14z" fill="url(#org)" stroke="#8a3a06" stroke-width=".9" stroke-linejoin="round"/></g>'
D["started-text"] = screen("") + '<g fill="#fff" stroke="#0b2f6b" stroke-width=".7" paint-order="stroke"><path d="M10 28l3.600-10h2.800L20 28h-2.700l-.7-2.200h-3.300l-.7 2.200zM13.900 23.700h2.100L15 20.400z"/><path d="M20 28l6.300-17h4.600L37.200 28h-4.400l-1.200-3.700h-6.100L24.300 28zM26.600 20.900h4L28.600 14.700z"/></g>'
D["app-setup"] = at(disc(24, 24, 20), -1, -1, .92) + at(screen(LEAFSCREEN), 17, 17, .64)
D["setup-nextto"] = at(screen(""), 16.500, -.7, .66) + at(screen(LEAFSCREEN), -1.500, 12, .78) + at(PLUS, 38.500, 36.500, .82)
D["setup-custom"] = at(screen(LEAFSCREEN), -2, 8, .86) + f'<g transform="rotate(4 34 14)">{checks(22, 2, 23.5, 25)}</g>'
D["setup-repair"] = at(screen(LEAFSCREEN), -2, 0, .92) + WRENCH
RAYS = "".join(f'<path d="M-2.300-10L0-15.500 2.300-10z" transform="rotate({a})" fill="url(#sun)" stroke="#b8730e" stroke-width=".7" stroke-linejoin="round"/>' for a in range(0, 360, 45))
D["mob-brightness"] = screen("") + f'<g transform="translate(32 30)">{RAYS}<circle r="8.500" fill="url(#sun)" stroke="#b8730e" stroke-width=".9"/><ellipse cx="0" cy="-3.500" rx="5.500" ry="3.600" fill="#fff" opacity=".6"/></g>'
TURN = '<path d="{0}" fill="none" stroke="#0b3f94" stroke-width="4.600"/><path d="{0}" fill="none" stroke="#3a8be8" stroke-width="2.600"/><path d="{1}" fill="#3a8be8" stroke="#0b3f94" stroke-width="1"/>'
UPRIGHT = plane((0, 0), (22, 2), (20.5, 34), (-1.5, 30.5))
D["mob-rotate"] = (at(screen("", False), 5, 9, .62) + '<g transform="translate(31 13) scale(.62)">' + f'<path d="{patch(UPRIGHT, 0, 0, 1, 1)}" fill="url(#frm)" stroke="#75808b" stroke-width="1.200" stroke-linejoin="round"/>' + shine(UPRIGHT, .1, .07, .9, .93) + "</g>"
                   + TURN.format("M9 9C16 1 31 1 38 8", "M33 11.500l8.500 1L41 3.500z") + TURN.format("M39 41C32 48 17 48 10 41", "M15 37.500l-8.500-1L7 45z"))
D["mob-second"] = at(screen(""), -1, -1, .82) + at(screen(""), 19, 17, .62)
CANVAS = plane((8, 8), (41, 11.5), (39.5, 32), (8.5, 29))
D["mob-projector"] = (sh(24, 45, 13, 1.900) + '<path d="M23.500 30v7M23.500 36l-9 9M23.500 36l1 9.500M23.500 36l10.500 8" fill="none" stroke="#6f7c8b" stroke-width="2" stroke-linecap="round"/>'
                      f'<path d="{patch(CANVAS, 0, 0, 1, 1)}" fill="url(#paper)" stroke="#75808b" stroke-width="1"/><path d="{CANVAS((.05, .1), (.95, .1), (.95, .3), (.05, .75))}" fill="#fff" opacity=".9"/>'
                      '<path d="M7.500 29.500l33 3.200" stroke="#59636e" stroke-width="2.200" stroke-linecap="round"/><path d="M6.500 6.500l36 4" stroke="#59636e" stroke-width="5" stroke-linecap="round"/><path d="M6.500 5.900l36 4" stroke="#dfe4e9" stroke-width="2.600" stroke-linecap="round"/><path d="M24 4.500v3" stroke="#59636e" stroke-width="2"/>')
# without a computer, but from the same Control Panel
D["cp-power"] = (sh(23, 45, 14, 1.900) + '<path d="M2.500 2.500q-.5 11.500 10.500 12M32 13.500c9-4.500 14 0 13 7-1 5.500-5 7.500-9 8.500" fill="none" stroke="#1a1c26" stroke-width="3.600" stroke-linecap="round"/><path d="M2.300 3q0 10.300 10.700 11M32 12.800c8.500-4 13 0 12 6.500" fill="none" stroke="#6d7284" stroke-width="1" stroke-linecap="round"/>'
                 '<path d="M11 9v32.500q0 3.300 11 3.300t11-3.300V9z" fill="url(#cell)" stroke="#0b5c14" stroke-width=".8"/><ellipse cx="22" cy="9" rx="11" ry="3.500" fill="url(#frm)" stroke="#5f6976" stroke-width=".8"/><path d="M17 4.500v3.500q0 1.700 5 1.700t5-1.700V4.500z" fill="url(#rod)" stroke="#5f6976" stroke-width=".7"/><ellipse cx="22" cy="4.500" rx="5" ry="1.900" fill="#fff" stroke="#5f6976" stroke-width=".7"/>'
                 '<path d="M12 22q8 5 20.300 0V13q-9 3-20.300 0z" fill="#fff" opacity=".25"/><path d="M17.500 31.500L7 36.200M22.500 35l-10.500 4.800" stroke="#7a4f17" stroke-width="4" stroke-linecap="round"/><path d="M17.500 31.500L7 36.200M22.500 35l-10.500 4.800" stroke="#eec27c" stroke-width="2.500" stroke-linecap="round"/>'
                 '<path d="M14.500 28l12.500-5.500 9.500-.5 2.500 6.500-7 6.500-8 3.700-9.500-3.700z" fill="url(#blk)" stroke="#0e1016" stroke-width=".8" stroke-linejoin="round"/><path d="M14.500 28l9.500 3.500 7-3.500 5.500-6" fill="none" stroke="#9aa0b4" stroke-width=".8"/><path d="M22 27.300l5.500-2.600M25 28.300l5-2.400" stroke="#0b0c10" stroke-width="1.200"/>')
D["cp-search"] = at(BASE["W_drive"], 2, 8, .94) + LENS
D["folder-search"] = at(BASE["W_fold"], -1, 0, .96) + at(LENS, 13, 13.500, .84)
D["cp-folderoptions"] = at(BASE["W_fold"], -3, 1.500, .96) + checks(23, 3, 22, 18, 1)
SERIF = '<path d="M0 26v-2.200l2.700-.8L11 0h5.200l8.300 23 2.500.8V26H15.500v-2.200l3-.8-1.700-5H7.600l-1.700 5 3 .8V26zM8.500 15.300h7.300L12.200 4.600z" fill-rule="evenodd" fill="url(#flg)" stroke="#0b2a78" stroke-width=".8" stroke-linejoin="round"/>'
D["cp-fonts"] = at(BASE["W_fold"], -3, -1, .96) + at(SERIF, 18, 17, 1.05)
D["cp-safe"] = ('<path d="M8 41l20 5 16-8-4-3z" fill="#000" opacity=".17"/><path d="M7 9L23 4.500 42 8 28 13z" fill="#fbf0cc" stroke="#7d5c14" stroke-width=".8" stroke-linejoin="round"/><path d="M28 13l14-5v29L28 44.500z" fill="url(#gld)" stroke="#7d5c14" stroke-width=".8" stroke-linejoin="round"/>'
                '<path d="M7 9l21 4v31.500L7 38.500z" fill="url(#gld)" stroke="#7d5c14" stroke-width=".9" stroke-linejoin="round"/><path d="M9.500 12.200l16 3v25.700l-16-4.500z" fill="none" stroke="#7d5c14" stroke-width=".9"/><path d="M9.800 13l15.400 2.900v7Q16 21 9.800 26z" fill="#fff" opacity=".35"/>'
                '<ellipse cx="17.500" cy="26.500" rx="6.600" ry="7.600" fill="url(#rbg)" stroke="#4c5866" stroke-width=".9"/><ellipse cx="17.500" cy="26.500" rx="3.300" ry="3.900" fill="url(#blk)" stroke="#2a2f38" stroke-width=".5"/>'
                + "".join(f'<path d="M17.500 26.500L{17.5 + 6 * math.cos(a):.1f} {26.5 + 6.9 * math.sin(a):.1f}" stroke="#5f6976" stroke-width="1.500" stroke-linecap="round"/>' for a in (.3, 1.35, 2.4, 3.44, 4.5, 5.5)) + '<circle cx="17.500" cy="26.500" r="1.600" fill="#eef2f5"/>')
COVER, SHEET = plane((16.5, 6), (39.5, 9), (26.5, 39), (2, 32.5)), plane((16.5, 6), (39.5, 9), (36.5, 43.5), (12, 37.5))
D["app-notepad"] = ('<path d="M9 36l28 8.500 9-3-2-6z" fill="#000" opacity=".16"/><path d="M41 8.500l3 .8 1.300 29.200-3.300 2z" fill="url(#wood)" stroke="#6b4a1c" stroke-width=".8" stroke-linejoin="round"/><path d="M39.500 9l2 .2L42.300 40l-5.800 3.500z" fill="#dfe6ec" stroke="#7d8da2" stroke-width=".7" stroke-linejoin="round"/>'
                    f'<path d="{patch(SHEET, 0, 0, 1, 1)}" fill="#fff" stroke="#7d8da2" stroke-width=".8" stroke-linejoin="round"/>' + "".join(f'<path d="{SHEET((.1, .22 + i * .1), (.98, .22 + i * .1), (.98, .225 + i * .1), (.1, .225 + i * .1))}" stroke="#a9c7dc" stroke-width=".7"/>' for i in range(8))
                    + f'<path d="{patch(COVER, 0, 0, 1, 1)}" fill="url(#tl)" fill-opacity=".9" stroke="#2a7f96" stroke-width=".8" stroke-linejoin="round"/><path d="{COVER((.35, .02), (.72, .02), (.5, .98), (.3, .98))}" fill="#fff" opacity=".3"/>'
                    + "".join(f'<ellipse cx="{18.3 + i * 2.35:.2f}" cy="{5.6 + i * .31:.2f}" rx="1" ry="3" fill="none" stroke="#4c5866" stroke-width=".9"/>' for i in range(9)))
D["cp-autoplay"] = (sh(23, 43, 18) + '<rect x="2.500" y="6" width="40" height="34" rx="1.500" fill="url(#paper)" stroke="#6f7c8b" stroke-width="1.100"/><path d="M3.500 9h38" stroke="#c4cdd7" stroke-width="4.400"/><path d="M30 8.800h2.500M34 8.800h2.500M38 8.800h2" stroke="#6f7c8b" stroke-width="1.500"/>'
                    '<rect x="6.500" y="14.500" width="17" height="21" fill="url(#teal)" stroke="#2a6f78" stroke-width=".8"/><path d="M7 27q8-9 16.200-12v5Q14 23 7 34z" fill="#fff" opacity=".35"/>' + lines(26, 16, 12, 4, 3.500, "#8b97a5", 1.300)
                    + '<circle cx="35" cy="35" r="10.500" fill="url(#grn)" stroke="#1d7a12" stroke-width="1"/><path d="M31.500 29.500v11l9-5.500z" fill="#fff"/>' + gloss("M25.500 33a9.500 9.500 0 0 1 19 0q-9.500-4-19 0z", .4))
D["cp-tools"] = at(BASE["W_gear"], -2, -2, .86) + checks(18, 19, 27, 24)
D["cp-action"] = (sh(17, 44.5, 10) + '<path d="M9 4h4v40H9z" fill="url(#silD)" stroke="#5f6976" stroke-width=".8"/><circle cx="11" cy="4.500" r="3" fill="url(#gold)" stroke="#a86a00" stroke-width=".7"/>'
                  '<path d="M13 8c9-5 14 5 29 0-3 7-3 12 0 20-15 5-20-5-29 0z" fill="url(#flg)" stroke="#0b2a78" stroke-width="1.100" stroke-linejoin="round"/><path d="M14 9.500c8-4 13 4 26 .5-1.500 3.500-2 6-1.800 9C28 21 21 14 14 18z" fill="#fff" opacity=".4"/>')
D["cp-internet"] = at(D["internet"], -2, -2, .88) + checks(22, 20, 23, 23)
D["app-started"] = (at(BOX.replace("#bokS)", "#aquS)").replace("#bok)", "#aqu)").replace("#4a87b6", "#4b9da2"), 7.500, -.6, .97)
                    + '<rect x="2.500" y="23.500" width="25" height="20" rx="1.500" fill="url(#aqu)" stroke="#3f8f95" stroke-width="1.100"/><rect x="4.700" y="25.700" width="20.600" height="15.600" fill="#fff" stroke="#9fd0d2" stroke-width=".8"/>'
                    + lines(7, 29.5, 11, 4, 3, "#8aa3ad", 1.300, .95) + '<rect x="19.300" y="28.500" width="3.500" height="3.500" rx=".6" fill="url(#gold)"/><rect x="17.500" y="36" width="6" height="3.200" rx=".6" fill="#2fa9b4"/>')

# ---- the tools that came last ---------------------------------------------------------------------------------------
D["app-cleanup"] = (at(BASE["W_drive"], -.5, -4.5, .98) + '<g transform="rotate(38 33 27)"><rect x="31.200" y="3.500" width="3.600" height="18.500" rx="1.700" fill="url(#cream2)" stroke="#8a5f24" stroke-width=".7"/>'
                    '<path d="M28.500 21h9l1.300 5.500H27.200z" fill="url(#tile)" stroke="#7a1a0c" stroke-width=".7" stroke-linejoin="round"/>'
                    '<path d="M27.200 26.500h11.600q1 8.500 5.200 15.500-10.500 3.500-22 0 4.200-7 5.200-15.500z" fill="url(#brs)" stroke="#9a6a1e" stroke-width=".8" stroke-linejoin="round"/>'
                    + "".join(f'<path d="M{33 + i * .95:.1f} 27.500Q{33 + i * 1.4:.1f} 35 {33 + i * 2.3:.1f} {42.6 - abs(i) * .25:.1f}" fill="none" stroke="#a8752a" stroke-width=".6" opacity=".7"/>' for i in range(-4, 5)) + '</g>')
D["scanner"] = (sh(24, 43, 20) + '<path d="M9.500 23L13 5.500q.3-1.500 1.800-1.500h23.400q1.500 0 1.900 1.500L44 23z" fill="url(#sil)" stroke="#5f6976" stroke-width=".9" stroke-linejoin="round"/><path d="M13 21l3-13.500h21.500L40.500 21z" fill="#fff" stroke="#aab4c0" stroke-width=".6"/>'
                '<path d="M3 30l6.500-8.500h31L45 30v9.500q0 2-2 2H5q-2 0-2-2z" fill="url(#sil)" stroke="#5f6976" stroke-width=".9" stroke-linejoin="round"/><path d="M8.500 29l4-5.700h24.800l3.200 5.700z" fill="url(#wall)" stroke="#1d3f68" stroke-width=".7" stroke-linejoin="round"/>'
                '<path d="M10.300 27.200l1.200-1.700h26.600l1 1.700z" fill="#e9fbff"/><path d="M9.500 28.800l3.300-4.800h24.200l2.800 4.800z" fill="#8fe6ff" opacity=".35"/>'
                '<path d="M3.500 31h41v3.500q-20 1.500-41 0z" fill="#fff" opacity=".45"/><rect x="33" y="35.500" width="5" height="2.600" rx="1.200" fill="#2f86e6" stroke="#0b469a" stroke-width=".4"/><circle cx="41" cy="36.800" r="1.300" fill="#57e04a" stroke="#1d7a12" stroke-width=".4"/>')
D["app-getprograms"] = (at(BASE["W_software"], -4, -1, .98) + '<path d="M29.500 20.500h9v11.300h6.300L34 44 23.200 31.800h6.300z" fill="url(#grass)" stroke="#2f7414" stroke-width="1.100" stroke-linejoin="round"/><path d="M30.700 21.700h6.600v7q-3.300 1.300-6.600.8z" fill="#fff" opacity=".45"/>')
D["event-error"] = ball("red", "#8a1408", '<path d="M20.900 10h6.200l-1.100 16.500h-4z" fill="#fff"/><circle cx="24" cy="32.500" r="3.200" fill="#fff"/>')

# ---- the gadgets ----------------------------------------------------------------------------------------------------
FIGURES = {"0": "M0 1.500q0-1.500 1.500-1.500T3 1.500v2q0 1.500-1.500 1.500T0 3.500z", "1": "M.6.900L2 0v5", "2": "M.1 1.200Q.4 0 1.500 0T2.900 1.400Q2.900 2.500 0 5h3", "3": "M.1.800Q.7 0 1.500 0 2.800 0 2.800 1.200T1.200 2.300Q3 2.400 3 3.600T1.500 5Q.5 5 0 4.200",
           "4": "M2.200 5V0L0 3.600h3", "5": "M2.800 0H.5L.3 2.200Q3 1.500 3 3.400 3 5 1.500 5 .5 5 0 4.300", "6": "M2.600.500Q.1.500.1 3.300.1 5 1.500 5T2.900 3.500 1.500 2 .2 3.200", "7": "M0 0h3L1.200 5", "8": "M1.500 2.300Q.2 2.300.2 1.200T1.500 0 2.800 1.200 1.500 2.300 0 3.700 1.500 5 3 3.700 1.500 2.300z",
           "9": "M.4 4.500Q2.900 4.500 2.900 1.700 2.900 0 1.500 0T.1 1.500 1.500 3 2.800 1.800"}


def number(n, cx, cy, h, c="#1c222b", sw=.9):
    """A number, drawn with strokes, around the middle cx, cy; h is its height."""
    k, w = h / 5, 4.1 * len(str(n)) - 1.1
    return f'<g transform="translate({cx - w * k / 2:.2f} {cy - h / 2:.2f}) scale({k:.3f})" fill="none" stroke="{c}" stroke-width="{sw}" stroke-linecap="round" stroke-linejoin="round">' + "".join(
        f'<path transform="translate({i * 4.1:.1f} 0)" d="{FIGURES[f]}"/>' for i, f in enumerate(str(n))) + "</g>"


def round_the(cx, cy, r, turn):
    """A place on a circle; 0 is at the top, 1 is once around."""
    a = turn * 2 * math.pi
    return cx + r * math.sin(a), cy - r * math.cos(a)


def ring(cx, cy, r, a, b, color, sw):
    (x1, y1), (x2, y2) = round_the(cx, cy, r, a), round_the(cx, cy, r, b)
    return f'<path d="M{x1:.2f} {y1:.2f}A{r} {r} 0 {int(b - a > .5)} 1 {x2:.2f} {y2:.2f}" fill="none" stroke="{color}" stroke-width="{sw}"/>'


def month():
    s = sh(24, 45, 19, 1.900) + '<rect x="5" y="6.500" width="38" height="38" rx=".8" fill="url(#paper)" stroke="#3a4350" stroke-width=".9"/><path d="M5.500 17.300h37" stroke="#d3dae2" stroke-width=".6"/>'
    s += "".join(f'<path d="M{10.4 + i * 5.45:.2f} 13.500V43.500" stroke="#dde3ea" stroke-width=".5"/>' for i in range(6))
    s += "".join(f'<circle cx="{8 + i * 3.56:.2f}" cy="8.500" r="1" fill="#3a4350"/><path d="M{8 + i * 3.56:.2f} 8.600q-1.900-1-1.700-3.200t1.600-2.200 1.200 2.500" fill="none" stroke="#2b323c" stroke-width=".9" stroke-linecap="round"/>' for i in range(10))
    s += '<path d="M9.500 10.600v3l-2.200-1.500zM38.500 10.600v3l2.200-1.500z" fill="#8a96a4"/><path d="M18 14v-3.500h.8q1.700 0 1.700 1.750T18.800 14zM24.300 10.500h-2.200V14h2.200M22.100 12.200h1.800M28.300 10.900q-2.300-1-2.400 1.300.1 2.500 2.400 1.500" fill="none" stroke="#3a4350" stroke-width=".7" stroke-linecap="round" stroke-linejoin="round"/>'
    s += "".join(f'<rect x="{6.600 + i * 5.45:.2f}" y="15.700" width="2.400" height="1" rx=".5" fill="{"#e8742a" if i == 0 else "#9aa6b3"}"/>' for i in range(7))
    for i in range(35):
        x, y, day = 7.8 + i % 7 * 5.4, 20.3 + i // 7 * 5.2, i
        if i == 28:
            s += f'<rect x="{x - 2.6:.2f}" y="{y - 2.5:.2f}" width="5.200" height="5" fill="#f07a1e"/>'
        s += number(*((day, x, y, 2.75, "#fff" if i == 28 else "#1c222b") if 0 < day < 32 else (day - 31 if day else 30, x, y, 2.75, "#b6bfc9")), 1.1)
    return s


def wall_clock():
    s = sh(24, 45.5, 15, 1.600) + '<circle cx="24" cy="24" r="21.300" fill="#23272d"/><circle cx="24" cy="24" r="21" fill="none" stroke="#6b7480" stroke-width=".7" opacity=".8"/><circle cx="24" cy="24" r="18.200" fill="#f8f5ea" stroke="#0c0e11" stroke-width=".8"/><path d="M7.500 19A17.600 17.600 0 0 1 40.500 19Q24 27 7.500 19z" fill="#fff" opacity=".55"/>'
    for i in range(60):
        a, b = round_the(24, 24, 17.3, i / 60), round_the(24, 24, 15.6 if i % 5 == 0 else 16.5, i / 60)
        s += f'<path d="M{a[0]:.2f} {a[1]:.2f}L{b[0]:.2f} {b[1]:.2f}" stroke="#23272d" stroke-width="{.9 if i % 5 == 0 else .35}"/>'
    s += "".join(number(i, *round_the(24, 24, 12.9, i / 12), 4, "#1c2026", 1) for i in range(1, 13))
    for turn, long, wide in ((10.17 / 12, 9.3, 1.9), (10 / 60, 14.2, 1.5)):
        (x, y), (u, v) = round_the(24, 24, long, turn), round_the(24, 24, -2.6, turn)
        s += f'<path d="M{u:.2f} {v:.2f}L{x:.2f} {y:.2f}" stroke="#101317" stroke-width="{wide}" stroke-linecap="round"/>'
    (x, y), (u, v) = round_the(24, 24, 15, 25 / 60), round_the(24, 24, -4, 25 / 60)
    return s + f'<path d="M{u:.2f} {v:.2f}L{x:.2f} {y:.2f}" stroke="#d0261a" stroke-width=".7" stroke-linecap="round"/><circle cx="24" cy="24" r="1.300" fill="#d0261a"/>'


def dial(cx, cy, r, chip, turn):
    k = r / 14
    s = f'<circle cx="{cx}" cy="{cy}" r="{r}" fill="url(#silD)" stroke="#39414b" stroke-width=".9"/><circle cx="{cx}" cy="{cy}" r="{r * .9:.2f}" fill="none" stroke="#fff" stroke-width="{.8 * k:.2f}" opacity=".9"/><circle cx="{cx}" cy="{cy}" r="{r * .84:.2f}" fill="url(#rbg)" stroke="#59626e" stroke-width=".5"/>'
    s += ring(cx, cy, round(r * .67, 2), .06, .18, "#f6a623", 3.4 * k) + ring(cx, cy, round(r * .67, 2), .18, .36, "#e2321c", 3.4 * k)
    for i in range(9):
        a, b = round_the(cx, cy, r * .8, -.36 + i * .09), round_the(cx, cy, r * .54, -.36 + i * .09)
        s += f'<path d="M{a[0]:.2f} {a[1]:.2f}L{b[0]:.2f} {b[1]:.2f}" stroke="{"#fff" if i > 4 else "#59626e"}" stroke-width="{.7 * k:.2f}"/>'
    s += f'<g transform="translate({cx} {cy}) scale({k:.3f})">' + chip + '<rect x="-4" y="6.800" width="8" height="3.600" rx=".7" fill="url(#blk)" stroke="#10131a" stroke-width=".4"/></g>'
    (x, y), (u, v) = round_the(cx, cy, r * .72, turn), round_the(cx, cy, r * .3, turn)
    return s + f'<path d="M{u:.2f} {v:.2f}L{x:.2f} {y:.2f}" stroke="#d0261a" stroke-width="{2.2 * k:.2f}" stroke-linecap="round"/>' + gloss(f"M{cx - r * .8:.2f} {cy - r * .2:.2f}A{r * .84:.2f} {r * .84:.2f} 0 0 1 {cx + r * .8:.2f} {cy - r * .2:.2f}Q{cx} {cy + r * .15:.2f} {cx - r * .8:.2f} {cy - r * .2:.2f}z", .35)


CHIP = '<path d="M-2.200-4.600v9.200M0-4.600v9.200M2.200-4.600v9.200M-4.600-2.200h9.200M-4.600 0h9.200M-4.600 2.200h9.200" stroke="#59626e" stroke-width=".8"/><rect x="-3.400" y="-3.400" width="6.800" height="6.800" rx=".8" fill="url(#blk)"/><rect x="-1.700" y="-1.700" width="3.400" height="3.400" rx=".4" fill="#c9d2dc"/>'
MEMORY = '<path d="M-3.300-4v8M-1.100-4v8M1.100-4v8M3.300-4v8" stroke="#59626e" stroke-width=".9"/><rect x="-4.600" y="-2.600" width="9.200" height="5.200" rx=".6" fill="url(#blk)"/><path d="M-3-1h6M-3 .8h6" stroke="#c9d2dc" stroke-width=".7"/>'
TULIP = '<path d="M0 0Q-1 8-.4 16" fill="none" stroke="#3f7a1e" stroke-width="1.300"/><path d="M-4.600-6.500Q-6 1.200 0 1.400 6 1.200 4.600-6.500q-1.500.4-2.500 2.200Q1.400-7 0-8.500q-1.400 1.500-2.100 4.200-1-1.800-2.500-2.200z" fill="url(#gold)" stroke="#a86a00" stroke-width=".5" stroke-linejoin="round"/><path d="M0-8q-2.600 4.500-.3 9.100Q3-3.500 0-8z" fill="#fff" opacity=".35"/>'
D["gad-calendar"] = month()
D["gad-clock"] = wall_clock()
D["gad-cpumeter"] = (sh(18, 42.5, 14, 1.700) + '<path d="M11.500 17.500L32 7.500 41 24.500 23.500 38z" fill="url(#silD)" stroke="#39414b" stroke-width=".9" stroke-linejoin="round"/>' + dial(36, 16, 10, MEMORY, -.06) + dial(17, 27, 14.5, CHIP, -.02))
D["gad-currency"] = (sh(24, 38.6, 21, 1.700) + '<rect x="2" y="10" width="44" height="27.500" rx="1.600" fill="#3d3a18"/><rect x="2.900" y="10.900" width="42.200" height="25.700" rx="1" fill="url(#cash)"/><path d="M3.500 23Q14 15 25 19T45 13.500V11H3.500z" fill="#fff" opacity=".22"/>'
                     '<path d="M3 33q10-6 20-3t22-4M3 35.500q10-5 21-2.500t21-4" fill="none" stroke="#fff" stroke-width=".4" opacity=".35"/>'
                     '<g fill="#7a6a1c" opacity=".8"><path d="M5.500 17q2.500-2 6-1.500l1.700 1.200-1.500 1.700-2 .6-.6 2 1.300 1.500 2.200 1.300-.4 2.500-1.600 3.200-.8-.6-.3-4-1.500-1.900-.9-2.500z"/><path d="M17.500 16.500l3-1.500 3.500.7 5-.5 2.500 1.500-1.500 1.300.3 1.700-1.700 2-1.300-1-1 .3-1-1.700-1.800.3 1.200 1.800-1.700 3.700-1.500 2-1.200-2.500-.3-2.600-1.800-1.800.8-2.300z"/><path d="M27.800 25.500l2-.8 1.300 1.700-1.300 1.300-2-.6z"/></g>'
                     '<rect x="34" y="13.500" width="9" height="8.500" fill="#fff" fill-opacity=".28" stroke="#7a6a1c" stroke-width=".6"/><path d="M35.500 16h6M35.500 17.900h6M35.500 19.800h4" stroke="#7a6a1c" stroke-width=".6"/>'
                     '<circle cx="38.500" cy="29.500" r="4.600" fill="#fff" fill-opacity=".2" stroke="#7a6a1c" stroke-width=".8"/><ellipse cx="38.500" cy="29.500" rx="2" ry="4.600" fill="none" stroke="#7a6a1c" stroke-width=".6"/><path d="M33.900 29.500h9.200M34.700 27h7.600M34.700 32h7.600" stroke="#7a6a1c" stroke-width=".6"/>')
D["gad-feeds"] = (sh(24, 45, 18, 1.700) + '<rect x="5" y="4" width="38" height="40" rx="1.600" fill="#0b0e14"/><rect x="5.900" y="4.900" width="36.200" height="38.200" rx="1" fill="url(#night)" stroke="#5a6472" stroke-width=".5"/><path d="M6 34.500h36v8q0 .5-.7.5H6.700q-.7 0-.7-.5z" fill="#000" opacity=".5"/>'
                  + "".join(f'<path d="M9 {9.5 + i * 8.2:.1f}h{long}" stroke="#eef2f7" stroke-width="1.700" stroke-dasharray="4.600 .9 6.300 .9 3.200 .9"/><path d="M9 {12.7 + i * 8.2:.1f}h7M32 {12.7 + i * 8.2:.1f}h7" stroke="#8fa0b4" stroke-width="1"/>' for i, long in enumerate((30, 28, 25)))
                  + '<rect x="33" y="34" width="8" height="8" rx="1.300" fill="url(#orgV)" stroke="#9c3a05" stroke-width=".4"/><circle cx="35.200" cy="39.800" r=".95" fill="#fff"/><path d="M34.300 37.300q3.300 0 3.300 3.400M34.300 35.400q5.200 0 5.200 5.300" fill="none" stroke="#fff" stroke-width="1.100"/>' + gloss("M6 5h36v8Q24 17 6 24z", .08))
D["gad-puzzle"] = (sh(24, 45, 18, 1.700) + '<rect x="4.500" y="3.500" width="39" height="41" rx="1.400" fill="url(#cream2)" stroke="#7a4e1c" stroke-width=".9"/><path d="M5.500 6q12 1.200 24-.3t13.500.5M5.500 42.300q14-1 26 0t11.500-.4" fill="none" stroke="#a87436" stroke-width=".5" opacity=".7"/><rect x="7.600" y="9.600" width="32.800" height="31.800" fill="#3b2410" stroke="#5d3a14" stroke-width=".8"/>'
                   '<path d="M9.500 6.400h7" stroke="#6a4316" stroke-width="1.400" stroke-dasharray="1.500 .5"/><circle cx="34.500" cy="6.500" r="1.500" fill="#6a4316"/><circle cx="38.700" cy="6.500" r="1.500" fill="#6a4316"/>'
                   '<clipPath id="puz"><path d="' + "".join(f"M{8.200 + i % 4 * 7.95:.2f} {10.100 + i // 4 * 7.75:.2f}h7.500v7.300h-7.500z" for i in range(15)) + '"/></clipPath>'
                   '<g clip-path="url(#puz)"><rect x="8" y="10" width="32" height="31" fill="url(#wall)"/><path d="M8 30Q22 21 40 27V41H8z" fill="#5fd0c0" opacity=".3"/><circle cx="33" cy="15" r="9" fill="#fff" opacity=".18"/><g transform="translate(8.500 10) scale(.31)">@LEAVES@</g></g>'
                   + "".join(f'<path d="M{8.200 + i % 4 * 7.95:.2f} {17.400 + i // 4 * 7.75:.2f}v-7.300h7.500" fill="none" stroke="#fff" stroke-width=".5" opacity=".55"/>' for i in range(15)))
D["gad-slideshow"] = (sh(24.5, 41.5, 20, 1.700) + '<rect x="2.500" y="7.500" width="43" height="33" rx="1.800" fill="url(#tl)" stroke="#2b5a68" stroke-width=".9"/><rect x="3.700" y="8.700" width="40.600" height="30.600" rx=".9" fill="#fff"/><rect x="5.300" y="10.300" width="37.400" height="27.400" fill="url(#sky)" stroke="#3c5a72" stroke-width=".5"/>'
                      '<clipPath id="sli"><rect x="5.300" y="10.300" width="37.400" height="27.400"/></clipPath><g clip-path="url(#sli)"><path d="M5 34q18-6 38-3v8H5z" fill="url(#grass)"/><path d="M36 12q4 3 7 9V10h-8z" fill="#fff" opacity=".25"/>'
                      + "".join(at(TULIP, x, y, k, f"rotate({t})") for x, y, k, t in ((10, 31, .62, -9), (16, 29.5, .7, 6), (35, 30, .74, 7), (40.5, 32.5, .62, 14), (22, 31.500, .75, -5), (28, 23.500, 1.350, 4))) + '</g>' + gloss("M5.300 10.300h37.400V19Q24 17 5.300 27z", .22))
D["gad-weather"] = ("".join('<path d="M{:.2f} {:.2f}L{:.2f} {:.2f}" stroke="#f5a81c" stroke-width=".9" stroke-linecap="round" opacity="{}"/>'.format(*round_the(24, 24, 16.5, i / 40), *round_the(24, 24, 22.6 if i % 2 else 20.3, i / 40), .75 if i % 2 else .5) for i in range(40))
                    + '<circle cx="24" cy="24" r="20" fill="#ffd35a" opacity=".3"/><circle cx="24" cy="24" r="16.600" fill="url(#sunny)" stroke="#d98a0c" stroke-width="1.200"/><circle cx="24" cy="24" r="15.200" fill="none" stroke="#fff3b0" stroke-width=".9" opacity=".7"/>'
                    + '<path d="M9.800 21.500a14.400 14.400 0 0 1 28.400 0Q24 27.500 9.800 21.500z" fill="#fff" opacity=".42"/><path d="M13.500 32a13.500 13.500 0 0 0 21 0q-10.500 4-21 0z" fill="#fff" opacity=".28"/>')

# the windows with mouse, power and file type settings
ARROW = '<path d="M0 0v17l4-3.600 2.600 6 2.700-1.200-2.600-5.800h5.300z" fill="#fff" stroke="#101418" stroke-width="1.100" stroke-linejoin="round"/>'
D["pointer-speed"] = ('<path d="M5 14h15M2 21h17M7 28h13" stroke="#0b5fae" stroke-width="2.600" stroke-linecap="round" opacity=".28"/><path d="M9 14h11M6 21h13M11 28h9" stroke="#2f8be0" stroke-width="2.600" stroke-linecap="round" opacity=".75"/>'
                      + at(ARROW, 23, 7, 1.62))
D["mouse-wheel"] = (at(D["mouse"], 0, 2, .84) + '<path d="M39 5l6 7.500h-4v5h-4v-5h-4z" fill="url(#bl)" stroke="#0b469a" stroke-width="1" stroke-linejoin="round"/><path d="M39 36.500l6-7.500h-4v-5h-4v5h-4z" fill="url(#bl)" stroke="#0b469a" stroke-width="1" stroke-linejoin="round"/>')
D["display-dim"] = screen("") + '<g transform="translate(33 31)"><path d="M3.500-10a11 11 0 1 0 7.500 14.500A9.500 9.500 0 0 1 3.500-10z" fill="url(#sun)" stroke="#b8730e" stroke-width="1" stroke-linejoin="round"/><path d="M1-7.500a8.800 8.800 0 0 0-6.500 11" fill="none" stroke="#fff" stroke-width="1.400" stroke-linecap="round" opacity=".7"/></g>'
D["file-types"] = sh(22, 45, 15, 1.900) + at(page() + lines(16, 15, 16, 5), -7, -1, .94) + at(D["file-exe"], 17, 16, .66)
