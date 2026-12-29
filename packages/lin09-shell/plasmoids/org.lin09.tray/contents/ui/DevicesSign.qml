// SPDX-License-Identifier: GPL-2.0-or-later
// Safely Remove Hardware and Eject Media
import QtQuick
import org.lin09.aero

Sign {
    key: "lin09.devices"
    name: "Safely Remove Hardware"
    present: drives.list.length > 0
    icon: "lin09-tray-remove"
    tip: "Safely Remove Hardware and Eject Media"

    RemovableDrives { id: drives }
    function click(cell) { Shell.menu(cell, 0, 0, entries(), choose); }
    function entries() {
        const list = [{ text: "Open Devices and Printers", key: "devices" }, null];
        for (const drive of drives.list) {
            list.push({ text: "Eject " + drive.name, key: "eject" + drive.id, icon: drive.icon, bold: true });
            drive.volumes.forEach(v => list.push({ text: "-   " + v, key: "", enabled: false }));
        }
        return list;
    }
    function choose(key) {
        if (key.startsWith("eject"))
            drives.eject(key.slice(5));
        else if (key)
            Shell.command("lin09-controlpanel", [key]);
    }
}
