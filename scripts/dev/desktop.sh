#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# A test desktop without an emulator, for work on the shell and the programs.
#
# The system tree of a build runs in a chroot at full speed, and KWin draws on a virtual screen without a graphics
# card. The tree itself stays untouched: all changes go to $WORK, normally the folder "work" of this repository. It must
# be on a real disk, not in the container's own layer. Run this inside the build container.
#
#   desktop.sh up [TREE]          prepare it; TREE is the system tree that build-iso.sh made
#   desktop.sh session [W H]      start KWin and Plasma directly (quick)
#   desktop.sh real [W H]         start the whole session the way a sign-in does, for a user who has no settings yet
#   desktop.sh start PROGRAM...   start a program on the desktop; its messages are in /tmp/PROGRAM.log of the tree
#   desktop.sh stop PROGRAM       stop it
#   desktop.sh user|sh COMMAND    run a command as the user of the desktop, or as root
#   desktop.sh in WORDS...        move the pointer and press keys, for example: in move 40 600 click key a
#   desktop.sh shot FILE.png      take a picture of the screen
#   desktop.sh build PACKAGE      build a package from packages/ and put it into the desktop
#   desktop.sh end | down         stop the programs of the desktop | and take the tree apart
set -e
here=$(dirname "$(readlink -f "$0")")
source=$(readlink -f "$here/../..")
WORK=${WORK:-$source/work}
tree=$WORK/tree
tools=$WORK/tools
uid=1000
sound_and_logs=(QT_FORCE_STDERR_LOGGING=1 LIBGL_ALWAYS_SOFTWARE=1)

[ -e /.dockerenv ] || { echo "Run this inside the build container." >&2; exit 1; }

in_tree() { chroot "$tree" "$@"; }

as_user() {
	in_tree setpriv --reuid=$uid --regid=$uid --init-groups env -i HOME=/home/tester USER=tester LOGNAME=tester \
		SHELL=/bin/bash PATH=/usr/bin:/usr/sbin LANG=en_US.UTF-8 XDG_RUNTIME_DIR=/run/user/$uid \
		DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/$uid/bus XDG_SESSION_TYPE=wayland \
		KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 KWIN_SCREENSHOT_NO_PERMISSION_CHECKS=1 "${sound_and_logs[@]}" "$@"
}

in_session() {
	local screen
	screen=$(find "$tree/run/user/$uid" -maxdepth 1 -name 'wayland-[0-9]' -printf '%f\n' 2>/dev/null | head -1)
	as_user WAYLAND_DISPLAY="${screen:-wayland-0}" DISPLAY=:0 QT_QPA_PLATFORM=wayland QT_NO_SYNTHESIZED_BOLD=1 \
		XDG_CURRENT_DESKTOP=KDE KDE_FULL_SESSION=true KDE_SESSION_VERSION=6 XDG_MENU_PREFIX=plasma- \
		XDG_CONFIG_DIRS=/home/tester/.config/kdedefaults:/usr/share/lin09/xdg:/etc/xdg:/usr/share/kde-settings/kde-profile/default/xdg \
		XDG_DATA_DIRS=/usr/local/share:/usr/share bash -c "$*"
}

keep_running() {
	in_session "setsid nohup $* > /tmp/$(basename "$1").log 2>&1 < /dev/null & disown; sleep .1"
}

wait_for() {
	for _ in $(seq 60); do [ -S "$tree/run/user/$uid/$1" ] && return; sleep .1; done
	echo "There is no $1 after 6 seconds." >&2
	return 1
}

make_tools() {
	mkdir -p "$tools"
	cp "$here/shot.py" "$tools/"
	local protocol=/usr/share/plasma-wayland-protocols/fake-input.xml
	[ "$tools/vinput" -nt "$here/vinput.c" ] || {
		wayland-scanner client-header $protocol "$tools/fake-input-client.h"
		wayland-scanner private-code $protocol "$tools/fake-input.c"
		gcc -O2 -I "$tools" -o "$tools/vinput" "$here/vinput.c" "$tools/fake-input.c" -lwayland-client -lm
	}
	[ "$tools/udmabuf-shim.so" -nt "$here/udmabuf-shim.c" ] || gcc -O2 -shared -fPIC -o "$tools/udmabuf-shim.so" "$here/udmabuf-shim.c" -ldl
}

