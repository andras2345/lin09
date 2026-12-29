// SPDX-License-Identifier: GPL-2.0-or-later
// White text that stays readable on every wallpaper.
import QtQuick

Text {
    color: "white"
    textFormat: Text.PlainText
    font.pixelSize: 13
    style: Text.Raised
    styleColor: Qt.rgba(0, .06, .2, .6)
}
