// SPDX-License-Identifier: GPL-2.0-or-later
// A white dial in a metal ring, as in the clock flyout of Windows 7
import QtQuick
Item {
    id: dial
    property date now
    property bool seconds: true
    readonly property real r: Math.min(width, height) / 2
    Canvas {
        anchors.fill: parent
        onWidthChanged: requestPaint()
        onPaint: {
            const g = getContext("2d"), r = dial.r; g.reset(); g.translate(r, r);
            let k = g.createLinearGradient(0, -r, 0, r);
            k.addColorStop(0, "#fdfeff"); k.addColorStop(.5, "#a9b9cd"); k.addColorStop(1, "#6f86a4");
            g.fillStyle = k; g.beginPath(); g.arc(0, 0, r - .5, 0, 2 * Math.PI); g.fill();
            g.strokeStyle = "#5c7391"; g.lineWidth = 1; g.stroke();
            k = g.createLinearGradient(0, -r, 0, r); k.addColorStop(0, "#7d93b0"); k.addColorStop(1, "#f4f8fd");
            g.fillStyle = k; g.beginPath(); g.arc(0, 0, r - 5, 0, 2 * Math.PI); g.fill();
            k = g.createLinearGradient(0, -r, 0, r); k.addColorStop(0, "#e9f1fa"); k.addColorStop(.45, "#ffffff"); k.addColorStop(1, "#dfe9f5");
            g.fillStyle = k; g.beginPath(); g.arc(0, 0, r - 7, 0, 2 * Math.PI); g.fill();
            for (let i = 0; i < 60; i++) {
                const big = i % 5 === 0, a = i * Math.PI / 30;
                g.strokeStyle = big ? "#3a4d68" : "#9db0c6"; g.lineWidth = big ? 2 : 1;
                g.beginPath(); g.moveTo(Math.sin(a) * (r - 10), -Math.cos(a) * (r - 10)); g.lineTo(Math.sin(a) * (r - (big ? 16 : 13)), -Math.cos(a) * (r - (big ? 16 : 13))); g.stroke();
            }
        }
    }
    component Hand: Rectangle {
        id: hand
        property real turn
        property real tail: 6
        property real len
        x: dial.r - width / 2; y: dial.r - len
        height: len + tail; radius: width / 2
        antialiasing: true
        transform: Rotation { origin { x: hand.width / 2; y: hand.len } angle: hand.turn }
    }
    Hand { width: 5; len: dial.r * .46; color: "#2b3c55"; turn: (dial.now.getHours() % 12 + dial.now.getMinutes() / 60) * 30 }
    Hand { width: 3.5; len: dial.r * .68; color: "#2b3c55"; turn: (dial.now.getMinutes() + dial.now.getSeconds() / 60) * 6 }
    Hand { visible: dial.seconds; width: 1.5; len: dial.r * .74; tail: 12; color: "#d02818"; turn: dial.now.getSeconds() * 6 }
    Rectangle { anchors.centerIn: parent; width: 8; height: 8; radius: 4; color: "#2b3c55"; border.color: "#fff" }
}
