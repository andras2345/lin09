// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import org.kde.desktop as Controls
import org.kde.kirigami as Kirigami
import org.kde.kitemmodels as Models
import org.kde.networkmanager as NM
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.networkmanagement as Net
import org.lin09.aero

Sign {
    id: root
    key: "lin09.network"
    name: "Network"
    readonly property bool portal: status.connectivity === NM.NetworkManager.Portal
    readonly property bool online: status.connectivity === NM.NetworkManager.Full || status.connectivity === NM.NetworkManager.UnknownConnectivity
    readonly property string access: portal ? "Sign-in is needed" : online ? "Internet access" : "No Internet access"
    readonly property bool radio: devices.wirelessDeviceAvailable && radios.wirelessHwEnabled
    readonly property bool flying: Net.Configuration.airplaneModeEnabled && (devices.wirelessDeviceAvailable || devices.modemDeviceAvailable)

    icon: {
        if (flying)
            return "network-flightmode-on";
        // KDE's module shows no connection for a network that leads nowhere, such as that of a printer
        const kde = sign.connectionIcon;
        const name = kde && !(connected.number > 0 && /disconnected|available/.test(kde)) ? kde : connected.sign();
        if (busy)
            return name.includes("wired") ? "network-wired" : "network-wireless-acquiring";
        const secret = name.replace("-locked", "").replace("-symbolic", "");
        return connected.number > 0 && !online && !secret.endsWith("-limited") && !secret.includes("disconnected") ? secret + "-limited" : secret;
    }
    busy: sign.connecting
    tip: busy ? "Connecting..." : flying ? "Airplane mode is on" : connected.number > 0 ? connected.names().join(", ") : available.number > 0 ? "Not connected - Connections are available" : "Not connected - No connections are available"
    detail: !busy && connected.number > 0 ? access : ""
    open: flyout.open

    Net.NetworkStatus { id: status }
    Net.ConnectionIcon { id: sign; connectivity: status.connectivity }
    Net.EnabledConnections { id: radios }
    Net.AvailableDevices { id: devices }
    Net.Handler { id: handler }
    Net.NetworkModel { id: all }
    Net.AppletProxyModel { id: sorted; sourceModel: all }

    /// A model that sorts itself anew does not say that it has a different number of rows
    component Rows: Models.KSortFilterProxyModel {
        id: some
        property int number: 0
        property int changed: 0
        function recount() {
            number = rowCount();
            ++changed;
        }
        Component.onCompleted: recount()
        onRowsInserted: recount()
        onRowsRemoved: recount()
        onModelReset: recount()
        onLayoutChanged: recount()
        onDataChanged: recount()
    }
    Rows {
        id: connected
        sourceModel: sorted
        filterRoleName: "ConnectionState"
        filterRowCallback: (row, parent) => sourceModel.data(sourceModel.index(row, 0, parent), filterRole) === Net.Enums.Activated
        function column(name) {
            changed;
            const role = Models.KRoleNames.role(name);
            return Array.from({ length: number }, (_, i) => data(index(i, 0), role));
        }
        function names() { return connected.column("ItemUniqueName").map(root.nice); }
        /// KDE's module names no sign while it still looks for the access point
        function sign() {
            const type = connected.column("Type")[0];
            return type === undefined ? "network-wired-disconnected" : type === Net.Enums.Wireless ? "network-wireless-" + Math.ceil(connected.column("Signal")[0] / 20) * 20 : "network-wired-activated";
        }
    }
    Rows {
        id: available
        sourceModel: sorted
        filterRoleName: "Type"
        filterRowCallback: (row, parent) => sourceModel.data(sourceModel.index(row, 0, parent), filterRole) === Net.Enums.Wireless
    }
    Rows {
        id: others
        sourceModel: sorted
        filterRoleName: "Type"
        filterRowCallback: (row, parent) => [Net.Enums.Vpn, root.wireguard, Net.Enums.Adsl, Net.Enums.Pppoe, Net.Enums.Bluetooth, Net.Enums.Cdma, Net.Enums.Gsm]
            .includes(sourceModel.data(sourceModel.index(row, 0, parent), filterRole))
    }
    readonly property int wireguard: 19     // not in the list of KDE's module
    /// NetworkManager's own name for a cable says nothing
    function nice(text) {
        const n = /^Wired connection (\d+)$/.exec(text);
        return n ? (n[1] === "1" ? "Network" : "Network " + n[1]) : text;
    }

    function click(cell) { flyout.toggle(cell); }
    function middle() { if (devices.wirelessDeviceAvailable || devices.modemDeviceAvailable) fly(!flying); }
    function fly(on) {
        handler.enableAirplaneMode(on);
        Net.Configuration.airplaneModeEnabled = on;
    }
    function entries() {
        const list = [{ text: "Troubleshoot problems", key: "troubleshoot" }, { text: "Open Network and Sharing Center", key: "network", bold: true }];
        if (portal)
            list.push({ text: "Open the sign-in page", key: "portal" });
        if (devices.wirelessDeviceAvailable || devices.modemDeviceAvailable)
            list.push(null);
        if (radio && !flying)
            list.push({ text: "Wi-Fi", key: "wifi", checked: radios.wirelessEnabled });
        if (devices.modemDeviceAvailable && radios.wwanHwEnabled && !flying)
            list.push({ text: "Mobile broadband", key: "mobile", checked: radios.wwanEnabled });
        if (devices.wirelessDeviceAvailable || devices.modemDeviceAvailable)
            list.push({ text: "Airplane mode", key: "plane", checked: flying });
        if (handler.hotspotSupported && !flying)
            list.push({ text: "Share this connection over Wi-Fi", key: "hotspot", checked: handler.hotspotActive });
        return list;
    }
    function choose(key) {
        switch (key) {
        case "portal": Qt.openUrlExternally(status.networkCheckUrl); break;
        case "wifi": handler.enableWireless(!radios.wirelessEnabled); break;
        case "mobile": handler.enableWwan(!radios.wwanEnabled); break;
        case "plane": fly(!flying); break;
        case "hotspot": handler.hotspotActive ? handler.stopHotspot() : handler.createHotspot(); break;
        case "troubleshoot": Shell.command("lin09-troubleshoot", ["internet"]); break;
        default: Shell.command("lin09-controlpanel", [key]);
        }
    }

    // ---- connecting
    KeyWindow {
        id: keyWindow
        property var target
        onTyped: key => root.connectNew(target, key)
    }
    function start(row, automatic) {
        const m = row.model;
        if (m.ConnectionState !== Net.Enums.Deactivated)
            return handler.deactivateConnection(m.ConnectionPath, m.DevicePath);
        if (m.Uuid) {
            if (automatic !== row.automatic)
                Shell.command("nmcli", ["connection", "modify", "uuid", m.Uuid, "connection.autoconnect", automatic ? "yes" : "no"]);
            return handler.activateConnection(m.ConnectionPath, m.DevicePath, m.SpecificPath);
        }
        const target = { name: m.ItemUniqueName, device: m.DevicePath, point: m.SpecificPath, automatic: automatic };
        const simple = [Net.Enums.StaticWep, Net.Enums.WpaPsk, Net.Enums.Wpa2Psk, Net.Enums.SAE].includes(m.SecurityType);
        if (m.Type !== Net.Enums.Wireless || !simple)
            return connectNew(target, "");      // open, or a kind whose settings NetworkManager asks for
        flyout.open = false;
        keyWindow.target = target;
        keyWindow.network = m.ItemUniqueName;
        keyWindow.wep = m.SecurityType === Net.Enums.StaticWep;
        keyWindow.show();
    }
    function connectNew(target, key) {
        if (key)
            handler.addAndActivateConnection(target.device, target.point, key);
        else
            handler.addAndActivateConnection(target.device, target.point);
        if (!target.automatic) {
            byHand.network = target.name;
            byHand.restart();
        }
    }
    Timer { // a new network is always one that connects by itself; the box was cleared for this one
        id: byHand
        property string network
        interval: 4000
        onTriggered: Shell.command("nmcli", ["connection", "modify", "id", network, "connection.autoconnect", "no"])
    }

    Flyout {
        id: flyout
        scope: "lin09-network"
        pageWidth: 276
        pageHeight: head.height + (lists.visible ? lists.height : 0)
        links: [{ text: "Open Network and Sharing Center", go: () => Shell.command("lin09-controlpanel", ["network"]) }]
        property string picked: ""
        onOpenChanged: {
            picked = "";
            if (open && radios.wirelessEnabled)
                handler.requestScan();
        }

        Column {
            id: head
            width: parent.width
            topPadding: 14
            Item {
                width: parent.width; height: 24
                Text { x: 18; text: connected.number > 0 ? "Currently connected to:" : ""; font.pixelSize: 12; color: "black" }
                Kirigami.Icon {
                    id: again
                    anchors { right: parent.right; rightMargin: 16 }
                    y: -2; width: 16; height: 16
                    visible: root.radio && radios.wirelessEnabled
                    source: "lin09-look-again"; fallback: "view-refresh"
                    RotationAnimator on rotation { running: handler.scanning; from: 0; to: 360; duration: 900; loops: Animation.Infinite; onStopped: again.rotation = 0 }
                    MouseArea { anchors { fill: parent; margins: -5 } Accessible.role: Accessible.Button; Accessible.name: "Look for networks"; onClicked: handler.requestScan() }
                }
            }
            Repeater {
                model: connected
                Item {
                    id: now
                    required property var model
                    property string place: "public"
                    readonly property bool tunnel: model.Type === Net.Enums.Vpn || model.Type === root.wireguard
                    width: head.width; height: 46
                    Component.onCompleted: Shell.networkSettings(model.ConnectionPath, s => place = s.place)
                    Kirigami.Icon { x: 17; y: 2; width: 32; height: 32; roundToIconSize: false; source: now.tunnel ? "lin09-vpn" : "lin09-network-" + now.place; fallback: "network-vpn" }
                    Column {
                        x: 57; y: 2; width: parent.width - x - 14
                        Text { width: parent.width; text: root.nice(now.model.ItemUniqueName); elide: Text.ElideRight; font { pixelSize: 12; bold: true } color: "black" }
                        Text { text: now.tunnel ? "Connected" : root.access; font.pixelSize: 12; color: "black" }
                    }
                }
            }
            Item { // nothing is connected
                visible: connected.number === 0
                width: parent.width; height: 46
                Kirigami.Icon { x: 17; y: 2; width: 32; height: 32; roundToIconSize: false; source: root.flying ? "network-flightmode-on" : "lin09-network"; fallback: "network-workgroup" }
                Column {
                    x: 57; y: 2; width: parent.width - x - 14
                    Text { text: root.busy ? "Connecting..." : "Not connected"; font { pixelSize: 12; bold: true } color: "black" }
                    Text {
                        width: parent.width; wrapMode: Text.Wrap; font.pixelSize: 12; color: "black"
                        text: root.flying ? "Airplane mode is on" : devices.wirelessDeviceAvailable && !radios.wirelessEnabled ? "Wi-Fi is turned off"
                            : available.number + others.number > 0 ? "Connections are available" : devices.wiredDeviceAvailable ? "No cable is plugged in" : "No network adapter was found"
                    }
                }
            }
            Item { visible: portal; width: parent.width; height: 26; Link { x: 57; text: "Open the sign-in page"; onPicked: { flyout.open = false; root.choose("portal"); } } }
            Item {
                visible: root.flying || radio && !radios.wirelessEnabled
                width: parent.width; height: 34
                Controls.Button { x: 57; text: root.flying ? "Turn off airplane mode" : "Turn on Wi-Fi"; onClicked: root.flying ? root.fly(false) : handler.enableWireless(true) }
            }
        }

        Flickable {
            id: lists
            visible: available.number + others.number > 0
            y: head.height
            width: parent.width
            height: Math.min(rows.height, 318)
            contentHeight: rows.height
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            readonly property bool long_: rows.height > height
            Controls.ScrollBar.vertical: Controls.ScrollBar { visible: lists.long_; policy: Controls.ScrollBar.AlwaysOn }
            Column {
                id: rows
                width: lists.width - (lists.long_ ? 18 : 0)
                bottomPadding: 8
                Rectangle { width: parent.width; height: 1; color: "#dfdfdf" }
                Section { title: "Dial-up and VPN"; list: others }
                Section { title: "Wireless Network Connection"; list: available }
            }
        }
        component Section: Column {
            id: section
            property string title
            property var list
            property bool shut: false
            visible: list.number > 0
            width: parent.width
            Item {
                width: parent.width; height: 34
                Text { x: 18; anchors.verticalCenter: parent.verticalCenter; text: section.title; color: "#6d6d6d"; font.pixelSize: 12 }
                Text { anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter } text: section.shut ? "⌄" : "⌃"; color: "#1c3f91"; font { pixelSize: 16; bold: true } }
                MouseArea { anchors.fill: parent; Accessible.role: Accessible.Button; Accessible.name: section.title; onClicked: section.shut = !section.shut }
            }
            Repeater {
                model: section.shut ? null : section.list
                delegate: NetworkRow {}
            }
        }
        component NetworkRow: Item {
            id: row
            required property var model
            property bool automatic: true
            readonly property string mark: model.Uuid || model.SpecificPath || model.ItemUniqueName
            readonly property bool chosen: flyout.picked === mark
            readonly property bool wireless: model.Type === Net.Enums.Wireless
            // KDE's module calls an open network unknown until it is connected for the first time
            readonly property bool open_: wireless && [Net.Enums.NoneSecurity, Net.Enums.UnknownSecurity].includes(model.SecurityType)
            readonly property bool working: model.ConnectionState === Net.Enums.Activating || model.ConnectionState === Net.Enums.Deactivating
            readonly property bool active_: model.ConnectionState === Net.Enums.Activated
            width: parent.width
            height: chosen ? 68 : 30
            Behavior on height { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
            clip: true
            Accessible.role: Accessible.ListItem
            Accessible.name: model.ItemUniqueName + (active_ ? ", connected" : "") + (wireless ? ", " + strength : "")
            readonly property string strength: ["Very weak", "Poor", "Fair", "Good", "Excellent"][Math.max(0, Math.min(4, Math.ceil(model.Signal / 20) - 1))]

            Rectangle {
                anchors { fill: parent; leftMargin: 6; rightMargin: 6; topMargin: 1; bottomMargin: 1 }
                radius: 3
                visible: row.chosen || area.containsMouse
                border.color: row.chosen ? "#7da2ce" : "#b8d6fb"
                gradient: Gradient {
                    GradientStop { position: 0; color: row.chosen ? "#ebf4fd" : "#fafcfe" }
                    GradientStop { position: 1; color: row.chosen ? "#d7e9fc" : "#ebf3fd" }
                }
            }
            PlasmaCore.ToolTipArea {
                anchors.fill: parent
                active: row.wireless && !row.chosen
                mainText: row.model.ItemUniqueName
                subText: "Signal strength: " + row.strength + "\nSecurity type: " + (row.open_ ? "Unsecured" : row.model.SecurityTypeString)
                MouseArea {
                    id: area
                    anchors.fill: parent
                    hoverEnabled: true
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onClicked: event => {
                        if (event.button === Qt.RightButton)
                            return row.menu(event.x, event.y);
                        if (!row.chosen && row.model.ConnectionPath)
                            Shell.networkSettings(row.model.ConnectionPath, s => row.automatic = s.automatic);
                        flyout.picked = row.chosen ? "" : row.mark;
                    }
                    onDoubleClicked: root.start(row, row.automatic)
                }
            }
            function menu(x, y) {
                const m = row.model, known = !!m.Uuid;
                flyout.menuAt(row, x, y, [{ text: row.active_ || row.working ? "Disconnect" : "Connect", key: "go", bold: true }, null,
                    { text: "Status", key: "status", enabled: row.active_ }, { text: "Properties", key: "properties", enabled: known }, { text: "Remove network", key: "remove", enabled: known }], key => {
                    if (key === "go")
                        root.start(row, row.automatic);
                    else if (key === "remove")
                        Shell.command("nmcli", ["connection", "delete", "uuid", m.Uuid]);
                    else {
                        flyout.open = false;
                        Shell.command("lin09-controlpanel", [key === "status" ? "network" : "connections?" + m.Uuid]);
                    }
                });
            }
            Text {
                x: 18; y: 8
                width: state.x - x - 8
                text: root.nice(row.model.ItemUniqueName); elide: Text.ElideRight
                color: area.containsMouse ? "#3399ff" : "#0066cc"; font.pixelSize: 12
            }
            Text {
                id: state
                x: (row.wireless ? bars.x - 8 : parent.width - 18) - width; y: 8
                text: row.active_ ? "Connected" : row.working ? "Connecting" : ""
                font { pixelSize: 12; bold: row.active_ } color: "black"
            }
            Ring { visible: row.working; x: state.x - 22; y: 7; width: 16 }
            SignalBars { id: bars; visible: row.wireless; anchors { right: parent.right; rightMargin: 16 } y: 5; signal: row.model.Signal }
            Kirigami.Icon { visible: row.open_; x: bars.x - 4; y: 2; width: 14; height: 14; roundToIconSize: false; source: "security-medium" }
            Controls.CheckBox {
                id: box
                x: 16; y: 36
                visible: row.chosen && !row.active_ && !row.working
                text: "Connect automatically"
                checked: row.automatic
            }
            Controls.Button {
                visible: row.chosen
                anchors { right: parent.right; rightMargin: 14 }
                y: 34
                text: row.active_ ? "Disconnect" : row.working ? "Cancel" : "Connect"
                onClicked: root.start(row, box.checked)
            }
        }
    }
}
