// SPDX-License-Identifier: GPL-2.0-or-later
// Put the Lin09 logo on the start button, unless another icon was chosen.
applet.currentConfigGroup = ["General"];
if (["", "start-here-kde", "start-here-kde-symbolic", "start-here"].includes(String(applet.readConfig("icon", "")))) {
    applet.writeConfig("icon", "lin09-logo-icon");
}
