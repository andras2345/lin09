// SPDX-License-Identifier: GPL-2.0-or-later
// The small bar at the right side of a gadget: close, options, and a grip to move it.
import QtQuick

Item {
    id: tools
    property bool shown: false
    property bool options: true
    property bool sizes: false  // the gadget has two of them
    property bool large: false
    signal close()
    signal configure()
    signal resize()

    // left of the gadget where the screen ends
    readonly property bool leftSide: !!parent?.parent && parent.x + parent.width + 18 > parent.parent.width
    x: parent ? (leftSide ? -width - 1 : parent.width + 1) : 0
    y: 4; z: 10
    width: 16; height: bar.height
    opacity: shown ? 1 : 0
    visible: opacity > 0
    Behavior on opacity { NumberAnimation { duration: 140 } }

    component Tool: Rectangle {
        id: tool
        property bool closes: false
        signal clicked()
        width: 16; height: 16
        color: "transparent"
        Rectangle {
            anchors { fill: parent; margins: 1 }
            radius: 2
            visible: area.containsMouse
            border.color: Qt.rgba(1, 1, 1, .7)
            gradient: Gradient {
                GradientStop { position: 0; color: tool.closes ? "#f0a392" : "#d6ecfb" }
                GradientStop { position: .5; color: tool.closes ? "#d9543a" : "#8cc4e8" }
                GradientStop { position: .52; color: tool.closes ? "#bd2c12" : "#4a9bd0" }
                GradientStop { position: 1; color: tool.closes ? "#d9632f" : "#9ddcf5" }
            }
            opacity: area.pressed ? .75 : 1
        }
        MouseArea { id: area; anchors.fill: parent; hoverEnabled: true; onClicked: tool.clicked() }
    }

    Rectangle {
        id: bar
        width: parent.width; height: column.height + 2
        radius: 3
        color: Qt.rgba(.05, .1, .18, .55)
        border.color: Qt.rgba(1, 1, 1, .45)
        Column {
            id: column
            y: 1
            Tool {
                closes: true
                onClicked: tools.close()
                Canvas {
                    anchors.fill: parent
                    onPaint: { const c = getContext("2d"); c.strokeStyle = "white"; c.lineWidth = 1.8; c.lineCap = "round"; c.moveTo(5, 5); c.lineTo(11, 11); c.moveTo(11, 5); c.lineTo(5, 11); c.stroke(); }
                }
            }
            Tool {
                visible: tools.sizes
                onClicked: tools.resize()
                Canvas { // an arrow out of a square, or into it
                    anchors.fill: parent
                    property bool large: tools.large
                    onLargeChanged: requestPaint()
                    onPaint: {
                        const c = getContext("2d"); c.reset(); c.strokeStyle = "white"; c.fillStyle = "white"; c.lineWidth = 1.2;
                        c.strokeRect(3.6, 3.6, 8.8, 8.8);
                        c.lineWidth = 1.6; c.beginPath(); c.moveTo(5.8, 10.2); c.lineTo(9.6, 6.4); c.stroke();
                        c.beginPath();
                        if (large) { c.moveTo(5, 11); c.lineTo(5, 7); c.lineTo(9, 11); } else { c.moveTo(11, 5); c.lineTo(11, 9); c.lineTo(7, 5); }
                        c.fill();
                    }
                }
            }
            Tool {
                visible: tools.options
                onClicked: tools.configure()
                Canvas { // a wrench
                    anchors.fill: parent
                    onPaint: { const c = getContext("2d"); c.strokeStyle = "white"; c.lineWidth = 2; c.lineCap = "round"; c.moveTo(4.5, 11.5); c.lineTo(8.6, 7.4); c.stroke(); c.beginPath(); c.lineWidth = 1.7; c.arc(10, 6, 2.3, -.1, Math.PI * 1.45); c.stroke(); }
                }
            }
            Item { // the grip; the gadget itself follows the pointer
                width: 16; height: 20
                Grid {
                    anchors.centerIn: parent
                    columns: 3; spacing: 2
                    Repeater { model: 12; Rectangle { width: 2; height: 2; radius: 1; color: Qt.rgba(1, 1, 1, .85) } }
                }
                HoverHandler { cursorShape: Qt.SizeAllCursor }
            }
        }
    }
}
