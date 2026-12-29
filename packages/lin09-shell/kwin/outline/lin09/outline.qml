// SPDX-License-Identifier: GPL-2.0-or-later
// Aero Snap: when a dragged window touches an edge of the screen, light spreads from the pointer and a sheet of glass grows
// out of it, up to the place that the window will take. Away from the edge the sheet goes back into the pointer; when the
// window is let go it fades below it.
//
// KWin shows its outline above all windows. The sheet belongs under the dragged one, so it leaves the window's place out.
import QtQuick
import org.kde.kirigami as Kirigami
import org.kde.kwin as KWin

QtObject {
    id: root

    readonly property bool active: outline.active
    readonly property rect target: outline.geometry
    readonly property int time: Kirigami.Units.longDuration * 1.25 // a quarter of a second
    property rect from       ///< where the sheet comes from
    property rect to         ///< and where it goes
    property real grown: 0   ///< how far it is, 0 to 1
    property rect hole       ///< the dragged window

    readonly property var dragged: active ? KWin.Workspace.activeWindow : null
    readonly property rect place: dragged ? dragged.frameGeometry : Qt.rect(0, 0, 0, 0)
    onPlaceChanged: if (dragged) hole = place

    function between(a, b) { return a + (b - a) * grown; }
    function sheet() { return Qt.rect(between(from.x, to.x), between(from.y, to.y), between(from.width, to.width), between(from.height, to.height)); }
    function pointer() { return Qt.rect(KWin.Workspace.cursorPos.x - 12, KWin.Workspace.cursorPos.y - 12, 24, 24); }

    onActiveChanged: {
        if (active) {
            const screen = KWin.Workspace.screenAt(Qt.point(target.x + target.width / 2, target.y + target.height / 2)).geometry;
            window.x = screen.x, window.y = screen.y, window.width = screen.width, window.height = screen.height;
            fade.stop();
            glass.opacity = 1;
            move(window.visible ? sheet() : pointer(), target);
            window.visible = true;
            light.x = KWin.Workspace.cursorPos.x - window.x;
            light.y = KWin.Workspace.cursorPos.y - window.y;
            spread.restart();
        } else if (KWin.Workspace.activeWindow && KWin.Workspace.activeWindow.move) {
            move(sheet(), pointer());
            vanish(.7);
        } else {
            vanish(.4); // the window is on its way to the place
        }
    }
    onTargetChanged: if (active && window.visible) move(sheet(), target)
    function move(a, b) {
        growing.stop();
        from = a, to = b, grown = 0;
        growing.start();
    }

    function vanish(part) {
        fading.duration = time * part;
        fade.restart();
    }

    property NumberAnimation growing: NumberAnimation { target: root; property: "grown"; from: 0; to: 1; duration: root.time; easing.type: Easing.OutCubic }
    property SequentialAnimation fade: SequentialAnimation {
        NumberAnimation { id: fading; target: glass; property: "opacity"; to: 0; easing.type: Easing.OutQuad }
        ScriptAction { script: window.visible = false }
    }
    property NumberAnimation spread: NumberAnimation { target: light; property: "size"; from: 0; to: 1; duration: root.time * 1.4; easing.type: Easing.OutQuad }

    property Window view: Window {
        id: window
        readonly property bool __kwin_outline: true // KWin's mark for it
        flags: Qt.BypassWindowManagerHint | Qt.FramelessWindowHint | Qt.WindowTransparentForInput
        color: "transparent"
        onSceneGraphError: (error, message) => console.warn("outline:", message)

        Item { // the light at the pointer
            id: light
            property real size: 1
            opacity: 1 - size
            Repeater {
                model: [{ r: 46, a: .10 }, { r: 34, a: .14 }, { r: 22, a: .20 }, { r: 12, a: .34 }]
                Rectangle {
                    required property var modelData
                    width: 2 * modelData.r * (.3 + .7 * light.size); height: width; radius: width / 2; x: -radius; y: -radius
                    color: Qt.rgba(.86, .95, 1, modelData.a)
                }
            }
            Rectangle {
                width: 16 + 96 * light.size; height: width; radius: width / 2; x: -radius; y: -radius
                color: "transparent"
                border { color: Qt.rgba(.92, .98, 1, .9); width: 1 + 2 * (1 - light.size) }
            }
        }
        Item {
            id: glass
            readonly property rect sheet: { const s = root.sheet(); return Qt.rect(s.x - window.x, s.y - window.y, s.width, s.height); }
            readonly property rect hole: Qt.rect(root.hole.x - window.x, root.hole.y - window.y, root.hole.width, root.hole.height)
            anchors.fill: parent
            Repeater { // above, below, left and right of the dragged window
                model: [Qt.rect(0, 0, glass.width, glass.hole.y), Qt.rect(0, glass.hole.y + glass.hole.height, glass.width, glass.height),
                    Qt.rect(0, glass.hole.y, glass.hole.x, glass.hole.height), Qt.rect(glass.hole.x + glass.hole.width, glass.hole.y, glass.width, glass.hole.height)]
                Item {
                    id: part
                    required property rect modelData
                    x: modelData.x; y: modelData.y; width: Math.max(0, modelData.width); height: Math.max(0, modelData.height)
                    clip: true
                    Rectangle {
                        readonly property int inset: Math.min(7, glass.sheet.width / 6)
                        x: glass.sheet.x - part.x + inset; y: glass.sheet.y - part.y + inset
                        width: glass.sheet.width - 2 * inset; height: glass.sheet.height - 2 * inset
                        radius: inset
                        border.color: Qt.rgba(.03, .13, .26, .7)
                        gradient: Gradient {
                            GradientStop { position: 0; color: Qt.rgba(1, 1, 1, .42) }
                            GradientStop { position: .1; color: Qt.rgba(.75, .89, 1, .26) }
                            GradientStop { position: 1; color: Qt.rgba(.62, .82, 1, .24) }
                        }
                        Rectangle { anchors { fill: parent; margins: 1 } radius: parent.radius - 1; color: "transparent"; border.color: Qt.rgba(1, 1, 1, .85) }
                        Rectangle { anchors { fill: parent; margins: 2 } radius: parent.radius - 2; color: "transparent"; border.color: Qt.rgba(1, 1, 1, .28) }
                        Rectangle { anchors { fill: parent; margins: 3 } radius: parent.radius - 3; color: "transparent"; border.color: Qt.rgba(1, 1, 1, .14) }
                    }
                }
            }
        }
    }
}
