// SPDX-License-Identifier: GPL-2.0-or-later
// The strip at the end of the taskbar: pointing at it looks through all windows, a click goes to the desktop.
import QtQuick
import QtQuick.Layouts
import org.kde.kwindowsystem
import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import org.lin09.aero

PlasmoidItem {
    id: root
    preferredRepresentation: fullRepresentation
    Plasmoid.constraintHints: Plasmoid.CanFillArea
    Plasmoid.backgroundHints: PlasmaCore.Types.NoBackground
    Layout.fillHeight: true
    Layout.minimumWidth: 15; Layout.preferredWidth: 15; Layout.maximumWidth: 15
    toolTipMainText: "Show desktop"
    property bool peeking: false

    Rectangle {
        anchors { fill: parent; topMargin: 2 }
        gradient: Gradient {
            GradientStop { position: 0; color: Qt.rgba(1, 1, 1, area.containsMouse ? .78 : .30) }
            GradientStop { position: .48; color: Qt.rgba(1, 1, 1, area.containsMouse ? .48 : .12) }
            GradientStop { position: .52; color: Qt.rgba(1, 1, 1, area.containsMouse ? .32 : .05) }
            GradientStop { position: 1; color: Qt.rgba(1, 1, 1, area.containsMouse ? .6 : .18) }
        }
        Rectangle { width: 1; height: parent.height; color: Qt.rgba(.02, .09, .2, .7) }
        Rectangle { x: 1; width: 1; height: parent.height; color: Qt.rgba(1, 1, 1, .5) }
    }
    Plasmoid.contextualActions: [
        PlasmaCore.Action { text: "Show desktop"; onTriggered: KWindowSystem.showingDesktop = !KWindowSystem.showingDesktop },
        PlasmaCore.Action { text: "Peek at desktop"; checkable: true; checked: Plasmoid.configuration.peek; onTriggered: Plasmoid.configuration.peek = checked }
    ]
    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        onEntered: if (Plasmoid.configuration.peek) wait.restart()
        onExited: { wait.stop(); if (root.peeking) { root.peeking = false; Shell.peekDesktop(false); } }
        onClicked: {
            wait.stop();
            if (root.peeking) { root.peeking = false; Shell.peekDesktop(false); }
            KWindowSystem.showingDesktop = !KWindowSystem.showingDesktop;
        }
        Timer { id: wait; interval: 550; onTriggered: if (!KWindowSystem.showingDesktop) { root.peeking = true; Shell.peekDesktop(true); } }
    }
}
