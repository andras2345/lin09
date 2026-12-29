// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import org.kde.plasma.private.sessions
import org.lin09.greeter
import org.lin09.signin

SignInScreen {
    id: screen
    users: Greeter.users
    offersOther: Greeter.offersOther
    sessions: Greeter.sessions
    session: Greeter.lastSession
    powerItems: [
        {text: "Shut down", shown: system.canShutdown, run: () => system.requestShutdown(SessionManagement.ConfirmationMode.Skip)},
        {text: "Restart", shown: system.canReboot, run: () => system.requestReboot(SessionManagement.ConfirmationMode.Skip)},
        {text: "Sleep", shown: system.canSuspend, run: () => { password = ""; system.suspend(); }},
        {text: "Hibernate", shown: system.canHibernate, run: () => { password = ""; system.hibernate(); }},
    ].filter(item => item.shown)
    onSwitched: choose(-1)
    onSubmitted: (login, password) => Greeter.signIn(login, password, session)
    Component.onCompleted: {
        const first = Greeter.first(), place = users.findIndex(user => user.login === first.login);
        if (place < 0)
            return;
        current = place;
        password = first.password;
        submit();
    }

    // the sign-in service draws the wallpaper itself
    Loader { anchors.fill: parent; z: -1; active: Greeter.test; sourceComponent: Backdrop {} }

    // appears softly over the wallpaper
    opacity: 0
    NumberAnimation on opacity { to: 1; duration: 350; easing.type: Easing.OutCubic }

    SessionManagement { id: system }
    Connections {
        target: Greeter
        function onFailed() { screen.fail("The user name or password is incorrect."); }
        function onMessage(text) { screen.remark = text; }
    }
}
