// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import org.kde.kirigami as Kirigami
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.private.volume as Sound
import org.lin09.aero

Sign {
    id: root
    readonly property bool madeUp: Sound.PreferredDevice.sink?.name === "auto_null" // by the sound server, when there is no device
    readonly property var speaker: madeUp ? null : Sound.PreferredDevice.sink
    readonly property int percent: speaker ? Math.round(speaker.volume * 100 / Sound.PulseAudio.NormalVolume) : 0
    readonly property bool muted: speaker ? speaker.muted : false
    readonly property string device: speaker?.description ?? ""
    key: "lin09.volume"
    name: "Volume"
    icon: !speaker ? "lin09-audio-none" : muted ? "audio-volume-muted" : percent === 0 ? "audio-volume-off" : percent <= 33 ? "audio-volume-low" : percent <= 66 ? "audio-volume-medium" : "audio-volume-high"
    tip: !speaker ? "No speakers or headphones are plugged in" : device + ": " + (muted ? "Muted" : percent + "%")
    open: flyout.open

    function set(to) {
        if (!speaker)
            return;
        speaker.muted = false;
        speaker.volume = Math.round(Math.max(0, Math.min(100, to)) * Sound.PulseAudio.NormalVolume / 100);
    }
    function mute() { if (speaker) speaker.muted = !speaker.muted; }
    function click(cell) { flyout.toggle(cell); }
    function middle() { mute(); }
    function wheel(steps) { set(percent + 2 * steps); }
    function entries() {
        return [{ text: "Open Volume Mixer", key: "mixer", bold: true }, { text: muted ? "Unmute" : "Mute", key: "mute", enabled: !!speaker }, null,
            { text: "Playback devices", key: "sound" }, { text: "Recording devices", key: "sound/1" }, { text: "Sounds", key: "sound/2" }];
    }
    function choose(key) {
        if (key === "mixer")
            Shell.command("lin09-mixer");
        else if (key === "mute")
            mute();
        else
            Shell.command("lin09-controlpanel", [key]);
    }

    Connections {
        target: Shell
        function onVolumeKeyPressed() { shown.restart(); }
    }
    Timer { id: shown; interval: 80; onTriggered: if (root.speaker) Shell.showVolume(root.muted ? 0 : root.percent) }

    Flyout {
        id: flyout
        scope: "lin09-volume"
        pageWidth: 68
        pageHeight: 246
        links: [{ text: "Mixer", go: () => Shell.command("lin09-mixer") }]
        onOpenChanged: if (open && slider.enabled) slider.forceActiveFocus()
        Rectangle { // the loudspeaker is a button for the settings of the device
            x: 14; y: 10; width: 40; height: 40; radius: 3
            visible: deviceButton.containsMouse
            border.color: "#b5bcc4"
            gradient: Gradient {
                GradientStop { position: 0; color: "#ffffff" }
                GradientStop { position: 1; color: deviceButton.pressed ? "#d8dde2" : "#e9ecef" }
            }
        }
        Kirigami.Icon { x: 18; y: 14; width: 32; height: 32; source: "lin09-speakers"; fallback: "audio-speakers"; roundToIconSize: false }
        MouseArea {
            id: deviceButton
            x: 14; y: 10; width: 40; height: 40
            hoverEnabled: true
            Accessible.role: Accessible.Button
            Accessible.name: root.device
            onClicked: { flyout.open = false; Shell.command("lin09-controlpanel", ["sound"]); }
            PlasmaCore.ToolTipArea { anchors.fill: parent; mainText: root.device }
        }
        VolumeSlider {
            id: slider
            x: 18; y: 60; height: 134
            enabled: !!root.speaker
            name: root.device
            value: root.percent
            muted: root.muted
            onMoved: to => root.set(to)
            onReleased: Shell.play("audio-volume-change")
        }
        Rectangle {
            x: 21; y: 206; width: 26; height: 26; radius: 3
            visible: button.containsMouse
            border.color: "#7da2ce"
            gradient: Gradient {
                GradientStop { position: 0; color: "#f3f8fe" }
                GradientStop { position: 1; color: button.pressed ? "#b6d5f5" : "#d6e8fb" }
            }
        }
        Kirigami.Icon { // the same sign in blue
            x: 26; y: 211; width: 16; height: 16
            source: root.icon
            roundToIconSize: false
            animated: false
            isMask: !root.muted
            color: "#1c6fc4"
        }
        MouseArea {
            id: button
            x: 21; y: 206; width: 26; height: 26
            hoverEnabled: true
            Accessible.role: Accessible.Button
            Accessible.name: root.muted ? "Unmute" : "Mute"
            Accessible.onPressAction: root.mute()
            onClicked: root.mute()
        }
    }
}
