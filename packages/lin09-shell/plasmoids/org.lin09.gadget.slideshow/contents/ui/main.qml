// SPDX-License-Identifier: GPL-2.0-or-later
// Slide Show gadget: the pictures of a folder in a white frame, with buttons below the pointer
import QtQuick
import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import org.lin09.aero

PlasmoidItem {
    id: root
    readonly property var cfg: Plasmoid.configuration
    Plasmoid.backgroundHints: PlasmaCore.Types.NoBackground
    preferredRepresentation: fullRepresentation
    toolTipMainText: "Slide Show"
    toolTipSubText: own ? decodeURIComponent(String(files[order[current]]).split("/").pop()) : "Choose a folder with your pictures in the options."
    PictureFolder { id: folder; folder: root.cfg.folder; recursive: root.cfg.recursive }
    // without pictures of the user, Lin09's own wallpapers show
    readonly property bool own: folder.files.length > 0
    readonly property var files: own ? folder.files : ["Lin09", "Lin09-Dawn", "Lin09-Forest", "Lin09-Dusk", "Lin09-Ocean", "Lin09-Winter", "Lin09-Night"].map(n => "file:///usr/share/wallpapers/" + n + "/contents/screenshot.jpg")
    property var order: [0]
    property int current: 0
    property bool playing: true
    signal shown(bool forward)
    function sort() {
        const l = [...files.keys()];
        if (cfg.shuffle) for (let i = l.length - 1; i > 0; i--) { const j = Math.floor(Math.random() * (i + 1)); [l[i], l[j]] = [l[j], l[i]]; }
        order = l; current = 0; shown(true);
    }
    onFilesChanged: sort()
    Connections { target: root.cfg; function onShuffleChanged() { root.sort(); } }
    Component.onCompleted: sort()
    function go(by) { current = (current + by + order.length) % order.length; shown(by > 0); timer.restart(); }
    Timer { id: timer; interval: Math.max(2, root.cfg.seconds) * 1000; repeat: true; running: root.visible && root.playing && root.files.length > 1; onTriggered: root.go(1) }
    Timer { interval: 10 * 60000; running: true; repeat: true; onTriggered: folder.refresh() }

    fullRepresentation: Item {
        id: box
        implicitWidth: 146; implicitHeight: 112
        Repeater { model: 4; Rectangle { required property int index; anchors { fill: parent; margins: 3 - index } radius: 2 + index; color: "transparent"; border { width: 1; color: Qt.rgba(0, 0, .05, .32 - index * .07) } } }
        Rectangle { anchors { fill: parent; margins: 4 } radius: 2; gradient: Gradient { GradientStop { position: 0; color: "#ffffff" } GradientStop { position: 1; color: "#dfe3e8" } } }
        Item {
            id: glass
            anchors { fill: parent; margins: 8 }
            clip: true
            Rectangle { anchors.fill: parent; color: "#10151c" }
            property Item front: a
            component Slide: Image {
                id: slide
                property real shift: 0
                x: shift; width: glass.width; height: glass.height
                fillMode: Image.PreserveAspectCrop; asynchronous: true; autoTransform: true; cache: false
                sourceSize { width: Math.ceil(glass.width * 1.6 * Screen.devicePixelRatio); height: 0 }
                onStatusChanged: if (glass.next === slide) { if (status === Image.Ready) glass.change(); else if (status === Image.Error && root.order.length > 1) skip.start(); }
            }
            Slide { id: a }
            Slide { id: b }
            property Item next: null
            property bool forward: true
            Timer { id: skip; interval: 200; onTriggered: root.go(1) } // a file that can't be shown
            function load(on) {
                forward = on; animation.stop(); front.shift = 0; front.opacity = 1; front.scale = 1; front.z = 0;
                next = front === a ? b : a; next.opacity = 0; next.z = 1;
                const url = root.files[root.order[root.current]] ?? "";
                if (next.source === url && next.status === Image.Ready) change(); else next.source = url;
            }
            function change() { const old = front; front = next; next = null; animation.begin(old, front); }
            SequentialAnimation {
                id: animation
                property Item from
                property Item to
                function begin(x, y) {
                    from = x; to = y;
                    const how = x.source.toString() === "" ? 0 : root.cfg.transition;
                    y.scale = how === 3 ? 1.25 : 1; y.shift = how === 2 ? (glass.forward ? 1 : -1) * glass.width : 0; y.opacity = how === 0 || how === 2 ? 1 : 0;
                    push.to = how === 2 ? -y.shift : 0;
                    if (how === 0) finish(); else restart();
                }
                function finish() { to.opacity = 1; to.shift = 0; to.scale = 1; from.opacity = 0; from.source = ""; }
                ParallelAnimation {
                    NumberAnimation { target: animation.to; property: "opacity"; to: 1; duration: 700 }
                    NumberAnimation { target: animation.to; property: "scale"; to: 1; duration: 800; easing.type: Easing.OutCubic }
                    NumberAnimation { target: animation.to; property: "shift"; to: 0; duration: 550; easing.type: Easing.InOutCubic }
                    NumberAnimation { id: push; target: animation.from; property: "shift"; duration: 550; easing.type: Easing.InOutCubic }
                }
                ScriptAction { script: animation.finish() }
            }
            Connections { target: root; function onShown(forward) { glass.load(forward); } }
            Component.onCompleted: load(true)
        }
        HoverHandler { id: over }
        Rectangle {
            anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 12 }
            width: 98; height: 24; radius: 4; z: 5
            opacity: over.hovered ? 1 : 0; visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: 180 } }
            gradient: Gradient { GradientStop { position: 0; color: "#e05a6675" } GradientStop { position: .5; color: "#e0202833" } GradientStop { position: 1; color: "#e010151c" } }
            border.color: "#a0ffffff"
            Row {
                anchors.centerIn: parent
                Repeater {
                    model: ["back", root.playing ? "pause" : "play", "next", "open"]
                    Item {
                        id: tool
                        required property string modelData
                        width: 23; height: 20
                        Rectangle { anchors.fill: parent; radius: 3; visible: hit.containsMouse; gradient: Gradient { GradientStop { position: 0; color: "#9fc9ee" } GradientStop { position: 1; color: "#2d6aa3" } } border { width: 1; color: "#d5ecff" } }
                        Canvas {
                            anchors.fill: parent
                            onPaint: {
                                const g = getContext("2d"); g.reset(); g.fillStyle = g.strokeStyle = "white"; g.lineWidth = 1.7;
                                switch (tool.modelData) {
                                case "back": g.fillRect(6.5, 5.5, 1.8, 9); g.moveTo(16, 5.5); g.lineTo(9, 10); g.lineTo(16, 14.5); g.fill(); break;
                                case "next": g.fillRect(14.7, 5.5, 1.8, 9); g.moveTo(7, 5.5); g.lineTo(14, 10); g.lineTo(7, 14.5); g.fill(); break;
                                case "pause": g.fillRect(7.6, 5.5, 2.7, 9); g.fillRect(12.8, 5.5, 2.7, 9); break;
                                case "play": g.moveTo(8, 5); g.lineTo(16.5, 10); g.lineTo(8, 15); g.fill(); break;
                                case "open": g.beginPath(); g.arc(10.3, 8.8, 3.7, 0, 7); g.stroke(); g.beginPath(); g.moveTo(13, 11.6); g.lineTo(16.6, 15.2); g.stroke(); break;
                                }
                            }
                        }
                        MouseArea { id: hit; anchors.fill: parent; hoverEnabled: true; onClicked: tool.modelData === "back" ? root.go(-1) : tool.modelData === "next" ? root.go(1) : tool.modelData === "open" ? box.openPicture() : root.playing = !root.playing }
                    }
                }
            }
        }
        function openPicture() {
            const file = root.files[root.order[root.current]];
            if (Shell.exists("org.lin09.photoviewer")) // it can be turned off
                Shell.command("lin09-photoviewer", [String(file)]);
            else
                Shell.open(file);
        }
    }
}
