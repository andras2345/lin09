// SPDX-License-Identifier: GPL-2.0-or-later
// A white field for a name or a password.
import QtQuick

FocusScope {
    id: box
    property alias text: input.text
    property bool secret: false
    property string placeholder
    signal accepted()
    implicitWidth: 225; implicitHeight: 27
    activeFocusOnTab: true

    function selectAll() { input.selectAll(); }
    function clear() { input.clear(); }

    Rectangle {
        anchors.fill: parent
        radius: 3
        color: "white"
        border.color: input.activeFocus ? "#2f7fcf" : "#5e7ea6"
    }
    Rectangle { anchors { fill: parent; margins: 1 } radius: 2; color: "transparent"; border.color: input.activeFocus ? "#a5d2f7" : "#dbe6f2" }
    Text {
        anchors { fill: input }
        verticalAlignment: Text.AlignVCenter
        visible: input.text === "" && input.preeditText === ""
        text: box.placeholder
        textFormat: Text.PlainText
        color: "#767c86"
        font.pixelSize: 13
        elide: Text.ElideRight
    }
    TextInput {
        id: input
        anchors { fill: parent; leftMargin: 7; rightMargin: 7 }
        focus: true
        clip: true
        verticalAlignment: TextInput.AlignVCenter
        color: "black"
        selectionColor: "#3399ff"; selectedTextColor: "white"
        selectByMouse: true
        font.pixelSize: 13
        echoMode: box.secret ? TextInput.Password : TextInput.Normal
        passwordCharacter: "\u25cf"
        inputMethodHints: box.secret ? Qt.ImhSensitiveData | Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText | Qt.ImhHiddenText : Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
        Accessible.name: box.placeholder
        Accessible.passwordEdit: box.secret
        onAccepted: box.accepted()
    }
}
