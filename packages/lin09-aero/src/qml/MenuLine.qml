// SPDX-License-Identifier: GPL-2.0-or-later
// A line between groups, fading out at the ends
import QtQuick
Item {
    property bool dark: false
    implicitHeight: 2
    Rectangle {
        width: parent.width; height: 1
        gradient: Gradient { orientation: Gradient.Horizontal
            GradientStop { position: 0; color: "transparent" }
            GradientStop { position: .2; color: dark ? Qt.rgba(0, .06, .16, .5) : Qt.rgba(.35, .5, .7, .45) }
            GradientStop { position: .8; color: dark ? Qt.rgba(0, .06, .16, .5) : Qt.rgba(.35, .5, .7, .45) }
            GradientStop { position: 1; color: "transparent" } }
    }
    Rectangle {
        y: 1; width: parent.width; height: 1
        gradient: Gradient { orientation: Gradient.Horizontal
            GradientStop { position: 0; color: "transparent" }
            GradientStop { position: .2; color: Qt.rgba(1, 1, 1, dark ? .35 : .9) }
            GradientStop { position: .8; color: Qt.rgba(1, 1, 1, dark ? .35 : .9) }
            GradientStop { position: 1; color: "transparent" } }
    }
}
