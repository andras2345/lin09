// SPDX-License-Identifier: GPL-2.0-or-later
// The upright slider of the volume window and of the Volume Mixer: a wedge, and a handle of blue glass that points at it.
import QtQuick
import QtQuick.Shapes

Item {
    id: slider
    property int value: 0               // percent
    property real level: 0              // what is playing right now, 0 to 1
    property bool muted: false
    property string name: "Volume"
    property real limit: -1             // percent: a line at the volume of the device, -1 for none
    property bool strong: true          // the wedge of the device; those of programs are lighter
    signal moved(int percent)
    signal released()
    property bool keyboard: false       // the last input came from the keyboard: the dotted line shows
    implicitWidth: 34
    implicitHeight: 128
    activeFocusOnTab: true
    onActiveFocusChanged: if (!activeFocus) keyboard = false; else if (focusReason === Qt.TabFocusReason || focusReason === Qt.BacktabFocusReason) keyboard = true
    opacity: enabled ? 1 : .4
    Accessible.role: Accessible.Slider
    Accessible.name: name
    Accessible.description: value + "%"
    Accessible.onIncreaseAction: go(value + 2)
    Accessible.onDecreaseAction: go(value - 2)

    function go(percent) {
        const v = Math.max(0, Math.min(100, Math.round(percent)));
        if (v !== value || muted) {
            moved(v);
            released();
        }
    }
    Keys.onPressed: event => {
        const to = { [Qt.Key_Up]: value + 1, [Qt.Key_Down]: value - 1, [Qt.Key_PageUp]: value + 10, [Qt.Key_PageDown]: value - 10, [Qt.Key_Home]: 100, [Qt.Key_End]: 0 }[event.key];
        if (to !== undefined) {
            keyboard = true;
            go(to);
            event.accepted = true;
        }
    }

    readonly property real way: height - 14             // from the middle of the handle at 100 to the one at 0
    readonly property real at: 7 + way * (1 - value / 100)

    component Dots: Image {
        fillMode: Image.Tile
        smooth: false
        source: "data:image/svg+xml,<svg xmlns='http://www.w3.org/2000/svg' width='2' height='2'><path d='M0 0h1v1H0zM1 1h1v1H1z'/></svg>"
    }
    Item { // the dotted line of the keyboard
        visible: slider.activeFocus && slider.keyboard
        anchors { fill: parent; margins: -4 }
        Dots { width: parent.width; height: 1 }
        Dots { width: parent.width; height: 1; y: parent.height - 1 }
        Dots { width: 1; height: parent.height }
        Dots { width: 1; height: parent.height; x: parent.width - 1 }
    }
    Rectangle { // the groove
        x: 7; y: 5; width: 4; height: slider.way + 4
        border.color: "#b9bdc2"; color: "#eceef0"
        Rectangle { // what is playing
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 1 }
            height: (parent.height - 2) * Math.min(1, slider.level) * slider.value / 100
            gradient: Gradient {
                GradientStop { position: 0; color: "#8fe08a" }
                GradientStop { position: 1; color: "#27a428" }
            }
        }
    }
    Shape {
        x: 15; y: 7; width: 16; height: slider.way
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: "transparent"; fillColor: slider.strong ? "#cfdbe5" : "#e6eaee"
            startX: 0; startY: slider.way
            PathLine { x: 0; y: 0 }
            PathLine { x: 13; y: 0 }
            PathLine { x: 0; y: slider.way }
        }
    }
    Repeater { // marks at the top, in the middle and at the bottom
        model: 3
        Rectangle { required property int index; x: 15; y: Math.round(7 + slider.way * index / 2); width: 16; height: 1; color: "#c3cad1" }
    }
    Rectangle { // the volume of the device, across all sliders of the Volume Mixer
        visible: slider.limit >= 0
        x: -parent.x; width: parent.parent?.width ?? 0; height: 1
        y: Math.round(7 + slider.way * (1 - slider.limit / 100))
        color: "#b7cbd9"
    }
    Shape {
        id: handle
        x: 2; y: Math.round(slider.at) - 6; width: 21; height: 13
        preferredRendererType: Shape.CurveRenderer
        readonly property bool lit: slider.activeFocus || area.containsMouse || area.pressed      // the others are white
        ShapePath {
            strokeColor: handle.lit ? "#1d6fa5" : "#7d858d"; strokeWidth: 1
            fillGradient: LinearGradient {
                y1: 0; y2: 13
                GradientStop { position: 0; color: handle.lit ? "#eefaff" : "#ffffff" }
                GradientStop { position: .48; color: handle.lit ? "#c3ecfb" : "#f3f4f5" }
                GradientStop { position: .52; color: handle.lit ? "#8bdaf8" : "#dfe2e5" }
                GradientStop { position: 1; color: handle.lit ? "#c0f1ff" : "#eceef0" }
            }
            PathSvg { path: "M2.500 .5H14.500L20.500 6.500 14.500 12.500H2.500Q.5 12.500 .5 10.500V2.500Q.5 .5 2.500 .5Z" }
        }
    }
    MouseArea {
        id: area
        anchors { fill: parent; margins: -4 }
        hoverEnabled: true
        preventStealing: true
        function set(y) {
            const v = Math.max(0, Math.min(100, Math.round(100 * (1 - (y - 4 - 7) / slider.way))));
            if (v !== slider.value || slider.muted)
                slider.moved(v);
        }
        onPressed: event => { slider.keyboard = false; slider.forceActiveFocus(Qt.MouseFocusReason); set(event.y); }
        onPositionChanged: event => { if (pressed) set(event.y); }
        onReleased: slider.released()
        onWheel: event => slider.go(slider.value + (event.angleDelta.y > 0 ? 2 : -2))
    }
}
