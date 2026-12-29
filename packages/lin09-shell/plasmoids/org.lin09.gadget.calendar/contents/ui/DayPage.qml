// SPDX-License-Identifier: GPL-2.0-or-later
// The orange page with one day. A click opens the month; the fold at the corner goes back to today.
import QtQuick

Sheet {
    id: page
    property date day
    property bool now: true
    signal opened()
    signal back()
    signal turned(int by)
    light: "#ffb052"; dark: "#d9540b"
    component Line: Text { width: parent.width; horizontalAlignment: Text.AlignHCenter; color: "white"; style: Text.Raised; styleColor: Qt.rgba(.45, .12, 0, .55); elide: Text.ElideRight }
    Column {
        anchors { left: parent.left; right: parent.right; margins: 4; verticalCenter: parent.verticalCenter; verticalCenterOffset: 3 }
        spacing: -3 * page.u
        Line { text: Qt.locale().dayName(page.day.getDay(), Locale.LongFormat); font { pixelSize: 15 * page.u; capitalization: Font.Capitalize } }
        Line { text: page.day.getDate(); font { pixelSize: 58 * page.u; weight: Font.DemiBold } }
        Line { text: Qt.locale().standaloneMonthName(page.day.getMonth(), Locale.LongFormat) + " " + page.day.getFullYear(); font { pixelSize: 13 * page.u; capitalization: Font.Capitalize } }
    }
    MouseArea { anchors.fill: parent; onClicked: page.opened(); onWheel: e => page.turned(e.angleDelta.y > 0 ? -1 : 1) }
    Canvas { // the corner is folded while another day than today shows
        visible: !page.now
        anchors { left: parent.left; bottom: parent.bottom }
        width: 26; height: 26
        onPaint: {
            const g = getContext("2d"); g.reset();
            g.fillStyle = "#f2efe9"; g.beginPath(); g.moveTo(0, 0); g.lineTo(0, 26); g.lineTo(26, 26); g.closePath(); g.fill();
            const k = g.createLinearGradient(4, 22, 14, 12); k.addColorStop(0, "#fff6ec"); k.addColorStop(1, "#ffd3a1");
            g.fillStyle = k; g.strokeStyle = "rgba(120,40,0,.45)"; g.lineWidth = .8; g.beginPath(); g.moveTo(.5, .5); g.lineTo(25.5, 25.5); g.lineTo(25.5, 9); g.quadraticCurveTo(12, 12, 9, 0.5); g.closePath(); g.fill(); g.stroke();
        }
        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: page.back() }
    }
}
