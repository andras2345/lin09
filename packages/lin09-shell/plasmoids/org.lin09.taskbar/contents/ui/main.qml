// SPDX-License-Identifier: GPL-2.0-or-later
// The taskbar: pinned programs and open windows as buttons, live previews above them.
import QtQuick
import QtQuick.Layouts
import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import org.kde.kirigami as Kirigami
import org.kde.taskmanager as TaskManager
import org.lin09.aero

PlasmoidItem {
    id: root
    preferredRepresentation: fullRepresentation
    Plasmoid.constraintHints: Plasmoid.CanFillArea
    Plasmoid.backgroundHints: PlasmaCore.Types.NoBackground
    readonly property int count: tasksModel.count - missing
    readonly property int combine: Plasmoid.configuration.combine
    readonly property bool labels: combine > 0 // names beside the icons
    readonly property int normal: height < 36 ? 46 : 62
    readonly property int slot: Math.min(normal, Math.max(34, count > 0 && !labels ? Math.floor(width / count) : normal))
    property int looked: 0 // goes up when buttons come and go
    readonly property int missing: { looked; let n = 0; for (let i = 0; i < buttons.count; i++) if (buttons.itemAt(i)?.missing) n++; return n; }
    readonly property int running: { looked; let n = 0; for (let i = 0; i < buttons.count; i++) if (buttons.itemAt(i)?.running) n++; return n; }
    readonly property int wide: !labels || !running ? slot : Math.max(44, Math.min(165, Math.floor((width - (count - running) * slot) / running)))
    Layout.fillWidth: true
    Layout.fillHeight: true
    Layout.minimumWidth: 62

    // The glass of the whole taskbar lies behind everything, white letters on it
    Glass {
        id: sheet
        kind: "taskbar"
        radius: 0
        z: -1000
        // the applet only gets into the panel after it was made
        readonly property Item ground: root.Window.contentItem
        onGroundChanged: {
            if (!ground) return;
            parent = ground;
            anchors.fill = ground;
            ground.Kirigami.Theme.inherit = false;
            ground.Kirigami.Theme.colorSet = Kirigami.Theme.Complementary;
        }
    }

    TaskManager.VirtualDesktopInfo { id: virtualDesktopInfo }
    TaskManager.ActivityInfo { id: activityInfo }
    TaskManager.TasksModel {
        id: tasksModel
        screenGeometry: Plasmoid.containment.screenGeometry
        activity: activityInfo.currentActivity
        virtualDesktop: virtualDesktopInfo.currentDesktop
        filterByCurrentVirtualDesktop: true
        filterByActivity: true
        filterByScreen: false
        hideActivatedLaunchers: true
        launchInPlace: true
        separateLaunchers: false
        sortMode: TaskManager.TasksModel.SortManual
        groupMode: root.combine === 2 ? TaskManager.TasksModel.GroupDisabled : TaskManager.TasksModel.GroupApplications
        groupInline: false
        groupingWindowTasksThreshold: root.combine === 1 ? Math.max(1, Math.floor(root.width / 165)) : -1
        onLauncherListChanged: Plasmoid.configuration.launchers = launcherList
        Component.onCompleted: {
            launcherList = Plasmoid.configuration.launchers;
            buttons.model = tasksModel; // only now, so that the buttons are not made twice
        }
    }
    Connections {
        target: Plasmoid.configuration
        function onLaunchersChanged() { tasksModel.launcherList = Plasmoid.configuration.launchers; }
    }
    readonly property alias tasks: tasksModel
    Binding {
        target: Plasmoid; property: "status"
        value: tasksModel.anyTaskDemandsAttention ? PlasmaCore.Types.NeedsAttentionStatus : PlasmaCore.Types.PassiveStatus
    }

    function childIndex(i, j) { return j < 0 ? tasksModel.makeModelIndex(i) : tasksModel.makeModelIndex(i, j); }
    function get(index, role) { return tasksModel.data(index, role); }

    // one entry per window of a button: [{id, title, icon, index, minimized, active, closable}]
    function windowsOf(i) {
        const out = [], idx = tasksModel.makeModelIndex(i), A = TaskManager.AbstractTasksModel;
        const one = ix => {
            const ids = get(ix, A.WinIdList) || [];
            out.push({ id: ids[0], title: get(ix, Qt.DisplayRole), icon: get(ix, Qt.DecorationRole), index: ix, minimized: get(ix, A.IsMinimized), active: get(ix, A.IsActive), closable: get(ix, A.IsClosable) });
        };
        const n = tasksModel.rowCount(idx);
        if (n > 0) for (let j = 0; j < n; j++) one(tasksModel.makeModelIndex(i, j));
        else if (get(idx, A.IsWindow)) one(idx);
        return out;
    }

    function press(i, modifiers) {
        const idx = tasksModel.makeModelIndex(i), A = TaskManager.AbstractTasksModel;
        const n = tasksModel.rowCount(idx);
        if (modifiers & Qt.ShiftModifier) { tasksModel.requestNewInstance(idx); return; }
        if (n > 1) {
            if (previews.open && previews.button === buttons.itemAt(i) && previews.pinned) previews.close();
            else previews.show(buttons.itemAt(i), true);
            return;
        }
        previews.close();
        if (get(idx, A.IsWindow) && get(idx, A.IsActive) && get(idx, A.IsMinimizable)) tasksModel.requestToggleMinimized(idx);
        else tasksModel.requestActivate(idx);
    }

    function publish() {
        for (let i = 0; i < buttons.count; i++) {
            const b = buttons.itemAt(i);
            if (!b) continue;
            const p = b.mapToGlobal(0, 0);
            tasksModel.requestPublishDelegateGeometry(tasksModel.makeModelIndex(i), Qt.rect(p.x, p.y, b.width, b.height), b);
        }
    }
    Timer { id: publishTimer; interval: 250; onTriggered: root.publish() }
    onCountChanged: publishTimer.restart()
    onSlotChanged: publishTimer.restart()
    onWideChanged: publishTimer.restart()

    // where a button starts
    function startOf(index) {
        let x = 0;
        for (let i = 0; i < index; i++) x += buttons.itemAt(i)?.width ?? slot;
        return x;
    }

    TaskShortcuts {
        onActivate: index => { const l = root.seen(); if (index < l.length) root.press(l[index], 0); }
        onStep: {
            const l = root.seen();
            if (!l.length) return;
            root.stepped = (root.stepped + 1) % l.length;
            previews.show(buttons.itemAt(l[root.stepped]), true);
        }
    }
    property int stepped: -1
    function seen() { return [...Array(buttons.count).keys()].filter(i => !buttons.itemAt(i)?.missing); }

    Item {
        id: strip
        anchors.fill: parent
        Repeater {
            id: buttons
            TaskButton { bar: root }
            onItemAdded: root.looked++
            onItemRemoved: root.looked++
        }
    }
    readonly property alias strip: strip
    readonly property alias previews: previews
    readonly property alias jumps: jumps

    // order while a button is dragged
    function dragTo(from, x) {
        let to = 0;
        while (to < buttons.count - 1 && startOf(to + 1) <= x) to++;
        if (to !== from) { tasksModel.move(from, to); return to; }
        return from;
    }

    Component.onCompleted: Shell.ready(Plasmoid) // its menu comes from there, too

    Previews { id: previews; bar: root }
    JumpList { id: jumps; bar: root }
}
