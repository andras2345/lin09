// SPDX-License-Identifier: GPL-2.0-or-later
// What the arrow opens: the signs that are not beside the clock
import QtQuick
import org.lin09.aero

Flyout {
    id: flyout
    property var signs: []              // of the system
    property var programs               // a model
    readonly property int count: signs.length + list.count
    signal menuOf(var sign, Item cell, real x, real y)
    signal use(var sign, Item cell)
    scope: "lin09-hidden"
    pageWidth: Math.max(118, 16 + 34 * Math.min(count, count > 9 ? 4 : 3))
    pageHeight: count > 0 ? grid.height + 16 : 12
    links: [{ text: "Customize...", go: () => Shell.command("lin09-controlpanel", ["trayicons"]) }]

    Grid {
        id: grid
        anchors.horizontalCenter: parent.horizontalCenter
        y: 8
        columns: flyout.count > 9 ? 4 : 3
        Repeater {
            id: list
            model: flyout.programs
            ProgramSign { width: 34; height: 34; dark: true; source: flyout.programs; onPicked: flyout.open = false }
        }
        Repeater {
            model: flyout.signs
            Cell {
                id: cell
                required property var modelData
                width: 34; height: 34; dark: true
                icon: modelData.icon; letters: modelData.letters; tip: modelData.tip; detail: modelData.detail; busy: modelData.busy
                onPicked: flyout.use(modelData, cell)
                onMiddle: modelData.middle()
                onWheel: steps => modelData.wheel(steps)
                onMenuAt: (x, y) => flyout.menuOf(modelData, cell, x, y)
            }
        }
    }
}
