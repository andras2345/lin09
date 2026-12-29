// SPDX-License-Identifier: GPL-2.0-or-later
// Lin09's Start button: a glass ball with the three leaves in it. It lights up under the pointer.
import QtQuick
import QtQuick.Shapes

Item {
    id: orb
    property real size: 39
    property bool lit: false
    property bool down: false
    width: size; height: size

    Rectangle { // light around it
        anchors.centerIn: parent
        width: orb.size * 1.36; height: width; radius: width / 2
        opacity: orb.lit ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: orb.lit ? 220 : 420 } }
        gradient: null
        color: "transparent"
        Canvas {
            anchors.fill: parent
            onPaint: {
                const g = getContext("2d"), r = width / 2; g.reset();
                const k = g.createRadialGradient(r, r, r * .55, r, r, r);
                k.addColorStop(0, "rgba(140,225,255,.95)"); k.addColorStop(.45, "rgba(110,210,255,.45)"); k.addColorStop(1, "rgba(110,210,255,0)");
                g.fillStyle = k; g.fillRect(0, 0, width, height);
            }
        }
    }
    component Ball: Canvas {
        property var body: []
        anchors.fill: parent
        onPaint: {
            const g = getContext("2d"), r = width / 2; g.reset(); g.translate(r, r);
            const disc = (rad, fill) => { g.fillStyle = fill; g.beginPath(); g.arc(0, 0, rad, 0, 2 * Math.PI); g.fill(); };
            disc(r - .3, "rgba(255,255,255,.42)");
            disc(r - 1.3, "#0b2f66");
            let k = g.createRadialGradient(0, r * .55, r * .1, 0, r * .1, r * 1.05);
            k.addColorStop(0, body[0]); k.addColorStop(.38, body[1]); k.addColorStop(.8, body[2]); k.addColorStop(1, body[3]);
            disc(r - 2.2, k);
            g.save(); g.beginPath(); g.arc(0, 0, r - 2.2, 0, 2 * Math.PI); g.clip();
            // light from below, gloss from above
            k = g.createRadialGradient(0, r * .92, 0, 0, r * .92, r * .95);
            k.addColorStop(0, "rgba(170,242,255,.95)"); k.addColorStop(.5, "rgba(90,200,250,.4)"); k.addColorStop(1, "rgba(90,190,250,0)");
            g.fillStyle = k; g.fillRect(-r, -r, 2 * r, 2 * r);
            k = g.createLinearGradient(0, -r + 2, 0, 0);
            k.addColorStop(0, "rgba(255,255,255,.72)"); k.addColorStop(.75, "rgba(255,255,255,.20)"); k.addColorStop(1, "rgba(255,255,255,.10)");
            g.fillStyle = k; g.beginPath(); g.ellipse(-r * .80, -r * 1.02, r * 1.60, r * 1.05); g.fill();
            g.restore();
        }
    }
    Ball { body: ["#58b4f0", "#2272c4", "#103f90", "#0b2c6c"] }
    Ball { body: ["#a6ecff", "#3da5ee", "#1a66c4", "#1450a6"]; opacity: orb.lit ? 1 : 0; Behavior on opacity { NumberAnimation { duration: orb.lit ? 220 : 420 } } }
    // three leaves, coloured
    Item {
        id: leaves
        anchors.centerIn: parent
        width: orb.size * .66; height: width
        readonly property real u: width / 100
        Repeater {
            model: [["#e2f6ff", "#7cc8ff", 0], ["#d4f7a8", "#62c028", 120], ["#ffe3a0", "#ff9420", 240]]
            Shape {
                required property var modelData
                anchors.fill: parent
                rotation: modelData[2]
                preferredRendererType: Shape.CurveRenderer
                ShapePath {
                    strokeWidth: 0; strokeColor: "transparent"
                    fillGradient: LinearGradient { x1: 50 * leaves.u; y1: 0; x2: 50 * leaves.u; y2: 46 * leaves.u
                        GradientStop { position: 0; color: modelData[0] } GradientStop { position: 1; color: modelData[1] } }
                    startX: 50 * leaves.u; startY: 44 * leaves.u
                    PathCubic { control1X: 30 * leaves.u; control1Y: 34 * leaves.u; control2X: 30 * leaves.u; control2Y: 12 * leaves.u; x: 50 * leaves.u; y: -2 * leaves.u }
                    PathCubic { control1X: 70 * leaves.u; control1Y: 12 * leaves.u; control2X: 70 * leaves.u; control2Y: 34 * leaves.u; x: 50 * leaves.u; y: 44 * leaves.u }
                }
            }
        }
        Rectangle { anchors.centerIn: parent; width: 13 * leaves.u; height: width; radius: width / 2; color: "white" }
    }
    Rectangle { anchors { fill: parent; margins: 2 } radius: width / 2; color: "#001a40"; opacity: orb.down ? .28 : 0 }
}
