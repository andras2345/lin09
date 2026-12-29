// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import org.kde.bluezqt as BluezQt
import org.lin09.aero

Sign {
    id: root
    readonly property var manager: BluezQt.Manager
    readonly property var adapter: manager.usableAdapter ?? manager.adapters[0] ?? null
    readonly property var paired: manager.devices.filter(d => d.paired)
    readonly property bool on: manager.bluetoothOperational
    key: "lin09.bluetooth"
    name: "Bluetooth Devices"
    present: manager.adapters.length > 0
    icon: "lin09-tray-bluetooth"
    tip: "Bluetooth Devices"
    detail: on ? paired.filter(d => d.connected).map(d => d.name).join("\n") : "Turned off"

    function click(cell) { Shell.menu(cell, 0, 0, entries(), choose); }
    function entries() {
        if (!on)
            return [{ text: "Turn on Bluetooth", key: "power", bold: true }, null, { text: "Open Settings", key: "kcm_bluetooth" }];
        const list = [{ text: "Add a Device", key: "add" }, { text: "Allow a Device to Connect", key: "visible", checked: !!adapter?.discoverable }, { text: "Show Bluetooth Devices", key: "devices", bold: true }];
        if (paired.length > 0)
            list.push(null, ...paired.map(d => ({ text: d.name, key: "device" + d.address, checked: d.connected })));
        list.push(null, { text: "Send a File", key: "send", enabled: paired.length > 0 }, null, { text: "Open Settings", key: "kcm_bluetooth" }, { text: "Turn off Bluetooth", key: "power" });
        return list;
    }
    function choose(key) {
        if (key === "power") {
            const to = !on;
            manager.bluetoothBlocked = !to;
            manager.adapters.forEach(a => a.powered = to);
        } else if (key === "add")
            Shell.command("bluedevil-wizard");
        else if (key === "visible")
            adapter.discoverable = !adapter.discoverable;
        else if (key === "send")
            Shell.command("bluedevil-sendfile");
        else if (key.startsWith("device") && key !== "devices") {
            const d = paired.find(d => "device" + d.address === key);
            d.connected ? d.disconnectFromDevice() : d.connectToDevice();
        } else if (key)
            Shell.command("lin09-controlpanel", [key]);
    }
}
