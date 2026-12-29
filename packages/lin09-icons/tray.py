# SPDX-License-Identifier: GPL-2.0-or-later
"""The one-coloured signs of the notification area. KDE colours them: white on the taskbar, dark on light areas."""
import math, os

HEAD = ('<svg xmlns="http://www.w3.org/2000/svg" width="{1}" height="{1}" viewBox="0 0 {1} {1}"><style type="text/css" id="current-color-scheme">'
        '.ColorScheme-Text{{color:#232629}}.ColorScheme-NegativeText{{color:#da4453}}.ColorScheme-NeutralText{{color:#f67400}}.ColorScheme-PositiveText{{color:#27ae60}}.ColorScheme-Highlight{{color:#3399ff}}</style>{0}</svg>')
F = 'class="ColorScheme-Text" fill="currentColor"'
S = 'class="ColorScheme-Text" fill="none" stroke="currentColor" stroke-linecap="round" stroke-linejoin="round"'
RED = 'class="ColorScheme-NegativeText" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="round"'
T = {}


def x(cx=16.5, cy=15.5, r=3):
    return f'<path d="M{cx - r} {cy - r}l{2 * r} {2 * r}M{cx + r} {cy - r}l{-2 * r} {2 * r}" {RED}/>'


# loudspeaker with waves
CONE = f'<path d="M3 8.5h3.2L11 4v14l-4.800-4.500H3z" {F}/>'
WAVES = ["M13.2 8.6q1.900 2.400 0 4.800", "M15.300 6.500q3.400 4.500 0 9", "M17.400 4.500q4.800 6.500 0 13"]


def volume(n):
    return CONE + "".join(f'<path d="{w}" {S} stroke-width="1.500" opacity="{1 if i < n else .3}"/>' for i, w in enumerate(WAVES))


for names, n in ((("audio-volume-high", "audio-on", "audio-ready", "audio-volume-high-warning", "audio-volume-high-danger"), 3), (("audio-volume-medium",), 2), (("audio-volume-low",), 1), (("audio-volume-off",), 0)):
    for a in names:
        T[a] = volume(n)
T["audio-volume-muted"] = T["audio-off"] = volume(0) + x(16, 14.5, 2.8)
MIC = f'<rect x="8" y="2.500" width="6" height="10.500" rx="3" {F}/><path d="M5 10.500c0 8 12 8 12 0M11 16.500v3M8 19.500h6" {S} stroke-width="1.500"/>'
for a in ("microphone-sensitivity-high", "microphone-sensitivity-medium", "microphone-sensitivity-low"):
    T[a] = MIC
T["microphone-sensitivity-muted"] = MIC + x(16.5, 15, 2.8)


# five bars for the strength of a wireless network
def bars(n, lit=1.0):
    return "".join(f'<rect x="{2.5 + i * 3.5}" y="{15.5 - i * 2.8:.1f}" width="2.500" height="{3 + i * 2.8:.1f}" rx=".5" {F} opacity="{lit if i < n else .28}"/>' for i in range(5))


LOCK = f'<path d="M14.500 14v-1.500a2 2 0 0 1 4 0V14" {S} stroke-width="1.200"/><rect x="13.500" y="14" width="6" height="5" rx=".8" class="ColorScheme-NeutralText" fill="currentColor"/>'
for p, n in ((0, 0), (20, 1), (40, 2), (60, 3), (80, 4), (100, 5)):
    T[f"network-wireless-{p}"] = T[f"network-wireless-connected-{p:02d}"] = bars(n)
    T[f"network-wireless-{p}-locked"] = bars(n) + LOCK
T["network-wireless"] = T["network-wireless-on"] = T["network-wireless-hotspot"] = T["network-wireless-connected"] = bars(5)
T["network-wireless-disconnected"] = T["network-wireless-available"] = bars(0) + f'<circle cx="6" cy="6" r="3" class="ColorScheme-NeutralText" fill="currentColor"/>'
T["network-wireless-off"] = T["network-wireless-offline"] = bars(0) + x()
T["network-wireless-acquiring"] = bars(2, .7)
for p, n in ((0, 0), (20, 1), (40, 2), (60, 3), (80, 4), (100, 5)):
    for k in ("", "-gprs", "-edge", "-umts", "-hsdpa", "-hspa", "-lte", "-5g"):
        T[f"network-mobile-{p}{k}"] = bars(n)
