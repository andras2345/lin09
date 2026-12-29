// SPDX-License-Identifier: GPL-2.0-or-later
// Calendar gadget: a page with the day and a page with the month. The small one shows one of them, the large one both.
import QtQuick
import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.clock

PlasmoidItem {
    id: root
    Plasmoid.backgroundHints: PlasmaCore.Types.NoBackground
    preferredRepresentation: fullRepresentation
    toolTipMainText: Qt.formatDate(today, Qt.locale(), Locale.LongFormat)
    Clock { id: clock; onDateTimeChanged: root.look() }
    property date today: new Date()
    property date shown: today          // the day on the orange page
    property int month: today.getMonth()
    property int year: today.getFullYear()
    readonly property bool isToday: same(shown, today)

    function same(a, b) { return a.getDate() === b.getDate() && a.getMonth() === b.getMonth() && a.getFullYear() === b.getFullYear(); }
    function look() { // a new day: the gadget goes along, unless another day was chosen
        const now = clock.dateTime;
        if (same(now, today)) return;
        const follow = isToday;
        today = now;
        if (follow) show(now);
    }
    function show(day) { shown = day; month = day.getMonth(); year = day.getFullYear(); }
    function turn(by) { const d = new Date(year, month + by, 1); month = d.getMonth(); year = d.getFullYear(); }

    fullRepresentation: Item {
        id: box
        implicitWidth: 146; implicitHeight: 146
        readonly property bool both: height >= 220
        property bool monthOpen: false

        DayPage {
            visible: box.both || !box.monthOpen
            width: box.width; height: box.both ? box.height / 2 : box.height
            day: root.shown
            now: root.isToday
            onTurned: by => root.show(new Date(root.shown.getFullYear(), root.shown.getMonth(), root.shown.getDate() + by))
            onOpened: if (!box.both) box.monthOpen = true
            onBack: root.show(root.today)
        }
        MonthPage {
            visible: box.both || box.monthOpen
            y: box.both ? box.height / 2 : 0
            width: box.width; height: box.both ? box.height / 2 : box.height
            month: root.month; year: root.year
            today: root.today; shown: root.shown
            onTurned: by => root.turn(by)
            onWent: (y, m) => { root.year = y; root.month = m; }
            onPicked: day => { root.show(day); box.monthOpen = false; }
        }
    }
}
