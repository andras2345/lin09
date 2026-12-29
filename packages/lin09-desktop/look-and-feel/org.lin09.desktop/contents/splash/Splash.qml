// SPDX-License-Identifier: GPL-2.0-or-later
// "Welcome" between signing in and the desktop. It continues the last picture of the sign-in screen.
import QtQuick
import org.lin09.signin

Backdrop {
    id: root
    // Plasma raises this from 1 to 6 while the desktop starts; some numbers can be left out. At 5 the desktop is there.
    property int stage

    Item {
        anchors.fill: parent
        opacity: root.stage < 5 ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 350; easing.type: Easing.InOutQuad } }

        Working { x: (parent.width - width) / 2; y: parent.height * .45 - 25; text: "Welcome" }     // where SignInScreen has it
        Wordmark {}
    }
}
