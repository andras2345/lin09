// SPDX-License-Identifier: GPL-2.0-or-later
// Small drawings for the kinds of weather, on a 48 x 48 grid
import QtQuick
Canvas {
    id: pic
    property string kind: "cloudy"   // clear, partly, cloudy, fog, rain, snow, storm
    property bool day: true
    onKindChanged: requestPaint()
    onDayChanged: requestPaint()
    onWidthChanged: requestPaint()
    onPaint: {
        const g = getContext("2d"); g.reset(); const u = Math.min(width, height) / 48; g.scale(u, u);
        const sun = (x, y, r) => {
            if (!day) {
                const k = g.createLinearGradient(x - r, y - r, x + r, y + r); k.addColorStop(0, "#ffffff"); k.addColorStop(1, "#b9cbe6");
                g.fillStyle = k; g.beginPath(); g.arc(x, y, r, .9, 4.4); g.bezierCurveTo(x - r * .1, y - r * .35, x + r * .05, y + r * .55, x + r * .62, y + r * .78); g.closePath(); g.fill();
                return;
            }
            let k = g.createRadialGradient(x, y, r * .6, x, y, r * 2); k.addColorStop(0, "rgba(255,226,120,.75)"); k.addColorStop(1, "rgba(255,226,120,0)");
            g.fillStyle = k; g.beginPath(); g.arc(x, y, r * 2, 0, 7); g.fill();
            k = g.createRadialGradient(x - r * .35, y - r * .4, r * .1, x, y, r); k.addColorStop(0, "#fffbe0"); k.addColorStop(.5, "#ffd84a"); k.addColorStop(1, "#f7a015");
            g.fillStyle = k; g.beginPath(); g.arc(x, y, r, 0, 7); g.fill();
        };
        const cloud = (x, y, s, top, bottom) => {
            g.save(); g.translate(x, y); g.scale(s, s);
            const k = g.createLinearGradient(0, -14, 0, 8); k.addColorStop(0, top); k.addColorStop(1, bottom);
            g.fillStyle = k; g.beginPath();
            g.moveTo(-14, 8); g.bezierCurveTo(-22, 8, -22, -3, -14, -3); g.bezierCurveTo(-14, -12, -2, -16, 2, -8); g.bezierCurveTo(8, -13, 17, -8, 14, -1); g.bezierCurveTo(21, -1, 21, 8, 14, 8);
            g.closePath(); g.fill(); g.strokeStyle = "rgba(60,85,120,.35)"; g.lineWidth = .7; g.stroke(); g.restore();
        };
        const drops = (n, color, len) => { g.strokeStyle = color; g.lineWidth = 2; g.lineCap = "round"; for (let i = 0; i < n; i++) { const x = 14 + i * 20 / (n - 1), y = 35 + (i % 2) * 3; g.beginPath(); g.moveTo(x, y); g.lineTo(x - len * .4, y + len); g.stroke(); } };
        switch (kind) {
        case "clear": sun(24, 24, 12); break;
        case "partly": sun(30, 17, 9); cloud(21, 28, .95, "#ffffff", "#c9d8ea"); break;
        case "cloudy": cloud(31, 18, .75, "#dfe8f3", "#a9bbd2"); cloud(21, 28, 1, "#ffffff", "#c3d2e5"); break;
        case "fog": cloud(24, 18, .95, "#eef3f9", "#b9c7d8"); g.strokeStyle = "rgba(235,242,250,.95)"; g.lineWidth = 2.4; g.lineCap = "round"; for (const [a, b, y] of [[8, 40, 31], [12, 36, 36.5], [9, 39, 42]]) { g.beginPath(); g.moveTo(a, y); g.lineTo(b, y); g.stroke(); } break;
        case "rain": cloud(24, 20, 1.05, "#e6edf6", "#93a9c4"); drops(4, "#6fc0ff", 7); break;
        case "storm": cloud(24, 19, 1.05, "#c4cede", "#6d7f9a"); drops(3, "#6fc0ff", 6); g.fillStyle = "#ffd32e"; g.strokeStyle = "#e08a00"; g.lineWidth = .6; g.beginPath(); g.moveTo(26, 24); g.lineTo(18, 35); g.lineTo(23, 35); g.lineTo(20, 45); g.lineTo(31, 31); g.lineTo(25.5, 31); g.lineTo(30, 24); g.closePath(); g.fill(); g.stroke(); break;
        case "snow": cloud(24, 19, 1.05, "#ffffff", "#b4c6dc"); g.fillStyle = "#fff"; for (const [x, y] of [[13, 34], [20, 39], [27, 34], [34, 39], [17, 44], [30, 44]]) { g.beginPath(); g.arc(x, y, 1.9, 0, 7); g.fill(); } break;
        }
    }
}
