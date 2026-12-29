// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import org.kde.desktop as Controls
import org.kde.kirigami as Kirigami
import org.kde.plasma.private.battery as Power
import org.kde.plasma.private.batterymonitor as Plans
import org.lin09.aero

Sign {
    id: root
    key: "lin09.power"
    name: "Power"
    present: battery.hasInternalBatteries || battery.hasCumulative
    readonly property int percent: battery.percent
    // KDE's module calls a dead battery that takes no charge full
    readonly property bool full: battery.state === Power.BatteryControlModel.FullyCharged && percent > 1
    readonly property bool charging: battery.state === Power.BatteryControlModel.Charging
    readonly property string time: {
        const minutes = Math.round(battery.smoothedRemainingMsec / 60000);
        if (minutes < 1 || full)
            return "";
        const h = Math.floor(minutes / 60), m = minutes % 60;
        return (h ? h + " hr " : "") + (m || !h ? m + " min " : "");
    }
    readonly property string status: full ? "Fully charged (" + percent + "%)"
        : charging ? (time ? percent + "% available (" + time + "until fully charged)" : percent + "% available (plugged in, charging)")
        : battery.pluggedIn ? percent + "% available (plugged in, not charging)"
        : time ? time + "(" + percent + "%) remaining" : percent + "% remaining"
    // a battery that has lost more than half of what it could hold
    readonly property bool worn: list.rows.some(b => b.feeds && b.health > 0 && b.health < 50)
    readonly property var devices: list.rows.filter(b => !b.feeds && b.there && b.percent >= 0)
    // the drawings go in steps of ten
    icon: worn ? "lin09-tray-battery-worn" + (battery.pluggedIn ? "-charging" : "")
        : "battery-" + String(Math.round(percent / 10) * 10).padStart(3, "0") + (battery.pluggedIn ? "-charging" : "")
    tip: status
    urgent: present && !battery.pluggedIn && percent <= 10
    open: flyout.open

    Power.BatteryControlModel { id: battery }
    Instantiator { // the rows as a list
        id: list
        property var rows: []
        function collect() { rows = Array.from({ length: count }, (_, i) => objectAt(i)).filter(Boolean); }
        model: battery
        delegate: QtObject {
            required property var model
            readonly property string name: model.PrettyName
            readonly property int percent: model.Percent
            readonly property int health: model.Capacity
            readonly property bool there: model.PluggedIn
            readonly property bool feeds: model.IsPowerSupply      // the computer runs on it
            onHealthChanged: Qt.callLater(list.collect)
            onThereChanged: Qt.callLater(list.collect)
        }
        onObjectAdded: Qt.callLater(collect)
        onObjectRemoved: Qt.callLater(collect)
    }
    Plans.PowerProfilesControl { id: plans }
    Plans.InhibitionControl { id: awake }

    readonly property var known: ({
        "balanced": "Balanced", "power-saver": "Power saver", "performance": "High performance"
    })
    function click(cell) { flyout.toggle(cell); }
    function entries() {
        return [{ text: "Adjust screen brightness", key: "power" }, { text: "Power Options", key: "power", bold: true }, { text: "Mobility Center", key: "mobility" }];
    }
    function choose(key) {
        if (key === "mobility")
            Shell.command("lin09-mobilitycenter");
        else
            Shell.command("lin09-controlpanel", [key]);
    }

    Flyout {
        id: flyout
        scope: "lin09-power"
        pageWidth: 256
        pageHeight: page.height
        links: [{ text: "Adjust screen brightness", go: () => Shell.command("lin09-controlpanel", ["power"]) },
            { text: "More power options", go: () => Shell.command("lin09-controlpanel", ["power"]) }]
        Column {
            id: page
            width: parent.width
            Item {
                width: parent.width; height: Math.max(52, text.height + 24)
                Kirigami.Icon { x: 18; y: 10; width: 32; height: 32; roundToIconSize: false; source: root.worn ? "lin09-battery-worn" : battery.pluggedIn ? "lin09-battery-plugged" : "lin09-battery"; fallback: "battery" }
                Text {
                    id: text
                    anchors { left: parent.left; leftMargin: 60; right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter }
                    text: root.status + (root.worn ? "\nConsider replacing your battery." : ""); wrapMode: Text.Wrap; font.pixelSize: 12; color: "black"
                }
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: "#dfdfdf" }
            }
            Item { width: 1; height: 8; visible: choices.visible }
            Column {
                id: choices
                x: 18; width: parent.width - 36
                visible: plans.isPowerProfileDaemonInstalled && plans.profiles.length > 0
                spacing: 2
                Text { text: "Select a power plan:"; font.pixelSize: 12; color: "#6d6d6d"; bottomPadding: 3 }
                Repeater {
                    model: ["balanced", "power-saver", "performance"].filter(p => plans.profiles.includes(p))
                    Controls.RadioButton {
                        required property string modelData
                        text: root.known[modelData]
                        checked: plans.activeProfile === modelData
                        onClicked: plans.setProfile(modelData)
                    }
                }
            }
            Item { width: 1; height: 8 }
            component Note: Item {
                id: note
                property alias text: what.text
                property alias icon: mark.source
                width: page.width; height: what.height + 14
                Kirigami.Icon { id: mark; x: 18; y: 2; width: 16; height: 16; source: "dialog-information" }
                Text { id: what; x: 42; y: 2; width: note.width - x - 14; wrapMode: Text.Wrap; font.pixelSize: 12; color: "#6d6d6d" }
            }
            Note { visible: root.worn; text: "There is a problem with your battery, so your computer might shut down suddenly." }
            Repeater { // programs that keep the computer awake
                model: awake.requestedInhibitions.filter(i => i.active)
                Note {
                    required property var modelData
                    text: (modelData.prettyName || modelData.appName || "A program") + " keeps the computer awake" + (modelData.reason ? ": " + modelData.reason : ".")
                }
            }
            Repeater { // a mouse, headphones ...
                model: root.devices
                Note {
                    required property var modelData
                    icon: "lin09-battery"
                    text: modelData.name + ": " + modelData.percent + "%"
                }
            }
        }
    }
}
