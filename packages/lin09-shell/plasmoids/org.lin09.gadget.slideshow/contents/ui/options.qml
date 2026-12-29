// SPDX-License-Identifier: GPL-2.0-or-later
// The options of the Slide Show
import QtQuick
import QtQuick.Controls as Q
import org.lin09.aero

Column {
    id: page
    property alias cfg_folder: pictures.folder
    property alias cfg_recursive: recursive.checked
    property int cfg_seconds
    property int cfg_transition
    property alias cfg_shuffle: shuffle.checked
    spacing: 4
    PictureFolder { id: pictures; recursive: recursive.checked }

    Q.Label { text: "Folder:" }
    Row {
        width: parent.width; spacing: 6
        Q.TextField { width: parent.width - browse.width - 6; readOnly: true; text: pictures.folder === "" ? "Pictures" : pictures.folder.split("/").pop(); Q.ToolTip.text: pictures.folder; Q.ToolTip.visible: hovered && pictures.folder !== "" }
        Q.Button { id: browse; text: "Browse…"; onClicked: pictures.choose(page.Window.window) }
    }
    Q.Label { font.pixelSize: 11; opacity: .75; text: pictures.files.length === 1 ? "1 picture" : pictures.files.length + " pictures" }
    Q.CheckBox { id: recursive; text: "Include subfolders" }
    Item { width: 1; height: 4 }
    Q.Label { text: "Show each picture for:" }
    Q.ComboBox {
        width: parent.width
        readonly property var times: [5, 10, 15, 30, 60, 300, 900]
        model: ["5 seconds", "10 seconds", "15 seconds", "30 seconds", "1 minute", "5 minutes", "15 minutes"]
        Component.onCompleted: currentIndex = Math.max(0, times.indexOf(page.cfg_seconds))
        onActivated: page.cfg_seconds = times[currentIndex]
    }
    Item { width: 1; height: 4 }
    Q.Label { text: "Transition between pictures:" }
    Q.ComboBox { width: parent.width; model: ["None", "Fade", "Slide", "Zoom"]; Component.onCompleted: currentIndex = page.cfg_transition; onActivated: page.cfg_transition = currentIndex }
    Item { width: 1; height: 2 }
    Q.CheckBox { id: shuffle; text: "Shuffle pictures" }
}
