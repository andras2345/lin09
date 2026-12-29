# SPDX-License-Identifier: GPL-2.0-or-later
# When the screen has not shown the last picture of a window after a tenth of a second, Qt
# takes the window for hidden, and draws it anew as soon as the picture is there. In a virtual
# machine, or without a driver for the graphics card, every picture takes that long, and all
# open windows are drawn without an end. So wait longer.
export QT_WAYLAND_FRAME_CALLBACK_TIMEOUT=2000
