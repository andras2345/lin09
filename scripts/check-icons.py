#!/usr/bin/env python3
"""check-icons.py ROOT [SOURCE]: finds icon names that no icon theme of an installed system has

ROOT is the tree of an installed Lin09. SOURCE is the folder "packages" (the names in its program code are checked too).
With --foreign it also lists the names in Lin09's own programs that come from another theme than Lin09's.
"""
import argparse, configparser, pathlib, re, sys

here = pathlib.Path(__file__).resolve().parent.parent / "packages"
opts = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
opts.add_argument("root", type=pathlib.Path)
opts.add_argument("source", type=pathlib.Path, nargs="?", default=here)
opts.add_argument("--foreign", action="store_true")
opts = opts.parse_args()
icons = opts.root / "usr/share/icons"

def names(folder):
    return {f.name.rsplit(".", 1)[0] for f in folder.rglob("*") if f.suffix in (".png", ".svg", ".svgz", ".xpm")}

def chain(theme, seen):
    """The theme and those that it falls back to, in the order in which they are searched"""
    index = icons / theme / "index.theme"
    if theme in seen or not index.exists():
        return seen
    seen.append(theme)
    ini = configparser.RawConfigParser(strict=False)
    ini.read(index, encoding="utf-8")
    for parent in ini.get("Icon Theme", "Inherits", fallback="").split(","):
        if parent.strip():
            chain(parent.strip(), seen)
    return seen

order = [t for t in chain("lin09", []) if t != "hicolor"] + ["hicolor"]
have = {theme: names(icons / theme) for theme in order}
have["pixmaps"] = names(opts.root / "usr/share/pixmaps")
own = have["lin09"]
every = set().union(*have.values())

used = {}
def use(name, where):
    if re.fullmatch(r"[A-Za-z0-9][\w.+-]*[A-Za-z0-9]", name):   # not the beginning of a name that a program puts together
        used.setdefault(name, set()).add(where)

# Programs in the menu and on the desktop
for part in ("usr/share/applications", "usr/share/lin09", "etc/xdg/autostart", "etc/skel", "usr/share/plasma"):
    for f in (opts.root / part).rglob("*.desktop"):
        if f.is_file():
            for name in re.findall(r"^Icon=(.+)$", f.read_text(errors="replace"), re.M):
                use(name.strip(), f.name)
# Lin09's own programs
CODE = [r'\b(?:icon|colorIcon|setIconByName|fromTheme)\((?:QStringLiteral\(|u)?"([^"]+)"',
        r'\b(?:icon|icon\.name|iconName)\s*:\s*"([^"]+)"']
PAGE = r'^\s*\{"[a-z]+", "[^"]+", "([^"]+)", "'   # a page in the list of the Control Panel
for f in opts.source.rglob("*"):
    if f.suffix in (".cpp", ".h", ".qml", ".js") and "BUILD" not in f.parts:
        text = f.read_text(errors="replace")
        for pattern in CODE + ([PAGE] if f.name == "catalog.cpp" else []):
            for name in re.findall(pattern, text, re.M):
                use(name, str(f.relative_to(opts.source)))

lost = sorted(n for n in used if n not in every)
for name in lost:
    print(f"no icon: {name}  ({', '.join(sorted(used[name])[:3])})")
if opts.foreign:
    for name in sorted(n for n in used if n in every and n not in own):
        source = next(t for t in have if name in have[t])
        if source != "hicolor" and any("/" in w for w in used[name]):
            print(f"from {source}: {name}  ({', '.join(sorted(w for w in used[name] if '/' in w)[:3])})")
if not lost:
    print(f"Icons: {len(used)} names in use, all of them exist")
sys.exit(bool(lost))
