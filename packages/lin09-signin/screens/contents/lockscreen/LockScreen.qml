// SPDX-License-Identifier: GPL-2.0-or-later
// The lock screen, once for each monitor. What belongs to all of them is in Locker.qml. The screen locker gives the names
// authenticator, config, kscreenlocker_userName and kscreenlocker_userImage, and puts the wallpaper behind this page.
import QtQuick
import org.kde.kscreenlocker as ScreenLocker
import org.kde.plasma.private.sessions
import org.lin09.signin
import "."

Item {
    id: root
    // the screen locker sets this when the first picture is on the screen
    property bool viewVisible: false
    implicitWidth: 800; implicitHeight: 600
    Component.onCompleted: Locker.touched()

    SessionManagement {
        id: system
        onAboutToSuspend: Locker.password = ""
    }

    // the clock, if the settings of the lock screen ask for it
    Column {
        id: time
        anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: parent.height * .05 }
        visible: config.alwaysShowClock && !Access.large
        z: 1
        SignInText { id: clock; anchors.horizontalCenter: parent.horizontalCenter; font { pixelSize: 56; weight: Font.Light } }
        SignInText { id: day; anchors.horizontalCenter: parent.horizontalCenter; font.pixelSize: 17 }
        Timer {
            interval: 1000; repeat: true; running: time.visible; triggeredOnStart: true
            onTriggered: {
                const now = new Date();
                clock.text = Qt.formatTime(now, Qt.locale().timeFormat(Locale.ShortFormat));
                day.text = now.toLocaleDateString(Qt.locale(), Locale.LongFormat);
            }
        }
    }

    SignInScreen {
        id: page
        anchors.fill: parent
        focus: live
        live: !Access.preview
        users: [{login: Access.login, name: kscreenlocker_userName, needsPassword: !Locker.open,
                 picture: kscreenlocker_userImage ? "file://" + kscreenlocker_userImage.split("/").map(encodeURIComponent).join("/") : ""}]
        note: "Locked"
        tip: Locker.tip
        canSwitch: system.canSwitchUser
        // Restart and shut down are not here: programs of the locked desktop could still have questions.
        powerItems: [
            {text: "Sleep", shown: system.canSuspend, run: () => { Locker.password = ""; system.suspend(); }},
            {text: "Hibernate", shown: system.canHibernate, run: () => { Locker.password = ""; system.hibernate(); }},
        ].filter(item => item.shown)
        onPasswordChanged: {
            Locker.password = password;
            Locker.touched();
        }
        onProblemChanged: Locker.problem = problem
        onRemarkChanged: Locker.remark = remark
        onSwitched: system.switchUser()
        onSubmitted: (login, password) => Locker.submit(password)
        Keys.onPressed: event => { Locker.touched(); event.accepted = false; }
    }
    // The page changes these itself too. That would end a binding there.
    Binding { target: page; property: "password"; value: Locker.password }
    Binding { target: page; property: "working"; value: Locker.checking }
    Binding { target: page; property: "failed"; value: Locker.failed }
    Binding { target: page; property: "problem"; value: Locker.problem }
    Binding { target: page; property: "remark"; value: Locker.remark }
    // hands, a pen or the pointer
    HoverHandler { onPointChanged: Locker.touched() }
    TapHandler { onPressedChanged: Locker.touched() }

    // "Preview" in the Screen Lock Settings: nothing is locked, and a click or a key closes it
    MouseArea {
        anchors.fill: parent
        z: 3
        visible: Access.preview
        focus: visible
        hoverEnabled: true
        onPressed: Access.endPreview()
        Keys.onPressed: Access.endPreview()
    }

    // other ways than the password: a card, the face, a key
    Row {
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 120 }
        spacing: 8
        visible: ways.count > 1
        Repeater {
            id: ways
            model: ScreenLocker.AuthenticatorModel
            PushButton {
                required property int type
                required property string tooltip
                required property bool functional
                visible: functional
                opacity: authenticator.authenticator === type ? 1 : .7
                text: tooltip
                onClicked: { authenticator.authenticator = type; Locker.remark = ""; }
            }
        }
    }

    Loader {
        id: media
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 100 }
        active: config.showMediaControls
        source: "MediaControls.qml"
        Connections { target: media.item; ignoreUnknownSignals: true; function onUsed() { Locker.touched(); } }
    }
    Loader {
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 24 }
        z: 2
        active: root.viewVisible
        source: "LockOsd.qml"
    }
}
