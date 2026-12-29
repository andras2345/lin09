// SPDX-License-Identifier: GPL-2.0-or-later
// The options of the Picture Puzzle
import QtQuick
import QtQuick.Controls as Q
import org.lin09.aero
import "pictures.js" as Pictures

Column {
    property alias cfg_picture: preview.current
    property alias cfg_numbers: numbers.checked
    spacing: 8
    Q.Label { text: "Select a picture:" }
    ChoicePreview {
        id: preview
        width: parent.width
        count: Pictures.list.length
        Image { anchors.centerIn: parent; width: 146; height: 146; source: Pictures.list[preview.current] ?? ""; sourceSize.height: 292; fillMode: Image.PreserveAspectCrop; asynchronous: true }
    }
    Q.CheckBox { id: numbers; text: "Show numbers on the tiles" }
}
