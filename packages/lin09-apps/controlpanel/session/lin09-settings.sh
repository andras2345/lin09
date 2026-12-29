# SPDX-License-Identifier: GPL-2.0-or-later
# lin09/bin has commands that Lin09 answers itself. They are found before those of KDE.
# Plasma sources this file before the desktop starts.
case :$PATH: in
*:/usr/libexec/lin09/bin:*) ;;
*) export PATH="/usr/libexec/lin09/bin:$PATH" ;;
esac
