// SPDX-License-Identifier: GPL-2.0-or-later
// The white field in a gadget's options that shows one of several looks, with "1 of 8" and two arrows below
import QtQuick

Rectangle {
    id: preview
    property int count: 1
    property int current: 0
    default property alias content: field.data
    implicitWidth: 260; implicitHeight: 204
    color: palette.base
    border.color: palette.mid

    component Arrow: Item {
        id: arrow
        property bool back: false
        signal clicked()
        width: 22; height: 22
        activeFocusOnTab: true
        Accessible.role: Accessible.Button
        Accessible.name: back ? "Previous" : "Next"
        Keys.onSpacePressed: clicked()
        Rectangle {
            anchors.fill: parent; radius: 11
            border.color: area.containsMouse || arrow.activeFocus ? "#3c7fb1" : "#8a9099"
            gradient: Gradient {
                GradientStop { position: 0; color: area.containsMouse ? "#f2fbff" : "#ffffff" }
                GradientStop { position: 1; color: area.pressed ? "#8fcdec" : area.containsMouse ? "#bfe6f9" : "#cfd4da" }
            }
            Canvas {
                anchors.fill: parent
                onPaint: { const c = getContext("2d"), s = arrow.back ? -1 : 1; c.fillStyle = "#1f2a38"; c.moveTo(11 - 3 * s, 6); c.lineTo(11 + 4 * s, 11); c.lineTo(11 - 3 * s, 16); c.fill(); }
            }
        }
        MouseArea { id: area; anchors.fill: parent; hoverEnabled: true; onClicked: { arrow.forceActiveFocus(); arrow.clicked(); } }
    }

    Item { id: field; anchors { left: parent.left; right: parent.right; top: parent.top; bottom: bar.top } clip: true }
    Rectangle {
        id: bar
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 1 }
        height: 34
        color: preview.palette.window
        Rectangle { width: parent.width; height: 1; color: preview.palette.mid; opacity: .5 }
        Row {
            anchors.centerIn: parent
            spacing: 14
            Arrow { back: true; onClicked: preview.current = (preview.current + preview.count - 1) % preview.count }
            Text { anchors.verticalCenter: parent.verticalCenter; width: 52; horizontalAlignment: Text.AlignHCenter; text: (preview.current + 1) + " of " + preview.count; color: preview.palette.windowText; font.pixelSize: 13 }
            Arrow { onClicked: preview.current = (preview.current + 1) % preview.count }
        }
    }
    WheelHandler { onWheel: e => preview.current = (preview.current + preview.count + (e.angleDelta.y > 0 ? -1 : 1)) % preview.count }
}
