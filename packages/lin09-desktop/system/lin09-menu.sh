# SPDX-License-Identifier: GPL-2.0-or-later
# The folders of "All Programs" in the Start menu: menus/plasma-applications.menu in this folder is found
# before Plasma's own. Plasma sources this file before the desktop starts.
case :$XDG_CONFIG_DIRS: in
*:/usr/share/lin09/xdg:*) ;;
*) export XDG_CONFIG_DIRS="/usr/share/lin09/xdg:${XDG_CONFIG_DIRS:-/etc/xdg}" ;;
esac
# Parts of the desktop that only Lin09's own programs open: hidden/applications keeps them out of the Start menu and
# its search.
case :$XDG_DATA_DIRS: in
*:/usr/share/lin09/hidden:*) ;;
*) export XDG_DATA_DIRS="/usr/share/lin09/hidden:${XDG_DATA_DIRS:-/usr/local/share:/usr/share}" ;;
esac
