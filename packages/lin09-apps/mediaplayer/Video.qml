// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtMultimedia

Rectangle {
    property bool fill: false
    readonly property rect source: out.sourceRect
    color: "black"
    VideoOutput {
        id: out
        objectName: "out"
        anchors.fill: parent
        fillMode: parent.fill ? VideoOutput.PreserveAspectCrop : VideoOutput.PreserveAspectFit
    }
}
