#!/bin/bash
# check-help.sh ROOT: looks at all links of the Help topics and of Getting Started in an installed system: pages of the Control Panel, programs, other topics
set -eu
root=${1:?usage: check-help.sh ROOT}; d=/usr/share/lin09/help; bad=0
links() { grep -rhoE "\]\(<?$1:[^)>]+" "$root$d" | sed -E "s/^\]\(<?$1://" | sort -u; }
mapfile -t topics < <(links topic)
for t in "${topics[@]}"; do
    case $t in browse|support|home) ;; *) [ -e "$root$d/$t.md" ] || { echo "no topic: $t"; bad=1; } ;; esac
done
mapfile -t targets < <(links settings; links run | sed 's/^/run:/')
lost=$(chroot "$root" env QT_QPA_PLATFORM=offscreen HOME=/tmp XDG_RUNTIME_DIR=/tmp lin09-controlpanel --missing "${targets[@]}" 2> /dev/null)
[ -z "$lost" ] || { echo "links to nowhere:"; echo "$lost"; bad=1; }
for f in "$root$d"/*.md; do
    head -1 "$f" | grep -q '^# ' && sed -n 2p "$f" | grep -qE '^<!-- [^:]+: .* -->$' || { echo "wrong beginning: ${f##*/}"; bad=1; }
done
[ $bad = 0 ] && echo "Help: $(ls "$root$d"/*.md | wc -l) topics, ${#targets[@]} links, all right"
exit $bad
