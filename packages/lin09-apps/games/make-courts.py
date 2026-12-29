#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Draws the kings, queens and jacks of the card games: make-courts.py courts.svg

Every picture has the id "king-spade" and so on and is 120 x 180. The lower half is the upper one turned around.
"""
import sys

INK = '#2a1c14'
SUITS = {  # robe, second colour, hair of king, queen and jack, mirrored
    'spade': (('#3f7fd0', '#173f86'), ('#d8463a', '#8f1717'), ('#a9a49c', '#6d675f'), ('#5b3a24', '#2c190e'), ('#8a5a2c', '#51310f'), False),
    'heart': (('#e2574a', '#9a1818'), ('#3f7fd0', '#173f86'), ('#a8713c', '#61390f'), ('#f0c765', '#b57d1c'), ('#f0c765', '#b57d1c'), True),
    'club': (('#3fa06a', '#125a35'), ('#e0a52e', '#9a6508'), ('#6b4a30', '#33200f'), ('#a8532a', '#5f2508'), ('#3d2a1d', '#1c110a'), False),
    'diamond': (('#ef8a3c', '#b04a0c'), ('#2f8fa8', '#0f5063'), ('#e4e1da', '#a6a198'), ('#33241c', '#140c08'), ('#a8532a', '#5f2508'), True),
}
SKIN, GOLD = ('#fde3cb', '#eebb94'), ('#ffe88a', '#c98d10')


class Sheet:
    def __init__(self):
        self.defs, self.body = {}, []

    def paint(self, colours):
        """The name of a gradient from the top to the bottom."""
        name = 'g' + ''.join(c.strip('#') for c in colours)
        stops = ''.join(f'<stop offset="{i / (len(colours) - 1):g}" stop-color="{c}"/>' for i, c in enumerate(colours))
        self.defs[name] = f'<linearGradient id="{name}" x1="0" y1="0" x2="0" y2="1">{stops}</linearGradient>'
        return f'url(#{name})'

    def path(self, d, fill, line=INK, width=1.1, more=''):
        fill = self.paint(fill) if isinstance(fill, tuple) else fill
        self.body.append(f'<path d="{d}" fill="{fill}" stroke="{line}" stroke-width="{width}" stroke-linejoin="round" stroke-linecap="round" {more}/>')

    def dot(self, x, y, r, fill, line='none', width=.8, ry=None):
        fill = self.paint(fill) if isinstance(fill, tuple) else fill
        self.body.append(f'<ellipse cx="{x}" cy="{y}" rx="{r}" ry="{ry or r}" fill="{fill}" stroke="{line}" stroke-width="{width}"/>')


def eyes(s, y, woman=False):
    for x in (52.5, 67.5):
        s.dot(x, y, 3.6, '#ffffff', INK, .7, 2.2)
        s.dot(x + .3, y, 1.7, '#33475e')
        s.dot(x + .8, y - .6, .55, '#ffffff')
        s.path(f'M{x - 4} {y - 1} Q{x} {y - 4} {x + 4} {y - 1}', 'none', width=1.3 if woman else .9)
        s.path(f'M{x - 4.6} {y - 5} Q{x} {y - 8} {x + 4.6} {y - 5}', 'none', width=.9 if woman else 1.7)


def hand(s, x, y, cuff):
    s.path(f'M{x - 7} {y + 7} L{x + 7} {y + 7} L{x + 9} {y + 17} L{x - 9} {y + 17} Z', cuff)
    s.path(f'M{x - 6} {y - 4} Q{x} {y - 7} {x + 6} {y - 4} L{x + 6} {y + 7} Q{x} {y + 9} {x - 6} {y + 7} Z', SKIN)
    for i in (-1, 2.6):
        s.path(f'M{x - 5} {y + i} L{x + 3} {y + i}', 'none', width=.7)


def belt(s, colour):
    """Lies over the seam between the two halves."""
    s.path('M4 101 L116 79 L116 87 L4 109 Z'.replace('101', '95').replace('109', '103').replace('79 L', '77 L').replace('87', '85'), GOLD)
    for i in range(9):
        x, y = 12 + i * 12, 97.4 - i * 1.93
        s.path(f'M{x - 4} {y + .7} L{x} {y - 3} L{x + 4} {y - .7} L{x} {y + 3} Z', colour if i % 2 else '#fff6d8', width=.7)


def king(s, robe, other, hair):
    s.path('M4 92 C6 66 24 55 42 51 L78 51 C96 55 114 66 116 92 Z', robe)
    s.path('M50 60 L70 60 L73 92 L47 92 Z', GOLD)
    for y in (76, 87):
        s.path(f'M54 {y} L60 {y - 5} L66 {y} L60 {y + 5} Z', other, width=.8)
    s.path('M33 52 C40 66 50 73 60 75 C70 73 80 66 87 52 L97 58 C89 77 74 86 60 88 C46 86 31 77 23 58 Z', ('#ffffff', '#dfe5ee'))
    for x, y in ((31, 62), (38, 71), (48, 78), (60, 81), (72, 78), (82, 71), (89, 62)):
        s.path(f'M{x} {y - 2.6} L{x + 1.5} {y + 1.8} L{x - 1.5} {y + 1.8} Z', INK, width=.4)
    # sceptre
    s.path('M101.5 24 L95.5 92 L98.5 92 L104.5 24 Z', GOLD, width=.9)
    s.dot(103.3, 17, 5.6, other, INK, 1)
    s.path('M103.4 11 L103.4 4 M100.4 7 L106.4 7', 'none', '#b07908', 2.4)
    hand(s, 99, 60, other)
    # head
    s.path('M39 18 C31 26 30 40 34 50 C38 56 45 54 46 48 L74 48 C75 54 82 56 86 50 C90 40 89 26 81 18 Z', hair)
    s.path('M44 20 L76 20 L76.5 36 C76 50 68 57 60 57 C52 57 44 50 43.5 36 Z', SKIN)
    eyes(s, 32)
    s.path('M60 31 L57.6 38.4 Q60 40.4 62.6 38.6', 'none', width=.9)
    s.path('M43 34 C45 41 50 43 54 42 C57 40 63 40 66 42 C70 43 75 41 77 34 C80 52 71 67 60 71 C49 67 40 52 43 34 Z', hair)
    s.path('M60 42 C56 38.5 49 39.5 45 44 C50 47 56 46.5 60 44 C64 46.5 70 47 75 44 C71 39.5 64 38.5 60 42 Z', (hair[0], hair[0]), width=.8)
    s.path('M56 47.4 Q60 49.8 64 47.4 Q60 52 56 47.4 Z', '#c8453c', width=.6)
    for x in (51, 56, 64, 69):
        s.path(f'M{x} {53 - abs(x - 60) / 4} Q{(x + 60) / 2} 60 {60 + (x - 60) / 3} 66', 'none', width=.6)
    # crown
    s.path('M41 20 L35 4 L46 11.5 L52 1.5 L60 10.5 L68 1.5 L74 11.5 L85 4 L79 20 Q60 25 41 20 Z', GOLD)
    s.path('M41 16 Q60 21.5 79 16 L78.6 22.5 Q60 28 41.4 22.5 Z', other)
    for x, y in ((48, 20.6), (60, 22.2), (72, 20.6)):
        s.dot(x, y, 1.9, '#fff3c4', INK, .5)
    for x, y in ((35, 4), (52, 2), (68, 2), (85, 4)):
        s.dot(x, y, 2, '#ffffff', INK, .6)


def queen(s, robe, other, hair):
    s.path('M37 24 C27 42 26 60 33 74 C40 78 48 72 50 64 L70 64 C72 72 80 78 87 74 C94 60 93 42 83 24 C76 10 44 10 37 24 Z', hair)
    s.path('M4 92 C6 74 22 65 43 61 Q60 78 77 61 C98 65 114 74 116 92 Z', robe)
    s.path('M52 48 L52 62 Q60 72 68 62 L68 48 Z', SKIN)
    s.path('M41 60 Q60 84 79 60 L85 62.5 Q60 95 35 62.5 Z', GOLD)
    for x, y in ((43, 65.6), (49, 71), (60, 76.4), (71, 71), (77, 65.6)):
        s.dot(x, y, 1.8, other, INK, .5)
    for x, y in ((52.4, 59), (55.4, 62.4), (60, 64.2), (64.6, 62.4), (67.6, 59)):
        s.dot(x, y, 1.6, '#ffffff', INK, .5)
    s.path('M17 92 C18 80 26 72 36 68 M103 92 C102 80 94 72 84 68', 'none', width=.9)
    # flower
    s.path('M22 92 C24 78 20 66 23 50', 'none', '#2f7d3a', 2.6)
    s.path('M22 62 C14 60 11 54 11 48 C18 49 22 54 22 62 Z', ('#7fce6a', '#2f7d3a'), width=.8)
    s.path('M23 52 C12 50 11 38 17 33 C20 36 26 36 29 33 C35 38 34 50 23 52 Z', other)
    s.path('M17 33 C18 28 28 28 29 33 C27 39 19 39 17 33 Z M18 41 C21 45 26 45 28.5 41', (other[0], other[0]), width=.8)
    hand(s, 23, 64, other)
    # head
    s.path('M45 27 C44.4 45 52 55 60 56 C68 55 75.6 45 75 27 C73 16 47 16 45 27 Z', SKIN)
    s.dot(50, 40, 3.4, '#f49a86', ry=2.4), s.dot(70, 40, 3.4, '#f49a86', ry=2.4)
    eyes(s, 33.5, True)
    s.path('M60 34 L58.6 40 Q60 41.4 61.8 40.4', 'none', width=.8)
    s.path('M55 45.6 Q57.6 43.6 60 45 Q62.4 43.6 65 45.6 Q60 50.6 55 45.6 Z', '#d3303a', width=.6)
    s.path('M41.5 38 C40 24 48 15 60 17 C72 15 80 24 78.5 38 C75.5 29 69 24.4 60 24 C51 24.4 44.5 29 41.5 38 Z', hair)
    # crown
    s.path('M43 18 L39 4.5 L49 10.5 L54 2 L60 9 L66 2 L71 10.5 L81 4.5 L77 18 Q60 11 43 18 Z', GOLD)
    s.path('M43 15 Q60 8.6 77 15 L77.4 20 Q60 13 42.6 20 Z', other)
    for x, y in ((39, 4.5), (54, 2.4), (66, 2.4), (81, 4.5)):
        s.dot(x, y, 2.1, '#ffffff', INK, .6)
    s.dot(60, 14, 2.2, '#fff3c4', INK, .5)


def jack(s, robe, other, hair):
    s.path('M4 92 C7 70 24 60 43 56 L77 56 C96 60 113 70 116 92 Z', robe)
    for a, b in ((24, 14), (39, 33), (75, 81), (88, 99)):
        s.path(f'M{a} {64 - abs(a - 60) / 12 + 1} L{a + 7} {61.4 - abs(a + 7 - 60) / 14 + 1} L{b + 9} 92 L{b - 1} 92 Z', other, width=.8)
    s.path('M52 60 L68 60 L70 92 L50 92 Z', GOLD)
    for y in (70, 78, 86):
        s.dot(60, y, 2.1, other, INK, .6)
    # halberd
    s.path('M99.5 14 L95 92 L98 92 L102.5 14 Z', ('#c08a4e', '#7a4c1c'), width=.8)
    s.path('M101.6 3 L104.4 15 L99.2 15 Z', ('#ffffff', '#9fb0c4'), width=.8)
    s.path('M103 17 C112 15 116 23 114 33 C110 29 106 29 102 31 Z M100 19 L91 16 C92 23 94 26 99 28 Z', ('#ffffff', '#9fb0c4'), width=.9)
    hand(s, 97.5, 60, other)
    # collar and head
    s.path('M41 53 C46 60 53 64 60 64 C67 64 74 60 79 53 L85 58 C78 69 69 73 60 73 C51 73 42 69 35 58 Z', ('#ffffff', '#d9e2ee'))
    for x, y in ((44, 60), (51, 65), (60, 67.4), (69, 65), (76, 60)):
        s.path(f'M{x} {y} L{x + (x - 60) / 9} {y + 5}', 'none', '#8a97a8', .8)
    s.path('M39 18 C33 32 33 48 40 56 C46 57 49 53 49 48 L71 48 C71 53 74 57 80 56 C87 48 87 32 81 18 Z', hair)
    s.path('M45 20 L75 20 L75.5 37 C75 50 67 57 60 57 C53 57 45 50 44.5 37 Z', SKIN)
    s.dot(50.4, 42, 3, '#f6ab90', ry=2.2), s.dot(69.6, 42, 3, '#f6ab90', ry=2.2)
    eyes(s, 34.5)
    s.path('M60 34 L57.8 41 Q60 42.8 62.4 41.4', 'none', width=.9)
    s.path('M55.4 47 Q60 50.6 64.6 47 Q60 51.8 55.4 47 Z', '#c8453c', width=.6)
    s.path('M43.6 33 C45 25 51 23 60 25.4 C69 23 75 25 76.4 33 C78 26 77 19 74 16 L46 16 C43 19 42 26 43.6 33 Z', hair)
    # cap with a feather
    s.path('M72 13 C78 0 92 -1 98 9 C91 7 86 11 80 18 Z', ('#ffffff', '#d5dfec'), width=.9)
    s.path('M76 13 C81 6 88 4 94 6', 'none', '#8a97a8', .8)
    s.path('M33 19 C31 7 46 1 62 2.6 C78 4 88 10 86 19 C80 15.6 70 15 60 15 C50 15 40 15.6 33 19 Z', other)
    s.path('M34.6 17 C42 13 52 12.6 60 12.6 C68 12.6 78 13 85 17 L84 22.6 C76 18.6 68 18 60 18 C52 18 43 18.6 35.4 22.6 Z', GOLD)
    s.dot(76, 14.4, 3.2, robe, INK, .7)


def main(out):
    s, groups = Sheet(), []
    for i, (suit, (robe, other, *hair, turned)) in enumerate(SUITS.items()):
        for j, (name, draw) in enumerate((('king', king), ('queen', queen), ('jack', jack))):
            s.body = []
            draw(s, robe, other, hair[j])
            half = ''.join(s.body)
            if turned:
                half = f'<g transform="matrix(-1 0 0 1 120 0)">{half}</g>'
            s.body = []
            belt(s, other)
            clip = f'<g clip-path="url(#upper)">{half}</g>'
            groups.append(f'<g transform="translate({j * 120} {i * 180})"><g id="{name}-{suit}"><rect width="120" height="180" fill="url(#paper)"/>'
                          f'{clip}<g transform="rotate(180 60 90)">{clip}</g>{"".join(s.body)}</g></g>')
    paper = '<linearGradient id="paper" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#fffdf2"/><stop offset="1" stop-color="#f6efd8"/></linearGradient>'
    with open(out, 'w') as f:
        f.write('<svg xmlns="http://www.w3.org/2000/svg" width="360" height="720" viewBox="0 0 360 720"><defs>' + paper
                + '<clipPath id="upper"><path d="M0 0 H120 V79 L0 101 Z"/></clipPath>' + ''.join(s.defs.values()) + '</defs>\n' + '\n'.join(groups) + '</svg>\n')


main(sys.argv[1])
