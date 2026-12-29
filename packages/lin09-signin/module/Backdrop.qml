// SPDX-License-Identifier: GPL-2.0-or-later
// Lin09's own wallpaper over the whole screen; black in high contrast.
import QtQuick

Rectangle {
    color: Access.contrast ? "black" : "#0b3f96"
    Image {
        anchors.fill: parent
        visible: !Access.contrast
        source: visible ? "file:///usr/share/wallpapers/Lin09/contents/images/3840x2560.jpg" : ""
        sourceSize.height: Screen.height * Screen.devicePixelRatio
        fillMode: Image.PreserveAspectCrop
    }
}
