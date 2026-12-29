// SPDX-License-Identifier: GPL-2.0-or-later
// CPU Meter gadget: a large dial for the processor and a small one for the memory
import QtQuick
import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import org.lin09.aero

PlasmoidItem {
    id: root
    Plasmoid.backgroundHints: PlasmaCore.Types.NoBackground
    preferredRepresentation: fullRepresentation
    toolTipMainText: "CPU: " + Math.round(load.cpu) + "%"
    toolTipSubText: "Memory: " + Math.round(load.memory) + "%"
    SystemLoad { id: load; running: root.visible }

    fullRepresentation: Item {
        id: box
        implicitWidth: 146; implicitHeight: 118
        readonly property real u: Math.min(width / 146, height / 118)
        Dial { x: 74 * box.u; y: 2 * box.u; width: 70 * box.u; height: width; value: load.memory; sign: "memory" }
        Dial { x: 2 * box.u; y: 20 * box.u; width: 95 * box.u; height: width; value: load.cpu; sign: "cpu" }
        TapHandler { onDoubleTapped: Shell.command("lin09-taskmanager", ["--performance"]) }
    }
}