T["network-mobile-on"] = T["network-mobile-available"] = bars(5)
T["network-mobile-off"] = bars(0) + x()
# a wired connection: screen and plug
WIRED = f'<rect x="2.500" y="3.500" width="13" height="10" rx="1" {S} stroke-width="1.600"/><path d="M9 13.500V17M5.500 17.500h7" {S} stroke-width="1.600"/><path d="M19 5v6M17.500 11h3v3.500q0 3-4 3" {S} stroke-width="1.500"/>'
T["network-wired"] = T["network-wired-activated"] = T["network-wired-available"] = WIRED
T["network-wired-activated-limited"] = T["network-limited"] = WIRED + '<path d="M16.500 10l4.500 8.500h-9z" class="ColorScheme-NeutralText" fill="currentColor"/><path d="M16.500 13v2.800M16.500 17v.2" stroke="#fff" stroke-width="1.200"/>'
T["network-wired-disconnected"] = T["network-wired-unavailable"] = T["network-unavailable"] = T["network-offline"] = WIRED + x()
T["network-wired-acquiring"] = f'<g opacity=".55">{WIRED}</g>'
T["network-vpn"] = T["network-wireless-connected-vpn"] = f'<path d="M7 10V7.500a4 4 0 0 1 8 0V10" {S} stroke-width="1.800"/><rect x="5" y="10" width="12" height="8.500" rx="1.200" {F}/>'
PLANE = f'<path d="M11 2q1.200 0 1.200 2v4.200l7 4.300v1.800l-7-2v4l2 1.500V19l-3.200-.9L7.800 19v-1.200l2-1.500v-4l-7 2v-1.800l7-4.300V4Q9.800 2 11 2z" {F}/>'
T["network-flightmode-on"] = T["airplane-mode"] = PLANE
T["network-flightmode-off"] = f'<g opacity=".45">{PLANE}</g>'
T["network-connect"] = f'<path d="M4 18l3.500-3.500M18 4l-3.500 3.500M7 9l6 6-1.500 1.500a4.200 4.200 0 0 1-6-6zM9 7l1.500-1.500a4.200 4.200 0 0 1 6 6L15 13z" {S} stroke-width="1.600"/>'
T["network-disconnect"] = T["network-connect"] + x(17, 16.5, 2.4)
BT = f'<path d="M6.500 7l9 8-4.500 4V3l4.500 4-9 8" {S} stroke-width="1.700"/>'
for a in ("network-bluetooth", "network-bluetooth-activated", "bluetooth-active", "preferences-system-bluetooth", "preferences-system-bluetooth-activated", "bluetooth"):
    T[a] = BT
for a in ("network-bluetooth-inactive", "preferences-system-bluetooth-inactive", "bluetooth-disabled"):
    T[a] = f'<g opacity=".45">{BT}</g>'


# battery lying on its side, with a plug while it charges
def battery(level, charging, colour="ColorScheme-Text"):
    w = 13.4 * level / 100
    s = f'<rect x="1.800" y="6.800" width="16" height="9" rx="1.400" {S} stroke-width="1.500"/><path d="M19 9.500h1.200v3.600H19z" {F}/>'
    if w > 0:
        s += f'<rect x="3.100" y="8.100" width="{w:.1f}" height="6.400" rx=".4" class="{colour}" fill="currentColor"/>'
    if charging:
        s += '<path d="M14.200 1.800l-5.400 8h3.400l-1.800 8.400 7-9.800h-3.700l2.300-6.600z" fill="#ffd32e" stroke="#7a4e00" stroke-width=".8" stroke-linejoin="round"/>'
    return s


for lv in range(0, 101, 10):
    colour = "ColorScheme-NegativeText" if lv <= 10 else "ColorScheme-NeutralText" if lv == 20 else "ColorScheme-Text"
    for ch in (False, True):
        for prof in ("", "-profile-powersave", "-profile-balanced", "-profile-performance"):
            leaf = '<path d="M16 13q5-1 5 5-6 1-5-5z" class="ColorScheme-PositiveText" fill="currentColor"/>' if prof.endswith("save") else '<path d="M14 18.500a3.500 3.500 0 1 1 7 0M17.500 18.500l1.500-2" class="ColorScheme-NeutralText" fill="none" stroke="currentColor" stroke-width="1.300"/>' if prof.endswith("mance") else ""
            T[f"battery-{lv:03d}{'-charging' if ch else ''}{prof}"] = battery(lv, ch, colour) + leaf
