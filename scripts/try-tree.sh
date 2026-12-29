#!/usr/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Run a command in a throwaway copy of the system tree, without an emulator.
# The tree itself does not change: writes go to WORKDIR.
# Usage: try-tree.sh ROOT WORKDIR COMMAND...
set -euo pipefail
root=$(realpath "$1"); work=$(realpath -m "$2"); shift 2
m=$work/tree
mkdir -p "$work"/{changes,overlay,tree}
if ! mountpoint -q "$m"; then
	mount -t overlay overlay -o "lowerdir=$root,upperdir=$work/changes,workdir=$work/overlay" "$m"
	mount -t proc proc "$m/proc"
	mount -t sysfs -o ro sysfs "$m/sys"
	mount --bind /dev "$m/dev"
	mount -t tmpfs tmpfs "$m/dev/shm" 2>/dev/null || true
	mount -t tmpfs tmpfs "$m/run"
	mount -t tmpfs tmpfs "$m/tmp"
fi
if [[ $1 == --stop ]]; then
	umount -R "$m"
	exit
fi
exec chroot "$m" "$@"
