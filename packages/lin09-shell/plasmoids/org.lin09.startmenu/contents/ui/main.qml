// SPDX-License-Identifier: GPL-2.0-or-later
// The round Start button and its menu.
import QtQuick
import QtQuick.Layouts
import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import org.kde.kirigami as Kirigami
import org.lin09.aero

PlasmoidItem {
    id: root
    preferredRepresentation: fullRepresentation
    Plasmoid.constraintHints: Plasmoid.CanFillArea
    Plasmoid.backgroundHints: PlasmaCore.Types.NoBackground
    Layout.fillHeight: true
    Layout.minimumWidth: 54; Layout.preferredWidth: 54; Layout.maximumWidth: 54
    toolTipMainText: "Start"

    function toggle() {
        if (menu.open || menu.justClosed) { menu.open = false; return; }
        const s = Plasmoid.containment.screenGeometry;
        menu.maxHeight = s.height - root.Window.height - 40;
        menu.left = 0;
        menu.bottom = root.Window.height - 1;
        menu.open = true;
    }
    Plasmoid.onActivated: toggle() // the Windows key

    Orb {
        id: orb
        anchors.centerIn: parent
        size: Math.min(root.height - 1, 39)
        lit: area.containsMouse || menu.open
        down: area.pressed
    }
    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton
        onPressed: root.toggle()
        Accessible.role: Accessible.Button
        Accessible.name: "Start"
    }
    StartMenu { id: menu; applet: root }

    Plasmoid.contextualActions: [
        PlasmaCore.Action { text: "Properties"; icon.name: "configure"; onTriggered: Shell.launch("org.lin09.controlpanel.desktop", ["taskbar"]) },
        PlasmaCore.Action { text: "Open Explorer"; icon.name: "system-file-manager"; onTriggered: Shell.launch("org.lin09.explorer.desktop") }
    ]
}
