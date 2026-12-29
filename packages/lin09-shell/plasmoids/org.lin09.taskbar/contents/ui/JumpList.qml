// SPDX-License-Identifier: GPL-2.0-or-later
// Right click on a taskbar button: recent documents and tasks of the program, pin and close at the bottom.
import QtQuick
import org.kde.kirigami as Kirigami
import org.kde.plasma.plasmoid
import org.kde.taskmanager as TaskManager
import org.lin09.aero

AeroPopup {
    id: popup
    property var bar
    property var button: null
    property var sections: []
    readonly property var names: ({ recent: "Recent", frequent: "Frequent", tasks: "Tasks" })
    readonly property bool pinned: button ? bar.tasks.launcherPosition(button.model.LauncherUrlWithoutIcon) !== -1 : false
    property bool pinnedNow: false
    readonly property rect area: bar ? bar.Plasmoid.containment.screenGeometry : Qt.rect(0, 0, 1368, 912)
    scope: "lin09-jumplist"
    slide: 10
    width: 262
    height: body.implicitHeight + 14

    function show(b) {
        button = b;
        pinnedNow = pinned;
        sections = Shell.jumpList(b.model.LauncherUrlWithoutIcon);
        const p = b.mapToItem(null, b.width / 2, 0).x;
        left = Math.round(Math.max(2, Math.min(area.width - width - 2, p - width / 2)));
        bottom = bar.height + 1;
        open = true;
    }
    function done() { open = false; }

    component Entry: Item {
        id: entry
        property string text
        property var icon
        property bool glass: false
        signal picked()
        width: parent ? parent.width : 0; height: 25
        activeFocusOnTab: true
        Keys.onReturnPressed: picked()
        Keys.onDownPressed: nextItemInFocusChain(true).forceActiveFocus()
        Keys.onUpPressed: nextItemInFocusChain(false).forceActiveFocus()
        Rectangle {
            anchors { fill: parent; leftMargin: 3; rightMargin: 3 }
            radius: 3
            visible: over.containsMouse || entry.activeFocus
            border.color: entry.glass ? Qt.rgba(1, 1, 1, .6) : "#aecff7"
            gradient: Gradient {
                GradientStop { position: 0; color: entry.glass ? Qt.rgba(1, 1, 1, .4) : "#f8fbfe" }
                GradientStop { position: 1; color: entry.glass ? Qt.rgba(1, 1, 1, .14) : "#e6f0fd" }
            }
        }
        Kirigami.Icon { x: 11; width: 16; height: 16; anchors.verticalCenter: parent.verticalCenter; source: entry.icon || "" }
        Text {
            anchors { left: parent.left; leftMargin: 35; right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter }
            text: entry.text; elide: Text.ElideMiddle; textFormat: Text.PlainText
            color: entry.glass ? "white" : "#0b1d35"; font.pixelSize: 12
            style: entry.glass ? Text.Raised : Text.Normal; styleColor: Qt.rgba(0, .03, .1, .8)
        }
        MouseArea { id: over; anchors.fill: parent; hoverEnabled: true; onClicked: entry.picked() }
    }

    Item {
        anchors.fill: parent
        focus: true
        Glass { anchors.fill: parent; kind: "menu"; radius: 6; blur: true }
        Column {
            id: body
            x: 6; y: 6
            width: parent.width - 12
            Rectangle {
                width: parent.width
                visible: popup.sections.length > 0
                height: visible ? upper.implicitHeight + 8 : 0
                color: "white"; border.color: Qt.rgba(.03, .12, .28, .6)
                Column {
                    id: upper
                    y: 4; width: parent.width
                    Repeater {
                        model: popup.sections
                        Column {
                            id: section
                            required property var modelData
                            width: upper.width
                            Item {
                                width: parent.width; height: 22
                                Text { id: headText; x: 10; anchors.verticalCenter: parent.verticalCenter; text: popup.names[section.modelData.title]; color: "#1e4fa3"; font.pixelSize: 12 }
                                Rectangle { anchors { left: headText.right; leftMargin: 6; right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter } height: 1; color: "#cfdcec" }
                            }
                            Repeater {
                                model: section.modelData.items
                                Entry { required property var modelData; text: modelData.text; icon: modelData.icon; onPicked: { Shell.runJump(modelData.key); popup.done(); } }
                            }
                        }
                    }
                }
            }
            Item { width: 1; height: 4; visible: popup.sections.length > 0 }
            Entry {
                glass: true
                text: popup.button ? popup.button.title : ""; icon: popup.button ? popup.button.model.decoration : ""
                onPicked: { popup.bar.tasks.requestNewInstance(popup.bar.tasks.makeModelIndex(popup.button.index)); popup.done(); }
            }
            Entry {
                glass: true
                visible: popup.button && String(popup.button.model.LauncherUrlWithoutIcon) !== ""
                height: visible ? 25 : 0
                text: popup.pinnedNow ? "Unpin this program from taskbar" : "Pin this program to taskbar"
                icon: popup.pinnedNow ? "window-unpin" : "window-pin"
                onPicked: {
                    const url = popup.button.model.LauncherUrlWithoutIcon;
                    popup.pinnedNow ? popup.bar.tasks.requestRemoveLauncher(url) : popup.bar.tasks.requestAddLauncher(url);
                    popup.done();
                }
            }
            Entry {
                glass: true
                visible: popup.button && popup.button.windows > 0
                height: visible ? 25 : 0
                text: popup.button && popup.button.windows > 1 ? "Close all windows" : "Close window"
                icon: "window-close"
                onPicked: { popup.bar.tasks.requestClose(popup.bar.tasks.makeModelIndex(popup.button.index)); popup.done(); }
            }
        }
    }
}