for a, lv in (("empty", 0), ("caution", 10), ("low", 20), ("good", 60), ("full", 100)):
    T[f"battery-{a}"], T[f"battery-{a}-charging"] = T[f"battery-{lv:03d}"], T[f"battery-{lv:03d}-charging"]
T["battery-missing"] = battery(0, False) + x(9.8, 11.3, 2)
GAUGE = f'<path d="M3.500 15.500a8 8 0 1 1 15 0" {S} stroke-width="1.700"/><path d="M11 13.500L{{0}}" {S} stroke-width="1.700"/><circle cx="11" cy="13.800" r="1.500" {F}/>'
T["battery-profile-powersave"] = GAUGE.format("6.800 10.200")
T["battery-profile-balanced"] = T["speedometer"] = GAUGE.format("11 7.500")
T["battery-profile-performance"] = GAUGE.format("15.200 10.200")
# messages: the flag; clipboard, brightness, night light, devices, camera
FLAG = f'<path d="M5 2.500v17" {S} stroke-width="1.700"/><path d="M6.500 3.500q3.500-1.600 6.500 0t6 0v8q-3 1.600-6 0t-6.500 0z" {F}/>'
for a in ("notification-inactive", "notifications", "notification", "preferences-desktop-notification-bell"):
    T[a] = FLAG
T["notification-active"] = T["notification-progress-active"] = T["notification-new"] = FLAG + '<circle cx="16.500" cy="15.500" r="4" class="ColorScheme-Highlight" fill="currentColor"/><path d="M16.500 13.300v2.800M16.500 17.400v.3" stroke="#fff" stroke-width="1.300" stroke-linecap="round"/>'
T["notifications-disabled"] = T["notification-disabled"] = f'<g opacity=".55">{FLAG}</g>' + x(16.5, 15.5, 2.6)
T["notification-progress-inactive"] = FLAG
T["klipper"] = f'<path d="M5 4.500h12q1 0 1 1v13q0 1-1 1H5q-1 0-1-1v-13q0-1 1-1z" {S} stroke-width="1.600"/><rect x="7.500" y="2.500" width="7" height="4" rx="1" {F}/><path d="M7.500 10.500h7M7.500 13h7M7.500 15.500h4.500" {S} stroke-width="1.300"/>'
SUN = f'<circle cx="11" cy="11" r="3.700" {F}/><path d="' + "".join(f"M{11 + 5.8 * math.cos(i * math.pi / 4):.2f} {11 + 5.8 * math.sin(i * math.pi / 4):.2f}L{11 + 8 * math.cos(i * math.pi / 4):.2f} {11 + 8 * math.sin(i * math.pi / 4):.2f}" for i in range(8)) + f'" {S} stroke-width="1.700"/>'
for a in ("video-display-brightness", "brightness-high", "display-brightness", "redshift-status-day", "brightness-low"):
    T[a] = SUN
MOON = f'<path d="M13.500 3.200a8 8 0 1 0 5.300 11.300A7 7 0 0 1 13.500 3.200z" {F}/>'
T["redshift-status-on"] = T["night-light"] = MOON
T["redshift-status-off"] = f'<g opacity=".45">{MOON}</g>'
T["device-notifier"] = f'<path d="M8.500 2.500h5V7h-5z" {S} stroke-width="1.500"/><path d="M6.500 7h9q1 0 1 1v7q0 4.500-5.500 4.500T5.500 15V8q0-1 1-1z" {F}/>'
CAM = f'<path d="M4 6h9q1.500 0 1.500 1.500v7Q14.500 16 13 16H4q-1.500 0-1.500-1.500v-7Q2.500 6 4 6zM15.500 9.500L20 6.500v9l-4.500-3z" {F}/>'
T["camera-on"] = T["camera-ready"] = CAM
T["camera-off"] = f'<g opacity=".5">{CAM}</g>' + x(16.5, 15.5, 2.6)
KB = f'<rect x="2" y="5.500" width="18" height="11" rx="1.500" {S} stroke-width="1.500"/><path d="M5 9h.1M8 9h.1M11 9h.1M14 9h.1M17 9h.1M6.500 13.500h9" {S} stroke-width="1.600"/>'
T["input-keyboard-virtual-on"] = T["input-keyboard-virtual-show"] = KB
T["input-keyboard-virtual-off"] = T["input-keyboard-virtual-hide"] = f'<g opacity=".5">{KB}</g>'
CUP = f'<path d="M4 7.500h11v6q0 4-4 4H8q-4 0-4-4zM15 9h1.500q2.500 0 2.500 2.300T16.500 13.500H15" {S} stroke-width="1.600"/><path d="M7.500 2.500q-1 1.200 0 2.500M11.500 2.500q-1 1.200 0 2.500" {S} stroke-width="1.300"/>'
T["system-suspend-inhibited"] = CUP
T["system-suspend-uninhibited"] = f'<g opacity=".5">{CUP}</g>'
UPD = f'<path d="M18.500 11a7.500 7.500 0 0 1-13.400 4.600M3.500 11a7.500 7.500 0 0 1 13.400-4.600" {S} stroke-width="1.800"/><path d="M17.800 2.800v4.400h-4.400M4.200 19.200v-4.400h4.400" {S} stroke-width="1.800"/>'
for a in ("update-none", "update-low", "update-medium", "update-high", "system-software-update-tray"):
    T[a] = UPD
