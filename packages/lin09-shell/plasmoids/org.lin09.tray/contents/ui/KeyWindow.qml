// SPDX-License-Identifier: GPL-2.0-or-later
// Asks for the key of a wireless network
import QtQuick
import org.kde.desktop as Controls

Window {
    id: ask
    property string network
    property bool wep: false
    signal typed(string key)
    readonly property bool good: wep ? /^(.{5}|.{13}|[0-9A-Fa-f]{10}|[0-9A-Fa-f]{26})$/.test(field.text) : field.text.length >= 8 && field.text.length <= 64

    title: "Connect to a Network"
    flags: Qt.Dialog
    width: 432; height: 246
    minimumWidth: width; maximumWidth: width; minimumHeight: height; maximumHeight: height
    color: "white"
    onVisibleChanged: if (visible) { field.text = ""; field.forceActiveFocus(); requestActivate(); }
    function send() { if (good) { visible = false; typed(field.text); } }

    Text { x: 24; y: 20; width: parent.width - 48; text: "Type the network security key"; color: "#003399"; font.pixelSize: 16 }
    Text { x: 24; y: 50; width: parent.width - 48; text: "Network name: " + ask.network; elide: Text.ElideRight; font.pixelSize: 12 }
    Text { x: 24; y: 84; text: "Security key:"; font.pixelSize: 12 }
    Controls.TextField {
        id: field
        x: 112; y: 78; width: 288
        echoMode: hide.checked ? TextInput.Password : TextInput.Normal
        inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase | Qt.ImhSensitiveData
        onAccepted: ask.send()
        Keys.onEscapePressed: ask.visible = false
    }
    Controls.CheckBox { id: hide; x: 112; y: 112; text: "Hide characters" }
    Text {
        x: 24; y: 146; width: parent.width - 48
        visible: field.text.length > 0 && !ask.good
        text: ask.wep ? "The key has 5 or 13 characters, or 10 or 26 digits from 0 to F." : "The key has 8 to 64 characters."
        color: "#6d6d6d"; font.pixelSize: 12
    }
    Rectangle {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 46
        color: "#f0f0f0"
        Rectangle { width: parent.width; height: 1; color: "#dfdfdf" }
        Row {
            anchors { right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter }
            spacing: 8
            Controls.Button { text: "OK"; width: 78; enabled: ask.good; highlighted: true; onClicked: ask.send() }
            Controls.Button { text: "Cancel"; width: 78; onClicked: ask.visible = false }
        }
    }
}
