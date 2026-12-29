// SPDX-License-Identifier: GPL-2.0-or-later
// What a sign of the system shows and does. The cells beside the clock and behind the arrow take it from here.
import QtQuick

Item {
    property string key                 // "lin09.volume"
    property string name                // "Volume", for the Control Panel
    property bool present: true         // there is something to show, for example a battery
    property bool urgent: false         // comes out from behind the arrow for as long as this is true
    property string icon
    property string letters: ""
    property string tip
    property string detail: ""
    property bool busy: false
    property bool open: false
    visible: false

    function click(cell) {}
    function middle() {}
    function wheel(steps) {}
    /// what a right-click offers, see Shell.menu()
    function entries() { return []; }
    function choose(key) {}
}
