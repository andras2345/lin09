// SPDX-License-Identifier: GPL-2.0-or-later
// One place beside the clock, or behind the arrow: a sign of 16 points that lights up under the pointer.
import QtQuick
import org.kde.kirigami as Kirigami
import org.kde.plasma.core as PlasmaCore

PlasmaCore.ToolTipArea {
    id: cell
    property var icon: ""
    property string letters: ""         // in place of a picture: the language
    property string tip: ""
    property string detail: ""
    property bool open: false           // its window is shown
    property bool busy: false
    property bool dark: false           // it stands on a light surface
    readonly property color ink: dark ? "#2b3a4c" : "white"     // of the drawings in one colour
    property alias over: area.containsMouse
    signal picked()
    signal menuAt(real x, real y)
    signal middle()
    signal wheel(int steps)

    implicitWidth: letters ? 26 : 24
    implicitHeight: 40
    mainText: tip
    subText: detail
    active: !open && tip.length > 0
    location: PlasmaCore.Types.BottomEdge   // the tip stands above, also behind the arrow
    activeFocusOnTab: true
    Keys.onReturnPressed: picked()
    Keys.onSpacePressed: picked()
    Keys.onMenuPressed: menuAt(width / 2, height / 2)
    Accessible.role: Accessible.Button
    Accessible.name: tip
    Accessible.description: detail
    Accessible.onPressAction: picked()

    Rectangle {
        anchors { fill: parent; topMargin: cell.dark ? 1 : 3; bottomMargin: cell.dark ? 1 : 2 }
        radius: 3
        opacity: area.containsMouse || cell.open || cell.activeFocus ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 150 } }
        border.color: cell.dark ? "#b8d6fb" : Qt.rgba(1, 1, 1, .5)
        gradient: Gradient {
            GradientStop { position: 0; color: cell.dark ? "#f7fbff" : Qt.rgba(1, 1, 1, .34) }
            GradientStop { position: .5; color: cell.dark ? "#eaf4fe" : Qt.rgba(1, 1, 1, .12) }
            GradientStop { position: 1; color: cell.dark ? "#dcebfc" : Qt.rgba(1, 1, 1, .2) }
        }
    }
    Kirigami.Icon {
        id: picture
        visible: !cell.letters
        x: Math.round((parent.width - width) / 2); y: Math.round((parent.height - height) / 2)
        width: 16; height: 16
        source: cell.icon
        roundToIconSize: false
        animated: false
        Kirigami.Theme.inherit: false
        Kirigami.Theme.textColor: cell.ink
        opacity: cell.busy ? .55 : 1
    }
    Text {
        visible: !!cell.letters
        anchors.centerIn: parent
        text: cell.letters
        color: cell.dark ? "#222" : "white"
        font.pixelSize: 12
        style: cell.dark ? Text.Normal : Text.Raised; styleColor: Qt.rgba(0, .04, .12, .7)
    }
    Ring { visible: cell.busy; anchors.centerIn: picture; width: 14 }
    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
        property int turned: 0
        // A menu opens when the button is let go. The one that opens at the press takes the pointer away, and this area would
        // wait for the end of that press forever.
        onClicked: event => {
            cell.hideImmediately();
            if (event.button === Qt.LeftButton)
                cell.picked();
            else if (event.button === Qt.MiddleButton)
                cell.middle();
            else
                cell.menuAt(event.x, event.y);
        }
        onWheel: event => {
            turned += event.angleDelta.y || event.angleDelta.x;
            const steps = Math.trunc(turned / 120);
            turned -= steps * 120;
            if (steps)
                cell.wheel(steps);
        }
    }
}
