# SPDX-License-Identifier: GPL-2.0-or-later
# First sign-in of a user: puts Computer, the user's own folder, Recycle Bin and Control Panel on the desktop.
# They are not in /etc/skel, because the name of the desktop's folder depends on the language.
# Plasma sources this file before the desktop starts.
(
	done=${XDG_STATE_HOME:-$HOME/.local/state}/lin09/desktop-icons
	[ -e "$done" ] && exit

	xdg-user-dirs-update 2> /dev/null
	desktop=$(xdg-user-dir DESKTOP) || exit
	[ "$desktop" != "$HOME" ] && mkdir -p "$desktop" "${done%/*}" || exit
	for icon in computer user-home recycle-bin control-panel; do
		# executable: Plasma puts a warning sign on the others
		[ -e "$desktop/$icon.desktop" ] || install -m755 "/usr/share/lin09/desktop-icons/$icon.desktop" "$desktop"
	done
	: > "$done"

	# The folder has the name of its owner.
	name=$(getent passwd "$(id -u)" | cut -d: -f5 | cut -d, -f1 | tr -d '\\&|')
	[ -n "$name" ] && sed -i "s|^Name=.*|Name=$name|; /^Name\[/d" "$desktop/user-home.desktop"
)
