// SPDX-License-Identifier: GPL-2.0-or-later
// A glass button with a word: "OK", "Switch User".
import QtQuick
import QtQuick.Effects

Item {
    id: button
    property alias text: words.text
    signal clicked()
    implicitWidth: Math.max(96, words.implicitWidth + 28); implicitHeight: 28
    activeFocusOnTab: true
    Keys.onReturnPressed: clicked()
    Keys.onEnterPressed: clicked()
    Keys.onSpacePressed: clicked()
    Accessible.role: Accessible.Button
    Accessible.name: text
    Accessible.onPressAction: clicked()

    RectangularShadow {
        anchors.fill: body
        radius: body.radius; blur: 14; spread: 1
        color: Qt.rgba(.6, .9, 1, .9)
        opacity: area.containsMouse || button.activeFocus ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 140 } }
    }
    Rectangle {
        id: body
        anchors.fill: parent
        radius: 4
        border.color: Qt.rgba(0, .08, .24, .85)
        gradient: Gradient {
            GradientStop { position: 0; color: "#8fb6e2" }
            GradientStop { position: .48; color: area.pressed ? "#2c62a6" : "#4a80c4" }
            GradientStop { position: .52; color: area.pressed ? "#0f3a78" : "#1d5098" }
            GradientStop { position: 1; color: "#4a9ad8" }
        }
    }
    Rectangle { anchors { fill: parent; margins: 1 } radius: 3; color: "transparent"; border.color: Qt.rgba(1, 1, 1, .5) }
    SignInText { id: words; anchors.centerIn: parent }
    MouseArea { id: area; anchors.fill: parent; hoverEnabled: true; onClicked: button.clicked() }
}
