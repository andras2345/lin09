// SPDX-License-Identifier: GPL-2.0-or-later
// The volume of the device and of each program that plays on it. As in Windows 7, the slider of a program stands at what is
// heard: its own volume under that of the device. A line shows the volume of the device; a program that is moved above it
// takes the device along.
import QtQuick
import org.kde.desktop as Controls
import org.kde.kirigami as Kirigami
import org.kde.kitemmodels as Models
import org.kde.plasma.private.volume as Sound
import org.lin09.aero

Rectangle {
    id: page
    readonly property int wide: 110     // a column
    readonly property int most: 7       // programs without a scroll bar
    readonly property bool madeUp: Sound.PreferredDevice.sink?.name === "auto_null" // by the sound server, when there is no device
    readonly property var device: picked ?? (madeUp ? null : Sound.PreferredDevice.sink)
    property var picked: null           // another device than the usual one
    readonly property string deviceName: device?.description ?? ""
    readonly property int master: percent(device)
    implicitWidth: 12 + 114 + 4 + Math.max(2, Math.min(most, columns.count + 1)) * wide + 6 + 12
    implicitHeight: 318
    color: colors.base
    SystemPalette { id: colors }

    function percent(thing) { return thing ? Math.round(thing.volume * 100 / Sound.PulseAudio.NormalVolume) : 0; }
    function set(thing, to) {
        if (!thing) // there is no device
            return;
        thing.muted = false;
        thing.volume = Math.round(Math.max(0, Math.min(100, to)) * Sound.PulseAudio.NormalVolume / 100);
    }
    function setProgram(thing, to) {
        if (to > master)
            set(device, to);
        set(thing, master > 0 ? Math.min(100, to * 100 / Math.max(to, master)) : 100);
    }

    component Group: Item {
        id: group
        property string title
        Rectangle {
            anchors { fill: parent; topMargin: 7 }
            color: "transparent"; radius: 3
            border.color: Qt.tint(colors.base, Qt.rgba(colors.text.r, colors.text.g, colors.text.b, .16))
        }
        Rectangle {
            x: 8; width: words.width + 6; height: 16
            color: colors.base
            Text { id: words; x: 3; text: group.title; color: colors.text; font.pixelSize: 12 }
        }
    }
    component Column_: Item {
        id: column
        property var thing                  // of the sound module
        property string name
        property string tip: name
        property var picture
        property bool main: false
        property bool plays: true           // what is playing can be measured
        property alias extra: extras.data
        signal pictureClicked()
        width: page.wide; height: 270
        Accessible.role: Accessible.Grouping
        Accessible.name: name

        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            y: -4; width: 40; height: 40; radius: 3
            visible: over.containsMouse
            border.color: "#b5bcc4"
            gradient: Gradient {
                GradientStop { position: 0; color: "#ffffff" }
                GradientStop { position: 1; color: "#e4e8ec" }
            }
        }
        Kirigami.Icon { anchors.horizontalCenter: parent.horizontalCenter; width: 32; height: 32; source: column.picture; fallback: "application-x-executable"; roundToIconSize: false }
        MouseArea {
            id: over
            anchors.horizontalCenter: parent.horizontalCenter
            y: -4; width: 40; height: 40
            hoverEnabled: true
            onClicked: column.pictureClicked()
            Controls.ToolTip.visible: containsMouse && column.tip
            Controls.ToolTip.text: column.tip
            Controls.ToolTip.delay: 500
        }
        Text {
            x: 6; y: 40; width: parent.width - 12 - (column.main && extras.visible ? 14 : 0)
            text: column.name; color: colors.text; font.pixelSize: 12
            horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight
        }
        Item { id: extras; x: parent.width - 22; y: 40; width: 18; height: 16; visible: page.devices.count > 1 && column.main }
        Item {
            y: 84; width: parent.width; height: 132
            VolumeSlider {
                id: slider
                x: Math.round((parent.width - width) / 2) + 2
                height: parent.height
                enabled: !!column.thing
                strong: column.main
                name: column.name
                limit: column.main ? -1 : page.master
                value: column.main ? page.master : Math.round(page.percent(column.thing) * page.master / 100)
                muted: !!column.thing?.muted
                level: value > 0 ? meter.volume : 0
                onMoved: to => column.main ? page.set(column.thing, to) : page.setProgram(column.thing, to)
                onReleased: if (column.main) helper.play()
            }
            Rectangle { // the line goes on to the slider of the device
                visible: column.main
                x: slider.x + 23; width: parent.width - x + 4; height: 1
                y: Math.round(7 + (slider.height - 14) * (1 - page.master / 100))
                color: "#b7cbd9"
            }
        }
        Sound.VolumeMonitor { id: meter; target: page.visible && column.plays && column.thing && !column.thing.muted ? column.thing : null }
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            y: 230; width: 28; height: 28; radius: 3
            visible: button.containsMouse || button.activeFocus
            border.color: "#b5bcc4"
            gradient: Gradient {
                GradientStop { position: 0; color: "#ffffff" }
                GradientStop { position: 1; color: button.pressed ? "#d8dde2" : "#e4e8ec" }
            }
        }
        Kirigami.Icon {
            anchors.horizontalCenter: parent.horizontalCenter
            y: 236; width: 16; height: 16
            source: column.thing?.muted ? "audio-volume-muted" : "audio-volume-high"
            roundToIconSize: false; animated: false
            isMask: !column.thing?.muted
            color: "#1c6fc4"
            opacity: column.thing ? 1 : .4
        }
        MouseArea {
            id: button
            anchors.horizontalCenter: parent.horizontalCenter
            y: 230; width: 28; height: 28
            hoverEnabled: true
            activeFocusOnTab: true
            enabled: !!column.thing
            readonly property string label: (column.thing?.muted ? "Unmute " : "Mute ") + column.name
            Accessible.role: Accessible.Button
            Accessible.name: label
            Accessible.onPressAction: clicked(null)
            Keys.onSpacePressed: clicked(null)
            onClicked: column.thing.muted = !column.thing.muted
            Controls.ToolTip.visible: containsMouse
            Controls.ToolTip.text: label
            Controls.ToolTip.delay: 500
        }
    }

    readonly property var devices: Sound.PulseObjectFilterModel { filterOutInactiveDevices: true; sourceModel: Sound.SinkModel {} }

    Group {
        x: 12; y: 10; width: 114; height: 296
        title: "Device"
        Column_ {
            x: 2; y: 24
            main: true
            thing: page.device
            name: page.deviceName || "No device"
            picture: "lin09-speakers"
            onPictureClicked: helper.settings("sound")
            extra: Text {
                anchors.centerIn: parent
                text: "▾"; color: colors.text; font.pixelSize: 13
                MouseArea {
                    anchors { fill: parent; margins: -6 }
                    Accessible.role: Accessible.ButtonDropDown
                    Accessible.name: "Choose the device"
                    onClicked: {
                        const role = Models.KRoleNames, list = [];
                        for (let i = 0; i < choices.count; ++i)
                            list.push(choices.objectAt(i).thing);
                        const at = mapToItem(null, 0, height);
                        const n = helper.choose(list.map(d => d.description), list.indexOf(page.device), at.x, at.y);
                        if (n >= 0)
                            page.picked = list[n];
                    }
                }
            }
        }
        Instantiator { id: choices; model: page.devices; delegate: QtObject { required property var model; readonly property var thing: model.PulseObject } }
    }
    Group {
        x: 130; y: 10; width: page.width - x - 12; height: 296
        title: "Applications"
        Flickable {
            id: list
            x: 3; y: 20; width: parent.width - 6; height: 272
            contentWidth: row.width
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            flickableDirection: Flickable.HorizontalFlick
            Controls.ScrollBar.horizontal: Controls.ScrollBar { policy: row.width > list.width ? Controls.ScrollBar.AlwaysOn : Controls.ScrollBar.AlwaysOff }
            topMargin: 4
            Row {
                id: row
                Repeater {
                    model: Sound.PulseObjectFilterModel {
                        filters: [{ role: "Name", value: "sink-input-by-media-role:event" }]
                        sourceModel: Sound.StreamRestoreModel {}
                    }
                    Column_ {
                        required property var model
                        thing: model.PulseObject
                        name: "System Sounds"
                        plays: false
                        picture: "lin09-systemsounds"
                        onPictureClicked: helper.settings("sound/2")
                    }
                }
                Repeater {
                    id: columns
                    model: Sound.PulseObjectFilterModel {
                        filters: [{ role: "VirtualStream", value: false }, { role: "Client", value: client => client?.name !== "libcanberra" }, { role: "DeviceIndex", value: page.device?.index ?? -1 }]
                        sourceModel: Sound.SinkInputModel {}
                    }
                    Column_ {
                        id: program
                        required property var model
                        readonly property var about: helper.program(model.Properties ?? {}, model.Client?.name || model.Name || "", model.IconName || "")
                        thing: model.PulseObject
                        name: about.name
                        tip: [about.name, model.Properties?.["media.name"] ?? ""].filter(t => t && !/^(playback|audio ?stream|pulse|pipewire)/i.test(t)).join("\n") || about.name
                        picture: about.icon
                        Rectangle { x: 0; y: 0; width: 1; height: 236; color: Qt.tint(colors.base, Qt.rgba(colors.text.r, colors.text.g, colors.text.b, .13)) }
                    }
                }
            }
        }
    }
}
