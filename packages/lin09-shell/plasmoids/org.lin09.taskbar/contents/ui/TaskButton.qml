// SPDX-License-Identifier: GPL-2.0-or-later
// One button: hollow for pinned programs, a pane of glass for running ones, stacked panes for several windows.
import QtQuick
import org.kde.kirigami as Kirigami
import org.kde.taskmanager as TaskManager
import org.lin09.aero

Item {
    id: button
    required property var model
    required property int index
    property var bar
    readonly property bool running: !model.IsLauncher && !model.IsStartup
    readonly property bool active: running && (model.IsActive === true)
    readonly property bool attention: model.IsDemandingAttention === true || launcher.urgent
    readonly property int windows: model.IsGroupParent ? model.ChildCount : (running ? 1 : 0)
    readonly property bool hovered: area.containsMouse || (bar.previews.open && bar.previews.button === button)
    readonly property color light: Shell.iconColor(model.decoration)
    readonly property string title: model.AppName || model.display || ""

    readonly property bool missing: model.IsLauncher === true && !model.AppId // uninstalled: the button comes back with the program
    readonly property bool named: bar.labels && running && width > 60
    x: { if (dragging) return dragX; bar.looked; return bar.startOf(index); }
    width: missing ? 0 : bar.labels && running ? bar.wide : bar.slot; height: bar.height
    visible: !missing
    z: dragging ? 10 : 0
    property bool dragging: false
    property real dragX: 0
    // When a pinned program starts or ends, its button is replaced in several steps: the new one comes at the end or beside it
    // and then takes the place. Nobody should see that, so nothing moves before it is over, and a new button does not slide.
    Behavior on x {
        enabled: !button.dragging && button.ready
        SequentialAnimation {
            PauseAnimation { duration: 60 }
            NumberAnimation { duration: 190; easing.type: Easing.OutCubic }
        }
    }
    property bool ready: false
    Timer { running: true; interval: 250; onTriggered: button.ready = true }
    Accessible.role: Accessible.Button
    Accessible.name: title

    SmartLauncherItem { id: launcher; launcherUrl: button.model.LauncherUrlWithoutIcon || "" }

    // panes
    Item {
        id: face
        anchors { fill: parent; leftMargin: 1; rightMargin: 1; topMargin: 2; bottomMargin: 1 }
        opacity: 1

        component Pane: Item {
            id: pane
            property real strength: 1
            property bool lit: false
            Rectangle {
                anchors.fill: parent; radius: 3; color: "transparent"
                border.color: Qt.rgba(.02, .09, .2, .62 * pane.strength)
            }
            Rectangle {
                anchors { fill: parent; margins: 1 }
                radius: 2
                border.color: Qt.rgba(1, 1, 1, (pane.lit ? .85 : .56) * pane.strength)
                gradient: Gradient {
                    GradientStop { position: 0; color: Qt.rgba(1, 1, 1, (pane.lit ? .62 : .34) * pane.strength) }
                    GradientStop { position: .48; color: Qt.rgba(1, 1, 1, (pane.lit ? .32 : .13) * pane.strength) }
                    GradientStop { position: .52; color: Qt.rgba(1, 1, 1, (pane.lit ? .18 : .05) * pane.strength) }
                    GradientStop { position: 1; color: Qt.rgba(1, 1, 1, (pane.lit ? .46 : .20) * pane.strength) }
                }
            }
        }
        // edges of further windows of the same program
        Pane { visible: button.windows > 2; width: parent.width; height: parent.height; strength: .55; lit: button.active }
        Pane { visible: button.windows > 1; width: parent.width - (button.windows > 2 ? 3 : 0); height: parent.height; strength: .75; lit: button.active }
        Pane {
            id: front
            width: parent.width - (button.windows > 2 ? 6 : button.windows > 1 ? 3 : 0); height: parent.height
            opacity: button.running ? 1 : 0
            lit: button.active
            Behavior on opacity { NumberAnimation { duration: 180 } }
        }
        // under the pointer: light in the colour of the program that follows the pointer
        Item {
            id: glow
            anchors.fill: front
            clip: true
            opacity: button.hovered ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: button.hovered ? 160 : 380 } }
            Rectangle {
                anchors { fill: parent; margins: 1 }
                radius: 2; color: Qt.rgba(1, 1, 1, .10); border.color: Qt.rgba(1, 1, 1, .7)
            }
            Item {
                id: spot
                x: (area.containsMouse ? area.mouseX - front.width * 0 : front.width / 2) - width / 2
                y: parent.height - height * .52
                width: 104; height: 74
                Behavior on x { enabled: !area.containsMouse; NumberAnimation { duration: 200 } }
                Canvas {
                    anchors.fill: parent
                    property color c: button.light
                    onCChanged: requestPaint()
                    onPaint: {
                        const g = getContext("2d");
                        g.reset();
                        g.save(); g.scale(1, height / width);
                        const r = g.createRadialGradient(width / 2, width / 2, 0, width / 2, width / 2, width / 2);
                        r.addColorStop(0, Qt.rgba(Math.min(1, c.r + .45), Math.min(1, c.g + .45), Math.min(1, c.b + .45), .98));
                        r.addColorStop(.32, Qt.rgba(c.r, c.g, c.b, .86));
                        r.addColorStop(.7, Qt.rgba(c.r, c.g, c.b, .30));
                        r.addColorStop(1, Qt.rgba(c.r, c.g, c.b, 0));
                        g.fillStyle = r; g.fillRect(0, 0, width, width); g.restore();
                    }
                }
            }
        }
        // the program wants something: pulses in orange, then stays orange
        Rectangle {
            anchors { fill: front; margins: 1 }
            radius: 2
            visible: button.attention
            opacity: 0
            gradient: Gradient {
                GradientStop { position: 0; color: Qt.rgba(1, .86, .55, .85) }
                GradientStop { position: .5; color: Qt.rgba(1, .66, .2, .75) }
                GradientStop { position: 1; color: Qt.rgba(1, .8, .4, .9) }
            }
            SequentialAnimation on opacity {
                running: button.attention
                loops: 7
                NumberAnimation { to: .3; duration: 420; easing.type: Easing.InOutQuad }
                NumberAnimation { to: 1; duration: 420; easing.type: Easing.InOutQuad }
            }
        }
        // progress of copies and downloads: green from the left
        Item {
            anchors { fill: front; margins: 2 }
            visible: launcher.progressVisible
            clip: true
            Rectangle {
                height: parent.height; width: parent.width * launcher.progress / 100
                Behavior on width { NumberAnimation { duration: 250 } }
                gradient: Gradient {
                    GradientStop { position: 0; color: Qt.rgba(.70, 1, .70, .75) }
                    GradientStop { position: .49; color: Qt.rgba(.30, .85, .35, .62) }
                    GradientStop { position: .5; color: Qt.rgba(.05, .70, .12, .66) }
                    GradientStop { position: 1; color: Qt.rgba(.35, .92, .40, .8) }
                }
            }
        }
        // a flash when a program starts
        Rectangle {
            id: flash
            anchors { fill: front; margins: 1 }
            radius: 2; color: "white"; opacity: 0
            SequentialAnimation {
                running: button.model.IsStartup === true
                loops: Animation.Infinite
                NumberAnimation { target: flash; property: "opacity"; to: .5; duration: 380; easing.type: Easing.OutQuad }
                NumberAnimation { target: flash; property: "opacity"; to: 0; duration: 480; easing.type: Easing.InQuad }
                onStopped: flash.opacity = 0
            }
        }

        Kirigami.Icon {
            id: icon
            readonly property int size: Math.min(32, button.height - 8)
            width: size; height: size
            x: (button.named ? 7 : Math.round((front.width - width) / 2)) + (area.pressed ? 1 : 0)
            y: Math.round((parent.height - height) / 2) + (area.pressed ? 1 : 0)
            source: button.model.decoration
            animated: false
        }
        Text {
            visible: button.named
            x: icon.x + icon.width + 6; width: front.width - x - 5
            anchors.verticalCenter: parent.verticalCenter
            text: button.model.display || ""; elide: Text.ElideRight; textFormat: Text.PlainText
            color: "white"; font.pixelSize: 12
            style: Text.Raised; styleColor: Qt.rgba(0, .06, .16, .75)
        }
        Rectangle { // number of messages
            visible: launcher.countVisible && launcher.count > 0
            anchors { right: icon.right; bottom: icon.bottom; margins: -4 }
            height: 15; width: Math.max(15, badge.implicitWidth + 7); radius: 7
            border.color: "white"
            gradient: Gradient { GradientStop { position: 0; color: "#ff7a62" } GradientStop { position: 1; color: "#c01a08" } }
            Text { id: badge; anchors.centerIn: parent; text: launcher.count > 99 ? "99+" : launcher.count; color: "white"; font { pixelSize: 9; bold: true } }
        }
    }

    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
        property real startX: 0
        property real startY: 0
        property int at: 0
        function jump() { hold.done = true; button.bar.previews.close(); button.bar.jumps.show(button); }
        onEntered: button.bar.previews.enter(button)
        onExited: button.bar.previews.leave()
        onPressed: mouse => { startX = mouse.x; startY = mouse.y; at = button.index; hold.done = false; hold.touch = mouse.source !== Qt.MouseEventNotSynthesized; }
        onPositionChanged: mouse => {
            if (!(pressedButtons & Qt.LeftButton) || hold.done) return;
            if (!button.dragging && startY - mouse.y > 20) { jump(); return; }
            if (!button.dragging && Math.abs(mouse.x - startX) > 10) {
                button.dragX = button.x;
                button.dragging = true;
                button.bar.previews.close();
            }
            if (button.dragging) {
                const p = mapToItem(button.bar.strip, mouse.x, 0).x;
                button.dragX = Math.max(0, Math.min(button.bar.width - button.width, p - startX));
                button.bar.dragTo(button.index, p);
            }
        }
        onReleased: mouse => {
            if (button.dragging) { button.dragging = false; button.bar.tasks.syncLaunchers(); button.bar.publish(); return; }
            if (!containsMouse || hold.done) return;
            if (mouse.button === Qt.RightButton) jump();
            else if (mouse.button === Qt.MiddleButton) button.bar.tasks.requestNewInstance(button.bar.tasks.makeModelIndex(button.index));
            else button.bar.press(button.index, mouse.modifiers);
        }
        onCanceled: button.dragging = false
        // The jump list opens with the right button, by dragging the button up, and with a long touch. Not with a long press
        // of the mouse: on a busy computer every click is one.
        Timer {
            id: hold
            property bool touch: false
            property bool done: false
            interval: 650
            running: area.pressed && touch && !done && !button.dragging
            onTriggered: area.jump()
        }
    }
    DropArea {
        anchors.fill: parent
        keys: ["text/uri-list"]
        onEntered: spring.restart()
        onExited: spring.stop()
        onDropped: drop => { spring.stop(); button.bar.tasks.requestOpenUrls(button.bar.tasks.makeModelIndex(button.index), drop.urls); drop.accept(); }
        Timer { id: spring; interval: 600; onTriggered: if (button.running) button.bar.tasks.requestActivate(button.bar.tasks.makeModelIndex(button.index)) }
    }
}
