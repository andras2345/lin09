// SPDX-License-Identifier: GPL-2.0-or-later
// How strong a wireless network is: five green bars
import QtQuick

Item {
    id: bars
    property int signal: 100
    implicitWidth: 23; implicitHeight: 20
    Repeater {
        model: 5
        Rectangle {
            required property int index
            readonly property bool lit: bars.signal > index * 20 + (index ? 5 : 0)
            x: index * 5; width: 4
            height: 4 + index * 4
            y: bars.height - height
            border.color: lit ? "#2f7d46" : "#a9aeb2"
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: lit ? "#7cc98d" : "#e9ebec" }
                GradientStop { position: .45; color: lit ? "#3f9f5a" : "#d3d6d9" }
                GradientStop { position: 1; color: lit ? "#2b8546" : "#bfc4c8" }
            }
        }
    }
}