for a, d in (("up", "M5.500 13.500L11 8l5.500 5.500z"), ("down", "M5.500 8.500L11 14l5.500-5.500z"), ("left", "M13.500 5.500L8 11l5.500 5.500z"), ("right", "M8.500 5.500L14 11l-5.500 5.500z")):
    T[f"arrow-{a}"] = T[f"pan-{a}"] = f'<path d="{d}" {F}/>'
T["media-tray"] = f'<path d="M7 4.500v13L18 11z" {F}/>'
T["printer-tray"] = f'<path d="M6 8V3h10v5M4.500 8h13q1.500 0 1.500 1.500V15h-3v-2H6v2H3V9.500Q3 8 4.500 8zM7 13.500h8V19H7z" {S} stroke-width="1.500"/>'


# ---- the signs that are always there: 16 points wide like those of Windows 7, white with a thin dark line around them
def sign(*parts, over="", dim=1):
    """A part is a path, or (path, width of its line), or (path, width, opacity)."""
    dark = light = ""
    for part in parts:
        d, w, o = (part, 0, 1) if isinstance(part, str) else (*part, 1)[:3]
        dark += f'<path d="{d}" fill="{"none" if w else "#000"}" stroke="#000" stroke-width="{w + 1.7}" stroke-linejoin="round" opacity="{.42 * dim:.2f}"/>'
        light += f'<path d="{d}" {f"""fill="none" stroke="currentColor" stroke-width="{w}" stroke-linejoin="round" """ if w else """fill="currentColor" """}class="ColorScheme-Text" opacity="{o * dim:.2f}"/>'
    return Small(dark + light + over)


class Small(str):
    """A drawing on 16 points; the others have 22."""


CROSS = ('<path d="M9.300 9.300l5 5M14.300 9.300l-5 5" fill="none" stroke="#3d0000" stroke-width="3.600" stroke-linecap="round" opacity=".75"/>'
         '<path d="M9.300 9.300l5 5M14.300 9.300l-5 5" fill="none" stroke="#f0332b" stroke-width="2.300" stroke-linecap="round"/>')
CAUTION = ('<path d="M10.500 6.300l5 9h-10z" fill="#ffd52b" stroke="#5a4100" stroke-width="1" stroke-linejoin="round"/>'
           '<path d="M10 9h1v3h-1zM10 13h1v1h-1z" fill="#241a00"/>')
FORBIDDEN = ('<circle cx="11.300" cy="11" r="4.500" fill="#fff" stroke="#4d0000" stroke-width=".7"/><path d="M8.600 8.300l5.400 5.400" stroke="#d3161c" stroke-width="1.700"/>'
             '<circle cx="11.300" cy="11" r="3.600" fill="none" stroke="#d3161c" stroke-width="1.700"/>')
STAR = '<path d="' + "M" + "L".join(f"{4.4 + (4 if i % 2 == 0 else 1.7) * math.sin(i * math.pi / 8):.2f} {4.4 - (4 if i % 2 == 0 else 1.7) * math.cos(i * math.pi / 8):.2f}" for i in range(16)) + 'z" fill="#ffb21f" stroke="#7a3d00" stroke-width=".6" stroke-linejoin="round"/>'

