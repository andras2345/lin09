// SPDX-License-Identifier: GPL-2.0-or-later
// The picture of a user in a glass frame. Without a picture it shows the first letter of the name.
import QtQuick
import QtQuick.Effects

Item {
    id: picture
    property string name
    property url source
    property bool hot: false            // under the pointer or chosen with the keys
    implicitWidth: 130; implicitHeight: 130

    RectangularShadow {
        anchors.fill: frame
        radius: frame.radius; blur: 18; offset.y: 4
        color: Qt.rgba(0, .04, .16, .65)
    }
    RectangularShadow {
        anchors.fill: frame
        radius: frame.radius; blur: 22; spread: 3
        color: Qt.rgba(.72, .93, 1, .95)
        opacity: picture.hot ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 160 } }
    }
    Rectangle {
        id: frame
        anchors.fill: parent
        radius: 7
        border.color: Qt.rgba(1, 1, 1, .85)
        gradient: Gradient {
            GradientStop { position: 0; color: Qt.rgba(.86, .93, 1, .82) }
            GradientStop { position: .47; color: Qt.rgba(.6, .78, .96, .7) }
            GradientStop { position: .53; color: Qt.rgba(.4, .64, .91, .7) }
            GradientStop { position: 1; color: Qt.rgba(.62, .84, 1, .8) }
        }
    }
    Rectangle {
        anchors { fill: parent; margins: 8 }
        radius: 2
        border.color: Qt.rgba(0, .1, .3, .6)
        gradient: Gradient {
            GradientStop { position: 0; color: "#ffb347" }
            GradientStop { position: 1; color: "#e2560c" }
        }
        Text {
            anchors.centerIn: parent
            visible: face.status !== Image.Ready
            text: picture.name.charAt(0).toUpperCase()
            textFormat: Text.PlainText
            color: "white"
            font { pixelSize: parent.height * .56; weight: Font.Light }
        }
        Image {
            id: face
            anchors { fill: parent; margins: 1 }
            source: picture.source
            sourceSize: Qt.size(256, 256)
            fillMode: Image.PreserveAspectCrop
            mipmap: true
            cache: false
        }
    }
}
