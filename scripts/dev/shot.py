#!/usr/bin/python3
"""shot.py FILE.png [X Y W H] [scale=N]: a picture of KWin's virtual screen."""
import dbus, os, sys
from PIL import Image
bus = dbus.SessionBus()
o = bus.get_object('org.kde.KWin.ScreenShot2', '/org/kde/KWin/ScreenShot2')
r, w = os.pipe()
i = dbus.Interface(o, 'org.kde.KWin.ScreenShot2')
opt = {'include-cursor': True, 'native-resolution': True}
m = i.CaptureWorkspace(dbus.Dictionary(opt, signature='sv'), dbus.types.UnixFd(w)); os.close(w)
n = int(m['stride']) * int(m['height']); data = b''
with open(r, 'rb', closefd=True) as f: data = f.read(n)
im = Image.frombuffer('RGBA', (int(m['width']), int(m['height'])), data, 'raw', 'RGBA', int(m['stride']), 1).convert('RGB')
a = [x for x in sys.argv[2:] if '=' not in x]
if len(a) == 4: x, y, w, h = map(int, a); im = im.crop((x, y, x + w, y + h))
for x in sys.argv[2:]:
    if x.startswith('scale='): s = float(x[6:]); im = im.resize((round(im.width * s), round(im.height * s)), Image.LANCZOS if s < 1 else Image.NEAREST)
im.save(sys.argv[1])