SPEAKER = ("M1 5h2v6H1z", "M4 5L8 1v14L4 11z")
SOUND = ("M9.800 6q1.600 2 0 4", "M11.500 4.200q3 3.800 0 7.600", "M13.200 2.400q4.500 5.600 0 11.200")


def loudness(n, over=""):
    return sign(*SPEAKER, *((w, 1.15, 1 if i < n else .28) for i, w in enumerate(SOUND)), over=over)


for names, n in ((("audio-volume-high", "audio-on", "audio-ready", "audio-volume-high-warning", "audio-volume-high-danger"), 3), (("audio-volume-medium",), 2), (("audio-volume-low",), 1), (("audio-volume-off",), 0)):
    for a in names:
        T[a] = loudness(n)
T["audio-volume-muted"] = T["audio-off"] = sign(*SPEAKER, over=FORBIDDEN)
T["lin09-audio-none"] = sign(*SPEAKER, over=CROSS)      # no loudspeaker connected


def strength(n, over="", dim=1):
    return sign(*((f"M{1 + 3 * i} {11 - 2 * i}h2v{3 + 2 * i}h-2z", 0, 1 if i < n else .3) for i in range(5)), over=over, dim=dim)


PADLOCK = '<path d="M10.800 11V9.500a1.700 1.700 0 0 1 3.400 0V11" fill="none" stroke="#5a4100" stroke-width="1.300"/><rect x="9.500" y="10.800" width="6" height="4.700" rx=".6" fill="#ffd52b" stroke="#5a4100" stroke-width=".8"/>'
for p, n in ((0, 0), (20, 1), (40, 2), (60, 3), (80, 4), (100, 5)):
    T[f"network-wireless-{p}"] = T[f"network-wireless-connected-{p:02d}"] = strength(n)
    T[f"network-wireless-{p}-locked"] = strength(n, PADLOCK)
    T[f"network-wireless-{p}-limited"] = strength(n, CAUTION)
    for k in ("", "-gprs", "-edge", "-umts", "-hsdpa", "-hspa", "-lte", "-5g"):
        T[f"network-mobile-{p}{k}"] = strength(n)
        T[f"network-mobile-{p}{k}-limited"] = strength(n, CAUTION)
for a in ("network-wireless", "network-wireless-on", "network-wireless-hotspot", "network-wireless-connected", "network-mobile-on", "network-mobile-available"):
    T[a] = strength(5)
T["network-wireless-disconnected"] = T["network-wireless-available"] = strength(0, STAR)
for a in ("network-wireless-off", "network-wireless-offline", "network-mobile-off"):
    T[a] = strength(0, CROSS)
T["network-wireless-acquiring"] = T["network-mobile-acquiring"] = strength(0)
# a screen with the plug of a cable
CABLE = ("M4 2h11v10H4zM5 3v8h9V3z", "M8 12h3v2H8z", ("M1.500 6v7.500q0 1 1 1H13", 1), "M0 0h1v2h1V0h1v5l-.8 1H.8L0 5z")
GLASS = '<path d="M5 3h9v8H5z" fill="#0b1f33" opacity=".45"/>'
for a in ("network-wired", "network-wired-activated", "network-wired-available", "network-wired-acquiring"):
    T[a] = sign(*CABLE, over=GLASS)
T["network-wired-activated-limited"] = T["network-limited"] = sign(*CABLE, over=GLASS + CAUTION)
T["network-wired-disconnected"] = T["network-wired-unavailable"] = T["network-unavailable"] = T["network-offline"] = sign(*CABLE, over=GLASS + CROSS)


def cell(level, plugged, over=""):
    """An upright battery, with a plug before it on mains power."""
    x, wide, high = (1, 3, 9 * level / 100) if plugged else (4, 4, 9 * level / 100)
    parts = [f"M{x + 2} 1h{wide}v1h2v13H{x}V2h2zM{x + 1} 3v11h{wide + 2}V3z"]
    if high > 0:
        parts.append(f"M{x + 2} {13 - high:.2f}h{wide}V13h-{wide}z")
    if not plugged:
        return sign(*parts, over=over)
    plug = "M8 0h1v4h3V0h1v4h2v3q0 2-2 2h-1v6h-2V9H9Q7 9 7 7V4h1z"
    back = sign(*parts)
    front = f'<path d="{plug}" fill="#10243c" stroke="#10243c" stroke-width="2.200" stroke-linejoin="round"/><path d="{plug}" class="ColorScheme-Text" fill="currentColor"/>'
    return Small(back + front + over)


