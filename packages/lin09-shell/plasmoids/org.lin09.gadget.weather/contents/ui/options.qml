// SPDX-License-Identifier: GPL-2.0-or-later
// The options of the weather gadget
import QtQuick
import QtQuick.Controls as Q
import org.lin09.aero

Column {
    id: page
    property string cfg_place
    property double cfg_latitude
    property double cfg_longitude
    property alias cfg_fahrenheit: fahrenheit.checked
    property string message: ""
    spacing: 4

    function search() {
        const text = field.text.trim();
        if (text === "") return;
        message = "Searching…"; found.model = [];
        const r = new XMLHttpRequest();
        r.onreadystatechange = () => {
            if (r.readyState !== XMLHttpRequest.DONE) return;
            if (r.status !== 200) { page.message = "The weather service can't be reached."; return; }
            const list = JSON.parse(r.responseText).results || [];
            page.message = list.length ? "" : "There is no place with this name.";
            found.model = list.map(p => ({ name: p.name, where: [p.admin1, p.country].filter(x => x).join(", "), lat: p.latitude, lon: p.longitude }));
            if (list.length) found.choose(0);
        };
        r.open("GET", "https://geocoding-api.open-meteo.com/v1/search?count=8&language=en&format=json&name=" + encodeURIComponent(text));
        r.send();
    }

    Q.Label { text: "Select current location:" }
    Row {
        width: parent.width; spacing: 6
        Q.TextField { id: field; width: parent.width - 34; placeholderText: "City or postal code"; Keys.onReturnPressed: page.search(); Keys.onEnterPressed: page.search() }
        Q.Button { width: 28; height: field.height; icon.name: "edit-find"; enabled: field.text.trim() !== ""; onClicked: page.search(); Accessible.name: "Search" }
    }
    Rectangle {
        width: parent.width; height: 122
        color: palette.base; border { width: 1; color: palette.mid }
        ListView {
            id: found
            anchors { fill: parent; margins: 1 } clip: true
            boundsBehavior: Flickable.StopAtBounds
            Q.ScrollBar.vertical: Q.ScrollBar {}
            function choose(i) { currentIndex = i; const p = model[i]; page.cfg_place = p.name; page.cfg_latitude = p.lat; page.cfg_longitude = p.lon; }
            delegate: Rectangle {
                id: line
                required property var modelData
                required property int index
                width: found.width; height: 34
                color: ListView.isCurrentItem ? "#cbe4f9" : hit.containsMouse ? "#eaf4fd" : "transparent"
                Text { x: 7; y: 2; width: parent.width - 20; elide: Text.ElideRight; text: line.modelData.name; font.pixelSize: 13; color: "#111" }
                Text { x: 7; y: 17; width: parent.width - 20; elide: Text.ElideRight; text: line.modelData.where; font.pixelSize: 11; color: "#5b6470" }
                MouseArea { id: hit; anchors.fill: parent; hoverEnabled: true; onClicked: found.choose(line.index) }
            }
        }
        Text { anchors { fill: parent; margins: 8 } visible: found.count === 0; wrapMode: Text.Wrap; text: page.message || "Type the name of a place and press Enter."; color: "#5b6470"; font.pixelSize: 12 }
    }
    Row {
        spacing: 6
        Q.Label { text: "Current location:" }
        Q.Label { text: page.cfg_place; font.bold: true }
    }
    Item { width: 1; height: 4 }
    Q.Label { text: "Show temperature in:" }
    Row {
        spacing: 18
        Q.RadioButton { id: fahrenheit; text: "Fahrenheit" }
        Q.RadioButton { text: "Celsius"; checked: !fahrenheit.checked }
    }
    Q.Label { font.pixelSize: 11; opacity: .75; text: "Weather data by Open-Meteo.com" }
}
