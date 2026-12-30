// SPDX-License-Identifier: GPL-2.0-or-later
// The screen of Ctrl+Alt+Del and of the power key: lock, switch user, log off, change the password, Task Manager and
// the red button. If a program only wants to shut down, restart or log off, it asks for that alone.
// Plasma's logout program gives sdtype, ShutdownType, maysd, canLogout, spdMethods and softwareUpdatePending.
import QtQuick
import org.kde.plasma.private.sessions
import org.lin09.signin

Item {
    id: root
    signal logoutRequested()
    signal haltRequested()
    signal haltUpdateRequested()
    signal suspendRequested(int spdMethod)
    signal rebootRequested()
    signal rebootRequested2(int opt)
    signal rebootUpdateRequested()
    signal cancelRequested()
    signal lockScreenRequested()
    signal cancelSoftwareUpdateRequested()

    readonly property bool all: sdtype === ShutdownType.ShutdownTypeDefault
    // the list is on one screen; the others only have the wallpaper
    readonly property bool main: Application.screens.length < 2 || Application.screens[0].name === Screen.name
    readonly property var question: {
        const updates = softwareUpdatePending ? " Updates will be installed." : "";
        switch (sdtype) {
        case ShutdownType.ShutdownTypeReboot:
            return {text: "Your computer will restart." + updates, button: "Restart", run: () => softwareUpdatePending ? rebootUpdateRequested() : rebootRequested()};
        case ShutdownType.ShutdownTypeHalt:
            return {text: "Your computer will shut down." + updates, button: "Shut down", run: () => softwareUpdatePending ? haltUpdateRequested() : haltRequested()};
        default:
            return {text: "Your programs will be closed, and you will be logged off.", button: "Log off", run: () => logoutRequested()};
        }
    }

    function start(program, page) {
        Access.start(program, page ? [page] : []);
        cancelRequested();
    }

    SessionManagement { id: system }
    SessionsModel { id: others; includeUnusedSessions: false; includeOwnSession: false }

    Backdrop { anchors.fill: parent }

    FocusScope {
        id: stage
        readonly property real zoom: Access.large ? 1.5 : 1
        visible: root.main
        focus: true
        width: parent.width / zoom; height: parent.height / zoom
        scale: zoom
        transformOrigin: Item.TopLeft
        Keys.onEscapePressed: root.cancelRequested()

        Column {
            anchors.horizontalCenter: parent.horizontalCenter
            y: parent.height * .42 - height / 2
            spacing: 26

            Column {
                id: list
                visible: root.all
                spacing: 4
                Repeater {
                    model: [
                        {text: "Lock this computer", shown: system.canLock, run: () => root.lockScreenRequested()},
                        {text: "Switch User", shown: system.canSwitchUser, run: () => { system.switchUser(); root.cancelRequested(); }},
                        {text: "Log off", shown: canLogout, run: () => root.logoutRequested()},
                        {text: "Change a password...", shown: true, run: () => root.start("lin09-controlpanel", "users/4")},
                        {text: "Start Task Manager", shown: true, run: () => root.start("lin09-taskmanager")},
                    ].filter(item => item.shown)
                    Item {
                        id: entry
                        required property var modelData
                        required property int index
                        readonly property bool hot: over.containsMouse || activeFocus
                        implicitWidth: 250; implicitHeight: 34
                        activeFocusOnTab: true
                        focus: index === 0
                        Accessible.role: Accessible.Button
                        Accessible.name: modelData.text
                        Accessible.onPressAction: modelData.run()
                        Keys.onReturnPressed: modelData.run()
                        Keys.onEnterPressed: modelData.run()
                        Keys.onSpacePressed: modelData.run()
                        Keys.onUpPressed: nextItemInFocusChain(false).forceActiveFocus()
                        Keys.onDownPressed: nextItemInFocusChain(true).forceActiveFocus()
                        Rectangle {
                            anchors.fill: parent
                            radius: 4
                            opacity: entry.hot ? 1 : 0
                            Behavior on opacity { NumberAnimation { duration: 130 } }
                            border.color: Qt.rgba(1, 1, 1, .5)
                            gradient: Gradient {
                                GradientStop { position: 0; color: Qt.rgba(1, 1, 1, .3) }
                                GradientStop { position: .49; color: Qt.rgba(1, 1, 1, .12) }
                                GradientStop { position: .51; color: Qt.rgba(1, 1, 1, .04) }
                                GradientStop { position: 1; color: Qt.rgba(1, 1, 1, .2) }
                            }
                        }
                        ArrowButton {
                            x: 7; anchors.verticalCenter: parent.verticalCenter
                            width: 21; height: 21
                            activeFocusOnTab: false
                            onClicked: entry.modelData.run()
                        }
                        SignInText { x: 40; anchors.verticalCenter: parent.verticalCenter; text: entry.modelData.text; font.pixelSize: 16 }
                        MouseArea { id: over; anchors.fill: parent; hoverEnabled: true; onClicked: entry.modelData.run() }
                    }
                }
            }

            // one question, with an answer after half a minute
            SignInText {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: !root.all
                horizontalAlignment: Text.AlignHCenter
                text: root.question.text + "\nThis happens by itself in " + clock.left + (clock.left === 1 ? " second." : " seconds.")
                font.pixelSize: 17
                lineHeight: 1.5
            }
            SignInText {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: others.count > 0 && sdtype !== ShutdownType.ShutdownTypeNone
                text: "Another user is logged on. If the computer shuts down or restarts, that person could lose unsaved work."
            }
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 10
                PushButton { visible: !root.all; focus: !root.all; text: root.question.button; onClicked: root.question.run() }
                PushButton { text: "Cancel"; onClicked: root.cancelRequested() }
            }
        }

        CornerButton {
            id: accessButton
            anchors { left: parent.left; bottom: parent.bottom; margins: 24 }
            picture: "access.svg"
            name: "Ease of access"
            down: menu.owner === accessButton
            onClicked: menu.show(accessButton, [
                {text: "Make items on the screen larger", checked: Access.large, run: () => Access.large = !Access.large},
                {text: "See more contrast in the colors (High Contrast)", checked: Access.contrast, run: () => Access.contrast = !Access.contrast},
            ])
        }
        Wordmark {}
        PowerButton {
            anchors { right: parent.right; bottom: parent.bottom; margins: 24 }
            visible: root.all && items.length > 0
            menu: menu
            items: [
                {text: "Install updates and shut down", shown: maysd && softwareUpdatePending, run: () => root.haltUpdateRequested()},
                {text: "Install updates and restart", shown: maysd && softwareUpdatePending, run: () => root.rebootUpdateRequested()},
                {text: softwareUpdatePending ? "Shut down without updating" : "Shut down", shown: maysd, run: () => root.haltRequested()},
                {text: softwareUpdatePending ? "Restart without updating" : "Restart", shown: maysd, run: () => root.rebootRequested()},
                {text: "Sleep", shown: spdMethods.SuspendState, run: () => root.suspendRequested(2)},
                {text: "Hibernate", shown: spdMethods.HibernateState, run: () => root.suspendRequested(4)},
            ].filter(item => item.shown)
        }
        SignInMenu { id: menu }
    }
    Timer {
        id: clock
        property int left: 30
        interval: 1000; repeat: true
        running: !root.all && root.main
        onTriggered: if (--left === 0) root.question.run()
    }

    // appears softly
    opacity: 0
    NumberAnimation on opacity { to: 1; duration: 180 }
}