for lv in range(0, 101, 10):
    state = CROSS if lv <= 0 else CAUTION if lv <= 10 else ""
    for profile in ("", "-profile-powersave", "-profile-balanced", "-profile-performance"):
        T[f"battery-{lv:03d}{profile}"] = cell(lv, False, state)
        T[f"battery-{lv:03d}-charging{profile}"] = cell(lv, True)
for a, lv in (("empty", 0), ("caution", 10), ("low", 20), ("good", 60), ("full", 100)):
    T[f"battery-{a}"], T[f"battery-{a}-charging"] = T[f"battery-{lv:03d}"], T[f"battery-{lv:03d}-charging"]
T["battery-missing"] = cell(0, False, CROSS)
T["lin09-tray-battery-worn"], T["lin09-tray-battery-worn-charging"] = cell(0, False, CROSS), cell(0, True, CROSS)
# the flag of the Action Center
BANNER = ("M1 1h1v14H1z", "M3 2h5.900q.5 0 .7.500.800.900 2.500.900 1.500 0 3.100-.7l-1.300 3.100.8 2.900q-1.500.8-3 .7-2-.1-2.700-1.200-.2-.3-.6-.3H3z")
for a in ("notification-inactive", "notifications", "notification", "preferences-desktop-notification-bell", "notification-progress-inactive"):
    T[a] = sign(*BANNER)
T["notification-active"] = T["notification-new"] = sign(*BANNER, over=CROSS)
T["notification-progress-active"] = sign(*BANNER, over='<circle cx="11.500" cy="11.500" r="3.800" fill="#1c7fe0" stroke="#fff" stroke-width=".9"/><path d="M11.500 9.300v2.400l1.600 1" fill="none" stroke="#fff" stroke-width="1.100"/>')
T["notifications-disabled"] = T["notification-disabled"] = sign(*BANNER, over=FORBIDDEN)
# coloured ones, as in Windows
T["lin09-tray-bluetooth"] = Small('<ellipse cx="8" cy="8" rx="5.300" ry="7.500" fill="#1467c8" stroke="#06295a" stroke-width=".8"/><path d="M8 .9a4.900 7 0 0 1 4.800 6Q8 9 3.200 6.900A4.900 7 0 0 1 8 .9z" fill="#fff" opacity=".28"/><path d="M5.400 5.300l5.200 5.200L8 13V3l2.600 2.500-5.200 5.200" fill="none" stroke="#fff" stroke-width="1.200" stroke-linejoin="round" stroke-linecap="round"/>')
T["lin09-tray-remove"] = Small('<g transform="rotate(38 6 7)"><path d="M4.300 0h4.400v3.700H4.300z" fill="#e9edf1" stroke="#2e3a46" stroke-width=".8"/><path d="M5.300 1.300h.9v1.200h-.9zM6.900 1.300h.9v1.200h-.9z" fill="#2e3a46"/><path d="M3.500 3.700h6v6.500q0 1.300-1.300 1.300H4.800q-1.300 0-1.300-1.300z" fill="#b9c4ce" stroke="#2e3a46" stroke-width=".8"/><path d="M4.500 4.500h1.500v6H4.500z" fill="#fff" opacity=".6"/><path d="M6.500 11.500v5" stroke="#dfe5ea" stroke-width="1.600"/></g>'
                              '<circle cx="11.300" cy="11.300" r="4.200" fill="#2fa62c" stroke="#0c4d10" stroke-width=".7"/><path d="M9.100 11.400l1.700 1.800 2.900-3.700" fill="none" stroke="#fff" stroke-width="1.500"/>')
T["lin09-tray-arrow"] = sign("M4 10L8 6l4 4z")


def write(out):
    d = f"{out}/tray/22"
    os.makedirs(d, exist_ok=True)
    done, n = {}, 0
    for name, s in T.items():
        for a in (name, name + "-symbolic"):
            f = f"{d}/{a}.svg"
            if os.path.lexists(f):
                os.remove(f)
            if s in done:
                os.symlink(done[s], f)
            else:
                done[s] = f"{a}.svg"
                open(f, "w").write(HEAD.format(s, 16 if isinstance(s, Small) else 22))
            n += 1
    return n
