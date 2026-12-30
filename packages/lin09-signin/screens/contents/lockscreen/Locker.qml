// SPDX-License-Identifier: GPL-2.0-or-later
// The password and its check, once for all monitors. Each monitor has a page of its own, LockScreen.qml, and the page goes
// away with its monitor: some drop their signal for a moment when they wake up. The screen locker does not ask its question
// again for the new page, so what happened before has to be known here.
// The screen locker gives the name authenticator.
pragma Singleton
import QtQuick
import org.kde.kscreenlocker as ScreenLocker
import org.lin09.signin

Item {
    id: locker
    // Somebody is at the computer. Only then the locker waits for a password or a finger.
    property bool present: false
    // the locker has asked for the password, and nobody has answered yet
    property bool asked: false
    // what was typed, until the locker asks for it. It can be empty.
    property string answer
    property bool answered: false
    // it opened without a password, so one more click opens the desktop
    property bool open: false

    // what all pages show
    property string password                   // as far as it is typed
    property bool checking: false
    property bool failed: false                // the last password was wrong, so the hint shows
    property string problem                    // waits for OK
    property string remark
    readonly property string tip: Access.preview ? "This is a preview. Click, or press a key, to close it."
                                : authenticator.authenticatorTypes & ScreenLocker.Authenticator.Fingerprint ? "You can also use the fingerprint reader." : ""

    function touched() {
        if (Access.preview)
            return;
        present = true;
        rest.restart();
    }
    function submit(text) {
        touched();
        if (open) {
            Qt.quit();
            return;
        }
        checking = true;
        answer = text;
        answered = true;
        send();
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
    function fail(text) {
        forget();
        checking = false;
        password = "";
        failed = true;
        problem = text;
    }
    function note(text) {
        if (text && !remark.includes(text))
            remark = remark ? remark + "\n" + text : text;
    }
    function hear(question) {
        asked = question !== "";
        // one more question after the password, for example for a code
        if (asked && checking && !answered) {
            checking = false;
            password = "";
            note(question);
        }
        // An answer in the same moment would get lost: the locker waits for it only after its signals.
        Qt.callLater(send);
    }
    onPresentChanged: {
        if (present) {
            authenticator.startAuthenticating();
        } else {
            asked = false;
            authenticator.stopAuthenticating();
        }
    }
    // The locker can have asked before there was a page.
    Component.onCompleted: asked = authenticator.promptForSecret !== "" || authenticator.prompt !== ""

    Timer {
        id: rest
        interval: 10000
        onTriggered: {
            if (locker.password || locker.checking)
                restart();
            else
                locker.present = false;
        }
    }
    // The locker needs a moment until it can ask, and it may end its question. It starts again as long as somebody is there.
    Timer { interval: 250; repeat: true; running: locker.present && !authenticator.unlocked; onTriggered: authenticator.startAuthenticating() }
    // An answer is there, but no question for it: the locker begins anew, each time with more patience.
    Timer {
        property int patience: 1
        interval: 4000 * patience
        repeat: true
        running: locker.answered && !locker.asked && !authenticator.inPasswordDelay
        onTriggered: {
            patience *= 2;
            authenticator.stopAuthenticating();
            authenticator.startAuthenticating();
        }
        onRunningChanged: if (!running) patience = 1
    }
    // Never wait for good: without a result the password can be typed again.
    Timer {
        interval: 60000
        running: locker.checking && !authenticator.unlocked
        onTriggered: {
            locker.present = false;
            locker.fail("Lin09 could not check the password. Type it again.");
            locker.touched();
        }
    }

    Connections {
        target: authenticator
        function onPromptForSecretChanged() { locker.hear(authenticator.promptForSecret); }
        function onPromptChanged() {
            locker.hear(authenticator.prompt);
            locker.note(authenticator.prompt);
        }
        function onInPasswordDelayChanged() { locker.send(); }
        function onInfoMessageChanged() { locker.note(authenticator.infoMessage); }
        function onErrorMessageChanged() { locker.note(authenticator.errorMessage); }
        function onNoninteractiveError(kind, from) { locker.note(from.errorMessage); }
        function onFailed(kind) {
            if (kind !== 0)
                return;                  // a finger or a card, not the password
            locker.asked = false;
            if (locker.checking && !locker.answered)
                locker.fail("The password is incorrect.");
            if (locker.present)
                authenticator.startAuthenticating();
        }
        function onSucceeded() {
            authenticator.stopAuthenticating();
            if (authenticator.hadPrompt || locker.checking)
                Qt.quit();
            else
                locker.open = true;
        }
    }
}
