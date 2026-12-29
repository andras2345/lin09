// SPDX-License-Identifier: GPL-2.0-or-later
// The window of a sign: a white page in a frame of glass, centred over the sign, with links on a light blue strip.
import QtQuick
import org.lin09.aero

AeroPopup {
    id: flyout
    property real pageWidth: 264
    property real pageHeight: page.childrenRect.height
    property var links: []              // [{text, go}]
    property real footHeight: links.length > 1 ? 20 + 20 * links.length : 42
    property bool justClosed: false
    property Item sign
    default property alias page: page.data

    width: pageWidth + 16
    height: pageHeight + footHeight + 16
    onDismissed: { justClosed = true; guard.restart(); }
    Timer { id: guard; interval: 220; onTriggered: flyout.justClosed = false }

    function toggle(item) {
        if (open || justClosed) {
            open = false;
            return;
        }
        sign = item;
        settle();
        open = true;
    }
    function settle() {
        const bar = sign?.Window.window;
        if (!bar)
            return;
        const middle = sign.mapToItem(null, sign.width / 2, 0).x;
        left = Math.round(Math.max(6, Math.min(sign.Screen.width - width - 6, middle - width / 2)));
        bottom = bar.height + 7;
    }
    onWidthChanged: if (open) settle()

    Item {
        anchors.fill: parent
        focus: true
        Glass { anchors.fill: parent; radius: 7; blur: true; hole: Qt.rect(8, 8, flyout.pageWidth, flyout.height - 16) }
        Rectangle {
            x: 8; y: 8; width: flyout.pageWidth; height: flyout.height - 16
            color: "white"
            clip: true
            Item { id: page; width: parent.width; height: flyout.pageHeight }
            Rectangle {
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                height: flyout.footHeight
                color: "#f1f5fb"
                Rectangle { width: parent.width; height: 1; color: "#ccd9ea" }
                Column {
                    anchors.centerIn: parent
                    spacing: 4
                    Repeater {
                        model: flyout.links
                        Link {
                            required property var modelData
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: modelData.text
                            onPicked: { flyout.open = false; modelData.go(); }
                        }
                    }
                }
            }
        }
    }
}
