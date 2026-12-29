// SPDX-License-Identifier: GPL-2.0-or-later
// A round measuring instrument from 0 to 100 percent, on a 100 x 100 grid with the centre at 0, 0
import QtQuick
import QtQuick.Shapes

Item {
    id: dial
    property real value: 0
    property string sign: "cpu"
    readonly property real u: width / 100
    readonly property real from: -135       // degrees, 0 is up
    readonly property real sweep: 270

    Canvas {
        anchors.fill: parent
        onWidthChanged: requestPaint()
        onPaint: {
            const g = getContext("2d"), full = 2 * Math.PI, rad = d => (d - 90) * Math.PI / 180;
            g.reset(); g.translate(width / 2, height / 2); g.scale(dial.u, dial.u);
            const disc = (r, fill) => { g.fillStyle = fill; g.beginPath(); g.arc(0, 0, r, 0, full); g.fill(); };
            for (let i = 0; i < 4; i++) disc(49.8 - i * .8, "rgba(0,10,30," + (.07 + i * .05) + ")");
            let k = g.createLinearGradient(-24, -46, 24, 46); k.addColorStop(0, "#ffffff"); k.addColorStop(.35, "#c3cad3"); k.addColorStop(.62, "#6f7883"); k.addColorStop(1, "#d6dce3"); disc(47, k);
            k = g.createLinearGradient(0, -42, 0, 42); k.addColorStop(0, "#4b545f"); k.addColorStop(1, "#f5f7fa"); disc(42.4, k);
            k = g.createRadialGradient(0, -14, 2, 0, 0, 42); k.addColorStop(0, "#ffffff"); k.addColorStop(.75, "#f1f2f4"); k.addColorStop(1, "#d2d6db"); disc(40.8, k);
            // the coloured scale: quiet, busy, very busy
            g.lineWidth = 6;
            for (const [a, b, c] of [[0, 60, "#9fc56a"], [60, 85, "#f2b63c"], [85, 100, "#dc3a22"]]) { g.strokeStyle = c; g.beginPath(); g.arc(0, 0, 35.5, rad(dial.from + a * dial.sweep / 100), rad(dial.from + b * dial.sweep / 100)); g.stroke(); }
            for (let i = 0; i <= 20; i++) {
                const a = (dial.from + i * dial.sweep / 20) * Math.PI / 180, big = i % 2 === 0;
                g.strokeStyle = big ? "#2a3038" : "rgba(42,48,56,.55)"; g.lineWidth = big ? 1.5 : .8;
                g.beginPath(); g.moveTo(Math.sin(a) * 39, -Math.cos(a) * 39); g.lineTo(Math.sin(a) * (big ? 30.5 : 33), -Math.cos(a) * (big ? 30.5 : 33)); g.stroke();
            }
            // a chip or a memory module
            g.translate(0, -15); g.strokeStyle = g.fillStyle = "#59626e"; g.lineWidth = 1.3;
            if (dial.sign === "cpu") {
                g.strokeRect(-5, -5, 10, 10); g.fillRect(-2.6, -2.6, 5.2, 5.2);
                for (const p of [-3, 0, 3]) for (const s of [-1, 1]) { g.beginPath(); g.moveTo(p, s * 5); g.lineTo(p, s * 7.6); g.moveTo(s * 5, p); g.lineTo(s * 7.6, p); g.stroke(); }
            } else {
                g.strokeRect(-9, -4, 18, 7);
                for (const p of [-6.8, -2, 2.8]) g.fillRect(p, -2.2, 4, 3.4);
                for (let p = -7.6; p <= 7.6; p += 2.53) { g.beginPath(); g.moveTo(p, 3); g.lineTo(p, 5.4); g.stroke(); }
            }
        }
    }
    Rectangle {
        anchors { horizontalCenter: parent.horizontalCenter; verticalCenter: parent.verticalCenter; verticalCenterOffset: 25 * dial.u }
        width: 27 * dial.u; height: 13 * dial.u; radius: 2 * dial.u
        gradient: Gradient { GradientStop { position: 0; color: "#1f252d" } GradientStop { position: 1; color: "#3b444f" } }
        border { width: 1; color: "#9aa4af" }
        Text { anchors.centerIn: parent; text: String(Math.round(dial.value)).padStart(2, "0") + "%"; color: "#ffffff"; font { pixelSize: 10 * dial.u; weight: Font.DemiBold } }
    }
    readonly property real wanted: from + value * sweep / 100
    property real angle: from
    onWantedChanged: { // every step of a moving needle draws the whole desktop anew, so it jumps when the change is small
        move.stop();
        if (Math.abs(wanted - angle) < 12)
            angle = wanted;
        else
            move.start();
    }
    NumberAnimation { id: move; target: dial; property: "angle"; to: dial.wanted; duration: 220; easing.type: Easing.OutCubic }
    Repeater { // the needle and its shadow
        model: 2
        Shape {
            id: needle
            required property int index
            x: dial.width / 2 + (index ? 0 : .8 * dial.u); y: dial.height / 2 + (index ? 0 : 1.6 * dial.u)
            preferredRendererType: Shape.CurveRenderer
            transform: [Rotation { angle: dial.angle }, Scale { xScale: dial.u; yScale: dial.u }]
            ShapePath { strokeColor: "transparent"; strokeWidth: -1; fillColor: needle.index ? "#d5360f" : "#38000000"; PathSvg { path: "M-2 9L-.6-33L0-35L.6-33L2 9Z" } }
        }
    }
    Rectangle { anchors.centerIn: parent; width: 13 * dial.u; height: width; radius: width / 2; gradient: Gradient { GradientStop { position: 0; color: "#6c7682" } GradientStop { position: 1; color: "#1d232b" } } border { width: 1; color: "#12161c" } }
    Canvas { // the glass over it
        anchors.fill: parent
        onWidthChanged: requestPaint()
        onPaint: {
            const g = getContext("2d"); g.reset(); g.translate(width / 2, height / 2); g.scale(dial.u, dial.u);
            const k = g.createLinearGradient(0, -40, 0, -2); k.addColorStop(0, "rgba(255,255,255,.7)"); k.addColorStop(1, "rgba(255,255,255,.05)");
            g.fillStyle = k; g.beginPath(); g.moveTo(-39, -8); g.quadraticCurveTo(0, -24, 39, -8); g.arc(0, 0, 39.8, -.2, Math.PI + .2, true); g.closePath(); g.fill();
        }
    }
}
