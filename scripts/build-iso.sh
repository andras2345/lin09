#!/usr/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Build the Lin09 ISO. Run this in the Fedora build container, as root.
#
#   build-iso.sh OUTDIR             packages, system tree and ISO
#   build-iso.sh OUTDIR check       only check the description
#   build-iso.sh OUTDIR prepare     only the system tree, OUTDIR/root
#   build-iso.sh OUTDIR create      only the ISO, from OUTDIR/root
set -euo pipefail
umask 022    # a container may have none, and then everybody could write to files in the image

top=$(realpath "$(dirname "$0")/..")
out=$(realpath -m "${1:?Usage: build-iso.sh OUTDIR [check|prepare|create]}")
step=${2:-all}
mkdir -p "$out"

description=$out/description
rm -rf "$description"
cp -r "$top/image" "$description"
sed -i "s|@TOP@|$top|" "$description/lin09.kiwi"

kiwi() { kiwi-ng --debug --type=iso --logfile "$out/kiwi-$1.log" "${@:2}"; }

kiwi check image info --description "$description" >/dev/null
[[ $step == check ]] && exit

if [[ $step != create ]]; then
	if grep -q " $out/root" /proc/mounts; then
		echo "An older build still has folders mounted in $out/root. Not deleting it." >&2
		exit 1
	fi
	rm -rf "$out/root"
	kiwi prepare system prepare --description "$description" --root "$out/root"
fi
if [[ $step != prepare ]]; then
	rm -rf "$out/iso"
	mkdir "$out/iso"
	# "system create" works from the description that "system prepare" saved in the tree
	cp "$description/lin09.kiwi" "$out/root/image/config.xml"
	cp "$description/grub.cfg.in" "$out/root/image/"
	kiwi create system create --root "$out/root" --target-dir "$out/iso"
	ls -l "$out/iso"/*.iso
fi
