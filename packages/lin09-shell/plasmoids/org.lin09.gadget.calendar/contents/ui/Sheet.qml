// SPDX-License-Identifier: GPL-2.0-or-later
// A page of the calendar with its shadow and the rings at the top
import QtQuick

Item {
    id: sheet
    property color light
    property color dark
    default property alias content: page.data
    readonly property real u: width / 146
    Repeater { // shadow
        model: 4
        Rectangle { required property int index; x: 4 - index; y: 12 - index; width: sheet.width - 8 + 2 * index; height: sheet.height - 16 + 2 * index; radius: 3 + index; color: "transparent"; border { width: 1; color: Qt.rgba(0, 0, .05, .3 - index * .07) } }
    }
    Rectangle { // the pages below
        anchors { fill: parent; leftMargin: 6; rightMargin: 4; topMargin: 12; bottomMargin: 3 } radius: 2
        color: "#f2efe9"; border { width: 1; color: "#a49c90" }
    }
    Rectangle {
        id: page
        anchors { fill: parent; leftMargin: 4; rightMargin: 6; topMargin: 10; bottomMargin: 5 } radius: 2
        gradient: Gradient { GradientStop { position: 0; color: sheet.light } GradientStop { position: 1; color: sheet.dark } }
        border { width: 1; color: Qt.darker(sheet.dark, 1.25) }
    }
    Row { // rings
        anchors.horizontalCenter: page.horizontalCenter
        y: 3; spacing: (page.width - 14 * 6) / 14
        Repeater {
            model: 14
            Item {
                width: 6; height: 14
                Rectangle { x: 0; y: 9; width: 5; height: 5; radius: 2.5; color: "#55000000" }
                Rectangle { x: 1; y: 0; width: 3; height: 12; radius: 1.5; gradient: Gradient { orientation: Gradient.Horizontal; GradientStop { position: 0; color: "#f4f6f8" } GradientStop { position: 1; color: "#6c747d" } } border { width: .5; color: "#4d545c" } }
            }
        }
    }
}
