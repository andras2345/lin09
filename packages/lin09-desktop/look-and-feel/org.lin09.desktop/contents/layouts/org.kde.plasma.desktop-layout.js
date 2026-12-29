// SPDX-License-Identifier: GPL-2.0-or-later
// The Lin09 desktop: glass taskbar at the bottom, icons at the left, gadgets at the top right.
const bar = new Panel;
bar.location = "bottom";
bar.height = 40;
bar.floating = false;
bar.floatingApplets = true;       // popups keep a small distance, as in Windows 7
bar.lengthMode = "fill";
bar.opacity = "translucent";
bar.hiding = "none";
bar.addWidget("org.lin09.startmenu");
bar.addWidget("org.lin09.taskbar");
bar.addWidget("org.lin09.tray");
bar.addWidget("org.lin09.clock");
bar.addWidget("org.lin09.showdesktop");

for (const desktop of desktops()) {
    desktop.wallpaperPlugin = "org.kde.image";
    desktop.currentConfigGroup = ["General"];
    desktop.writeConfig("arrangement", 1);      // icons in columns from the top left
    desktop.writeConfig("iconSize", 3);         // 48 px
    desktop.writeConfig("labelWidth", 1);
    desktop.writeConfig("textLines", 2);
    desktop.writeConfig("sortMode", 0);         // the user's own order
    desktop.writeConfig("previews", true);
    desktop.writeConfig("popups", false);       // no arrow on folders that opens them in a popup
    desktop.writeConfig("selectionMarkers", false);
    desktop.writeConfig("useTypeAhead", true);  // a letter selects the next icon that begins with it
    desktop.reloadConfig();
}
const first = desktops()[0];
if (first) {
    const s = screenGeometry(first.screen < 0 ? 0 : first.screen);
    first.addWidget("org.lin09.gadget.clock", s.width - 164, 16, 146, 146);
    first.addWidget("org.lin09.gadget.weather", s.width - 164, 172, 146, 84);
}
