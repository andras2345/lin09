# SPDX-License-Identifier: GPL-2.0-or-later
#
# First sign-in of a user: the keyboard that was chosen in the first-start setup
# comes first, then US and Hungarian. Without this, every desktop would start
# with the US keyboard of /etc/xdg/kxkbrc, whatever was chosen.
#
# Plasma sources this file before the desktop starts.
(
	config=${XDG_CONFIG_HOME:-$HOME/.config}/kxkbrc
	[ -e "$config" ] && exit

	status=$(localectl --no-pager status) || exit
	layouts=$(printf '%s\n' "$status" | sed -n 's/^ *X11 Layout: *//p')
	variants=$(printf '%s\n' "$status" | sed -n 's/^ *X11 Variant: *//p')
	case $layouts:$variants in
	:* | '(unset)'* | us: | us,hu:) exit ;;   # /etc/xdg/kxkbrc fits
	esac

	for other in us hu; do
		case ,$layouts, in
		*,$other,*) ;;
		*) layouts=$layouts,$other variants=$variants, ;;
		esac
	done
	mkdir -p "${config%/*}"
	printf '[Layout]\nLayoutList=%s\nUse=true\nVariantList=%s\n' "$layouts" "$variants" > "$config"
)
