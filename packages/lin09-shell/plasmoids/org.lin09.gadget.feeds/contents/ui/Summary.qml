// SPDX-License-Identifier: GPL-2.0-or-later
// The sheet beside the gadget with the summary of a piece of news
import QtQuick
import org.lin09.aero

AeroPopup {
    id: popup
    property Item gadget
    property var item: null
    readonly property bool hasLink: item !== null && item.link !== ""
    width: 340
    height: body.height + 38
    slide: 0
    transientParent: null // otherwise it would count as active, and stay open, while the desktop is active

    function show(news) {
        if (open && item === news) { open = false; return; }
        item = news;
        Shell.toScreenOf(popup, gadget);
        const at = gadget.mapToGlobal(0, 0), s = gadget.Window.window, x = at.x - s.x, y = at.y - s.y;
        left = x - width - 6 >= 4 ? x - width - 6 : x + gadget.width + 22;
        bottom = Math.max(46, Math.min(s.height - height - 8, s.height - y - height));
        open = true;
    }
    function read() { if (hasLink) Qt.openUrlExternally(item.link); open = false; }

    Glass { anchors.fill: parent; blur: true; hole: Qt.rect(7, 7, popup.width - 14, popup.height - 14) }
    Rectangle { anchors { fill: parent; margins: 7 } color: "white" }
    Column {
        id: body
        focus: true
        Keys.onEscapePressed: popup.open = false
        x: 19; y: 19; width: popup.width - 38
        spacing: 6
        Text {
            width: parent.width; wrapMode: Text.Wrap; textFormat: Text.PlainText; maximumLineCount: 4; elide: Text.ElideRight
            text: popup.item?.title ?? ""; color: popup.hasLink ? link.containsMouse ? "#3399ff" : "#0066cc" : "#1e395b"; font { pixelSize: 15; underline: link.containsMouse }
            MouseArea { id: link; anchors.fill: parent; enabled: popup.hasLink; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: popup.read() }
        }
        Text { width: parent.width; elide: Text.ElideRight; textFormat: Text.PlainText; color: "#6d6d6d"; font.pixelSize: 11; text: popup.item ? [isNaN(popup.item.date) ? "" : popup.item.date.toLocaleString(Qt.locale(), Locale.ShortFormat), popup.item.source].filter(t => t).join(" · ") : "" }
        Text { width: parent.width; visible: text !== ""; wrapMode: Text.Wrap; textFormat: Text.PlainText; maximumLineCount: 12; elide: Text.ElideRight; text: popup.item?.text ?? ""; color: "#202020"; font.pixelSize: 13; lineHeight: 1.1 }
        Text {
            visible: popup.hasLink
            text: "Read online"; color: more.containsMouse ? "#3399ff" : "#0066cc"; font { pixelSize: 12; underline: more.containsMouse }
            MouseArea { id: more; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: popup.read() }
        }
    }
}
