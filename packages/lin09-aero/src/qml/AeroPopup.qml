// SPDX-License-Identifier: GPL-2.0-or-later
// A popup over the taskbar. It fades and slides in, and closes when something else gets the focus.
import QtQuick
import org.lin09.aero

Window {
    id: popup
    property bool open: false
    property bool keyboard: true
    property string scope: "lin09-popup"
    property real left: 0
    property real bottom: 0
    property int slide: 12
    property int duration: 170
    property bool hold: false // a menu of the popup has the focus
    default property alias content: holder.data
    signal dismissed()

    /// see Shell.menu(); the popup stays open for as long as the menu does
    function menuAt(item, x, y, entries, then) {
        hold = true;
        Shell.menu(item, x, y, entries, key => {
            hold = false;
            if (key) then(key);
            if (open && keyboard && !active) leave.restart();
        });
    }

    flags: Qt.FramelessWindowHint
    color: "transparent"
    visible: false
    // On Wayland a window is not told where it is, and the tips of what is in it would open in the corner of the screen
    x: Screen.virtualX + left
    y: Screen.virtualY + Screen.height - bottom - height

    onOpenChanged: {
        if (open) {
            if (keyboard)
                Shell.popup = popup;        // closes the one that was open
            Shell.place(popup, left, bottom, keyboard, scope);
            visible = true;
            hide.stop();
            show.restart();
            if (keyboard) requestActivate();
        } else {
            show.stop();
            hide.restart();
            dismissed();
        }
    }
    onLeftChanged: if (visible) Shell.move(popup, left, bottom)
    onActiveChanged: if (!active && open && keyboard && !hold) leave.restart()
    Timer { id: leave; interval: 60; onTriggered: if (!popup.active && !popup.hold) popup.open = false }

    Item {
        id: holder
        width: parent.width; height: parent.height
        opacity: 0
        Keys.onEscapePressed: popup.open = false
    }
    ParallelAnimation {
        id: show
        NumberAnimation { target: holder; property: "opacity"; to: 1; duration: popup.duration; easing.type: Easing.OutCubic }
        NumberAnimation { target: holder; property: "y"; from: popup.slide; to: 0; duration: popup.duration + 40; easing.type: Easing.OutCubic }
    }
    SequentialAnimation {
        id: hide
        ParallelAnimation {
            NumberAnimation { target: holder; property: "opacity"; to: 0; duration: popup.duration * .8; easing.type: Easing.InCubic }
            NumberAnimation { target: holder; property: "y"; to: popup.slide * .6; duration: popup.duration * .8; easing.type: Easing.InCubic }
        }
        ScriptAction { script: popup.visible = false }
    }
}
