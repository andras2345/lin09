// SPDX-License-Identifier: GPL-2.0-or-later
// The logo with the name, at the lower edge of the screen.
import QtQuick

Image {
    anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 46 }
    width: 156; height: 39
    source: Qt.resolvedUrl("wordmark.svg")     // it would look in the folder of the file that uses it
    sourceSize: Qt.size(468, 117)
    mipmap: true
}
