// SPDX-License-Identifier: GPL-2.0-or-later
// The sign-in and the lock screen: the users, the password, an answer that waits for OK, and the buttons in the corners.
// The program around it checks the password and answers with fail() or remark.
import QtQuick
import org.kde.plasma.private.keyboardindicator as KeyboardIndicator
import org.kde.plasma.workspace.components as Workspace
import org.kde.plasma.workspace.keyboardlayout as Keyboards

FocusScope {
    id: screen
    // {login, name, picture, needsPassword}
    property var users: []
    // whose password is asked for; -1 shows all users, users.length asks for the name too
    property int current: users.length === 1 ? 0 : users.length ? -1 : 0
    // the list also has a place for somebody whose account is on another computer
    property bool offersOther: false
    property string note: ""                 // a line below the name, such as "Locked"
    property bool working: false               // the password is being checked
    property string problem                    // waits for OK
    property string remark                     // below the password
    property string tip                        // below it, for as long as it is true
    property bool live: true                   // false: it only shows what it looks like, and leaves the keys to others
    property bool failed: false                // the last password was wrong, so the hint shows
    property bool canSwitch: users.length > 1  // shows "Switch User"
    property var powerItems: []
    property var sessions: []
    property int session: 0
    property alias password: passwordBox.text
    readonly property bool other: current === users.length
    readonly property var user: users[current] ?? {login: "", name: other ? "Other User" : "", picture: "", needsPassword: true}
    signal submitted(string login, string password)
    signal switched()

    function submit() {
        if (working || other && !loginBox.text)
            return;
        working = true;
        remark = "";
        submitted(other ? loginBox.text : user.login, passwordBox.text);
    }
    function fail(text) {
        working = false;
        failed = true;
        passwordBox.clear();
        problem = text;
    }
    function choose(index) {
        current = index;
        failed = false;
        remark = "";
        passwordBox.clear();
        loginBox.clear();
        if (current >= 0 && !other && !user.needsPassword)
            submit();
    }
    // the keys go to what is on the screen now
    function settle() {
        if (menu.owner || !live)
            return;
        const item = problem ? okButton : current < 0 ? list : other && !loginBox.text ? loginBox : passwordBox.visible ? passwordBox : arrow;
        item.forceActiveFocus();
    }
    onCurrentChanged: Qt.callLater(settle)
    onProblemChanged: Qt.callLater(settle)
    onWorkingChanged: Qt.callLater(settle)
    onUsersChanged: Qt.callLater(settle)
    Component.onCompleted: settle()

    KeyboardIndicator.KeyState { id: capsLock; key: Qt.Key_CapsLock }
    Rectangle { anchors.fill: parent; color: "black"; visible: Access.contrast }

    Item {
        id: stage
        readonly property real zoom: Access.large ? 1.5 : 1
        width: parent.width / zoom; height: parent.height / zoom
        scale: zoom
        transformOrigin: Item.TopLeft

        Item {
            id: middle
            anchors.horizontalCenter: parent.horizontalCenter
            width: parent.width
            // the on-screen keyboard needs the lower part of the screen
            y: Keyboards.KWinVirtualKeyboard.visible ? Math.max(8, parent.height * .27 - 130) : parent.height * .45 - 130
            Behavior on y { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }

            // all users
            GridView {
                id: list
                readonly property int places: screen.users.length + (screen.offersOther ? 1 : 0)
                readonly property int columns: Math.max(1, Math.min(places, Math.floor((stage.width - 40) / cellWidth)))
                visible: screen.current < 0 && !screen.working && !screen.problem
                anchors.horizontalCenter: parent.horizontalCenter
                width: columns * cellWidth
                height: Math.min(Math.ceil(places / columns) * cellHeight, stage.height - 260)
                y: Math.max(20 - middle.y, 110 - height / 2)
                cellWidth: 190; cellHeight: 190
                interactive: contentHeight > height
                clip: interactive
                model: places
                keyNavigationEnabled: true
                Keys.onReturnPressed: screen.choose(currentIndex)
                Keys.onEnterPressed: screen.choose(currentIndex)
                Keys.onSpacePressed: screen.choose(currentIndex)
                delegate: Item {
                    id: tile
                    required property int index
                    readonly property var user: screen.users[index] ?? {name: "Other User", picture: ""}
                    width: list.cellWidth; height: list.cellHeight
                    Accessible.role: Accessible.Button
                    Accessible.name: user.name
                    UserPicture {
                        anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: 14 }
                        name: tile.user.name
                        source: tile.user.picture
                        hot: over.containsMouse || list.activeFocus && tile.GridView.isCurrentItem
                    }
                    SignInText {
                        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 12 }
                        width: parent.width - 12
                        horizontalAlignment: Text.AlignHCenter
                        elide: Text.ElideRight
                        text: tile.user.name
                        font.pixelSize: 19
                    }
                    MouseArea { id: over; anchors.fill: parent; hoverEnabled: true; onClicked: screen.choose(tile.index) }
                }
            }

            // one user
            Column {
                visible: screen.current >= 0 && !screen.working && !screen.problem
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 0

                UserPicture {
                    anchors.horizontalCenter: parent.horizontalCenter
                    name: screen.user.name
                    source: screen.user.picture
                }
                Item { width: 1; height: 12 }
                SignInText {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: Math.min(implicitWidth, stage.width - 40)
                    elide: Text.ElideRight
                    text: screen.user.name
                    font.pixelSize: 24
                }
                SignInText {
                    anchors.horizontalCenter: parent.horizontalCenter
                    visible: text !== ""
                    text: screen.note
                    font.pixelSize: 15
                }
                Item { width: 1; height: 12 }
                TextBox {
                    id: loginBox
                    anchors.horizontalCenter: parent.horizontalCenter
                    visible: screen.other
                    placeholder: "User name"
                    onAccepted: passwordBox.forceActiveFocus()
                }
                Item { width: 1; height: 8; visible: screen.other }
                Item {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: passwordBox.width; height: passwordBox.height
                    TextBox {
                        id: passwordBox
                        visible: screen.user.needsPassword
                        placeholder: "Password"
                        secret: true
                        onAccepted: screen.submit()
                    }
                    ArrowButton {
                        id: arrow
                        x: passwordBox.visible ? parent.width + 9 : parent.width / 2 - width / 2
                        onClicked: screen.submit()
                    }
                }
                Item { width: 1; height: 12 }
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    visible: capsLock.locked && screen.user.needsPassword
                    spacing: 6
                    Image { width: 16; height: 16; source: "warning.svg"; sourceSize: Qt.size(48, 48); mipmap: true }
                    SignInText { text: "Caps Lock is on" }
                }
                SignInText {
                    readonly property string hint: screen.failed && !screen.other ? Access.hint(screen.user.login) : ""
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: Math.min(420, stage.width - 40)
                    visible: text !== ""
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    text: [hint ? "Password hint: " + hint : "", screen.remark, screen.tip].filter(line => line).join("\n")
                }
                Item { width: 1; height: 22; visible: switchButton.visible }
                PushButton {
                    id: switchButton
                    anchors.horizontalCenter: parent.horizontalCenter
                    visible: screen.canSwitch
                    text: "Switch User"
                    onClicked: {
                        passwordBox.clear();
                        screen.switched();
                    }
                }
            }

            // an answer that waits for OK
            Column {
                visible: screen.problem !== ""
                anchors.horizontalCenter: parent.horizontalCenter
                y: 100
                spacing: 22
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 12
                    Image { width: 32; height: 32; source: "error.svg"; sourceSize: Qt.size(96, 96); mipmap: true }
                    SignInText {
                        anchors.verticalCenter: parent.verticalCenter
                        width: Math.min(implicitWidth, stage.width - 120)
                        wrapMode: Text.Wrap
                        text: screen.problem
                        font.pixelSize: 15
                    }
                }
                PushButton {
                    id: okButton
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "OK"
                    onClicked: screen.problem = ""
                }
            }

            Working {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: screen.working
                y: 105
                text: "Welcome"
            }
        }

        // the corners
        Row {
            x: 24; y: 18
            spacing: 8
            CornerButton {
                visible: layouts.hasMultipleKeyboardLayouts
                tipAbove: false
                text: layouts.layoutNames.shortName.toUpperCase()
                name: "Keyboard: " + layouts.layoutNames.longName
                onClicked: { layouts.keyboardLayout.switchToNextLayout(); screen.settle(); }
                Workspace.KeyboardLayoutSwitcher { id: layouts; anchors.fill: parent; acceptedButtons: Qt.NoButton }
            }
            CornerButton {
                id: sessionButton
                visible: screen.sessions.length > 1
                tipAbove: false
                text: screen.sessions[screen.session] ?? ""
                name: "The desktop that opens"
                down: menu.owner === sessionButton
                onClicked: menu.show(sessionButton, screen.sessions.map((session, i) => ({text: session, checked: i === screen.session, run: () => { screen.session = i; screen.settle(); }})))
            }
        }
        CornerButton {
            id: accessButton
            anchors { left: parent.left; bottom: parent.bottom; margins: 24 }
            picture: "access.svg"
            name: "Ease of access"
            down: menu.owner === accessButton
            onClicked: menu.show(accessButton, [
                {text: "Type without the keyboard (On-Screen Keyboard)", checked: Keyboards.KWinVirtualKeyboard.visible, run: () => {
                    screen.settle();                     // it writes into the field that has the cursor
                    if (Keyboards.KWinVirtualKeyboard.visible)
                        Keyboards.KWinVirtualKeyboard.active = false;
                    else
                        Keyboards.KWinVirtualKeyboard.forceActivate();
                }},
                {text: "Make items on the screen larger", checked: Access.large, run: () => { Access.large = !Access.large; screen.settle(); }},
                {text: "See more contrast in the colors (High Contrast)", checked: Access.contrast, run: () => { Access.contrast = !Access.contrast; screen.settle(); }},
            ])
        }
        Wordmark {}
        PowerButton {
            anchors { right: parent.right; bottom: parent.bottom; margins: 24 }
            visible: items.length > 0
            items: screen.powerItems
            menu: menu
        }
        SignInMenu { id: menu; onVisibleChanged: if (!visible) Qt.callLater(screen.settle) }
    }
}
