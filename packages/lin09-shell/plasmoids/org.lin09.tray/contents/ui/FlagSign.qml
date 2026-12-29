// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only
// The flag beside the clock. Messages from programs come up as balloons; the ones that were missed stay in a list.
// Which messages come up, and for how long, follows Plasma's own notifications widget by Kai Uwe Broulik.
import QtQuick
import org.kde.notificationmanager as NotificationManager
import org.kde.taskmanager as TaskManager
import org.lin09.aero

Sign {
    id: root
    property Item anchor                // what the balloons point at
    readonly property int missed: list.model.unreadNotificationsCount
    readonly property int jobs: list.model.activeJobsCount
    readonly property int progress: list.model.jobsPercentage
    key: "lin09.actioncenter"
    name: "Action Center"
    icon: settings.quiet ? "notification-disabled" : jobs > 0 ? "notification-progress-active" : "notifications"
    tip: "Action Center"
    detail: jobs > 0 ? (jobs === 1 ? "1 task is running" : jobs + " tasks are running")
        : missed > 0 ? (missed === 1 ? "1 new message" : missed + " new messages")
        : settings.quiet ? "Messages are kept here and do not come up" : "No new messages"
    open: list.open

    function showList() {
        const bar = anchor?.Window.window;
        if (!bar)
            return;
        const x = anchor.mapToItem(null, anchor.width / 2, 0).x, wide = anchor.Screen.width;
        list.left = Math.round(Math.min(wide - list.width - 6, Math.max(6, x - list.width / 2)));
        list.bottom = bar.height + 7;
        messages.hideInhibitionSummary();
        list.open = true;
    }
    function click(cell) {
        if (list.open || list.justClosed)
            list.open = false;
        else
            showList();
    }
    function middle() { setQuiet(!settings.quiet); }
    function entries() {
        return [{ text: "Open Action Center", key: "actioncenter", bold: true }, { text: "Open Lin09 Update", key: "update" }, null,
            { text: "Do not show new messages", key: "quiet", checked: settings.quiet }, { text: "Choose which programs show messages", key: "kcm_notifications" }];
    }
    function choose(key) {
        if (key === "quiet")
            setQuiet(!settings.quiet);
        else if (key)
            Shell.command("lin09-controlpanel", [key]);
    }
    function configure() { choose("kcm_notifications"); }
    function setQuiet(on) {
        if (on) {
            const later = new Date();
            later.setFullYear(later.getFullYear() + 1);
            settings.notificationsInhibitedUntil = later;
        } else {
            settings.notificationsInhibitedUntil = undefined;
            settings.revokeApplicationInhibitions();
            settings.fullscreenFocused = false;
            settings.screensMirrored = false;
        }
        settings.save();
    }

    NotificationManager.Settings {
        id: settings
        property date now: new Date()
        // "Do not disturb": by the user, by a program such as a presentation, or while a program fills the screen
        readonly property bool quiet: NotificationManager.Server.valid
            && (notificationsInhibitedUntil.getTime() > now.getTime() || notificationsInhibitedByApplication
                || inhibitNotificationsWhenFullscreen && fullscreenFocused || inhibitNotificationsWhenScreensMirrored && screensMirrored)
        onQuietChanged: {
            NotificationManager.Server.inhibited = quiet;
            if (!quiet)     // one message for all that came in the meantime
                messages.showInhibitionSummary(lowPriorityHistory ? NotificationManager.Notifications.LowUrgency : NotificationManager.Notifications.NormalUrgency,
                    historyBlacklistedApplications, historyBlacklistedServices);
        }
        onNotificationsInhibitedUntilChanged: now = new Date()
    }
    Timer { interval: 60000; repeat: true; running: list.open || !isNaN(settings.notificationsInhibitedUntil.getTime()); triggeredOnStart: true; onTriggered: settings.now = new Date() }

    // ---- balloons
    NotificationManager.Notifications {
        id: messages
        limit: 6
        showExpired: false
        showDismissed: false
        showAddedDuringInhibition: false
        showJobs: settings.jobsInNotifications
        blacklistedDesktopEntries: settings.popupBlacklistedApplications
        blacklistedNotifyRcNames: settings.popupBlacklistedServices.filter(name => !root.leaving || name !== "plasma_workspace")
        whitelistedDesktopEntries: settings.quiet ? settings.doNotDisturbPopupWhitelistedApplications : []
        whitelistedNotifyRcNames: [...(settings.quiet ? settings.doNotDisturbPopupWhitelistedServices : []), ...(root.leaving ? ["plasma_workspace"] : [])]
        sortMode: NotificationManager.Notifications.SortByTypeAndUrgency
        sortOrder: Qt.AscendingOrder
        groupMode: NotificationManager.Notifications.GroupDisabled
        window: root.anchor?.Window.window ?? null
        urgencies: (!settings.quiet || settings.criticalPopupsInDoNotDisturbMode ? NotificationManager.Notifications.CriticalUrgency : 0)
            | (settings.quiet ? 0 : NotificationManager.Notifications.NormalUrgency)
            | (!settings.quiet && settings.lowPriorityPopups ? NotificationManager.Notifications.LowUrgency : 0)
        onShowNotificationsRequested: root.showList()
    }
    Instantiator {
        id: balloons
        model: messages
        delegate: Balloon {
            source: messages
            rules: settings
            onChanged: Qt.callLater(root.stack)
            onConfigure: root.configure()
            onActivateProgram: name => root.activate(name)
        }
        onObjectAdded: (index, balloon) => {
            Qt.callLater(root.stack);
            messages.playSoundHint(messages.index(index, 0));
        }
        onObjectRemoved: (index, balloon) => {
            messages.startTimeout(balloon.notificationId);     // the model takes care of it again
            Qt.callLater(root.stack);
        }
    }
    // the first balloon points at the flag, or at the arrow if the flag is behind it; the others stand on it
    function stack() {
        const bar = root.anchor?.Window.window;
        if (!bar)
            return;
        const flag = root.anchor.mapToItem(null, root.anchor.width / 2, 0).x, screen = root.anchor.Screen;
        let bottom = bar.height + 2;
        for (let i = 0; i < balloons.count; ++i) {
            const b = balloons.objectAt(i);
            if (!b)
                continue;
            b.tail = i === 0;
            const left = Math.round(Math.min(flag - b.width + 74, screen.width - b.width - 2));
            b.tailAt = flag - left;
            if (bottom + b.height > screen.height * .8 && i > 0)
                b.withdraw();
            else
                b.stand(left, bottom);
            bottom += b.height - b.shadow - b.foot + 8;
        }
    }

    // Logging off waits for programs that do not close. KWin would end them after two minutes, with everything that is not
    // saved in them. Here logging off is called off when nobody answers, and the question comes up whatever the settings are.
    readonly property bool leaving: {
        for (let i = 0; i < questions.count; ++i)
            if (questions.objectAt(i)?.running)
                return true;
        return false;
    }
    NotificationManager.Notifications {
        id: all
        showExpired: false
        urgencies: NotificationManager.Notifications.CriticalUrgency | NotificationManager.Notifications.NormalUrgency | NotificationManager.Notifications.LowUrgency
    }
    Instantiator {
        id: questions
        model: all
        delegate: Timer {
            required property int index
            required property var model
            interval: 100000        // the two minutes began ten seconds before the question
            running: model.hints?.["x-kde-eventId"] === "cancellogout"
            onTriggered: all.close(all.index(index, 0))
        }
    }

    TaskManager.TasksModel { id: tasks; groupMode: TaskManager.TasksModel.GroupDisabled }
    // a message without an action of its own brings its program to the front
    function activate(desktopEntry) {
        for (let i = 0; i < tasks.rowCount(); ++i) {
            const at = tasks.index(i, 0);
            if (tasks.data(at, TaskManager.AbstractTasksModel.AppId) === desktopEntry + ".desktop")
                return tasks.requestActivate(at);
        }
    }

    MessageList {
        id: list
        rules: settings
        onConfigure: root.configure()
        onActivateProgram: name => root.activate(name)
        onQuietPicked: root.setQuiet(!settings.quiet)
    }
}
