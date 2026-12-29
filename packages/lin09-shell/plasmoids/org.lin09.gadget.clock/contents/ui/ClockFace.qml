// SPDX-License-Identifier: GPL-2.0-or-later
// The eight dials of the clock with their hands, on a 120 x 120 grid with the centre at 0, 0
import QtQuick
import QtQuick.Shapes

Item {
    id: clock
    readonly property int count: 8
    property int face: 0        // night, classic, station, Roman, flower, glass, diner, chronograph
    property date time
    property bool seconds: true
    property string name: ""
    readonly property real u: Math.min(width, height) / 120
    readonly property int hour: time.getHours()
    readonly property int minute: time.getMinutes()
    readonly property int second: time.getSeconds()
    implicitWidth: 146; implicitHeight: 146

    // the shapes of the hands point to twelve o'clock; second: 7 has its own small dial for the seconds
    readonly property var hands: [
        { hour: "M-2-26Q0-28.5 2-26V3H-2Z", minute: "M-1.3-39Q0-41 1.3-39V3H-1.3Z", second: "M-.55-42H.55V9H-.55Z", color: "#fff", tint: "#ff5a3c", cap: 3.4 },
        { hour: "M-2.3 6L-1.7-26L0-28L1.7-26L2.3 6Z", minute: "M-1.9 7L-1-39.5L0-42L1-39.5L1.9 7Z", second: "M-.8 11L-.35-42H.35L.8 11Z", color: "#141414", tint: "#c8161d", cap: 2.8 },
        { hour: "M-2.6 9L-2-28H2L2.6 9Z", minute: "M-2.1 9L-1.5-44H1.5L2.1 9Z", second: "M-.6 12V-26.2A4.6 4.6 0 0 1-.5-35.3V-42H.5V-35.3A4.6 4.6 0 0 1 .6-26.2V12ZM0-33.4A2.6 2.6 0 0 0 0-28.2A2.6 2.6 0 0 0 0-33.4Z", color: "#17191c", tint: "#1b78c2", cap: 3 },
        { hour: "M-1.1 7L-.8-13C-5.6-15-4.4-20.5 0-28C4.4-20.5 5.6-15 .8-13L1.1 7Z", minute: "M-1 8L-.7-25C-4-27-3-33 0-42.5C3-33 4-27 .7-25L1 8Z", second: "M-.4 12L-.25-40H.25L.4 12Z", color: "#1d2f6b", tint: "#8a1a12", cap: 2.6 },
        { hour: "M0 5C-4.6-4-4.4-14 0-22C4.4-14 4.6-4 0 5Z", minute: "M0 5C-3.4-8-3.2-22 0-33C3.2-22 3.4-8 0 5Z", second: "M-.45 8V-32H.45V8Z", color: "#2f7d32", tint: "#d8265f", cap: 3.2 },
        { hour: "M-1.7 4V-27H1.7V4Z", minute: "M-1.3 4V-42H1.3V4Z", second: "M-.5 9V-44H.5V9Z", color: "#fff", tint: "#8fe0ff", cap: 3 },
        { hour: "M-2.6 4L-1.6-15L-3.4-17L0-27L3.4-17L1.6-15L2.6 4Z", minute: "M-2 4L-1.2-27L-2.6-29L0-39L2.6-29L1.2-27L2 4Z", second: "M-.6 10L-.3-38H.3L.6 10Z", color: "#111", tint: "#d11a10", cap: 3.2 },
        { hour: "M-2 5L-2.3-17L0-28L2.3-17L2 5Z", minute: "M-1.6 6L-1.9-29L0-44L1.9-29L1.6 6Z", second: "", color: "#f4f7fb", tint: "#ffb01f", cap: 3 }
    ]
    readonly property var look: hands[face] ?? hands[0]

    Canvas {
        id: dial
        readonly property int face: clock.face
        readonly property int day: clock.time.getDay()
        onFaceChanged: requestPaint()
        onDayChanged: if (face === 7) requestPaint()
        anchors.centerIn: parent
        width: 120 * clock.u; height: width
        onWidthChanged: requestPaint()
        onPaint: {
            const g = getContext("2d"), u = clock.u, full = 2 * Math.PI;
            g.reset(); g.translate(width / 2, height / 2); g.scale(u, u);
            g.textAlign = "center"; g.textBaseline = "middle";
            const disc = (r, fill, x, y) => { g.fillStyle = fill; g.beginPath(); g.arc(x || 0, y || 0, r, 0, full); g.fill(); };
            const down = (r, ...stops) => { const k = g.createLinearGradient(-r * .5, -r, r * .5, r); for (const [at, c] of stops) k.addColorStop(at, c); return k; };
            const round = (r, y, ...stops) => { const k = g.createRadialGradient(0, y, 2, 0, y * .3, r); for (const [at, c] of stops) k.addColorStop(at, c); return k; };
            const mark = (a, from, to, w, c) => { g.strokeStyle = c; g.lineWidth = w; g.beginPath(); g.moveTo(Math.sin(a) * from, -Math.cos(a) * from); g.lineTo(Math.sin(a) * to, -Math.cos(a) * to); g.stroke(); };
            const marks = (n, from, to, w, c, skip) => { for (let i = 0; i < n; i++) if (!skip || i % skip) mark(i * full / n, from, to, w, c); };
            const numbers = (list, r, font, c, turned) => {
                g.font = font; g.fillStyle = c;
                list.forEach((t, i) => { if (t === "") return; const a = (i + 1) * full / list.length; g.save(); g.translate(Math.sin(a) * r, -Math.cos(a) * r + (turned ? 0 : .6)); if (turned) g.rotate(a); g.fillText(t, 0, 0); g.restore(); });
            };
            const shade = () => { for (let i = 0; i < 4; i++) disc(59.6 - i * .8, "rgba(0,10,30," + (.07 + i * .05) + ")"); };

            switch (face) {
            case 1: // classic: black ring, cream dial
                shade();
                disc(57, down(57, [0, "#7b7b7b"], [.3, "#1f1f1f"], [.65, "#050505"], [1, "#4b4b4b"]));
                disc(51.4, down(52, [0, "#000"], [1, "#6a6a6a"]));
                disc(50, round(56, -12, [0, "#fffef9"], [.6, "#f6f2e5"], [1, "#d5cfbd"]));
                marks(60, 48, 45.6, .8, "#3a3833", 5); marks(12, 48, 43.6, 1.8, "#1b1a18");
                numbers([1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12], 36.4, "500 11px 'Noto Sans'", "#1b1a18");
                break;
            case 2: // station: bars on white
                shade();
                disc(57, down(57, [0, "#f7f9fb"], [.4, "#b4bcc6"], [.7, "#7f8995"], [1, "#d3d9e0"]));
                disc(52.4, "#59626d"); disc(51.4, round(56, -14, [0, "#ffffff"], [.8, "#f6f7f9"], [1, "#e2e6ea"]));
                marks(60, 48.6, 45, 1.3, "#17191c", 5); marks(12, 48.6, 38, 3.4, "#17191c");
                break;
            case 3: { // Roman numerals in brass
                shade();
                disc(57, down(57, [0, "#fff6cf"], [.3, "#d9ab43"], [.6, "#8c6315"], [1, "#f1d58b"]));
                disc(53, down(53, [0, "#7a5510"], [1, "#fbe7ab"]));
                disc(51.2, round(58, -12, [0, "#fffdf3"], [.7, "#f8efd6"], [1, "#e3d3a6"]));
                g.strokeStyle = "#5d4a22"; g.lineWidth = .5;
                for (const r of [49, 46, 28.5]) { g.beginPath(); g.arc(0, 0, r, 0, full); g.stroke(); }
                marks(60, 49, 46, .5, "#5d4a22", 5); marks(12, 49, 46, 1.6, "#3b2c0d");
                numbers(["I", "II", "III", "IIII", "V", "VI", "VII", "VIII", "IX", "X", "XI", "XII"], 37.2, "700 10.5px 'Liberation Serif'", "#2e230c", true);
                break;
            }
            case 4: { // a flower
                for (const [n, r, l, w, a, b, off] of [[8, 34, 25, 15.5, "#d92f73", "#f77fae", .5], [8, 31, 26, 15, "#f0538f", "#ffc1d8", 0]])
                    for (let i = 0; i < n; i++) {
                        g.save(); g.rotate((i + off) * full / n);
                        const k = g.createLinearGradient(0, -r - l, 0, -r + l); k.addColorStop(0, b); k.addColorStop(1, a);
                        g.fillStyle = k; g.strokeStyle = "rgba(140,10,60,.35)"; g.lineWidth = .7;
                        g.beginPath(); g.moveTo(0, -10); g.bezierCurveTo(-w * 1.25, -r, -w, -r - l, 0, -r - l + 1.5); g.bezierCurveTo(w, -r - l, w * 1.25, -r, 0, -10); g.fill(); g.stroke();
                        g.restore();
                    }
                disc(37.2, "rgba(120,0,50,.25)");
                disc(36, round(40, -12, [0, "#fffbd6"], [.55, "#ffe46b"], [1, "#f3ae1c"]));
                for (let i = 0; i < 12; i++) { const a = i * full / 12; disc(i % 3 ? 1.3 : 2.3, i % 3 ? "#b8730a" : "#8a4b00", Math.sin(a) * 31, -Math.cos(a) * 31); }
                break;
            }
            case 5: // glass
                shade();
                disc(57, down(57, [0, "rgba(255,255,255,.95)"], [.5, "rgba(190,220,245,.55)"], [1, "rgba(255,255,255,.85)"]));
                g.globalCompositeOperation = "destination-out"; disc(53.4, "#000"); g.globalCompositeOperation = "source-over";
                disc(53.4, down(53, [0, "rgba(120,170,215,.62)"], [.5, "rgba(30,85,140,.5)"], [1, "rgba(12,48,92,.6)"]));
                g.strokeStyle = "rgba(0,30,70,.5)"; g.lineWidth = .8; g.beginPath(); g.arc(0, 0, 53, 0, full); g.stroke();
                marks(60, 49, 47, .8, "rgba(255,255,255,.65)", 5); marks(12, 49, 43, 1.7, "#fff");
                numbers(["", "", 3, "", "", 6, "", "", 9, "", "", 12], 34.5, "300 14px 'Noto Sans'", "#fff");
                break;
            case 6: // diner: red ring and a chequered band
                shade();
                disc(57, down(57, [0, "#ffb3a7"], [.28, "#e0281a"], [.65, "#8d0a02"], [1, "#f2705f"]));
                disc(51.6, down(52, [0, "#6b7480"], [.5, "#ffffff"], [1, "#a8b1bc"]));
                disc(50, "#fff");
                for (let ring = 0; ring < 2; ring++)
                    for (let i = 0; i < 48; i++)
                        if ((i + ring) % 2) { const a = i * full / 48; g.fillStyle = "#141414"; g.beginPath(); g.arc(0, 0, 49.4 - ring * 4, a, a + full / 48); g.arc(0, 0, 45.4 - ring * 4, a + full / 48, a, true); g.fill(); }
                disc(40.6, "#c81a0f"); disc(39.4, round(44, -10, [0, "#ffffff"], [1, "#efe6d2"]));
                numbers(["", "", 3, "", "", 6, "", "", 9, "", "", 12], 28.6, "900 15px 'Noto Sans'", "#c81a0f");
                for (let i = 0; i < 12; i++) if (i % 3) { const a = i * full / 12; disc(1.7, "#222", Math.sin(a) * 33, -Math.cos(a) * 33); }
                break;
            case 7: { // chronograph: 24 hours, the day of the week and the seconds in small dials
                shade();
                disc(57, down(57, [0, "#ffffff"], [.3, "#aab4c0"], [.62, "#5d6874"], [1, "#d9dfe6"]));
                for (let i = 0; i < 60; i++) mark(i * full / 60, 57, 54.6, .9, "rgba(20,30,45,.55)");
                disc(53, "#0a1524"); disc(51.6, round(56, -16, [0, "#3d6fa8"], [.5, "#173a66"], [1, "#071a34"]));
                marks(60, 49.4, 46.8, .7, "rgba(255,255,255,.75)", 5); marks(12, 49.4, 42.6, 2, "#f4f7fb");
                for (const [x, y, n] of [[-22, 0, 8], [22, 0, 7], [0, 23, 12]]) {
                    disc(13.4, "rgba(210,225,240,.9)", x, y); disc(12.4, "#0c2545", x, y);
                    g.save(); g.translate(x, y); marks(n, 11.6, 9.6, .7, "rgba(255,255,255,.85)"); g.restore();
                }
                g.save(); g.translate(22, 0); numbers(["M", "T", "W", "T", "F", "S", "S"], 7, "600 5px 'Noto Sans'", "rgba(255,255,255,.8)"); g.restore();
                g.save(); g.translate(22, 0); g.rotate((day || 7) * full / 7); g.fillStyle = "#ffb01f"; g.beginPath(); g.moveTo(-1.2, -9.4); g.lineTo(1.2, -9.4); g.lineTo(0, -12); g.fill(); g.restore();
                g.save(); g.translate(-22, 0); numbers([6, 12, 18, 24], 6.6, "600 5px 'Noto Sans'", "rgba(255,255,255,.8)"); g.restore();
                numbers(["", "", "", "", "", "", "", "", "", "", "", 12], 35.4, "600 11px 'Noto Sans'", "#f4f7fb");
                break;
            }
            default: { // night: a dark glossy dial in a silver ring
                shade();
                disc(56.5, down(57, [0, "#ffffff"], [.35, "#c3ccd8"], [.6, "#8d99a8"], [1, "#dfe5ed"]));
                disc(52.8, down(53, [0, "#5d6877"], [1, "#eef2f7"]));
                const k = g.createRadialGradient(0, -34, 4, 0, -10, 66); k.addColorStop(0, "#55617a"); k.addColorStop(.55, "#1d2533"); k.addColorStop(1, "#070a10");
                disc(50.5, k);
                marks(60, 47.5, 45.5, .8, "rgba(255,255,255,.35)", 5); marks(12, 47.5, 42, 1.4, "rgba(255,255,255,.85)", 3); marks(4, 47.5, 39.5, 2.2, "#fff");
            }
            }
        }
    }

    Text { // the name of the clock
        visible: clock.name !== ""
        anchors { horizontalCenter: parent.horizontalCenter; verticalCenter: parent.verticalCenter; verticalCenterOffset: (clock.face === 7 ? -17 : 19) * clock.u }
        width: 52 * clock.u; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight
        text: clock.name
        font { pixelSize: Math.max(8, 9 * clock.u) }
        color: [0, 5, 7].includes(clock.face) ? "#e8eef6" : clock.face === 4 ? "#7a4200" : "#3a3a3a"
    }

    component Hand: Item { // with its shadow on the dial
        id: hand
        property string shape
        property color color
        property real turn
        property real x0: 0
        property real y0: 0
        x: dial.x; y: dial.y; width: dial.width; height: dial.height
        visible: shape !== ""
        Repeater {
            model: 2
            Shape {
                required property int index
                x: hand.width / 2 + hand.x0 * clock.u + (index ? 0 : .7 * clock.u); y: hand.height / 2 + hand.y0 * clock.u + (index ? 0 : 1.3 * clock.u)
                preferredRendererType: Shape.CurveRenderer
                transform: [Rotation { angle: hand.turn }, Scale { xScale: clock.u; yScale: clock.u }]
                ShapePath { strokeColor: "transparent"; strokeWidth: -1; fillColor: index ? hand.color : "#40000000"; fillRule: ShapePath.OddEvenFill; PathSvg { path: hand.shape } }
            }
        }
    }
    Loader { // the hands of the small dials
        anchors.fill: parent
        active: clock.face === 7
        sourceComponent: Item {
            Hand { x0: -22; shape: "M-.7 2L-.4-9H.4L.7 2Z"; color: "#fff"; turn: (clock.hour + clock.minute / 60) * 15 }
            Hand { y0: 23; shape: "M-.7 3L-.4-11H.4L.7 3Z"; color: clock.look.tint; turn: clock.second * 6; visible: clock.seconds }
        }
    }
    Hand { shape: clock.look.hour; color: clock.look.color; turn: (clock.hour % 12 + clock.minute / 60) * 30 }
    Hand { shape: clock.look.minute; color: clock.look.color; turn: (clock.minute + (clock.seconds ? clock.second / 60 : 0)) * 6 }
    // it jumps: a smooth hand would draw the whole desktop anew many times a second
    Hand { shape: clock.look.second; color: clock.look.tint; turn: clock.second * 6; visible: clock.seconds && shape !== "" }
    Rectangle { // the pin in the middle
        anchors.centerIn: parent
        width: 2 * clock.look.cap * clock.u; height: width; radius: width / 2
        color: clock.face === 0 || clock.face === 5 || clock.face === 7 ? "#d8dee8" : clock.face === 3 ? "#c8992e" : clock.look.color
        border { width: 1; color: Qt.darker(color, 1.7) }
    }
    Canvas { // the glass over it
        anchors.fill: dial
        visible: clock.face !== 4
        readonly property int face: clock.face
        readonly property bool strong: [0, 5, 7].includes(face)
        onFaceChanged: requestPaint()
        onWidthChanged: requestPaint()
        onPaint: {
            const g = getContext("2d"), u = clock.u; g.reset(); g.translate(width / 2, height / 2); g.scale(u, u);
            const k = g.createLinearGradient(0, -50, 0, -4); k.addColorStop(0, "rgba(255,255,255," + (strong ? .4 : .26) + ")"); k.addColorStop(1, "rgba(255,255,255," + (strong ? .06 : 0) + ")");
            g.fillStyle = k; g.beginPath(); g.moveTo(-48.5, -10); g.quadraticCurveTo(0, -30, 48.5, -10); g.arc(0, 0, 49.5, -.2, Math.PI + .2, true); g.closePath(); g.fill();
        }
    }
}
