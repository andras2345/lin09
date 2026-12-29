// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only
// The content of one message or one running task, for a balloon and for the list.
import QtQuick
import org.kde.kirigami as Kirigami
import org.kde.notificationmanager as NotificationManager

Item {
    id: message
    required property var model
    required property var source               // the Notifications model that it is from
    property bool brief: false                // in the list
    property real side: 0                     // room for buttons at the right of the title
    readonly property var at: source.index(model.index, 0)
    readonly property bool job: model.type === NotificationManager.Notifications.JobType
    readonly property bool running: job && model.jobState !== NotificationManager.Notifications.JobStateStopped
    readonly property bool paused: job && model.jobState === NotificationManager.Notifications.JobStateSuspended
    readonly property var picture: model.image || (model.iconName !== icon.source ? model.iconName : null)
    property alias replying: reply.visible
    signal activateProgram(string name)
    signal keyboardNeeded()
    implicitHeight: all.implicitHeight

    // KWin's question when programs are still open while logging off: in the words of this system
    readonly property bool leaving: model.hints?.["x-kde-eventId"] === "cancellogout"
    readonly property var waiting: leaving ? (model.body ?? "").split(/<br ?\/?>/).filter(line => line.startsWith("•")) : []
    readonly property var actions: (model.actionNames ?? []).map((name, i) => ({name: name, text: leaving && i < 2 ? ["Cancel", "Close anyway"][i] : (model.actionLabels ?? [])[i] ?? name}))

    readonly property int then: model.resident ? NotificationManager.Notifications.None : NotificationManager.Notifications.Close
    function open() {
        if (leaving)
            return;     // only its buttons answer it
        if (job) {
            const folder = model.jobDetails?.effectiveDestUrl;
            if (folder && !running) {
                Qt.openUrlExternally(folder);
                source.close(at);
            }
        } else if (model.hasDefaultAction) {
            source.invokeDefaultAction(at, then);
        } else {
            activateProgram(model.desktopEntry);
            source.close(at);
        }
    }

    component Action: Text {
        id: action
        signal picked()
        color: tap.containsMouse ? "#3399ff" : "#0066cc"
        font { pixelSize: 12; underline: tap.containsMouse }
        textFormat: Text.PlainText
        Accessible.role: Accessible.Link
        Accessible.name: text
        Accessible.onPressAction: picked()
        MouseArea { id: tap; anchors { fill: parent; margins: -4 } hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: action.picked() }
    }

    Column {
        id: all
        width: parent.width
        spacing: 4

        Item {
            width: parent.width; height: title.height
            Kirigami.Icon {
                id: icon
                width: 16; height: 16; y: 2
                source: message.model.applicationIconName || (/^(\/|file:)/.test(message.model.iconName) ? "" : message.model.iconName) || "dialog-information"
            }
            Text {
                id: title
                x: 24; width: parent.width - 24 - message.side
                text: message.leaving ? (message.waiting.length === 1 ? "1 program still needs to close" : message.waiting.length + " programs still need to close")
                    : message.paused ? message.model.summary + " (paused)"
                    : message.job && !message.running ? message.model.summary + (message.model.jobError ? " (failed)" : " (finished)") : message.model.summary || message.model.applicationName
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                maximumLineCount: message.brief ? 1 : 2
                elide: Text.ElideRight
                color: "#003399"
                font.pixelSize: message.brief ? 13 : 15
            }
        }
        Row {
            width: parent.width
            spacing: 8
            Text {
                id: body
                width: parent.width - (picture.visible ? picture.width + 8 : 0)
                visible: text !== ""
                text: message.leaving ? [...message.waiting, "Save your work and close it, then Lin09 goes on. \"Close anyway\" does not save anything."].join("<br/>")
                    : message.model.body || (message.running && message.model.jobDetails?.descriptionValue1 || "")
                textFormat: Text.StyledText
                wrapMode: Text.Wrap
                maximumLineCount: message.brief ? 3 : 8
                elide: Text.ElideRight
                color: "#1b1b1b"; linkColor: "#0066cc"
                font.pixelSize: 12
                onLinkActivated: link => Qt.openUrlExternally(link)
                HoverHandler { enabled: body.hoveredLink !== ""; cursorShape: Qt.PointingHandCursor }
            }
            Kirigami.Icon {
                id: picture
                visible: !!message.picture && !message.job && !message.brief
                width: 48; height: 48
                source: message.picture
            }
        }

        // a running task
        Item {
            visible: message.running
            width: parent.width; height: 15
            Rectangle {
                anchors.fill: parent
                radius: 2; border.color: "#b2b2b2"
                gradient: Gradient {
                    GradientStop { position: 0; color: "#f4f4f4" }
                    GradientStop { position: .5; color: "#d6d6d6" }
                    GradientStop { position: 1; color: "#eaeaea" }
                }
            }
            Rectangle {
                x: 1; y: 1; height: parent.height - 2
                width: Math.round((parent.width - 2) * Math.max(0, Math.min(100, message.model.percentage)) / 100)
                gradient: Gradient {
                    GradientStop { position: 0; color: message.paused ? "#fdf3b0" : "#cdf5c9" }
                    GradientStop { position: .45; color: message.paused ? "#f2dc3f" : "#6fdc63" }
                    GradientStop { position: .5; color: message.paused ? "#dcc000" : "#1fbd1c" }
                    GradientStop { position: 1; color: message.paused ? "#efe06b" : "#5fe05a" }
                }
            }
        }

        // what can be done
        Flow {
            width: parent.width
            layoutDirection: Qt.RightToLeft
            spacing: 14
            visible: !message.replying && children.length > 1
            Action { visible: message.running && !!message.model.killable; text: "Cancel"; onPicked: message.source.killJob(message.at) }
            Action {
                visible: message.running && !!message.model.suspendable
                text: message.paused ? "Resume" : "Pause"
                onPicked: message.paused ? message.source.resumeJob(message.at) : message.source.suspendJob(message.at)
            }
            Action { visible: message.job && !message.running && !!message.model.jobDetails?.effectiveDestUrl; text: "Open"; onPicked: message.open() }
            Repeater {
                model: message.job ? [] : [...message.actions].reverse()
                Action {
                    required property var modelData
                    text: modelData.text
                    onPicked: message.source.invokeAction(message.at, modelData.name, message.then)
                }
            }
            Action {
                visible: !!message.model.hasReplyAction
                text: message.model.replyActionLabel || "Reply"
                onPicked: { reply.visible = true; message.keyboardNeeded(); field.forceActiveFocus(); }
            }
        }
        Row {
            id: reply
            visible: false
            width: parent.width
            spacing: 8
            function send() { if (field.text) message.source.reply(message.at, field.text, message.then); }
            Rectangle {
                width: parent.width - send.width - 8; height: 24
                border.color: field.activeFocus ? "#3d7bad" : "#abadb3"
                TextInput {
                    id: field
                    anchors { fill: parent; margins: 4 }
                    clip: true
                    selectByMouse: true
                    selectionColor: "#3399ff"
                    font.pixelSize: 12
                    onAccepted: reply.send()
                }
                Text { anchors { fill: parent; margins: 4 } visible: field.text === ""; text: message.model.replyPlaceholderText || "Type your answer"; color: "#6d6d6d"; font.pixelSize: 12 }
            }
            Action { id: send; anchors.verticalCenter: parent.verticalCenter; text: message.model.replySubmitButtonText || "Send"; onPicked: reply.send() }
        }
    }
}
