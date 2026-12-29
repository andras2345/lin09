// SPDX-License-Identifier: GPL-2.0-or-later
// Alt+Tab: live previews side by side on a sheet of glass, the title of the chosen window above them.
import QtQuick
import org.kde.kwin as KWin
import org.kde.kirigami as Kirigami
import org.lin09.aero

KWin.TabBoxSwitcher {
    id: tabBox
    Instantiator {
        active: tabBox.visible
        delegate: Window {
            id: window
            readonly property int count: grid.count
            readonly property int cellW: count > 14 ? 148 : 178
            readonly property int cellH: count > 14 ? 116 : 138
            readonly property int columns: Math.max(1, Math.min(count, Math.floor((tabBox.screenGeometry.width * .86 - 40) / cellW), count > 7 ? Math.ceil(count / Math.ceil(count / 7)) : 7))
            readonly property int rows: Math.max(1, Math.ceil(count / columns))
            width: Math.max(300, columns * cellW + 40)
            height: rows * cellH + 78
            x: tabBox.screenGeometry.x + Math.round((tabBox.screenGeometry.width - width) / 2)
            y: tabBox.screenGeometry.y + Math.round((tabBox.screenGeometry.height - height) / 2)
            flags: Qt.ToolTip | Qt.BypassWindowManagerHint | Qt.FramelessWindowHint
            color: "transparent"
            visible: true
            onSceneGraphError: () => {}

            Glass { anchors.fill: parent; radius: 8; blur: true }
            GlowText {
                anchors.horizontalCenter: parent.horizontalCenter
                y: 14
                width: Math.min(implicitWidth, parent.width - 30)
                centered: true
                text: grid.currentItem ? grid.currentItem.caption : ""
                font.pixelSize: 14
            }
            GridView {
                id: grid
                anchors { fill: parent; topMargin: 50; leftMargin: 20; rightMargin: 16; bottomMargin: 24 }
                focus: true
                model: tabBox.model
                currentIndex: tabBox.currentIndex
                cellWidth: window.cellW; cellHeight: window.cellH
                interactive: false
                keyNavigationWraps: true
                highlightMoveDuration: 0
                onCurrentIndexChanged: tabBox.currentIndex = currentIndex
                highlight: Item {
                    Rectangle {
                        anchors { fill: parent; rightMargin: 4; bottomMargin: 2 }
                        radius: 4
                        border.color: Qt.rgba(.05, .25, .5, .8)
                        gradient: Gradient {
                            GradientStop { position: 0; color: Qt.rgba(1, 1, 1, .72) }
                            GradientStop { position: .5; color: Qt.rgba(.82, .93, 1, .42) }
                            GradientStop { position: 1; color: Qt.rgba(.62, .86, 1, .66) }
                        }
                        Rectangle { anchors { fill: parent; margins: 1 } radius: 3; color: "transparent"; border.color: Qt.rgba(1, 1, 1, .85) }
                    }
                }
                delegate: MouseArea {
                    id: cell
                    readonly property string caption: model.caption
                    width: grid.cellWidth; height: grid.cellHeight
                    hoverEnabled: true
                    onClicked: tabBox.model.activate(index)
                    Accessible.name: model.caption
                    Accessible.role: Accessible.ListItem
                    Item {
                        anchors { fill: parent; margins: 12; rightMargin: 16; bottomMargin: 14 }
                        KWin.WindowThumbnail { id: thumb; anchors.fill: parent; wId: model.windowId }
                        Kirigami.Icon {
                            width: 32; height: 32
                            source: model.icon
                            anchors { right: parent.right; bottom: parent.bottom; rightMargin: -4; bottomMargin: -4 }
                        }
                    }
                    Rectangle { // light under the pointer
                        anchors { fill: parent; rightMargin: 4; bottomMargin: 2 }
                        radius: 4
                        visible: cell.containsMouse && !cell.GridView.isCurrentItem
                        color: Qt.rgba(1, 1, 1, .18); border.color: Qt.rgba(1, 1, 1, .6)
                    }
                }
                Keys.onPressed: event => {
                    if (event.key == Qt.Key_Left) moveCurrentIndexLeft();
                    else if (event.key == Qt.Key_Right) moveCurrentIndexRight();
                    else if (event.key == Qt.Key_Up) moveCurrentIndexUp();
                    else if (event.key == Qt.Key_Down) moveCurrentIndexDown();
                }
            }
            GlowText {
                anchors.centerIn: parent
                visible: grid.count === 0
                text: "No open windows"
                centered: true
                font.pixelSize: 14
            }
        }
    }
}
