// SPDX-License-Identifier: GPL-2.0-or-later
// Weather gadget. Asks Open-Meteo.com every half hour; the forecast shows when the gadget is made taller.
import QtQuick
import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore

PlasmoidItem {
    id: root
    Plasmoid.backgroundHints: PlasmaCore.Types.NoBackground
    preferredRepresentation: fullRepresentation
    property var now: null
    property var days: []
    property bool failed: false
    readonly property var kinds: [[0, "clear", "Clear"], [1, "partly", "Mostly clear"], [2, "partly", "Partly cloudy"], [3, "cloudy", "Cloudy"], [48, "fog", "Fog"], [57, "rain", "Drizzle"], [67, "rain", "Rain"], [77, "snow", "Snow"], [82, "rain", "Showers"], [86, "snow", "Snow showers"], [99, "storm", "Thunderstorm"]]
    function kind(code) { for (const k of kinds) if (code <= k[0]) return k; return kinds[3]; }
    readonly property string query: "latitude=" + Plasmoid.configuration.latitude.toFixed(2) + "&longitude=" + Plasmoid.configuration.longitude.toFixed(2) + (Plasmoid.configuration.fahrenheit ? "&temperature_unit=fahrenheit" : "")
    onQueryChanged: { now = null; load(); }
    toolTipMainText: Plasmoid.configuration.place
    toolTipSubText: now ? Math.round(now.temperature_2m) + "°, " + kind(now.weather_code)[2] : failed ? "The weather service can't be reached" : "Loading…"

    function load() {
        const r = new XMLHttpRequest(), asked = query;
        r.onreadystatechange = () => {
            if (r.readyState !== XMLHttpRequest.DONE || asked !== root.query) return;
            try {
                const d = JSON.parse(r.responseText);
                root.now = d.current;
                root.days = d.daily.time.map((t, i) => ({ name: Qt.locale().dayName(new Date(t + "T12:00").getDay(), Locale.ShortFormat), code: d.daily.weather_code[i], high: Math.round(d.daily.temperature_2m_max[i]), low: Math.round(d.daily.temperature_2m_min[i]) }));
                root.failed = false; timer.interval = 30 * 60000;
            } catch (e) { root.failed = true; timer.interval = 60000; }
            timer.restart();
        };
        r.open("GET", "https://api.open-meteo.com/v1/forecast?" + query + "&current=temperature_2m,weather_code,is_day&daily=weather_code,temperature_2m_max,temperature_2m_min&timezone=auto&forecast_days=4");
        r.send();
    }
    Timer { id: timer; interval: 60000; running: true; onTriggered: root.load() }
    Component.onCompleted: load()

    fullRepresentation: Item {
        id: box
        implicitWidth: 146; implicitHeight: 84
        readonly property bool tall: height >= 140
        readonly property var is: root.now ? root.kind(root.now.weather_code) : null
        readonly property bool day: !root.now || root.now.is_day === 1
        readonly property bool grey: is !== null && ["cloudy", "fog", "rain", "storm", "snow"].includes(is[1])
        Rectangle { anchors { fill: parent; margins: 1 } radius: 9; color: "transparent"; border { width: 3; color: Qt.rgba(0, .04, .12, .16) } }
        Rectangle { // sky
            anchors { fill: parent; margins: 3 } radius: 7
            gradient: Gradient {
                GradientStop { position: 0; color: !box.day ? "#e0162a55" : box.grey ? "#d8586f8d" : "#d82f7fd0" }
                GradientStop { position: 1; color: !box.day ? "#d03b5a92" : box.grey ? "#c892a9c4" : "#c89fd6f8" }
            }
            border.color: Qt.rgba(1, 1, 1, .75)
            Rectangle { // gloss
                anchors { left: parent.left; right: parent.right; top: parent.top; margins: 1 } height: Math.min(40, parent.height / 2); radius: 6
                gradient: Gradient { GradientStop { position: 0; color: Qt.rgba(1, 1, 1, .42) } GradientStop { position: 1; color: Qt.rgba(1, 1, 1, .05) } }
            }
        }
        component Line: Text { color: "#fff"; style: Text.Raised; styleColor: Qt.rgba(0, .05, .15, .65); font.pixelSize: 12; elide: Text.ElideRight }
        WeatherPicture { anchors { right: parent.right; rightMargin: 9; top: parent.top; topMargin: 6 } width: 48; height: 48; visible: root.now !== null; kind: box.is ? box.is[1] : "cloudy"; day: box.day }
        Line { x: 13; y: 5; font { pixelSize: 31; weight: Font.Light } text: root.now ? Math.round(root.now.temperature_2m) + "°" : "…" }
        Line { x: 13; y: 43; width: parent.width - 26; text: Plasmoid.configuration.place; font.weight: Font.DemiBold }
        Line { x: 13; y: 59; width: parent.width - 26; text: box.is ? box.is[2] : root.failed ? "No connection" : "Loading…" }
        Row {
            visible: box.tall && root.days.length > 1
            x: 8; y: 84; width: parent.width - 16
            Repeater {
                model: root.days.slice(1)
                Column {
                    id: d
                    required property var modelData
                    width: parent.width / 3
                    Line { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: d.modelData.name }
                    WeatherPicture { anchors.horizontalCenter: parent.horizontalCenter; width: 28; height: 28; kind: root.kind(d.modelData.code)[1] }
                    Line { width: parent.width; horizontalAlignment: Text.AlignHCenter; font.pixelSize: 11; text: d.modelData.high + "° " + d.modelData.low + "°" }
                }
            }
        }
    }
}
