// SPDX-License-Identifier: GPL-2.0-or-later
// Flip 3D: the open windows stand behind each other like cards, seen from the side. Win+Tab turns to the next one.
import QtQuick
import org.kde.kwin as KWin
import org.lin09.aero

KWin.TabBoxSwitcher {
    id: tabBox
    Instantiator {
        active: tabBox.visible
        delegate: Window {
            id: window
            x: tabBox.screenGeometry.x; y: tabBox.screenGeometry.y
            width: tabBox.screenGeometry.width; height: tabBox.screenGeometry.height
            flags: Qt.ToolTip | Qt.BypassWindowManagerHint | Qt.FramelessWindowHint
            visibility: Window.FullScreen
            visible: true
            color: "transparent"
            onSceneGraphError: () => {}

            property real spread: 0 // 0: windows at their places, 1: the stack
            Component.onCompleted: spread = 1
            Behavior on spread { NumberAnimation { duration: 320; easing.type: Easing.OutCubic } }

            KWin.DesktopBackground {
                anchors.fill: parent
                activity: KWin.Workspace.currentActivity
                desktop: KWin.Workspace.currentVirtualDesktop
                outputName: window.screen.name
            }
            Rectangle { anchors.fill: parent; color: Qt.rgba(0, .04, .12, .34 * window.spread) }

            Item {
                id: stage
                anchors.fill: parent
                readonly property int n: list.count
                // all cards share one vanishing point, so the whole stage is turned
                transform: Rotation { origin { x: window.width * .5; y: window.height * .5 } axis { x: 0; y: 1; z: 0 } angle: 32 * window.spread }
                // follows the chosen window smoothly, also across the end of the list
                property real turn: 0
                property int target: 0
                Behavior on turn { NumberAnimation { duration: 210; easing.type: Easing.OutCubic } }
                function go(i) {
                    if (n < 1) return;
                    let d = (i - target) % n;
                    if (d > n / 2) d -= n;
                    if (d < -n / 2) d += n;
                    target += d;
                    turn = target;
                }
                Connections { target: tabBox; function onCurrentIndexChanged() { stage.go(tabBox.currentIndex); } }

                Repeater {
                    id: list
                    model: tabBox.model
                    delegate: Item {
                        id: card
                        // place in the stack: 0 is in front
                        readonly property real place: {
                            const n = list.count;
                            let p = (index - stage.turn) % n;
                            if (p < -0.999) p += n;
                            return p;
                        }
                        readonly property real back: Math.max(0, place)
                        readonly property real gone: place < 0 ? -place : 0 // the front card turns away to the end
                        readonly property real k: Math.min(1, .62 * window.width / Math.max(1, thumb.implicitWidth), .66 * window.height / Math.max(1, thumb.implicitHeight))
                        readonly property real size: Math.pow(.885, back)
                        width: Math.round(thumb.implicitWidth * k); height: Math.round(thumb.implicitHeight * k)
                        z: 1000 - place * 10
                        visible: back < 9
                        opacity: (gone > 0 ? 1 - gone : 1) * (back > 7 ? 9 - back - 1 : 1) * Math.min(1, window.spread * 1.6)
                        x: window.width * .60 - width / 2 - window.width * .82 * (1 - size) * window.spread + gone * window.width * .30
                        y: window.height * .58 - height / 2 - window.height * .50 * (1 - size) * window.spread + gone * window.height * .22
                        scale: size * (1 + gone * .28)

                        Rectangle { anchors { fill: parent; margins: -1 } color: "transparent"; border { color: Qt.rgba(0, 0, 0, .4); width: 1 } }
                        KWin.WindowThumbnail { id: thumb; anchors.fill: parent; wId: model.windowId }
                        Rectangle { anchors.fill: parent; color: Qt.rgba(0, .04, .1, Math.min(.42, card.back * .075)) }
                        TapHandler { onTapped: tabBox.model.activate(index) }
                    }
                }
                WheelHandler { onWheel: event => { tabBox.currentIndex = (tabBox.currentIndex + (event.angleDelta.y < 0 ? 1 : list.count - 1)) % list.count; } }
            }
            GlowText {
                anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 56 }
                width: Math.min(implicitWidth, parent.width * .8)
                centered: true; color: "black"
                font.pixelSize: 18
                text: { const m = tabBox.model, i = tabBox.currentIndex; return m && list.count > 0 && list.itemAt(i) ? m.data(m.index(i, 0), Qt.UserRole + 1) || "" : "No open windows"; }
            }
        }
    }
}
