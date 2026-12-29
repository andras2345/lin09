// SPDX-License-Identifier: GPL-2.0-or-later
// Feed Headlines gadget: the newest headlines of a feed, four at a time. A click opens the summary beside the gadget.
import QtQuick
import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import org.lin09.aero
import "feeds.js" as Feeds

PlasmoidItem {
    id: root
    readonly property var cfg: Plasmoid.configuration
    Plasmoid.backgroundHints: PlasmaCore.Types.NoBackground
    preferredRepresentation: fullRepresentation
    toolTipMainText: "Feed Headlines"
    toolTipSubText: reader.failed ? "The feed can't be read." : reader.items.length ? reader.items[0].source : ""
    property int first: 0
    readonly property int step: 4
    readonly property int count: reader.items.length
    FeedReader {
        id: reader
        limit: root.cfg.count
        feeds: root.cfg.feed === "" && !root.cfg.own ? Feeds.list.map(f => f.url) : [root.cfg.feed]
        onItemsChanged: if (root.first >= items.length) root.first = 0
    }
    Timer { interval: reader.failed ? 2 * 60000 : 30 * 60000; running: true; repeat: true; onTriggered: reader.refresh() }

    function turn(by) { const last = Math.max(0, Math.ceil(count / step) - 1) * step; first = first + by * step > last ? 0 : first + by * step < 0 ? last : first + by * step; }
    function ago(date) {
        if (isNaN(date)) return "";
        const min = Math.round((Date.now() - date) / 60000);
        return min < 1 ? "just now" : min < 60 ? min + " min ago" : min < 24 * 60 ? Math.round(min / 60) + " h ago" : date.toLocaleDateString(Qt.locale(), Locale.ShortFormat);
    }

    fullRepresentation: Item {
        id: box
        implicitWidth: 146; implicitHeight: 176
        Repeater { model: 3; Rectangle { required property int index; anchors { fill: parent; margins: 2 - index + 1 } radius: 6; color: "transparent"; border { width: 1; color: Qt.rgba(0, 0, .05, .25 - index * .06) } } }
        Rectangle {
            id: sheet
            anchors { fill: parent; margins: 3 } radius: 5
            gradient: Gradient { GradientStop { position: 0; color: "#3a4656" } GradientStop { position: .12; color: "#1c2532" } GradientStop { position: 1; color: "#080c13" } }
            border.color: "#8794a6"
            Column {
                id: list
                anchors { fill: parent; margins: 1; bottomMargin: 26 }
                Repeater {
                    model: reader.items.slice(root.first, root.first + root.step)
                    Item {
                        id: row
                        required property var modelData
                        required property int index
                        width: list.width; height: list.height / root.step
                        Rectangle { anchors.fill: parent; radius: 3; visible: hit.containsMouse || summary.item === row.modelData && summary.open; gradient: Gradient { GradientStop { position: 0; color: "#5a7ca6" } GradientStop { position: 1; color: "#24405f" } } }
                        Rectangle { visible: row.index > 0; x: 6; width: parent.width - 12; height: 1; color: Qt.rgba(1, 1, 1, .13) }
                        Text { x: 7; y: 3; width: parent.width - 14; text: row.modelData.title; elide: Text.ElideRight; textFormat: Text.PlainText; color: "white"; font { pixelSize: 12; weight: Font.DemiBold } }
                        Text { x: 7; y: 19; width: parent.width - 14; text: [root.ago(row.modelData.date), row.modelData.source].filter(t => t).join(" · "); elide: Text.ElideRight; textFormat: Text.PlainText; color: "#9fb2c8"; font.pixelSize: 10 }
                        MouseArea { id: hit; anchors.fill: parent; hoverEnabled: true; onClicked: summary.show(row.modelData); onDoubleClicked: summary.read() }
                    }
                }
            }
            Text { anchors.centerIn: list; width: parent.width - 20; visible: !root.count; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; text: reader.failed ? "The feed can't be read. Check your network connection." : "Loading…"; color: "#c6d3e2"; font.pixelSize: 12 }
            WheelHandler { onWheel: e => root.turn(e.angleDelta.y > 0 ? -1 : 1) }

            component Arrow: Item {
                id: arrow
                property int by
                width: 18; height: 18
                opacity: root.count > root.step ? 1 : .35
                Rectangle { anchors.fill: parent; radius: 9; visible: over.containsMouse; gradient: Gradient { GradientStop { position: 0; color: "#7fa9d8" } GradientStop { position: 1; color: "#2c5583" } } }
                Text { anchors.centerIn: parent; text: arrow.by < 0 ? "◂" : "▸"; color: "white"; font.pixelSize: 13 }
                MouseArea { id: over; anchors.fill: parent; hoverEnabled: true; onClicked: root.turn(arrow.by) }
            }
            Row {
                anchors { left: parent.left; leftMargin: 6; bottom: parent.bottom; bottomMargin: 5 }
                visible: root.count > 0
                Arrow { by: -1 }
                Text { anchors.verticalCenter: parent.verticalCenter; width: 54; horizontalAlignment: Text.AlignHCenter; text: (root.first + 1) + " – " + Math.min(root.count, root.first + root.step); color: "#d6e1ee"; font.pixelSize: 11 }
                Arrow { by: 1 }
            }
            Canvas { // the sign of news feeds
                anchors { right: parent.right; bottom: parent.bottom; margins: 6 }
                width: 16; height: 16
                onPaint: {
                    const g = getContext("2d"); g.reset(); const k = g.createLinearGradient(0, 0, 0, 16); k.addColorStop(0, "#ffb45e"); k.addColorStop(1, "#e96a0a");
                    g.fillStyle = k; g.beginPath(); g.roundedRect(0, 0, 16, 16, 3, 3); g.fill();
                    g.fillStyle = g.strokeStyle = "white"; g.beginPath(); g.arc(4.6, 11.4, 1.5, 0, 7); g.fill(); g.lineWidth = 1.7;
                    for (const r of [4.6, 8.2]) { g.beginPath(); g.arc(3.4, 12.6, r, -Math.PI / 2, 0); g.stroke(); }
                }
                MouseArea { anchors.fill: parent; onClicked: reader.refresh() }
            }
        }
        Summary { id: summary; gadget: box }
        Connections { target: root; function onFirstChanged() { summary.open = false; } }
    }
}
