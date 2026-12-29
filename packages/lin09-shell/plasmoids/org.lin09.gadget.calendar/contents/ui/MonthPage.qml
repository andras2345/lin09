// SPDX-License-Identifier: GPL-2.0-or-later
// The white page with a month. A click on its name shows the months of the year, a click on a day opens that day.
import QtQuick

Sheet {
    id: page
    property int month
    property int year
    property date today
    property date shown
    property bool months: false
    signal turned(int by)
    signal went(int year, int month)
    signal picked(date day)
    light: "#ffffff"; dark: "#e9e6e0"
    readonly property int first: Qt.locale().firstDayOfWeek % 7
    readonly property int offset: (new Date(year, month, 1).getDay() - first + 7) % 7
    readonly property int size: 11 * u

    component Arrow: Item {
        id: arrow
        property int by
        width: 22; height: 18
        Text { anchors.centerIn: parent; text: arrow.by < 0 ? "◂" : "▸"; font.pixelSize: 13; color: hit.containsMouse ? "#e3640f" : "#8b8579" }
        MouseArea { id: hit; anchors.fill: parent; hoverEnabled: true; onClicked: page.months ? page.went(page.year + arrow.by, page.month) : page.turned(arrow.by) }
    }
    MouseArea { anchors.fill: parent; onWheel: e => page.months ? page.went(page.year + (e.angleDelta.y > 0 ? -1 : 1), page.month) : page.turned(e.angleDelta.y > 0 ? -1 : 1) }
    Item {
        id: head
        x: 2; y: 7; width: parent.width - 4; height: 18
        Arrow { by: -1; anchors.left: parent.left }
        Text {
            anchors.centerIn: parent
            text: page.months ? page.year : Qt.locale().standaloneMonthName(page.month, Locale.ShortFormat).toUpperCase() + " " + page.year
            font { pixelSize: 12 * page.u; weight: Font.DemiBold } color: title.containsMouse ? "#e3640f" : "#4a463f"
            MouseArea { id: title; anchors { fill: parent; margins: -3 } hoverEnabled: true; onClicked: page.months = !page.months }
        }
        Arrow { by: 1; anchors.right: parent.right }
    }
    Grid {
        id: days
        visible: !page.months
        anchors { left: parent.left; right: parent.right; top: head.bottom; bottom: parent.bottom; leftMargin: 6; rightMargin: 6; bottomMargin: 6 }
        columns: 7
        readonly property real w: width / 7
        readonly property real h: height / 7
        Repeater {
            model: 7
            Text {
                required property int index
                readonly property int day: (index + page.first) % 7
                width: days.w; height: days.h; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                text: Qt.locale().standaloneDayName(day, Locale.NarrowFormat); font { pixelSize: page.size - 1; weight: Font.DemiBold } color: day === 0 ? "#c9531a" : "#8b8579"
            }
        }
        Repeater {
            model: 42
            Rectangle {
                id: cell
                required property int index
                readonly property date day: new Date(page.year, page.month, index - page.offset + 1)
                readonly property bool other: day.getMonth() !== page.month
                readonly property bool now: day.toDateString() === page.today.toDateString()
                width: days.w; height: days.h; radius: 1
                color: now ? "#ee7419" : hit.containsMouse ? "#ffe3c4" : "transparent"
                border { width: !now && day.toDateString() === page.shown.toDateString() ? 1 : 0; color: "#ee7419" }
                Text { anchors.centerIn: parent; text: cell.day.getDate(); font { pixelSize: page.size; bold: cell.now } color: cell.now ? "white" : cell.other ? "#bdb8ae" : cell.day.getDay() === 0 ? "#c9531a" : "#3a372f" }
                MouseArea { id: hit; anchors.fill: parent; hoverEnabled: true; onClicked: page.picked(cell.day) }
            }
        }
    }
    Grid {
        id: chooser
        visible: page.months
        anchors { left: parent.left; right: parent.right; top: head.bottom; bottom: parent.bottom; margins: 6 }
        columns: 3
        Repeater {
            model: 12
            Rectangle {
                id: one
                required property int index
                readonly property bool now: index === page.today.getMonth() && page.year === page.today.getFullYear()
                width: chooser.width / 3; height: chooser.height / 4; radius: 2
                color: now ? "#ee7419" : over.containsMouse ? "#ffe3c4" : "transparent"
                Text { anchors.centerIn: parent; text: Qt.locale().standaloneMonthName(one.index, Locale.ShortFormat); font { pixelSize: page.size + 1; capitalization: Font.Capitalize } color: one.now ? "white" : "#3a372f" }
                MouseArea { id: over; anchors.fill: parent; hoverEnabled: true; onClicked: { page.went(page.year, one.index); page.months = false; } }
            }
        }
    }
}
