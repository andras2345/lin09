#!/bin/bash
# Show the boot screen in a virtual X server and save pictures of it.
# Usage (inside the build container): test-boot-screen.sh WIDTH HEIGHT MODE OUTDIR SECONDS...
set -u
W=$1 H=$2 MODE=$3 OUT=$4; shift 4
SRC=$(dirname "$(dirname "$(readlink -f "$0")")")
T=/usr/share/plymouth/themes/lin09
mkdir -p "$OUT" $T; cp -r "$SRC"/art/out/plymouth/* "$SRC"/packages/lin09-artwork/plymouth/* $T/
mkdir -p /etc/plymouth; printf '[Daemon]\nTheme=lin09\nDeviceScale=1\nShowDelay=0\n' > /etc/plymouth/plymouthd.conf
N=$((W + H)); N=$((N % 90 + 10))
Xvfb :$N -screen 0 ${W}x${H}x24 >/dev/null 2>&1 & X=$!
sleep 1; export DISPLAY=:$N
plymouthd --kernel-command-line="quiet rhgb splash plymouth.ignore-serial-consoles" --no-daemon --no-boot-log --mode=$MODE --debug --debug-file=$OUT/debug-$MODE.log >/dev/null 2>&1 & P=$!
sleep 1; plymouth show-splash; S=$(date +%s.%N)
[ -n "${HOOK:-}" ] && (eval "$HOOK") &
for t in "$@"; do
  sleep "$(python3 -c "import time; print(max(0, $S + $t - time.time()))")"
  xwd -root -silent -out "$OUT/$MODE-$W-$t.xwd"
done
plymouth quit; sleep .5; kill $P $X 2>/dev/null; wait 2>/dev/null
for f in "$OUT"/$MODE-$W-*.xwd; do magick "$f" "${f%.xwd}.png" && rm "$f"; done
grep -i "error\|parse\|warn" $OUT/debug-$MODE.log | head
