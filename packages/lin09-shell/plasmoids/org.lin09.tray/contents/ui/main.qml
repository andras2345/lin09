// SPDX-License-Identifier: GPL-2.0-or-later
// The notification area, in the order of Windows 7: language, arrow, programs, flag, battery, network, sound. KDE's system
// tray is behind it (see lin09-aero/src/tray): it knows which programs have a sign and which of them are hidden.
import QtQuick
import QtQuick.Layouts
import org.kde.kitemmodels as Models
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.plasmoid
import org.lin09.aero

ContainmentItem {
    id: root
    Layout.fillHeight: true
    Layout.minimumWidth: row.width
    Layout.preferredWidth: row.width
    Layout.maximumWidth: row.width

    readonly property var settings: Plasmoid.configuration
    // Each sign is loaded on its own: if one needs something that is missing, the others still show.
    readonly property var loaders: [keyboard, flag, bluetooth, devices, printer, battery, network, volume]
    readonly property var signs: loaders.map(l => l.item).filter(s => s && s.present && !settings.off.includes(s.key))
    /// always beside the clock, never, or only while it wants something; see the page "Notification Area Icons"
    function front(key, calls) { return settings.showAllItems || settings.shownItems.includes(key) || calls && !settings.hiddenItems.includes(key); }
    function hidden(sign) { return !front(sign.key, sign.urgent); }
    readonly property var beside: signs.filter(s => !hidden(s) && s !== keyboard.item)
    readonly property var behind: signs.filter(s => hidden(s))

    Loader { id: keyboard; visible: false; source: "KeyboardSign.qml" }
    Loader { id: flag; visible: false; source: "FlagSign.qml"; onLoaded: item.anchor = Qt.binding(() => root.place(item)) }
    Loader { id: bluetooth; visible: false; source: "BluetoothSign.qml" }
    Loader { id: devices; visible: false; source: "DevicesSign.qml" }
    Loader { id: printer; visible: false; source: "PrinterSign.qml" }
    Loader { id: battery; visible: false; source: "BatterySign.qml" }
    Loader { id: network; visible: false; source: "NetworkSign.qml" }
    Loader { id: volume; visible: false; source: "VolumeSign.qml" }

    /// where a sign is on the taskbar: its cell, or the arrow
    function place(sign) {
        for (let i = 0; i < cells.count; ++i)
            if (cells.itemAt(i)?.modelData === sign)
                return cells.itemAt(i);
        return arrow.visible ? arrow : row;
    }
    function menu(sign, cell, x, y) {
        const own = sign.entries();
        const all = [...own, own.length ? null : undefined, { text: "Customize notification icons", key: "customize" }].filter(e => e !== undefined);
        const then = key => {
            if (key === "customize")
                Shell.command("lin09-controlpanel", ["trayicons"]);
            else if (key)
                sign.choose(key);
        };
        overflow.open ? overflow.menuAt(cell, x, y, all, key => { overflow.open = false; then(key); }) : Shell.menu(cell, x, y, all, then);
    }

    component Programs: Models.KSortFilterProxyModel {
        id: programs
        required property bool beside
        filterRowCallback: {
            const front = (settings.shownItems, settings.hiddenItems, settings.showAllItems, root.front);      // look again when one of them changes
            return (row, parent) => {
                const at = sourceModel.index(row, 0, parent), get = name => sourceModel.data(at, programs.Models.KRoleNames.role(name));
                if (get("itemType") === "Plasmoid" || settings.disabledStatusNotifiers.includes(get("itemId")))
                    return false;
                return beside === front(get("itemId"), get("status") === PlasmaCore.Types.NeedsAttentionStatus);
            };
        }
        Component.onCompleted: sourceModel = Plasmoid.systemTrayModel       // a binding would loop, see KDE's main.qml
    }
    Programs { id: shown; beside: true }
    Programs { id: kept; beside: false }

    // the page "Notification Area Icons" lists every program that has had a sign
    Instantiator {
        model: Plasmoid.systemTrayModel
        delegate: QtObject {
            required property var model
            readonly property string sign: model.itemType === "Plasmoid" ? "" : model.itemId ?? ""      // a program tells it a moment later
            readonly property string name: String(model.Title || model.ToolTipTitle || model.name || sign).replace(/[,=]/g, " ")
            function note() {
                if (sign && !root.settings.seen.some(s => s.startsWith(sign + "=")))
                    root.settings.seen = [...root.settings.seen, sign + "=" + name + "=" + (model.IconName ?? "")].slice(-60);
            }
            onSignChanged: Qt.callLater(note)
            Component.onCompleted: note()
        }
    }

    MouseArea { // between the signs: nothing for the taskbar behind to act on
        anchors.fill: parent
        onWheel: event => event.accepted = true
    }
    Row {
        id: row
        height: parent.height
        leftPadding: 4
        Cell {
            id: language
            readonly property var sign: keyboard.item
            visible: !!sign && root.signs.includes(sign) && !root.hidden(sign)
            height: row.height
            letters: sign?.letters ?? ""; tip: sign?.tip ?? ""
            onPicked: sign.click(language)
            onWheel: steps => sign.wheel(steps)
            onMenuAt: (x, y) => root.menu(sign, language, x, y)
        }
        Cell {
            id: arrow
            visible: !root.settings.showAllItems
            height: row.height
            icon: "lin09-tray-arrow"
            tip: "Show hidden icons"
            open: overflow.open
            onPicked: overflow.toggle(arrow)
            onMenuAt: (x, y) => Shell.menu(arrow, x, y, [{ text: "Customize notification icons", key: "trayicons" }], key => { if (key) Shell.command("lin09-controlpanel", [key]); })
        }
        Repeater {
            model: shown
            ProgramSign { height: row.height; source: shown }
        }
        Repeater {
            id: cells
            model: root.beside
            Cell {
                id: cell
                required property var modelData
                height: row.height
                icon: modelData.icon; tip: modelData.tip; detail: modelData.detail; busy: modelData.busy; open: modelData.open
                onPicked: modelData.click(cell)
                onMiddle: modelData.middle()
                onWheel: steps => modelData.wheel(steps)
                onMenuAt: (x, y) => root.menu(modelData, cell, x, y)
                Rectangle { // how far the tasks are
                    visible: cell.modelData === flag.item && flag.item.jobs > 0
                    anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 5 }
                    width: 18; height: 3
                    color: Qt.rgba(0, .1, .25, .6)
                    Rectangle { width: parent.width * (flag.item?.progress ?? 0) / 100; height: parent.height; color: "#59d44b" }
                }
                Rectangle { // new messages
                    visible: cell.modelData === flag.item && flag.item.missed > 0 && flag.item.jobs === 0
                    x: 15; y: Math.round(parent.height / 2) + 1
                    width: 8; height: 8; radius: 4
                    border.color: "#fff4d6"
                    gradient: Gradient {
                        GradientStop { position: 0; color: "#ffcf5a" }
                        GradientStop { position: 1; color: "#f08a00" }
                    }
                }
            }
        }
    }
    Overflow {
        id: overflow
        signs: root.behind
        programs: kept
        onUse: (sign, cell) => {
            // some signs have nothing but a menu; it stays with this window until something is chosen
            if (["lin09.bluetooth", "lin09.devices", "lin09.language"].includes(sign.key))
                return overflow.menuAt(cell, 0, 0, sign.entries(), key => { overflow.open = false; sign.choose(key); });
            sign.click(arrow); // its own window opens over the arrow
            overflow.open = false;
        }
        onMenuOf: (sign, cell, x, y) => root.menu(sign, cell, x, y)
    }

    Plasmoid.onActivated: overflow.toggle(arrow)
}
