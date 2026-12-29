// SPDX-License-Identifier: GPL-2.0-or-later
// A flat entry on glass that gets a light frame under the pointer, as at the right side of the Start menu.
import QtQuick

Item {
    id: button
    property alias text: label.text
    property color color: "white"
    property bool pressed: area.pressed
    property bool hovered: area.containsMouse
    property bool highlighted: false
    property int fontSize: 13
    property int align: Text.AlignLeft
    property int padding: 9
    signal clicked()
    implicitWidth: label.implicitWidth + 2 * padding
    implicitHeight: 32
    activeFocusOnTab: true
    Keys.onReturnPressed: clicked()
    Keys.onSpacePressed: clicked()
    Accessible.role: Accessible.Button
    Accessible.name: text

    Rectangle {
        anchors.fill: parent
        radius: 3
        opacity: area.containsMouse || button.highlighted || button.activeFocus ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 130 } }
        border.color: Qt.rgba(1, 1, 1, .58)
        gradient: Gradient {
            GradientStop { position: 0; color: Qt.rgba(1, 1, 1, area.pressed ? .18 : .36) }
            GradientStop { position: .49; color: Qt.rgba(1, 1, 1, .13) }
            GradientStop { position: .51; color: Qt.rgba(0, .05, .15, .12) }
            GradientStop { position: 1; color: Qt.rgba(1, 1, 1, .15) }
        }
    }
    Text {
        id: label
        anchors { fill: parent; leftMargin: button.padding; rightMargin: button.padding }
        verticalAlignment: Text.AlignVCenter
        horizontalAlignment: button.align
        elide: Text.ElideRight
        color: button.color
        font.pixelSize: button.fontSize
        style: Text.Raised; styleColor: Qt.rgba(0, .05, .12, .55)
    }
    MouseArea { id: area; anchors.fill: parent; hoverEnabled: true; onClicked: button.clicked() }
}
