#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Writes kde-mimeapps.list: every kind of file that one of Lin09's own programs opens gets that program by default.
Run it again after a change of a MimeType= line. If two programs open the same kind, the first one below wins."""
import pathlib, re

here = pathlib.Path(__file__).parent
ORDER = ["explorer", "photoviewer", "mediaplayer", "wordpad", "notepad", "remotedesktop", "getprograms", "gadgets", "windowsprograms", "fontviewer"]
OTHERS = {
    "application/pdf": "org.mozilla.firefox.desktop",
    "text/html": "org.mozilla.firefox.desktop",
    "application/xhtml+xml": "org.mozilla.firefox.desktop",
    "x-scheme-handler/http": "org.mozilla.firefox.desktop",
    "x-scheme-handler/https": "org.mozilla.firefox.desktop",
}
chosen = dict(OTHERS)
for name in ORDER:
    text = (here / f"org.lin09.{name}.desktop").read_text()
    for kind in re.search(r"^MimeType=(.*)$", text, re.M)[1].strip(";").split(";"):
        chosen.setdefault(kind, f"org.lin09.{name}.desktop")
lines = ["[Default Applications]"] + [f"{k}={v}" for k, v in sorted(chosen.items())]
(here / "kde-mimeapps.list").write_text("\n".join(lines) + "\n")
print(len(chosen), "kinds of files")
