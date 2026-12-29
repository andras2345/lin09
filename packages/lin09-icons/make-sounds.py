#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Make the sound theme "lin09": glass, soft mallets, warm low notes and air in a small bright
room, the way desktops sounded around 2009. Everything is computed here, there are no samples,
and all tunes are Lin09's own.

Usage: make-sounds.py OUTDIR [NAME ...]
Needs numpy and oggenc.
"""
import io, os, subprocess, sys, wave
import numpy as np

RATE = 48000
NOTE = {n: i for i, n in enumerate(("C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"))}
rng = np.random.default_rng(2009)


def hz(n):
    return n if isinstance(n, (int, float)) else 440 * 2 ** ((NOTE[n[:-1]] + 12 * int(n[-1]) - 57) / 12)


def shape(n, attack, fall):
    """Swells in softly within attack seconds, then falls by 60 dB in fall seconds."""
    t = np.arange(n) / RATE
    up = np.where(t < attack, .5 - .5 * np.cos(np.pi * np.minimum(t, attack) / max(attack, 1e-4)), 1)
    return up * 10 ** (-3 * np.maximum(0, t - attack) / fall)


def tone(f, sec, parts, wide=1.0, drift=0.0):
    """Partials (ratio, level, attack, fall). Left and right are a hair apart, which makes the sound wide."""
    n = int(sec * RATE)
    t = np.arange(n) / RATE
    out = np.zeros((n, 2))
    for ratio, level, attack, fall in parts:
        if f * ratio > 15000:
            continue
        e = shape(n, attack, fall) * level
        for side in (0, 1):
            s = -1 if side else 1
            cents = wide * s * 1.3
            tremble = 1 + .05 * wide * np.sin(2 * np.pi * (4.3 + ratio * .4) * t + side * 2.1)
            phase = 2 * np.pi * f * ratio * 2 ** (cents / 1200) * (t + drift * np.exp(-t / .03) * .03) + side * wide * .9 * ratio
            out[:, side] += np.sin(phase) * e * tremble
    return out


def glass(n, sec=1.2, attack=.022, fall=.95, bright=.3, wide=1.0):
    """The rubbed or softly struck glass that most sounds are made of: nearly a pure tone."""
    return tone(hz(n), sec, ((1, 1, attack, fall), (2, .22 * bright, attack * .7, fall * .75), (3, .10 * bright, attack * .5, fall * .5), (4.03, .10 * bright, .004, fall * .30), (6.8, .03 * bright, .002, fall * .16)), wide)


def mallet(n, sec=.7, fall=.42, hard=.5, wide=.35):
    """A felt mallet on a warm bar."""
    f = hz(n)
    out = tone(f, sec, ((1, 1, .005, fall), (2, .10, .004, fall * .6), (3.98, .20 * hard, .002, fall * .24), (9.1, .05 * hard, .001, fall * .09), (.5, .16, .010, fall * .8)), wide, .012)
    k = int(.004 * RATE)
    out[:k] += (rng.standard_normal((k, 1)) * np.hanning(2 * k)[k:, None]) * .05 * hard
    return out


def low(n, sec=.8, fall=.55):
    """The warm note that carries a message."""
    return tone(hz(n), sec, ((1, 1, .014, fall), (2, .55, .018, fall * .85), (4, .10, .012, fall * .4)), .15, .02)


def shards(freqs, sec=1.0, fall=.55, spread=.012, wide=1.6):
    """Thin bars of glass, tuned to nothing in particular."""
    n = int(sec * RATE)
    out = np.zeros((n, 2))
    for i, f in enumerate(freqs):
        s = tone(f, sec, ((1, 1, .0015, fall * (1.1 - .5 * i / len(freqs))),), wide)
        at = int(rng.uniform(0, spread) * RATE)
        pan = rng.uniform(-.8, .8)
        s[:, 0] *= np.sqrt((1 - pan) / 2)
        s[:, 1] *= np.sqrt((1 + pan) / 2)
        out[at:] += s[:n - at] * .8 ** i
    return out


def pad(notes, sec, attack=.4, release=1.2):
    """A slow warm chord."""
    n = int(sec * RATE)
    t = np.arange(n) / RATE
    out = np.zeros((n, 2))
    e = (.5 - .5 * np.cos(np.pi * np.minimum(1, t / attack))) * (.5 + .5 * np.cos(np.pi * np.clip((t - (sec - release)) / release, 0, 1)))
    for k, name in enumerate(notes):
        f = hz(name)
        for side in (0, 1):
            for c, g in ((-3.5, .5), (0, .8), (4, .5)):
                ph = rng.uniform(0, 2 * np.pi)
                w = 2 * np.pi * f * 2 ** ((c + (1 if side else -1) * .9) / 1200) * t + ph
                open_ = .25 + .75 * np.minimum(1, t / (attack * 2))
                out[:, side] += g * (np.sin(w) + .30 * open_ * np.sin(2 * w) + .12 * open_ ** 2 * np.sin(3 * w) + .05 * open_ ** 2 * np.sin(4 * w)) * e / len(notes)
    return out


def air(sec, lo, hi, up=.5, power=1.6):
    """Filtered noise that swells until the point up (0 to 1) and fades."""
    n = int(sec * RATE)
    f = np.fft.rfftfreq(n, 1 / RATE)
    band = np.exp(-((np.log(np.maximum(f, 1)) - np.log((lo * hi) ** .5)) / (np.log(hi / lo) / 2)) ** 2)
    out = np.stack([np.fft.irfft(np.fft.rfft(rng.standard_normal(n)) * band, n) for _ in (0, 1)], 1)
    x = np.linspace(0, 1, n)
    e = np.where(x < up, np.sin(np.pi / 2 * x / up), np.cos(np.pi / 2 * (x - up) / (1 - up))) ** power
    return out / np.abs(out).max() * e[:, None]


def paper(sec, cracks, seed):
    """Paper that gets crumpled: many tiny snaps, dense at first."""
    r = np.random.default_rng(seed)
    n = int(sec * RATE)
    out = np.zeros((n, 2))
    for _ in range(cracks):
        at = min(n - 400, int(abs(r.beta(1.5, 2.4)) * n))
        k = int(r.uniform(.0015, .011) * RATE)
        f = np.exp(r.uniform(np.log(900), np.log(7500)))
        t = np.arange(k) / RATE
        s = (r.standard_normal(k) * .7 + np.sin(2 * np.pi * f * t) * .6) * np.exp(-t * r.uniform(350, 1400)) * r.uniform(.12, 1) ** 2
        k = min(k, n - at)
        pan = r.uniform(-.6, .6)
        out[at:at + k] += np.outer(s[:k], (np.sqrt((1 - pan) / 2), np.sqrt((1 + pan) / 2)))
    return out + air(sec, 1800, 8000, .22, 1.2) * .10


def room(sec=1.1):
    """What a small bright room answers."""
    n = int(sec * 1.2 * RATE)
    t = np.arange(n) / RATE
    f = np.fft.rfftfreq(n, 1 / RATE)
    out = np.zeros((n, 2))
    for lo, hi, last, g in ((260, 900, .75, .8), (900, 3200, 1.0, 1.0), (3200, 10000, .62, .8)):
        band = np.exp(-((np.log(np.maximum(f, 1)) - np.log((lo * hi) ** .5)) / (np.log(hi / lo) * .6)) ** 2)
        for side in (0, 1):
            s = np.fft.irfft(np.fft.rfft(rng.standard_normal(n)) * band, n)
            out[:, side] += s / np.sqrt((s ** 2).mean()) * 10 ** (-3 * t / (sec * last)) * g
    out *= np.minimum(1, t / .012)[:, None]
    return out / np.sqrt((out ** 2).sum(0))


ROOM = room()


def mix(sec, *parts, wet=.30):
    """parts: (start, gain, place from left -1 to right 1, sound)"""
    n = int(sec * RATE)
    dry = np.zeros((n, 2))
    for at, gain, place, s in parts:
        i = int(at * RATE)
        s = s[:n - i]
        dry[i:i + len(s), 0] += s[:, 0] * gain * np.sqrt(1 - place * .8)
        dry[i:i + len(s), 1] += s[:, 1] * gain * np.sqrt(1 + place * .8)
    m = 1 << int(np.ceil(np.log2(n + len(ROOM))))
    answer = np.stack([np.fft.irfft(np.fft.rfft(dry[:, s], m) * np.fft.rfft(ROOM[:, s], m), m)[:n] for s in (0, 1)], 1)
    return dry + answer * wet * 4.2


GLINT = (4310, 5090, 6230, 7480)
S = {
    # sign in: a breath, four notes of our own tune and a chord that opens
    "desktop-login": lambda: mix(4.0, (0, .30, 0, pad(("E2", "B2", "E3"), 3.6, .55, 1.9)), (.05, .30, 0, pad(("B3", "F#4", "G#4"), 3.5, .8, 1.9)), (0, .035, 0, air(2.6, 2600, 9000, .42)),
                                 (.16, .42, -.35, glass("E5", 1.9, .03, 1.5, .5)), (.16, .20, -.2, mallet("E4", 1.0, .7, .3)), (.46, .40, .35, glass("B4", 1.9, .03, 1.5, .5)), (.46, .16, .2, mallet("B3", 1.0, .7, .3)),
                                 (.76, .42, -.2, glass("F#5", 2.0, .03, 1.6, .5)), (1.18, .46, .1, glass("B5", 2.6, .035, 2.2, .5)), (1.18, .26, -.4, glass("G#5", 2.6, .05, 2.2, .3)), (1.18, .22, .4, glass("E5", 2.6, .05, 2.2, .3)), (1.18, .20, 0, mallet("E3", 1.4, 1.0, .2)),
                                 *[(1.25 + i * .13, .030, (-.7, .5, -.2, .8, 0)[i], glass(n, 1.2, .01, .8, .2)) for i, n in enumerate(("B6", "E7", "F#7", "B7", "E7"))], wet=.62),
    "desktop-logout": lambda: mix(2.2, (0, .30, 0, pad(("A2", "E3", "B3"), 2.0, .20, 1.3)), (.02, .44, .3, glass("B5", 1.4, .02, 1.1, .4)), (.20, .42, -.3, glass("G#5", 1.5, .02, 1.2, .4)), (.44, .46, 0, glass("E5", 1.6, .025, 1.4, .4)), (.44, .22, 0, mallet("E3", 1.0, .8, .2)), (.1, .02, 0, air(1.3, 2400, 8000, .2)), wet=.5),
    # messages
    "dialog-information": lambda: mix(1.15, (0, .50, -.2, glass("B4", 1.0, .008, .8, .5)), (.075, .55, .2, glass("F#5", 1.0, .008, .85, .5)), (.075, .040, .3, shards((4710, 5230), .8, .6)), (0, .16, 0, low("B2", .5, .35))),
    "dialog-question": lambda: mix(.75, (0, .55, -.1, mallet("G#4", .6, .36, .35)), (.085, .50, .1, mallet("C#5", .6, .34, .3)), (.085, .05, 0, glass("C#6", .5, .01, .4, .2)), wet=.2),
    "dialog-warning": lambda: mix(1.4, (0, .52, -.5, glass("C#6", 1.2, .03, .95, .15, 1.6)), (.11, .55, .5, glass("F#5", 1.2, .03, 1.05, .15, 1.6)), (.11, .13, 0, low("F#3", .7, .5)), wet=.34),
    "dialog-error": lambda: mix(1.05, (0, .52, 0, low("B2", .9, .72)), (0, .20, 0, mallet("B3", .8, .55, .8)), (.004, .15, 0, shards((1240, 1915, 2370, 2605, 4480, 5120), .95, .62, .02)), (.010, .10, .1, glass("A#5", .8, .004, .5, .6)), wet=.26),
    "dialog-warning-auth": lambda: mix(1.35, (0, .30, 0, low("E2", 1.0, .75)), (0, .46, -.3, glass("E4", 1.0, .012, .75, .35)), (.135, .54, .3, glass("B4", 1.15, .012, 1.0, .4)), (.135, .20, 0, low("B2", 1.0, .75)), (.135, .10, -.1, glass("E5", 1.1, .02, .9, .2)), (.14, .012, 0, shards(GLINT, .7, .5)), wet=.36),
    "bell": lambda: mix(.45, (0, .60, 0, mallet("B3", .4, .24, .7)), (0, .12, 0, mallet("F#5", .3, .16, .3)), (0, .20, 0, low("B2", .3, .16)), wet=.12),
    "message-new-instant": lambda: mix(1.15, (0, .34, 0, low("B2", .8, .6)), (.02, .40, -.45, glass("C#6", 1.0, .022, .8, .2, 1.6)), (.10, .46, .45, glass("E6", 1.0, .022, .8, .2, 1.6)), wet=.32),
    "message-new-email": lambda: mix(1.5, (0, .42, -.5, glass("E5", 1.2, .03, .95, .2, 1.6)), (.13, .42, .1, glass("G#5", 1.2, .03, .95, .2, 1.6)), (.26, .46, .5, glass("C#6", 1.2, .03, 1.05, .2, 1.6)), (.26, .02, 0, shards(GLINT, .7, .5)), wet=.36),
    "message-sent-instant": lambda: mix(.6, (0, .40, -.3, glass("E6", .5, .01, .36, .2)), (.055, .36, .3, glass("B6", .5, .01, .36, .2)), (0, .03, 0, air(.3, 2500, 9000, .3)), wet=.26),
    "service-login": lambda: mix(1.1, (0, .40, -.3, glass("F#5", .9, .025, .7, .25)), (.12, .44, .3, glass("A5", .9, .025, .8, .25)), (0, .14, 0, low("D3", .6, .45))),
    "service-logout": lambda: mix(1.1, (0, .40, .3, glass("A5", .9, .025, .7, .25)), (.12, .44, -.3, glass("F#5", .9, .025, .8, .25)), (.12, .14, 0, low("D3", .6, .45))),
    # devices and power: warm bars, two notes up or down
    "device-added": lambda: mix(.72, (0, .56, -.1, mallet("B3", .55, .34, .5)), (.105, .62, .1, mallet("E4", .6, .42, .5)), (.105, .06, 0, mallet("B5", .4, .3, .2)), (0, .18, 0, low("B2", .35, .25)), wet=.16),
    "device-removed": lambda: mix(.72, (0, .58, .1, mallet("E4", .55, .34, .5)), (.105, .60, -.1, mallet("B3", .6, .42, .5)), (0, .05, 0, mallet("B5", .4, .24, .2)), (.105, .20, 0, low("B2", .45, .32)), wet=.16),
    "power-plug": lambda: mix(.95, (0, .44, -.2, mallet("E4", .6, .36, .3)), (.08, .44, 0, mallet("B4", .6, .38, .3)), (.16, .42, .2, glass("E5", .8, .012, .65, .3)), wet=.22),
    "power-unplug": lambda: mix(.95, (0, .42, .2, mallet("E5", .6, .34, .3)), (.08, .44, 0, mallet("B4", .6, .38, .3)), (.16, .46, -.2, mallet("E4", .8, .5, .3)), wet=.22),
    "battery-caution": lambda: mix(1.15, (0, .46, -.4, glass("D5", .9, .03, .8, .2)), (.17, .46, .4, glass("B4", .95, .03, .85, .2)), wet=.3),
    "battery-low": lambda: mix(1.5, (0, .46, -.4, glass("D6", .9, .02, .7, .2)), (.17, .46, .4, glass("B5", .95, .02, .7, .2)), (.40, .46, -.4, glass("D6", .9, .02, .7, .2)), (.57, .46, .4, glass("B5", .95, .02, .8, .2)), (0, .10, 0, low("G2", 1.2, .9)), wet=.32),
    "battery-full": lambda: mix(1.4, (0, .38, -.3, glass("B4", 1.0, .02, .8, .3)), (.09, .38, .1, glass("E5", 1.0, .02, .8, .3)), (.18, .40, .3, glass("B5", 1.1, .02, .95, .3)), wet=.34),
    "audio-volume-change": lambda: mix(.34, (0, .60, 0, mallet("A4", .3, .20, .35)), (0, .10, 0, mallet("E5", .25, .14, .2)), wet=.10),
    # results
    "completion-success": lambda: mix(2.0, (0, .40, -.4, glass("E5", 1.6, .06, 1.2, .2, 1.8)), (.13, .40, .3, glass("B5", 1.7, .06, 1.3, .2, 1.8)), (.30, .44, 0, glass("G#6", 1.6, .06, 1.3, .15, 1.8)), (.30, .012, 0, shards(GLINT, 1.0, .8)), wet=.42),
    "completion-partial": lambda: mix(.9, (0, .50, 0, glass("B5", .8, .03, .7, .2, 1.5)), wet=.32),
    "completion-fail": lambda: mix(.85, (0, .50, 0, mallet("C#4", .5, .3, .35)), (.12, .50, 0, mallet("A3", .5, .32, .35)), (.24, .54, 0, mallet("G3", .6, .42, .35)), (0, .30, 0, low("A2", .8, .6)), wet=.16),
    "completion-rotation": lambda: mix(.09, (0, .5, 0, mallet("E6", .08, .05, .2)), wet=.05),
    "outcome-success": lambda: mix(1.0, (0, .42, -.3, glass("B5", .8, .012, .6, .25)), (.085, .46, .3, glass("E6", .9, .012, .75, .25)), wet=.3),
    "outcome-failure": lambda: mix(.8, (0, .50, 0, mallet("F4", .5, .3, .4)), (.13, .54, 0, mallet("D4", .6, .42, .4)), (0, .24, 0, low("D3", .7, .5)), wet=.18),
    "trash-empty": lambda: mix(.62, (0, 1, 0, paper(.55, 130, 7)), wet=.06),
    # small clicks
    "button-pressed": lambda: mix(.06, (0, 1, 0, paper(.03, 3, 4)), (0, .3, 0, mallet(1450, .04, .025, .2)), wet=.02),
    "menu-command": lambda: mix(.13, (0, .5, 0, shards((6980, 9260, 5670, 11500), .11, .07, .002)), wet=.10),
    "navigation-start": lambda: mix(.08, (0, .5, 0, mallet(1010, .06, .035, .9)), (0, .24, 0, shards((2310, 1240, 1710), .06, .035, .001)), (0, .35, 0, paper(.03, 4, 11)), wet=.03),
    "camera-shutter": lambda: mix(.30, (0, .8, 0, paper(.05, 14, 21)), (.095, 1, 0, paper(.09, 20, 22)), (0, .25, 0, mallet(210, .08, .05, .9)), (.10, .25, 0, mallet(160, .1, .07, .9)), wet=.06),
    # calls, alarms, games
    "phone-incoming-call": lambda: mix(3.3, *[(i * 1.55 + j * .15, .40, (-.4, .4)[j % 2], glass(n, 1.0, .02, .75, .3)) for i in range(2) for j, n in enumerate(("E6", "G#6", "F#6", "G#6", "B5"))], *[(i * 1.55, .16, 0, low("E3", 1.2, 1.0)) for i in range(2)], wet=.34),
    "alarm-clock-elapsed": lambda: mix(2.6, *[(i * .62 + j * .10, .46, (-.4, .4, 0)[j], glass(n, .7, .008, .5, .4)) for i in range(4) for j, n in enumerate(("B5", "E6", "B5"))], wet=.24),
    "game-card": lambda: mix(.14, (0, .9, -.1, paper(.05, 10, 31)), (0, .20, 0, mallet(620, .05, .03, .4)), wet=.05),
    "game-card-place": lambda: mix(.18, (0, .8, 0, paper(.035, 7, 33)), (.004, .55, 0, mallet(190, .09, .06, .7)), (.004, .12, 0, mallet(760, .05, .03, .4)), wet=.06),
    "game-card-deal": lambda: mix(.95, *[(i * .024 + .012 * (i % 3), .55 + .25 * (i % 2), -.6 + i * .043, paper(.045, 7, 50 + i)) for i in range(28)], wet=.06),
    "game-tile": lambda: mix(.16, (0, .55, 0, mallet("E5", .12, .07, .6)), (0, .22, 0, shards((3310, 4740), .08, .05, .001)), (0, .3, 0, paper(.02, 3, 41)), wet=.08),
    "game-flag": lambda: mix(.34, (0, .5, -.1, mallet("B4", .2, .12, .5)), (.055, .5, .1, mallet("F#5", .25, .16, .4)), wet=.12),
    "game-mine": lambda: mix(1.5, (0, 1.2, 0, air(1.3, 45, 700, .012, 1.1)), (0, .55, 0, air(.45, 800, 6500, .01, 1.8)), (0, .9, 0, low("E1", 1.1, .7)), (0, .5, 0, low("B1", .6, .35)), wet=.16),
    "game-over-winner": lambda: mix(2.7, *[(i * .10, .36, (-.5, .5)[i % 2], glass(n, 1.6, .012, 1.0 + i * .06, .35)) for i, n in enumerate(("E5", "F#5", "G#5", "B5", "C#6", "E6", "G#6", "B6"))], (.72, .30, 0, pad(("E3", "B3", "G#4"), 1.9, .15, 1.3)), (.75, .02, 0, shards(GLINT, 1.2, .9)), wet=.46),
    "game-over-loser": lambda: mix(1.8, (0, .46, -.2, mallet("G#4", .9, .5, .3)), (.20, .46, .1, mallet("F#4", .9, .5, .3)), (.40, .46, .2, mallet("D4", .9, .5, .3)), (.66, .52, 0, mallet("A3", 1.1, .8, .3)), (.66, .24, 0, low("A2", 1.0, .8)), wet=.26),
}
SAME = {"theme-demo": "desktop-login", "bell-window-system": "bell", "dialog-error-serious": "dialog-error", "dialog-error-critical": "dialog-error", "message-attention": "dialog-information", "message-highlight": "message-new-instant",
        "message-contact-in": "service-login", "message-contact-out": "service-logout", "media-insert-request": "dialog-question", "complete-media-burn": "completion-success", "complete-media-error": "completion-fail", "button-pressed-modifier": "button-pressed",
        "system-ready": "desktop-login", "message": "message-new-instant", "complete": "completion-success", "window-attention": "bell", "power-unplug-battery-low": "battery-low", "screen-capture": "camera-shutter", "network-connectivity-established": "device-added", "network-connectivity-lost": "device-removed"}
LOUD = {"desktop-login": .42, "desktop-logout": .30, "navigation-start": .055, "menu-command": .028, "button-pressed": .05, "completion-rotation": .05, "trash-empty": .15, "camera-shutter": .20, "game-card": .11, "game-card-place": .13, "game-card-deal": .14, "game-tile": .12, "game-flag": .14, "game-mine": .34, "phone-incoming-call": .34, "alarm-clock-elapsed": .36}

out = sys.argv[1]
only = sys.argv[2:]
os.makedirs(f"{out}/stereo", exist_ok=True)
for name, make in S.items():
    if only and name not in only:
        continue
    s = make()
    s = s / np.abs(s).max() * LOUD.get(name, .24)
    n = min(len(s), int(.05 * RATE))
    s[-n:] *= (.5 + .5 * np.cos(np.linspace(0, np.pi, n)))[:, None]
    b = io.BytesIO()
    with wave.open(b, "wb") as w:
        w.setnchannels(2); w.setsampwidth(2); w.setframerate(RATE)
        w.writeframes((s * 32767 + rng.uniform(-.5, .5, s.shape)).astype("<i2").tobytes())
    subprocess.run(["oggenc", "-Q", "-q", "6", "-s", "9", "-o", f"{out}/stereo/{name}.oga", "-"], input=b.getvalue(), check=True)
for a, b in SAME.items():
    if os.path.lexists(f"{out}/stereo/{a}.oga"):
        os.remove(f"{out}/stereo/{a}.oga")
    os.symlink(f"{b}.oga", f"{out}/stereo/{a}.oga")
open(f"{out}/index.theme", "w").write("[Sound Theme]\nName=Lin09\nComment=Glass, soft mallets and air, made for Lin09\nDirectories=stereo\nExample=theme-demo\n\n[stereo]\nOutputProfile=stereo\n")
print(len(S), "sounds")
