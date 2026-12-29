// SPDX-License-Identifier: GPL-2.0-or-later
// A small glass button for the corners of the screen, blue or red.
import QtQuick
import QtQuick.Effects

Item {
    id: button
    property url picture
    property string text              // instead of a picture
    property string name              // for the tooltip and for screen readers
    property bool red: false
    property bool down: area.pressed
    property bool tipAbove: true
    signal clicked()
    implicitWidth: Math.max(38, words.implicitWidth + 18); implicitHeight: 28
    activeFocusOnTab: true
    Keys.onReturnPressed: clicked()
    Keys.onEnterPressed: clicked()
    Keys.onSpacePressed: clicked()
    Accessible.role: Accessible.Button
    Accessible.name: name
    Accessible.onPressAction: clicked()

    RectangularShadow {
        anchors.fill: body
        radius: body.radius; blur: 14; spread: 1
        color: button.red ? Qt.rgba(1, .66, .5, .95) : Qt.rgba(.6, .9, 1, .95)
        opacity: area.containsMouse || button.activeFocus ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 140 } }
    }
    Rectangle {
        id: body
        anchors.fill: parent
        radius: 4
        border.color: button.red ? "#450e06" : "#0c2a52"
        gradient: Gradient {
            GradientStop { position: 0; color: button.red ? "#eeb3a6" : "#a9cdf0" }
            GradientStop { position: .48; color: button.red ? (button.down ? "#a8351f" : "#cf5a42") : (button.down ? "#2a62a4" : "#4c88c8") }
            GradientStop { position: .52; color: button.red ? (button.down ? "#7d1807" : "#ad2a12") : (button.down ? "#0c3d78" : "#1c5a9e") }
            GradientStop { position: 1; color: button.red ? "#e27a55" : "#5fb4e8" }
        }
    }
    Rectangle { anchors { fill: parent; margins: 1 } radius: 3; color: "transparent"; border.color: Qt.rgba(1, 1, 1, .45) }
    Image {
        anchors.centerIn: parent
        width: 18; height: 18
        source: button.picture
        sourceSize: Qt.size(72, 72)
        mipmap: true
    }
    SignInText { id: words; anchors.centerIn: parent; text: button.text; font { pixelSize: 12; weight: Font.DemiBold } }
    MouseArea { id: area; anchors.fill: parent; hoverEnabled: true; onClicked: button.clicked() }

    Rectangle {
        id: tipBox
        visible: opacity > 0
        opacity: area.containsMouse && tipTime.done && !button.down ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 120 } }
        y: button.tipAbove ? -height - 7 : button.height + 7
        width: tip.implicitWidth + 14; height: tip.implicitHeight + 8
        radius: 3
        border.color: "#767676"
        gradient: Gradient {
            GradientStop { position: 0; color: "white" }
            GradientStop { position: 1; color: "#e4e5f0" }
        }
        Text { id: tip; anchors.centerIn: parent; text: button.name; textFormat: Text.PlainText; color: "#4c4c4c"; font.pixelSize: 12 }
    }
    Timer {
        id: tipTime
        property bool done: false
        interval: 500
        running: area.containsMouse && !done
        onTriggered: {
            // in the middle of the button, but always inside the screen
            const left = button.mapFromItem(null, 4, 0).x, right = button.mapFromItem(null, button.Window.width - 4, 0).x - tipBox.width;
            tipBox.x = Math.max(left, Math.min(right, button.width / 2 - tipBox.width / 2));
            done = true;
        }
    }
    Connections { target: area; function onContainsMouseChanged() { if (!area.containsMouse) tipTime.done = false; } }
}
