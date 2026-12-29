// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

Text {
    id: link
    signal picked()
    color: area.containsMouse ? "#3399ff" : "#0066cc"
    font { pixelSize: 12; underline: area.containsMouse || activeFocus }
    activeFocusOnTab: true
    Keys.onReturnPressed: picked()
    Keys.onSpacePressed: picked()
    Accessible.role: Accessible.Link
    Accessible.name: text
    Accessible.onPressAction: picked()
    MouseArea { id: area; anchors { fill: parent; margins: -4 } hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: link.picked() }
}
