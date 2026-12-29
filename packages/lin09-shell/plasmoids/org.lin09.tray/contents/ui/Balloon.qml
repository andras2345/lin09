// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only
// One message over the taskbar. The first one has a tail that points at the flag.
import QtQuick
import QtQuick.Effects
import QtQuick.Shapes
import org.kde.notificationmanager as NotificationManager
import org.lin09.aero

Window {
    id: balloon
    required property int index
    required property var model
    required property string notificationId
    property var source
    property var rules                        // the settings of the Action Center
    property bool tail: true
    property real tailAt: width - 60
    signal changed()
    signal configure()
    signal activateProgram(string name)

    readonly property bool job: model.type === NotificationManager.Notifications.JobType
    readonly property int shadow: 10
    readonly property int foot: 16
    readonly property int time: {
        if (job && model.jobState !== NotificationManager.Notifications.JobStateStopped)
            return rules.permanentJobPopups ? 0 : rules.popupTimeout;
        if (job && model.jobError)
            return 3 * rules.popupTimeout;      // then the list keeps it
        return model.timeout === -1 ? rules.popupTimeout + (model.urls?.length ? 5000 : 0) : model.timeout;
    }

    width: 330 + 2 * shadow
    height: message.implicitHeight + 24 + shadow + foot
    color: "transparent"
    flags: Qt.FramelessWindowHint | Qt.WindowDoesNotAcceptFocus
    visible: false
    onHeightChanged: changed()

    function stand(left, bottom) {
        if (visible) {
            Shell.move(balloon, left, bottom);
        } else {
            Shell.place(balloon, left, bottom, false, "notification");
            visible = true;
        }
    }
    function withdraw() { visible = false; }
    function leave() {
        // what still has buttons stays in the list
        const useful = model.hasDefaultAction || model.actionNames?.length > 0 || model.hasReplyAction;
        if (job && model.jobState !== NotificationManager.Notifications.JobStateStopped)
            model.dismissed = true;
        else if (model.resident || useful && !model.transient)
            model.expired = true;
        else
            source.expire(source.index(index, 0));
    }

    Timer {
        interval: balloon.time
        running: balloon.visible && balloon.time > 0 && !over.hovered && !message.replying
        onTriggered: balloon.leave()
    }
    Component.onCompleted: {
        source.stopTimeout(source.index(index, 0));      // the balloon looks after the time itself
        if (rules.quiet)
            model.wasAddedDuringInhibition = false;
        if (!job && model.desktopEntry && !model.notifyRcName) {
            rules.registerKnownApplication(model.desktopEntry);      // then it is in the list of the settings
            rules.save();
        }
    }

    Item {
        id: body
        anchors.fill: parent
        readonly property real w: width - balloon.shadow
        readonly property real h: height - balloon.foot

        RectangularShadow {
            x: balloon.shadow; y: balloon.shadow + 2
            width: body.w - x; height: body.h - y
            radius: 7; blur: 9; color: Qt.rgba(0, 0, 0, .45)
        }
        Shape {
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: "#767676"; strokeWidth: 1
                fillGradient: LinearGradient {
                    y1: balloon.shadow; y2: body.h
                    GradientStop { position: 0; color: "#ffffff" }
                    GradientStop { position: 1; color: "#e4e5f0" }
                }
                PathSvg {
                    path: {
                        const l = balloon.shadow + .5, t = balloon.shadow + .5, r = Math.round(body.w) - .5, b = Math.round(body.h) - .5, c = 7;
                        const p = Math.max(l + 24, Math.min(r - 24, balloon.tailAt));
                        const foot = balloon.tail ? `L ${p + 9} ${b} L ${p} ${b + 13} L ${p - 9} ${b}` : "";
                        return `M ${l + c} ${t} H ${r - c} A ${c} ${c} 0 0 1 ${r} ${t + c} V ${b - c} A ${c} ${c} 0 0 1 ${r - c} ${b} ${foot} H ${l + c} A ${c} ${c} 0 0 1 ${l} ${b - c} V ${t + c} A ${c} ${c} 0 0 1 ${l + c} ${t} Z`;
                    }
                }
            }
        }
        MouseArea {
            anchors { fill: parent; margins: balloon.shadow }
            acceptedButtons: Qt.LeftButton | Qt.MiddleButton
            onClicked: event => event.button === Qt.MiddleButton ? balloon.source.close(balloon.source.index(balloon.index, 0)) : message.open()
        }
        Message {
            id: message
            x: balloon.shadow + 12; y: balloon.shadow + 11
            width: body.w - x - 12
            model: balloon.model
            source: balloon.source
            side: buttons.width + 6
            onActivateProgram: name => balloon.activateProgram(name)
            onKeyboardNeeded: { balloon.flags = Qt.FramelessWindowHint; Shell.keyboard(balloon); }
        }
        Row {
            id: buttons
            x: body.w - width - 9; y: balloon.shadow + 9
            spacing: 2
            component Small: Item {
                id: small
                property string sign
                property string name
                signal picked()
                width: 20; height: 20
                Accessible.role: Accessible.Button
                Accessible.name: name
                Accessible.onPressAction: picked()
                Rectangle { anchors.fill: parent; radius: 3; visible: tap.containsMouse; color: "#dcebfc"; border.color: "#7da2ce" }
                Shape {
                    anchors.centerIn: parent
                    width: 16; height: 16
                    preferredRendererType: Shape.CurveRenderer
                    ShapePath { strokeColor: "#5a5a5a"; strokeWidth: 1.6; fillColor: "transparent"; capStyle: ShapePath.RoundCap; PathSvg { path: small.sign } }
                }
                MouseArea { id: tap; anchors.fill: parent; hoverEnabled: true; onClicked: small.picked() }
            }
            Small {
                visible: !message.leaving && (balloon.model.configurable || !!balloon.model.desktopEntry)
                name: "Choose how messages come up"
                sign: "M8 5.2 A2.8 2.8 0 1 1 7.99 5.2 M8 1.6 V3.4 M8 12.6 V14.4 M1.6 8 H3.4 M12.6 8 H14.4 M3.5 3.5 L4.7 4.7 M11.3 11.3 L12.5 12.5 M3.5 12.5 L4.7 11.3 M11.3 4.7 L12.5 3.5"
                onPicked: balloon.model.configurable ? balloon.source.configure(balloon.source.index(balloon.index, 0)) : balloon.configure()
            }
            Small {
                name: "Close"
                sign: "M4 4 L12 12 M12 4 L4 12"
                onPicked: balloon.job && message.running ? balloon.model.dismissed = true : balloon.source.close(balloon.source.index(balloon.index, 0))
            }
        }
        HoverHandler { id: over; onHoveredChanged: if (hovered) balloon.model.read = true }
    }
}
