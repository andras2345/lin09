// SPDX-License-Identifier: GPL-2.0-or-later
// The round glass button beside the password.
import QtQuick
import QtQuick.Effects

Item {
    id: button
    signal clicked()
    implicitWidth: 27; implicitHeight: 27
    activeFocusOnTab: true
    opacity: enabled ? 1 : .5
    Keys.onReturnPressed: clicked()
    Keys.onEnterPressed: clicked()
    Keys.onSpacePressed: clicked()
    Accessible.role: Accessible.Button
    Accessible.name: "Sign in"
    Accessible.onPressAction: clicked()

    RectangularShadow {
        anchors.fill: rim
        radius: width / 2; blur: 12; spread: 2
        color: Qt.rgba(.7, .93, 1, .9)
        opacity: area.containsMouse || button.activeFocus ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 140 } }
    }
    Rectangle {
        id: rim
        anchors.fill: parent
        radius: width / 2
        border.color: Qt.rgba(0, .1, .3, .7)
        gradient: Gradient {
            GradientStop { position: 0; color: "#eef7ff" }
            GradientStop { position: .5; color: "#a9cdf0" }
            GradientStop { position: 1; color: "#dff0ff" }
        }
    }
    Rectangle {
        anchors { fill: parent; margins: 2.5 }
        radius: width / 2
        border.color: Qt.rgba(0, .12, .35, .55)
        gradient: Gradient {
            GradientStop { position: 0; color: area.pressed ? "#4f8fce" : "#8cc3f5" }
            GradientStop { position: .48; color: area.pressed ? "#1c5ca6" : "#3f8bd8" }
            GradientStop { position: .52; color: area.pressed ? "#0b4488" : "#1864b8" }
            GradientStop { position: 1; color: area.pressed ? "#3b8fdc" : "#4db3f5" }
        }
    }
    Image {
        anchors { fill: parent; margins: 5.5 }
        source: "arrow.svg"
        sourceSize: Qt.size(64, 64)
        mipmap: true
        mirror: Application.layoutDirection === Qt.RightToLeft
    }
    MouseArea { id: area; anchors.fill: parent; hoverEnabled: true; onClicked: button.clicked() }
}
