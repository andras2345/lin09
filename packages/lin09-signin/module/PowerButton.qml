// SPDX-License-Identifier: GPL-2.0-or-later
// The red button in the lower right corner, with an arrow that opens the other choices.
import QtQuick

Row {
    id: power
    property var items: []               // {text, run}; the first one is what the button itself does
    property SignInMenu menu
    spacing: 2

    CornerButton {
        id: main
        red: true
        picture: "power.svg"
        name: power.items.length ? power.items[0].text : ""
        onClicked: power.items[0].run()
    }
    CornerButton {
        id: more
        width: 20
        red: true
        name: "More choices"
        visible: power.items.length > 1
        down: power.menu.owner === more
        onClicked: power.menu.show(more, power.items)
        Keys.onUpPressed: clicked()

        Canvas {
            anchors.centerIn: parent
            width: 9; height: 6
            onPaint: {
                const g = getContext("2d");
                g.reset();
                g.fillStyle = "white";
                g.moveTo(0, height); g.lineTo(width / 2, 0); g.lineTo(width, height);
                g.fill();
            }
        }
    }
}
