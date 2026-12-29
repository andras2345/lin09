// SPDX-License-Identifier: GPL-2.0-or-later
// Time over date, as at the right end of the Windows 7 taskbar. A click opens the calendar and a dial.
import QtQuick
import QtQuick.Layouts
import QtQml.Models
import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.clock
import org.kde.kirigami as Kirigami
import org.lin09.aero

PlasmoidItem {
    id: root
    preferredRepresentation: fullRepresentation
    Plasmoid.constraintHints: Plasmoid.CanFillArea
    Plasmoid.backgroundHints: PlasmaCore.Types.NoBackground
    readonly property bool small: height < 36
    property date now: clock.dateTime
    // as chosen on the page "Region and Language", with all four digits of the year
    readonly property string shortDate: Qt.locale().toString(now, Qt.locale().dateFormat(Locale.ShortFormat).replace(/(^|[^y])yy(?!y)/, "$1yyyy"))
    readonly property string longDate: Qt.locale().toString(now, Qt.locale().dateFormat(Locale.LongFormat))
    Layout.fillHeight: true
    Layout.preferredWidth: Plasmoid.configuration.off ? 0 : Math.max(66, label.implicitWidth + 14)
    visible: !Plasmoid.configuration.off
    Layout.maximumWidth: Layout.preferredWidth
    Layout.minimumWidth: Layout.preferredWidth
    readonly property string otherTimes: others.length ? [["Local time", now]].concat(others.map((c, i) => [c.name, times[i]])).map(([name, time]) => name + ": " + shortTime(time) + ", " + weekday(time)).join("\n") : ""

    // the clocks for other time zones that were chosen in "Date and Time"
    readonly property var others: {
        try {
            return JSON.parse(Plasmoid.configuration.clocks || "[]").filter(c => c.on && c.zone).map(c => ({ zone: c.zone, name: c.name || c.zone.split("/").pop().replace(/_/g, " ") }));
        } catch (e) {
            return [];
        }
    }
    property list<date> times
    function shortTime(t: date): string { return Qt.locale().toString(t, Qt.locale().timeFormat(Locale.ShortFormat)); }
    function weekday(t: date): string { return Qt.locale().toString(t, "dddd"); }
    Instantiator {
        model: root.others
        delegate: Clock {
            required property var modelData
            required property int index
            timeZone: modelData.zone
            trackSeconds: flyout.visible
            onTimeChanged: root.times[index] = dateTime
            onTimeZoneChanged: root.times[index] = dateTime
            Component.onCompleted: root.times[index] = dateTime
        }
    }

    Clock { // tells every minute, or every second while the dial is open, and at once when the time was set or the computer woke up
        id: clock
        trackSeconds: flyout.visible
        onTimeChanged: root.now = dateTime
    }

    Rectangle { // light under the pointer
        anchors { fill: parent; topMargin: 3; bottomMargin: 2; leftMargin: 1; rightMargin: 1 }
        radius: 3
        opacity: area.containsMouse || flyout.open ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 150 } }
        border.color: Qt.rgba(1, 1, 1, .5)
        gradient: Gradient {
            GradientStop { position: 0; color: Qt.rgba(1, 1, 1, .34) }
            GradientStop { position: .5; color: Qt.rgba(1, 1, 1, .12) }
            GradientStop { position: 1; color: Qt.rgba(1, 1, 1, .2) }
        }
    }
    Text {
        id: label
        anchors.centerIn: parent
        horizontalAlignment: Text.AlignHCenter
        lineHeight: 1.06
        text: root.shortTime(root.now) + (root.small ? "" : "\n" + root.shortDate)
        color: "white"; font.pixelSize: 12
        style: Text.Raised; styleColor: Qt.rgba(0, .04, .12, .7)
    }
    PlasmaCore.ToolTipArea { // Plasma shows the tip of a plasmoid only for its small icon, and this one has none
        anchors.fill: parent
        active: !flyout.open
        location: Plasmoid.location
        mainText: root.longDate
        subText: root.otherTimes
        MouseArea {
            id: area
            anchors.fill: parent
            hoverEnabled: true
            onClicked: {
                if (flyout.open || flyout.justClosed) { flyout.open = false; return; }
                root.now = clock.dateTime;
                calendar.reset();
                const x = root.mapToItem(null, root.width / 2, 0).x, s = Plasmoid.containment.screenGeometry;
                flyout.left = Math.round(Math.min(s.width - flyout.width - 6, Math.max(6, x - flyout.width / 2)));
                flyout.bottom = root.Window.height + 7;
                flyout.open = true;
            }
        }
    }

    AeroPopup {
        id: flyout
        property bool justClosed: false
        onDismissed: { justClosed = true; guard.restart(); }
        Timer { id: guard; interval: 220; onTriggered: flyout.justClosed = false }
        scope: "lin09-clock"
        readonly property int more: root.others.length * 134
        width: 344 + more; height: 262
        Item {
            anchors.fill: parent
            focus: true
            Glass { anchors.fill: parent; radius: 7; blur: true; hole: Qt.rect(8, 8, 328 + flyout.more, 246) }
            Rectangle {
                x: 8; y: 8; width: 328 + flyout.more; height: 246; color: "white"
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter; y: 10
                    text: root.longDate; color: "#0b2a5b"; font.pixelSize: 13
                }
                Item { // calendar
                    id: calendar
                    x: 10; y: 36; width: 172; height: 168
                    property int year: 2026
                    property int month: 0
                    function reset() { year = root.now.getFullYear(); month = root.now.getMonth(); }
                    function step(d) { const t = new Date(year, month + d, 1); slideX = d * 40; year = t.getFullYear(); month = t.getMonth(); back.restart(); }
                    property real slideX: 0
                    NumberAnimation { id: back; target: calendar; property: "slideX"; to: 0; duration: 180; easing.type: Easing.OutCubic }
                    readonly property int first: Qt.locale().firstDayOfWeek
                    Component.onCompleted: reset()
                    component Arrow: Text {
                        signal picked()
                        font.pixelSize: 11; color: tap.containsMouse ? "#1e7fe0" : "#3c4a60"
                        MouseArea { id: tap; anchors { fill: parent; margins: -8 } hoverEnabled: true; onClicked: parent.picked() }
                    }
                    Arrow { x: 4; y: 2; text: "◀"; onPicked: calendar.step(-1) }
                    Arrow { x: parent.width - 14; y: 2; text: "▶"; onPicked: calendar.step(1) }
                    Text { anchors.horizontalCenter: parent.horizontalCenter; text: Qt.locale().toString(new Date(calendar.year, calendar.month, 1), "MMMM yyyy"); font.pixelSize: 12; color: "#111" }
                    Item {
                        y: 22; width: parent.width; height: 146; clip: true
                        Grid {
                            x: calendar.slideX; opacity: 1 - Math.abs(calendar.slideX) / 60
                            columns: 7
                            Repeater {
                                model: 7
                                Text { required property int index; width: 24; height: 19; horizontalAlignment: Text.AlignHCenter; font.pixelSize: 11; color: "#444"; text: Qt.locale().dayName((calendar.first + index) % 7, Locale.NarrowFormat) }
                            }
                            Repeater {
                                model: 42
                                Item {
                                    id: cell
                                    required property int index
                                    readonly property date day: { const f = new Date(calendar.year, calendar.month, 1); return new Date(calendar.year, calendar.month, 1 - (f.getDay() - calendar.first + 7) % 7 + index); }
                                    readonly property bool today: day.toDateString() === root.now.toDateString()
                                    width: 24; height: 21
                                    Rectangle {
                                        anchors { fill: parent; margins: 1 }
                                        radius: 2
                                        visible: cell.today || dayArea.containsMouse
                                        border.color: cell.today ? "#3c7fb1" : "#b8d6fb"
                                        color: cell.today ? "#d5e9fb" : "#f0f7fe"
                                    }
                                    Text { anchors.centerIn: parent; text: cell.day.getDate(); font.pixelSize: 11; color: cell.today ? "#0a4b96" : cell.day.getMonth() === calendar.month ? "#111" : "#9aa3ad" }
                                    MouseArea { id: dayArea; anchors.fill: parent; hoverEnabled: true }
                                }
                            }
                        }
                    }
                    WheelHandler { onWheel: event => calendar.step(event.angleDelta.y > 0 ? -1 : 1) }
                }
                ClockDial { x: 194; y: 40; width: 122; height: 122; now: root.now; seconds: true }
                Text { x: 194; width: 122; y: 174; horizontalAlignment: Text.AlignHCenter; text: Qt.locale().toString(root.now, Qt.locale().timeFormat(Locale.LongFormat).replace(/ ?t+/, "")); color: "#222"; font.pixelSize: 12 }
                Repeater { // other time zones
                    model: root.others
                    Item {
                        required property int index
                        required property var modelData
                        readonly property date time: root.times[index] ?? root.now
                        x: 328 + index * 134; y: 40; width: 122
                        ClockDial { width: 122; height: 122; now: parent.time; seconds: true }
                        Text {
                            y: 126; width: parent.width; horizontalAlignment: Text.AlignHCenter
                            text: parent.modelData.name; elide: Text.ElideRight; color: "#0b2a5b"; font.pixelSize: 12
                        }
                        Text { y: 142; width: parent.width; horizontalAlignment: Text.AlignHCenter; text: root.shortTime(parent.time) + ", " + root.weekday(parent.time); elide: Text.ElideRight; color: "#222"; font.pixelSize: 11 }
                    }
                }
                Rectangle {
                    anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                    height: 34
                    color: "#f1f5fb"
                    Rectangle { width: parent.width; height: 1; color: "#ccd9ea" }
                    Text {
                        anchors.centerIn: parent
                        text: "Change date and time settings..."
                        color: link.containsMouse ? "#3399ff" : "#0066cc"; font { pixelSize: 12; underline: link.containsMouse }
                        MouseArea { id: link; anchors { fill: parent; margins: -6 } hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: { flyout.open = false; Shell.command("lin09-controlpanel", ["datetime"]); } }
                    }
                }
            }
        }
    }
}
