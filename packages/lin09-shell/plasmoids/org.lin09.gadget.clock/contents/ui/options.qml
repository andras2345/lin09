// SPDX-License-Identifier: GPL-2.0-or-later
// The options of the clock
import QtQuick
import QtQuick.Controls as Q
import org.lin09.aero

Column {
    id: page
    property alias cfg_face: preview.current
    property alias cfg_name: name.text
    property string cfg_timeZone
    property alias cfg_seconds: seconds.checked
    spacing: 4

    ChoicePreview {
        id: preview
        width: parent.width
        count: picture.count
        ClockFace { id: picture; anchors.centerIn: parent; width: 134; height: 134; face: preview.current; name: name.text; seconds: seconds.checked; time: new Date(2009, 9, 22, 10, 9, 24) }
    }
    Item { width: 1; height: 4 }
    Q.Label { text: "Clock name:" }
    Q.TextField { id: name; width: parent.width; maximumLength: 20 }
    Item { width: 1; height: 2 }
    Q.Label { text: "Time zone:" }
    Q.ComboBox {
        id: zone
        width: parent.width
        textRole: "text"; valueRole: "id"
        model: [{ id: "", text: "Current computer time" }].concat(Shell.timeZones())
        Component.onCompleted: currentIndex = Math.max(0, indexOfValue(page.cfg_timeZone))
        onActivated: page.cfg_timeZone = currentValue
    }
    Item { width: 1; height: 2 }
    Q.CheckBox { id: seconds; text: "Show the second hand" }
}
