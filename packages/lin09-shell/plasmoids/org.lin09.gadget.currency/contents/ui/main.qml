// SPDX-License-Identifier: GPL-2.0-or-later
// Currency gadget. A number typed in one row is converted in the others. The rates come from the European Central Bank,
// which sets them once on every working day.
import QtQuick
import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import org.lin09.aero

PlasmoidItem {
    id: root
    readonly property var cfg: Plasmoid.configuration
    Plasmoid.backgroundHints: PlasmaCore.Types.NoBackground
    preferredRepresentation: fullRepresentation
    readonly property var saved: { try { return JSON.parse(cfg.rates); } catch (e) { return { day: "", rates: {} }; } }
    readonly property var rates: Object.assign({ EUR: 1 }, saved.rates)
    readonly property bool ready: saved.day !== ""
    property bool failed: false
    readonly property var names: ({ AUD: "Australian Dollar", BRL: "Brazilian Real", CAD: "Canadian Dollar", CHF: "Swiss Franc", CNY: "Chinese Yuan", CZK: "Czech Koruna", DKK: "Danish Krone", EUR: "Euro", GBP: "British Pound", HKD: "Hong Kong Dollar", HUF: "Hungarian Forint", IDR: "Indonesian Rupiah", ILS: "Israeli Shekel", INR: "Indian Rupee", ISK: "Icelandic Króna", JPY: "Japanese Yen", KRW: "South Korean Won", MXN: "Mexican Peso", MYR: "Malaysian Ringgit", NOK: "Norwegian Krone", NZD: "New Zealand Dollar", PHP: "Philippine Peso", PLN: "Polish Zloty", RON: "Romanian Leu", SEK: "Swedish Krona", SGD: "Singapore Dollar", THB: "Thai Baht", TRY: "Turkish Lira", USD: "US Dollar", ZAR: "South African Rand" })
    readonly property var currencies: {
        const own = Qt.locale().currencySymbol(Locale.CurrencyIsoCode), start = own === "EUR" || !names[own] ? ["EUR", "USD", "GBP", "CHF"] : ["EUR", own, own === "USD" ? "GBP" : "USD", "CHF"];
        return start.map((c, i) => names[cfg.currencies[i]] ? cfg.currencies[i] : c);
    }
    toolTipMainText: "Currency"
    toolTipSubText: ready ? "Rates of the European Central Bank from " + new Date(saved.day + "T12:00").toLocaleDateString(Qt.locale(), Locale.ShortFormat) + (failed ? "\nNewer rates can't be reached." : "") : failed ? "The rates can't be reached." : "Loading…"

    function amount(row) { return cfg.amount / (rates[currencies[cfg.row]] || NaN) * (rates[currencies[row]] || NaN); }
    function choose(row, currency) { const l = currencies.slice(); l[row] = currency; cfg.currencies = l; }
    function type(row, text) {
        const n = parseFloat(text.replace(/[^0-9.,-]/g, "").replace(",", "."));
        cfg.row = row; cfg.amount = isFinite(n) ? Math.abs(n) : 0;
    }
    function load() {
        const r = new XMLHttpRequest();
        r.onreadystatechange = () => {
            if (r.readyState !== XMLHttpRequest.DONE) return;
            const day = /time='([0-9-]+)'/.exec(r.responseText), found = {};
            const rate = /currency='([A-Z]{3})' rate='([0-9.]+)'/g;
            for (let m = rate.exec(r.responseText); m !== null; m = rate.exec(r.responseText)) found[m[1]] = Number(m[2]);
            failed = r.status !== 200 || !day || !found.USD;
            if (!failed) cfg.rates = JSON.stringify({ day: day[1], rates: found });
            timer.interval = failed ? 5 * 60000 : 3 * 3600000; timer.restart();
        };
        r.open("GET", "https://www.ecb.europa.eu/stats/eurofxref/eurofxref-daily.xml");
        r.send();
    }
    Timer { id: timer; onTriggered: root.load() }
    Component.onCompleted: load()

    fullRepresentation: Item {
        id: box
        implicitWidth: 146; implicitHeight: 84
        Rectangle { anchors { fill: parent; margins: 1 } radius: 9; color: "transparent"; border { width: 3; color: Qt.rgba(0, .04, .02, .2) } }
        Rectangle { // a banknote
            anchors { fill: parent; margins: 3 } radius: 7
            gradient: Gradient { GradientStop { position: 0; color: "#c9b65a" } GradientStop { position: .5; color: "#a58d2b" } GradientStop { position: 1; color: "#7d6714" } }
            border.color: "#efe3a6"
            Canvas { // the fine lines of it
                anchors { fill: parent; margins: 2 } opacity: .5
                onWidthChanged: requestPaint(); onHeightChanged: requestPaint()
                onPaint: {
                    const g = getContext("2d"); g.reset(); g.lineWidth = .6; g.strokeStyle = "rgba(255,244,190,.5)";
                    for (let i = 0; i < 9; i++) { g.beginPath(); for (let x = 0; x <= width; x += 3) g.lineTo(x, height / 2 + Math.sin(x / 17 + i * .35) * (height / 2 - 5) * Math.cos(i * .33)); g.stroke(); }
                    g.strokeStyle = "rgba(70,55,0,.35)"; const cx = width - 24, cy = height / 2;
                    for (let i = 0; i < 18; i++) { g.save(); g.translate(cx, cy); g.rotate(i * Math.PI / 18); g.scale(1, .34); g.beginPath(); g.arc(0, 0, 24, 0, 7); g.restore(); g.stroke(); }
                }
            }
            Rectangle { anchors { left: parent.left; right: parent.right; top: parent.top; margins: 1 } height: Math.min(34, parent.height / 2.2); radius: 6; gradient: Gradient { GradientStop { position: 0; color: Qt.rgba(1, 1, 1, .4) } GradientStop { position: 1; color: Qt.rgba(1, 1, 1, .04) } } }
        }
        Column {
            x: 10; y: 4; width: parent.width - 20
            Repeater {
                model: box.height >= 140 ? 4 : 2
                Item {
                    id: line
                    required property int index
                    readonly property string currency: root.currencies[index]
                    readonly property real value: root.amount(index)
                    width: parent.width; height: 36.5
                    Rectangle { visible: line.index > 0; width: parent.width; height: 1; color: Qt.rgba(.25, .2, 0, .4); Rectangle { y: 1; width: parent.width; height: 1; color: Qt.rgba(1, .97, .75, .35) } }
                    Rectangle { x: -4; y: 3; width: line.width - 40; height: 19; radius: 2; color: Qt.rgba(1, 1, .92, input.activeFocus ? .95 : .22); visible: input.activeFocus || over.hovered; border { width: 1; color: Qt.rgba(.25, .2, 0, .5) } }
                    TextInput {
                        id: input
                        y: 2; width: line.width - 48; height: 20; clip: true; verticalAlignment: TextInput.AlignVCenter
                        font { pixelSize: text.length > 11 ? 12 : 15; weight: Font.DemiBold }
                        color: activeFocus ? "#2b2300" : "#fffdf0"; selectByMouse: true; selectionColor: "#3b8ac4"; maximumLength: 14
                        validator: RegularExpressionValidator { regularExpression: /[0-9]*[.,]?[0-9]*/ }
                        readonly property string shown: isNaN(line.value) ? "—" : line.value.toLocaleString(Qt.locale(), "f", line.value !== 0 && line.value < .1 ? 4 : line.value >= 100000 ? 0 : 2)
                        onShownChanged: if (!activeFocus) text = shown
                        Component.onCompleted: text = shown
                        onActiveFocusChanged: { if (activeFocus) { text = root.cfg.row === line.index ? String(root.cfg.amount) : isNaN(line.value) ? "" : line.value.toFixed(2); selectAll(); } else text = shown; }
                        onTextEdited: root.type(line.index, text)
                        Keys.onReturnPressed: focus = false
                        Keys.onEnterPressed: focus = false
                        Keys.onEscapePressed: focus = false
                        HoverHandler { id: over; cursorShape: Qt.IBeamCursor }
                    }
                    Text { y: 20; width: line.width; elide: Text.ElideRight; text: root.names[line.currency]; font.pixelSize: 11; color: "#fffbe2"; style: Text.Raised; styleColor: Qt.rgba(.2, .15, 0, .6) }
                    Rectangle {
                        anchors.right: parent.right; y: 4; width: 40; height: 17; radius: 3
                        color: pick.containsMouse ? Qt.rgba(1, 1, .9, .4) : "transparent"; border { width: pick.containsMouse ? 1 : 0; color: Qt.rgba(1, 1, .9, .7) }
                        Text { anchors { left: parent.left; leftMargin: 4; verticalCenter: parent.verticalCenter } text: line.currency; color: "#fffdf0"; font { pixelSize: 11; weight: Font.DemiBold } style: Text.Raised; styleColor: Qt.rgba(.2, .15, 0, .6) }
                        Text { anchors { right: parent.right; rightMargin: 3; verticalCenter: parent.verticalCenter } text: "▾"; color: "#fffdf0"; font.pixelSize: 9 }
                        MouseArea {
                            id: pick
                            anchors.fill: parent; hoverEnabled: true
                            onClicked: Shell.menu(this, 0, height, Object.keys(root.names).sort((a, b) => root.names[a].localeCompare(root.names[b])).map(c => ({ key: c, text: root.names[c] + " (" + c + ")", checked: c === line.currency })), key => root.choose(line.index, key))
                        }
                    }
                }
            }
        }
    }
}
