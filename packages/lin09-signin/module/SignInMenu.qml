// SPDX-License-Identifier: GPL-2.0-or-later
// The menu of a button in a corner. A click beside it or Escape closes it.
import QtQuick
import QtQuick.Effects

FocusScope {
    id: menu
    property var items: []               // {text, checked, run}
    property Item owner: null            // the button that opened it
    anchors.fill: parent
    visible: owner !== null
    z: 100

    function show(button, list) {
        const at = button.mapToItem(menu, 0, 0);
        items = list;
        paper.x = Qt.binding(() => Math.max(6, Math.min(menu.width - paper.width - 6, at.x < menu.width / 2 ? at.x : at.x + button.width - paper.width)));
        paper.y = Qt.binding(() => at.y > menu.height / 2 ? at.y - paper.height - 5 : at.y + button.height + 5);
        owner = button;
        entries.current = 0;
        entries.forceActiveFocus();
    }
    function close() {
        const button = owner;
        owner = null;
        if (button)
            button.forceActiveFocus();
    }
    function choose(index) {
        const item = items[index];
        close();
        item.run();
    }

    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onPressed: menu.close(); onWheel: event => event.accepted = true }
    RectangularShadow { anchors.fill: paper; offset { x: 2; y: 3 } blur: 10; color: Qt.rgba(0, 0, 0, .5) }
    Rectangle {
        id: paper
        width: entries.width + 4; height: entries.height + 4
        color: "#f1f1f1"
        border.color: "#979797"
        Rectangle { x: 28; y: 2; width: 1; height: parent.height - 4; color: "#e2e3e3" }
        Rectangle { x: 29; y: 2; width: 1; height: parent.height - 4; color: "white" }

        Column {
            id: entries
            property int current: 0
            x: 2; y: 2
            width: {
                let widest = 150;
                for (let i = 0; i < list.count; i++)
                    widest = Math.max(widest, list.itemAt(i)?.implicitWidth ?? 0);
                return widest;
            }
            Keys.onUpPressed: current = (current + menu.items.length - 1) % menu.items.length
            Keys.onDownPressed: current = (current + 1) % menu.items.length
            Keys.onReturnPressed: menu.choose(current)
            Keys.onEnterPressed: menu.choose(current)
            Keys.onSpacePressed: menu.choose(current)
            Keys.onEscapePressed: menu.close()
            Keys.onTabPressed: menu.close()

            Repeater {
                id: list
                model: menu.items
                Item {
                    id: entry
                    required property var modelData
                    required property int index
                    implicitWidth: words.implicitWidth + 62; implicitHeight: 24
                    width: entries.width
                    Accessible.role: Accessible.MenuItem
                    Accessible.name: modelData.text
                    Rectangle {
                        anchors.fill: parent
                        visible: entries.current === entry.index
                        radius: 3
                        border.color: "#aecff7"
                        gradient: Gradient {
                            GradientStop { position: 0; color: "#f1f6fc" }
                            GradientStop { position: 1; color: "#ddeafb" }
                        }
                    }
                    Text {
                        x: 9; anchors.verticalCenter: parent.verticalCenter
                        visible: !!entry.modelData.checked
                        text: "\u2713"; color: "#0c1a7c"; font { pixelSize: 13; weight: Font.Bold }
                    }
                    Text { id: words; x: 36; anchors.verticalCenter: parent.verticalCenter; text: entry.modelData.text; textFormat: Text.PlainText; color: "black"; font.pixelSize: 13 }
                    MouseArea { anchors.fill: parent; hoverEnabled: true; onPositionChanged: entries.current = entry.index; onClicked: menu.choose(entry.index) }
                }
            }
        }
    }
}
