// SPDX-License-Identifier: GPL-2.0-or-later
// Live previews of a program's windows above its taskbar button. Pointing at one shows that window alone (Aero Peek).
import QtQuick
import org.kde.kirigami as Kirigami
import org.kde.pipewire as PipeWire
import org.kde.taskmanager as TaskManager
import org.kde.plasma.plasmoid
import org.kde.plasma.private.mpris as Mpris
import org.lin09.aero

AeroPopup {
    id: popup
    property var bar
    property var button: null
    property bool pinned: false       // opened with a click, stays until something else gets clicked
    property var entries: []
    property bool inside: false
    property var peeked: null
    readonly property bool list: entries.length * 232 > (bar ? bar.Plasmoid.containment.screenGeometry.width : 1368) - 30 // too many: only names
    readonly property rect area: bar ? bar.Plasmoid.containment.screenGeometry : Qt.rect(0, 0, 1368, 912)
    scope: "tooltip"                  // this type of window stays visible while Peek hides the others
    keyboard: false
    slide: 8
    duration: 150
    width: Math.max(60, content.implicitWidth + 16)
    height: content.implicitHeight + 16

    function enter(b) {
        closeTimer.stop();
        if (open) { if (b !== button) show(b, false); }
        else { waiting = b; openTimer.restart(); }
    }
    function leave() { openTimer.stop(); closeTimer.restart(); }
    property var waiting: null
    Timer { id: openTimer; interval: 380; onTriggered: if (popup.waiting && popup.waiting.hovered) popup.show(popup.waiting, false) }
    Timer { id: closeTimer; interval: 280; onTriggered: if (!popup.inside) popup.close() }
    // the pointer can leave without a message when a window goes away under it
    Timer { interval: 700; repeat: true; running: popup.open && !popup.pinned; onTriggered: if (!popup.inside && !(popup.button && popup.button.hovered)) popup.close() }

    function show(b, byClick) {
        if (!b || bar.jumps.open) return;
        openTimer.stop();
        button = b; pinned = byClick;
        entries = bar.windowsOf(b.index);
        place();
        open = true;
    }
    function place() {
        if (!button) return;
        const p = button.mapToItem(null, button.width / 2, 0).x;
        left = Math.round(Math.max(2, Math.min(area.width - width - 2, p - width / 2)));
        bottom = bar.height + 1;
    }
    onWidthChanged: place()
    function close() { openTimer.stop(); closeTimer.stop(); pinned = false; open = false; endPeek(); }
    function endPeek() { peekTimer.stop(); if (peeked) { Shell.peek([]); peeked = null; } }
    Timer { id: peekTimer; property var id; interval: 550; onTriggered: { popup.peeked = id; Shell.peek([id]); } }
    Connections {
        target: popup.bar ? popup.bar.tasks : null
        function onDataChanged() { refresh.restart(); }
        function onRowsRemoved() { refresh.restart(); }
        function onRowsInserted() { refresh.restart(); }
    }
    Timer {
        id: refresh; interval: 60
        onTriggered: {
            if (!popup.open || !popup.button) return;
            const now = popup.bar.windowsOf(popup.button.index);
            if (now.map(e => e.id + e.title + e.active).join() === popup.entries.map(e => e.id + e.title + e.active).join()) return;
            if (now.length === 0) popup.close();
            else popup.entries = now;
        }
    }
    Mpris.Mpris2Model { id: players }

    Item {
        anchors.fill: parent
        HoverHandler { onHoveredChanged: { popup.inside = hovered; if (!hovered) { popup.endPeek(); closeTimer.restart(); } else closeTimer.stop(); } }
        Glass { anchors.fill: parent; kind: "menu"; radius: 6; blur: true }

        Loader {
            id: content
            anchors.centerIn: parent
            sourceComponent: popup.entries.length === 0 ? nameOnly : popup.list ? names : thumbs
        }
    }

    Component { // a pinned program that isn't running
        id: nameOnly
        Text {
            text: popup.button ? popup.button.title : ""
            color: "white"; font.pixelSize: 12
            leftPadding: 4; rightPadding: 4
            style: Text.Raised; styleColor: Qt.rgba(0, 0, 0, .6)
        }
    }

    component Head: Item {
        id: head
        property var entry
        property bool hot
        implicitHeight: 24
        Kirigami.Icon { width: 16; height: 16; anchors.verticalCenter: parent.verticalCenter; x: 1; source: head.entry.icon }
        Text {
            anchors { left: parent.left; leftMargin: 23; right: parent.right; rightMargin: 24; verticalCenter: parent.verticalCenter }
            text: head.entry.title || ""; elide: Text.ElideRight; textFormat: Text.PlainText
            color: "white"; font.pixelSize: 12
            style: Text.Raised; styleColor: Qt.rgba(0, .03, .1, .8)
        }
        CaptionButton {
            width: 20; height: 17
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            visible: head.entry.closable !== false
            opacity: head.hot || Kirigami.Settings.tabletMode ? 1 : 0
            hover: close.containsMouse ? 1 : 0
            pressed: close.pressed
            Behavior on opacity { NumberAnimation { duration: 120 } }
            Behavior on hover { NumberAnimation { duration: 140 } }
            MouseArea { id: close; anchors { fill: parent; margins: -4 } hoverEnabled: true; onClicked: { popup.endPeek(); popup.bar.tasks.requestClose(head.entry.index); } }
        }
    }

    Component {
        id: thumbs
        Row {
            spacing: 2
            Repeater {
                model: popup.entries
                Item {
                    id: thumb
                    required property var modelData
                    required property int index
                    readonly property bool hot: hover.hovered
                    width: 224; height: 162 + (player ? 28 : 0)
                    readonly property var player: popup.entries.length === 1 && popup.button ? players.playerForLauncherUrl(popup.button.model.LauncherUrlWithoutIcon, popup.button.model.AppPid) : null
                    onHotChanged: {
                        if (hot && !modelData.minimized) { peekTimer.id = modelData.id; popup.peeked ? (popup.peeked = modelData.id, Shell.peek([modelData.id])) : peekTimer.restart(); }
                        else if (hot) popup.endPeek();
                        else peekTimer.stop();
                    }
                    Rectangle {
                        anchors.fill: parent; radius: 4
                        opacity: thumb.hot || thumb.modelData.active ? 1 : 0
                        Behavior on opacity { NumberAnimation { duration: 140 } }
                        border.color: Qt.rgba(1, 1, 1, thumb.hot ? .75 : .4)
                        gradient: Gradient {
                            GradientStop { position: 0; color: Qt.rgba(1, 1, 1, thumb.hot ? .38 : .2) }
                            GradientStop { position: .5; color: Qt.rgba(1, 1, 1, .10) }
                            GradientStop { position: 1; color: Qt.rgba(.75, .92, 1, thumb.hot ? .34 : .14) }
                        }
                    }
                    Head { x: 8; y: 4; width: parent.width - 14; entry: thumb.modelData; hot: thumb.hot }
                    Item {
                        id: picture
                        x: 10; y: 32; width: 204; height: 120
                        PipeWire.PipeWireSourceItem {
                            id: cast
                            readonly property size size: streamSize
                            readonly property real k: size.width > 0 ? Math.min(picture.width / size.width, picture.height / size.height) : 1
                            anchors.centerIn: parent
                            width: size.width > 0 ? size.width * k : picture.width; height: size.height > 0 ? size.height * k : picture.height
                            nodeId: request.nodeId
                            // drawn once at half size and shrunk from there, else thin lines get lost
                            layer { enabled: ready; smooth: true; mipmap: true; textureSize: Qt.size(Math.max(1, size.width / 2), Math.max(1, size.height / 2)) }
                            opacity: ready ? 1 : 0   // not "visible": the picture only starts when the item is visible
                            TaskManager.ScreencastingRequest { id: request; uuid: popup.visible ? thumb.modelData.id : "" }
                        }
                        Rectangle { // until the picture is there
                            anchors { fill: parent; leftMargin: 14; rightMargin: 14 }
                            visible: !cast.ready
                            color: Qt.rgba(1, 1, 1, .25); border.color: Qt.rgba(1, 1, 1, .5); radius: 3
                            Kirigami.Icon { anchors.centerIn: parent; width: 48; height: 48; source: thumb.modelData.icon }
                        }
                        Rectangle { visible: cast.ready; anchors { fill: cast; margins: -1 } color: "transparent"; border.color: Qt.rgba(0, .05, .15, .55) }
                    }
                    Row { // music: buttons in the preview
                        visible: !!thumb.player
                        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 6 }
                        spacing: 3
                        Repeater {
                            model: [["media-skip-backward", "Previous", "canGoPrevious"], [thumb.player && thumb.player.playbackStatus === Mpris.PlaybackStatus.Playing ? "media-playback-pause" : "media-playback-start", "PlayPause", "canControl"], ["media-skip-forward", "Next", "canGoNext"]]
                            Rectangle {
                                required property var modelData
                                width: 30; height: 24; radius: 3
                                enabled: thumb.player && thumb.player[modelData[2]]
                                opacity: enabled ? 1 : .4
                                border.color: Qt.rgba(1, 1, 1, .6)
                                gradient: Gradient { GradientStop { position: 0; color: Qt.rgba(1, 1, 1, m.containsMouse ? .6 : .34) } GradientStop { position: 1; color: Qt.rgba(1, 1, 1, m.containsMouse ? .3 : .08) } }
                                Kirigami.Icon { anchors.centerIn: parent; width: 16; height: 16; source: parent.modelData[0] }
                                MouseArea { id: m; anchors.fill: parent; hoverEnabled: true; onClicked: thumb.player[parent.modelData[1]]() }
                            }
                        }
                    }
                    HoverHandler { id: hover }
                    TapHandler { onTapped: { popup.endPeek(); popup.bar.tasks.requestActivate(thumb.modelData.index); popup.close(); } }
                    TapHandler { acceptedButtons: Qt.MiddleButton; onTapped: { popup.endPeek(); popup.bar.tasks.requestClose(thumb.modelData.index); } }
                }
            }
        }
    }
    Component {
        id: names
        Column {
            Repeater {
                model: popup.entries
                Item {
                    id: row
                    required property var modelData
                    width: 260; height: 28
                    Rectangle { anchors.fill: parent; radius: 3; visible: rowHover.hovered; color: Qt.rgba(1, 1, 1, .25); border.color: Qt.rgba(1, 1, 1, .6) }
                    Head { x: 5; y: 2; width: parent.width - 10; entry: row.modelData; hot: rowHover.hovered }
                    HoverHandler { id: rowHover; onHoveredChanged: { if (hovered && !row.modelData.minimized) { peekTimer.id = row.modelData.id; peekTimer.restart(); } } }
                    TapHandler { onTapped: { popup.endPeek(); popup.bar.tasks.requestActivate(row.modelData.index); popup.close(); } }
                }
            }
        }
    }
}