up() {
	[ -z "$1" ] || { mkdir -p "$WORK"; readlink -f "$1" > "$WORK/system"; }
	make_tools
	mkdir -p "$WORK"/{changes,overlay,tree}
	if ! mountpoint -q "$tree"; then
		mount -t overlay overlay -o "lowerdir=$(cat "$WORK/system"),upperdir=$WORK/changes,workdir=$WORK/overlay" "$tree"
		mount -t proc proc "$tree/proc"
		mount -t sysfs -o ro sysfs "$tree/sys"
		mount --rbind /dev "$tree/dev"
		mount -t tmpfs tmpfs "$tree/run"
		mount -t tmpfs tmpfs "$tree/tmp"
		mkdir -p "$tree/opt/desktop-tools"
		mount --bind "$tools" "$tree/opt/desktop-tools"
	fi
	in_tree id tester >/dev/null 2>&1 || in_tree useradd --create-home --uid $uid --groups wheel tester
	mkdir -p "$tree"/run/{dbus,lock} && install -d -o $uid -g $uid -m 700 "$tree/run/user/$uid"
	chmod 1777 "$tree/tmp" && mkdir -p -m 1777 "$tree/tmp/.X11-unix"
	# the test tool for pictures and a normal user may start KWin
	setcap -r "$tree/usr/bin/kwin_wayland" 2>/dev/null || true
	[ -S "$tree/run/dbus/system_bus_socket" ] || in_tree sh -c 'setsid nohup dbus-daemon --system --nofork --nopidfile >/dev/null 2>&1 &'
}

virtual_screen="KWIN_COMPOSE=O2 KWIN_DISABLE_VULKAN=1 KWIN_EFFECTS_FORCE_ANIMATIONS=1 LD_PRELOAD=/opt/desktop-tools/udmabuf-shim.so"

session() {
	end
	keep_running dbus-daemon --session --nofork --nopidfile --address=unix:path=/run/user/$uid/bus
	wait_for bus
	in_session "unset WAYLAND_DISPLAY DISPLAY; setsid nohup env $virtual_screen kwin_wayland --virtual --width ${1:-1368} --height ${2:-912} --xwayland --socket wayland-0 --no-lockscreen > /tmp/kwin.log 2>&1 < /dev/null & disown; sleep .1"
	wait_for wayland-0
	in_session "dbus-update-activation-environment --all"
	keep_running kded6
	keep_running plasmashell --no-respawn
}

real() {
	end
	# KWin is told to draw on a virtual screen. It looks at its own name, so the real one keeps it.
	local real=$tree/usr/lib64/kwin-real/kwin_wayland
	[ -e "$real" ] || { mkdir -p "$(dirname "$real")"; mv "$tree/usr/bin/kwin_wayland" "$real"; }
	printf '#!/bin/bash\nexport %s\nexec /usr/lib64/kwin-real/kwin_wayland --virtual --width %s --height %s "$@" 2>/tmp/kwin.log\n' \
		"$virtual_screen" "${1:-1368}" "${2:-912}" > "$tree/usr/bin/kwin_wayland"
	chmod 755 "$tree/usr/bin/kwin_wayland"
	rm -rf "$tree/home/tester" && cp -a "$tree/etc/skel" "$tree/home/tester" && chown -R $uid:$uid "$tree/home/tester"
	as_user XDG_SESSION_CLASS=user XDG_SEAT=seat0 XDG_VTNR=1 bash -c \
		"setsid nohup dbus-daemon --session --nofork --nopidfile --address=unix:path=/run/user/$uid/bus >/dev/null 2>&1 &
		 sleep .5; cd; setsid nohup startplasma-wayland > /tmp/session.log 2>&1 < /dev/null & disown; sleep .1"
}

build() {
	local target=$WORK/build/$1
	cmake -S "$source/packages/$1" -B "$target" -G Ninja -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_BUILD_TYPE=RelWithDebInfo > "$target.log" 2>&1 || { tail -30 "$target.log"; return 1; }
	ninja -C "$target"
	DESTDIR=$tree ninja -C "$target" install > /dev/null
}

# The programs of the desktop are those whose root folder is in the tree; with a number only those of that user.
programs() {
	local user folder root
	find /proc -maxdepth 2 -path '/proc/[0-9]*/root' -printf '%U %h %l\n' 2>/dev/null | while read -r user folder root; do
		if [[ $root/ == "$tree"/* ]] && [[ -z $1 || $user == "$1" ]]; then echo "${folder#/proc/}"; fi
	done
}

stop() {
	local p
	for p in $(programs $uid); do
		[ "$(cat "/proc/$p/comm" 2>/dev/null)" != "${1::15}" ] || kill "$p"
	done
}

end() {
	programs $uid | xargs -r kill -9 2>/dev/null || true
	sleep .3
	rm -rf "${tree:?}/run/user/$uid"/* "$tree"/tmp/.X[0-9]*
}

action=$1
shift || { sed -n '3,20s/^# \{0,1\}//p' "$0"; exit 1; }
case $action in
up) up "$@" ;;
session | real | build | stop | end) "$action" "$@" ;;
start) keep_running "$@" ;;
user) in_session "$@" ;;
sh) in_tree bash -c "$*" ;;
in) in_session "/opt/desktop-tools/vinput $(printf '%q ' "$@")" ;;
shot) in_session "python3 /opt/desktop-tools/shot.py /tmp/shot.png ${*:2}" && cp "$tree/tmp/shot.png" "$1" ;;
down)
	programs "" | xargs -r kill -9 2>/dev/null || true
	sleep 1
	umount -R "$tree"
	;;
*) echo "unknown: $action" >&2; exit 1 ;;
esac
