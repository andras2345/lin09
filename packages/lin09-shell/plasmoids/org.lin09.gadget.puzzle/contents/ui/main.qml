// SPDX-License-Identifier: GPL-2.0-or-later
// Picture Puzzle gadget: fifteen tiles of a picture and a free place. A click moves the tiles between it and the free place.
import QtQuick
import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import "pictures.js" as Pictures

PlasmoidItem {
    id: root
    readonly property var cfg: Plasmoid.configuration
    Plasmoid.backgroundHints: PlasmaCore.Types.NoBackground
    preferredRepresentation: fullRepresentation
    toolTipMainText: "Picture Puzzle"
    toolTipSubText: solved ? "Solved in " + clockText(cfg.time) : clockText(cfg.time + passed)
    readonly property string picture: Pictures.list[cfg.picture] ?? Pictures.list[0]
    property var tiles: []              // for every place, which tile lies there; 15 is the free one
    readonly property bool solved: tiles.length === 16 && tiles.every((t, i) => t === i)
    property bool running: false
    property bool won: false            // by the player, not by the button
    property int passed: 0              // seconds since the time was saved
    onPictureChanged: if (tiles.length) shuffle()
    Component.onCompleted: { const l = cfg.tiles.split(",").map(Number); if (l.length === 16 && l.slice().sort((a, b) => a - b).every((t, i) => t === i)) tiles = l; else shuffle(); }
    Timer { interval: 1000; repeat: true; running: root.running && root.visible; onTriggered: root.passed++ }

    function clockText(s) { return Math.floor(s / 60) + ":" + String(s % 60).padStart(2, "0"); }
    function keep() { cfg.time += passed; passed = 0; cfg.tiles = tiles.join(","); }
    function start(l) { running = won = false; passed = 0; cfg.time = 0; tiles = l; cfg.tiles = l.join(","); }
    function solve() { start([...Array(16).keys()]); }
    function shuffle() { // by moves, so that it can always be solved
        const l = [...Array(16).keys()];
        for (let n = 0, free = 15, before = -1; n < 240; ) {
            const x = free % 4, next = [[x > 0, free - 1], [x < 3, free + 1], [free > 3, free - 4], [free < 12, free + 4]].filter(m => m[0] && m[1] !== before).map(m => m[1]), to = next[Math.floor(Math.random() * next.length)];
            l[free] = l[to]; l[to] = 15; before = free; free = to; n++;
        }
        start(l);
    }
    function press(place) {
        const free = tiles.indexOf(15), row = Math.floor(place / 4) === Math.floor(free / 4), column = place % 4 === free % 4;
        if (solved || place === free || !row && !column) return;
        const l = tiles.slice(), step = (row ? 1 : 4) * Math.sign(place - free);
        for (let i = free; i !== place; i += step) l[i] = l[i + step];
        l[place] = 15; tiles = l; running = true;
        if (solved) { running = false; won = true; }
        keep();
    }

    fullRepresentation: Item {
        id: box
        implicitWidth: 146; implicitHeight: 160
        Repeater { model: 3; Rectangle { required property int index; anchors { fill: parent; margins: 2 - index + 1 } radius: 6; color: "transparent"; border { width: 1; color: Qt.rgba(0, 0, .05, .25 - index * .06) } } }
        Rectangle { // the wooden frame
            anchors { fill: parent; margins: 3 } radius: 5
            gradient: Gradient { GradientStop { position: 0; color: "#b98350" } GradientStop { position: .12; color: "#8d5a2e" } GradientStop { position: 1; color: "#5a3416" } }
            border.color: "#d8a877"
        }
        component Tool: Item {
            id: tool
            property string name
            signal clicked()
            property alias pressed: hit.pressed
            width: 20; height: 18
            Rectangle { anchors.fill: parent; radius: 3; visible: hit.containsMouse; color: hit.pressed ? "#3d210b" : "#6d4420"; border { width: 1; color: "#e2b586" } }
            Canvas {
                anchors.fill: parent
                property string name: tool.name
                onNameChanged: requestPaint()
                onPaint: {
                    const g = getContext("2d"); g.reset(); g.fillStyle = g.strokeStyle = "#ffeed8"; g.lineWidth = 1.5;
                    switch (name) {
                    case "pause": g.fillRect(6.5, 5, 2.4, 8); g.fillRect(11, 5, 2.4, 8); break;
                    case "play": g.moveTo(7, 4.5); g.lineTo(14, 9); g.lineTo(7, 13.5); g.fill(); break;
                    case "show": g.beginPath(); g.moveTo(3.5, 9); g.quadraticCurveTo(10, 1.5, 16.5, 9); g.quadraticCurveTo(10, 16.5, 3.5, 9); g.stroke(); g.beginPath(); g.arc(10, 9, 2.3, 0, 7); g.fill(); break;
                    case "solve": g.beginPath(); g.moveTo(5, 9.5); g.lineTo(8.6, 13); g.lineTo(15, 5); g.stroke(); break;
                    case "shuffle": g.beginPath(); g.moveTo(4, 5.5); g.lineTo(7, 5.5); g.lineTo(12, 12.5); g.lineTo(15.5, 12.5); g.moveTo(4, 12.5); g.lineTo(7, 12.5); g.lineTo(12, 5.5); g.lineTo(15.5, 5.5); g.stroke(); for (const y of [5.5, 12.5]) { g.beginPath(); g.moveTo(14, y - 2.6); g.lineTo(17.4, y); g.lineTo(14, y + 2.6); g.fill(); } break;
                    }
                }
            }
            MouseArea { id: hit; anchors.fill: parent; hoverEnabled: true; onClicked: tool.clicked() }
        }
        Rectangle { x: 9; y: 7; width: 44; height: 16; radius: 2; color: "#2a1505"; border { width: 1; color: "#a9743f" } Text { anchors.centerIn: parent; text: root.clockText(root.cfg.time + root.passed); color: "#ffd89c"; font { pixelSize: 11; weight: Font.DemiBold } } }
        Row {
            anchors { right: parent.right; rightMargin: 8 } y: 6
            Tool { name: root.running ? "pause" : "play"; opacity: root.solved ? .4 : 1; onClicked: if (!root.solved) { root.running = !root.running; root.keep(); } }
            Tool { id: show; name: "show" }
            Tool { name: root.solved ? "shuffle" : "solve"; onClicked: root.solved ? root.shuffle() : root.solve() }
        }
        Rectangle { // the board
            id: board
            anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 9 } width: 126; height: 126
            color: "#23150a"; border { width: 1; color: "#1a0e05" }
            readonly property real side: (width - 2) / 4
            Repeater {
                model: 16
                Item {
                    id: tile
                    required property int index                 // which part of the picture
                    readonly property int place: root.tiles.indexOf(index)
                    readonly property bool whole: root.solved || show.pressed
                    readonly property int at: show.pressed ? index : place
                    visible: at >= 0 && (index !== 15 || whole)
                    x: 1 + at % 4 * board.side; y: 1 + Math.floor(at / 4) * board.side
                    width: board.side; height: board.side; clip: true
                    Behavior on x { NumberAnimation { duration: 110; easing.type: Easing.OutQuad } }
                    Behavior on y { NumberAnimation { duration: 110; easing.type: Easing.OutQuad } }
                    Image { x: -(tile.index % 4) * board.side; y: -Math.floor(tile.index / 4) * board.side; width: board.side * 4; height: width; source: root.picture; sourceSize.height: 256; fillMode: Image.PreserveAspectCrop; asynchronous: true }
                    Rectangle { anchors.fill: parent; visible: !tile.whole; color: "transparent"; border { width: 1; color: Qt.rgba(0, 0, 0, .55) } Rectangle { x: 1; y: 1; width: parent.width - 2; height: 1; color: Qt.rgba(1, 1, 1, .5) } Rectangle { x: 1; y: 1; width: 1; height: parent.height - 2; color: Qt.rgba(1, 1, 1, .35) } }
                    Text { visible: root.cfg.numbers && !tile.whole; x: 4; y: 1; text: tile.index + 1; color: "white"; style: Text.Outline; styleColor: Qt.rgba(0, 0, 0, .6); font { pixelSize: 11; weight: Font.DemiBold } }
                    MouseArea { anchors.fill: parent; onPressed: root.press(tile.place) }
                }
            }
            Rectangle {
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 1 } height: 26
                visible: root.won; color: Qt.rgba(0, 0, 0, .6)
                Text { anchors.centerIn: parent; text: "Solved in " + root.clockText(root.cfg.time) + "!"; color: "white"; font { pixelSize: 12; weight: Font.DemiBold } }
            }
        }
    }
}
