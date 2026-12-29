// SPDX-License-Identifier: GPL-2.0-or-later
// The lock screen. The screen locker gives the names authenticator, config, kscreenlocker_userName and
// kscreenlocker_userImage, and puts the wallpaper behind this page.
import QtQuick
import org.kde.kscreenlocker as ScreenLocker
import org.kde.plasma.private.sessions
import org.lin09.signin

Item {
    id: root
    // the screen locker sets this when the first picture is on the screen
    property bool viewVisible: false
    // Somebody is at the computer. Only then the locker waits for a password or a finger.
    property bool present: false
    // the locker has asked for the password, and nobody has answered yet
    property bool asked: false
    // what was typed, until the locker asks for it. It can be empty.
    property string answer
    property bool answered: false
    // it opened without a password, so one more click opens the desktop
    property bool open: false
    implicitWidth: 800; implicitHeight: 600

    function touched() {
        present = true;
        rest.restart();
    }
    function send() {
        if (!answered || !asked || authenticator.inPasswordDelay)
            return;
        const text = answer;
        forget();
        asked = false;
        authenticator.respond(text);
    }
    function forget() {
        answer = "";
        answered = false;
    }
    function note(text) {
        if (text && !page.remark.includes(text))
            page.remark = page.remark ? page.remark + "\n" + text : text;
    }
    onPresentChanged: {
        if (present) {
            authenticator.startAuthenticating();
        } else {
            asked = false;
            authenticator.stopAuthenticating();
        }
    }
    Component.onCompleted: touched()

    Timer {
        id: rest
        interval: 10000
        onTriggered: {
            if (page.password || page.working)
                restart();
            else
                root.present = false;
        }
    }
    // The locker needs a moment until it can ask, and it may end its question. It starts again as long as somebody is there.
    Timer { interval: 250; repeat: true; running: root.present && !authenticator.unlocked; onTriggered: authenticator.startAuthenticating() }
    // Never wait for good: without a result the password can be typed again.
    Timer {
        interval: 60000
        running: page.working && !authenticator.unlocked
        onTriggered: {
            root.present = false;
            root.forget();
            page.fail("Lin09 could not check the password. Type it again.");
            root.touched();
        }
    }

    Connections {
        target: authenticator
        // An answer in the same moment would get lost: the locker waits for it only after these signals.
        function onPromptForSecretChanged() {
            root.asked = authenticator.promptForSecret !== "";
            Qt.callLater(root.send);
        }
        function onPromptChanged() {
            root.asked = authenticator.prompt !== "";
            root.note(authenticator.prompt);
            Qt.callLater(root.send);
        }
        function onInPasswordDelayChanged() { root.send(); }
        function onInfoMessageChanged() { root.note(authenticator.infoMessage); }
        function onErrorMessageChanged() { root.note(authenticator.errorMessage); }
        function onNoninteractiveError(kind, from) { root.note(from.errorMessage); }
        function onFailed(kind) {
            if (kind !== 0)
                return;                  // a finger or a card, not the password
            root.asked = false;
            root.forget();
            page.fail("The password is incorrect.");
            if (root.present)
                authenticator.startAuthenticating();
        }
        function onSucceeded() {
            authenticator.stopAuthenticating();
            if (authenticator.hadPrompt || page.working) {
                Qt.quit();
            } else {
                root.open = true;
                page.working = false;
            }
        }
    }
    SessionManagement {
        id: system
        onAboutToSuspend: page.password = ""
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
        focus: true
        users: [{login: Access.login, name: kscreenlocker_userName, needsPassword: !root.open,
                 picture: kscreenlocker_userImage ? "file://" + kscreenlocker_userImage.split("/").map(encodeURIComponent).join("/") : ""}]
        note: "Locked"
        canSwitch: system.canSwitchUser
        // Restart and shut down are not here: programs of the locked desktop could still have questions.
        powerItems: [
            {text: "Sleep", shown: system.canSuspend, run: () => { page.password = ""; system.suspend(); }},
            {text: "Hibernate", shown: system.canHibernate, run: () => { page.password = ""; system.hibernate(); }},
        ].filter(item => item.shown)
        remark: authenticator.authenticatorTypes & ScreenLocker.Authenticator.Fingerprint ? "You can also use the fingerprint reader." : ""
        onPasswordChanged: root.touched()
        onSwitched: system.switchUser()
        onSubmitted: (login, password) => {
            root.touched();
            if (root.open) {
                Qt.quit();
                return;
            }
            root.answer = password;
            root.answered = true;
            root.send();
        }
        Keys.onPressed: event => { root.touched(); event.accepted = false; }
    }
    // hands, a pen or the pointer
    HoverHandler { onPointChanged: root.touched() }
    TapHandler { onPressedChanged: root.touched() }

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
                onClicked: { authenticator.authenticator = type; page.remark = ""; }
            }
        }
    }

    Loader {
        id: media
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 100 }
        active: config.showMediaControls
        source: "MediaControls.qml"
        Connections { target: media.item; ignoreUnknownSignals: true; function onUsed() { root.touched(); } }
    }
    Loader {
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 24 }
        z: 2
        active: root.viewVisible
        source: "LockOsd.qml"
    }
}
