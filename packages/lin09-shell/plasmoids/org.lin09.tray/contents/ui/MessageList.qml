// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only
// What a click on the flag opens: the messages that were missed, and the tasks that are running.
import QtQuick
import org.kde.notificationmanager as NotificationManager
import org.lin09.aero

AeroPopup {
    id: list
    property var rules                        // the settings of the Action Center
    property alias model: messages
    property bool justClosed: false
    signal configure()
    signal activateProgram(string name)
    signal quietPicked()
    scope: "lin09-actioncenter"
    width: 360
    height: panel.height + 16
    onDismissed: {
        messages.lastRead = undefined;      // all of them have been seen now
        justClosed = true;
        guard.restart();
    }
    Timer { id: guard; interval: 220; onTriggered: list.justClosed = false }

    NotificationManager.Notifications {
        id: messages
        showExpired: true
        showDismissed: true
        showJobs: list.rules.jobsInNotifications
        sortMode: NotificationManager.Notifications.SortByDate
        groupMode: NotificationManager.Notifications.GroupDisabled
        ignoreBlacklistDuringInhibition: true
        blacklistedDesktopEntries: list.rules.historyBlacklistedApplications
        blacklistedNotifyRcNames: list.rules.historyBlacklistedServices
        urgencies: NotificationManager.Notifications.CriticalUrgency | NotificationManager.Notifications.NormalUrgency
            | (list.rules.lowPriorityHistory ? NotificationManager.Notifications.LowUrgency : 0)
    }
    function age(when) {
        const minutes = Math.floor((list.rules.now - when) / 60000);
        if (isNaN(minutes) || minutes < 1)
            return "Just now";
        if (minutes < 60)
            return minutes === 1 ? "1 minute ago" : minutes + " minutes ago";
        if (when.toDateString() === list.rules.now.toDateString())
            return Qt.locale().toString(when, Qt.locale().timeFormat(Locale.ShortFormat));
        return Qt.locale().toString(when, "d MMMM");
    }

    component Entry: Text {
        id: entry
        signal picked()
        color: tap.containsMouse ? "#3399ff" : "#0066cc"
        font { pixelSize: 12; underline: tap.containsMouse }
        Accessible.role: Accessible.Link
        Accessible.name: text
        Accessible.onPressAction: picked()
        MouseArea { id: tap; anchors { fill: parent; margins: -5 } hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: entry.picked() }
    }

    Item {
        anchors.fill: parent
        focus: true
        Glass { anchors.fill: parent; radius: 7; blur: true; hole: Qt.rect(8, 8, panel.width, panel.height) }
        Rectangle {
            id: panel
            x: 8; y: 8; width: 344; height: head.height + Math.max(54, Math.min(view.contentHeight, 380)) + foot.height

            Item {
                id: head
                width: parent.width; height: 40
                Text {
                    x: 14; anchors.verticalCenter: parent.verticalCenter
                    text: view.count === 0 ? "No new messages" : view.count === 1 ? "1 message" : view.count + " messages"
                    color: "#003399"; font.pixelSize: 15
                }
                Entry {
                    anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter }
                    visible: messages.expiredNotificationsCount > 0
                    text: "Clear all"
                    onPicked: messages.clear(NotificationManager.Notifications.ClearExpired)
                }
            }
            Text {
                visible: view.count === 0
                anchors { left: parent.left; right: parent.right; top: head.bottom; leftMargin: 14; rightMargin: 14 }
                text: list.rules.quiet ? "New messages do not come up now. They are collected here." : "Messages that you missed are listed here."
                wrapMode: Text.Wrap; color: "#444"; font.pixelSize: 12
            }
            ListView {
                id: view
                y: head.height
                width: parent.width; height: panel.height - head.height - foot.height
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: messages
                delegate: Rectangle {
                    id: row
                    required property int index
                    required property var model
                    width: view.width; height: message.implicitHeight + 34
                    color: over.hovered ? "#eef6fe" : "transparent"
                    Rectangle { width: parent.width - 28; x: 14; height: 1; color: "#dfe5ee" }
                    MouseArea { anchors.fill: parent; onClicked: { message.open(); list.open = false; } }
                    Message {
                        id: message
                        x: 14; y: 9; width: parent.width - 28
                        brief: true
                        side: 22
                        model: row.model
                        source: messages
                        onActivateProgram: name => list.activateProgram(name)
                    }
                    Text {
                        x: 14; anchors { bottom: parent.bottom; bottomMargin: 7 }
                        text: [row.model.applicationName, message.running ? row.model.percentage + "%" : list.age(isNaN(row.model.updated) ? row.model.created : row.model.updated)].filter(t => t).join("  ·  ")
                        color: "#6d6d6d"; font.pixelSize: 11
                    }
                    Text {
                        anchors { right: parent.right; rightMargin: 12; top: parent.top; topMargin: 8 }
                        visible: over.hovered && !message.running
                        text: "✕"; color: remove.containsMouse ? "#c42b1c" : "#777"; font.pixelSize: 12
                        MouseArea { id: remove; anchors { fill: parent; margins: -6 } hoverEnabled: true; onClicked: messages.close(messages.index(row.index, 0)) }
                    }
                    HoverHandler { id: over }
                }
            }
            Rectangle {
                id: foot
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                height: 36
                color: "#f1f5fb"
                Rectangle { width: parent.width; height: 1; color: "#ccd9ea" }
                Entry {
                    x: 14; anchors.verticalCenter: parent.verticalCenter
                    text: "Open Action Center"
                    onPicked: { list.open = false; Shell.command("lin09-controlpanel", ["actioncenter"]); }
                }
                Entry {
                    anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter }
                    text: list.rules.quiet ? "Show new messages again" : "Do not disturb"
                    onPicked: list.quietPicked()
                }
            }
        }
    }
}
