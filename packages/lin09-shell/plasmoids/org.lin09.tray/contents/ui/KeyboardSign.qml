// SPDX-License-Identifier: GPL-2.0-or-later
// The keyboard language, as on the Language Bar: EN, HU ...
import QtQuick
import org.kde.plasma.workspace.keyboardlayout as Keyboard
import org.lin09.aero

Sign {
    id: root
    readonly property var layouts: keyboard.layoutsList
    readonly property var now: layouts[keyboard.layout] ?? { shortName: "", displayName: "", longName: "" }
    key: "lin09.language"
    name: "Input Indicator"
    present: layouts.length > 1
    letters: short_(now)
    tip: now.longName

    Keyboard.KeyboardLayout { id: keyboard }
    function short_(layout) {
        const name = layout.displayName || layout.shortName;
        return ["us", "gb", "ca", "au", "in", "za", "nz"].includes(name) ? "EN" : name.slice(0, 2).toUpperCase();
    }
    function click(cell) { Shell.menu(cell, 0, 0, entries(), choose); }
    function wheel(steps) { steps > 0 ? keyboard.switchToPreviousLayout() : keyboard.switchToNextLayout(); }
    function entries() {
        const list = layouts.map((layout, i) => ({ text: short_(layout) + "  " + layout.longName, key: "layout" + i, checked: i === keyboard.layout }));
        return [...list, null, { text: "Settings...", key: "kcm_keyboard" }];
    }
    function choose(key) {
        if (key.startsWith("layout"))
            keyboard.layout = Number(key.slice(6));
        else if (key)
            Shell.command("lin09-controlpanel", [key]);
    }
}
