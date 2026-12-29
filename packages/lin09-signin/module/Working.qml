// SPDX-License-Identifier: GPL-2.0-or-later
// The turning ring with a word beside it.
import QtQuick

Row {
    id: working
    property alias text: words.text
    spacing: 14

    Image {
        anchors.verticalCenter: parent.verticalCenter
        width: 30; height: 30
        source: "ring.png"
        mipmap: true
        RotationAnimator on rotation { from: 0; to: 360; duration: 1200; loops: Animation.Infinite; running: working.visible }
    }
    SignInText {
        id: words
        anchors.verticalCenter: parent.verticalCenter
        font { pixelSize: 25; weight: Font.Light }
    }
}
