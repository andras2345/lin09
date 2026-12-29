#!/bin/bash
# install.sh DESTDIR: puts the parts of the shell in place (used by the spec file and by scripts/dev)
set -e
cd "$(dirname "$0")"; d=$1/usr/share
put() { mkdir -p "$2"; cp -r --no-preserve=ownership "$1"/. "$2"/; }
put kwin/effects $d/kwin/effects
put kwin/scripts $d/kwin/scripts
put kwin/outline $d/kwin/outline
put kwin/tabbox $d/kwin/tabbox
[ -n "$(ls desktoptheme/lin09 2>/dev/null)" ] && put desktoptheme/lin09 $d/plasma/desktoptheme/lin09
[ -n "$(ls plasmoids 2>/dev/null)" ] && put plasmoids $d/plasma/plasmoids
exit 0
