// SPDX-License-Identifier: GPL-2.0-or-later
// The window with the settings of a gadget: a dark head with its name, the settings, OK and Cancel.
// The settings are the file "options.qml" of Lin09's own gadgets, or the pages that any other widget brings along.
// Both have a property "cfg_name" for every setting "name".
import QtQuick
import QtQuick.Controls as Q
import QtQuick.Window
import org.kde.kirigami as Kirigami
import org.kde.plasma.plasmoid

Window {
    id: window
    property string name
    property url options
    property url model
    property list<var> pages: []        // {name, source}
    property int current: 0
    readonly property bool own: options.toString() !== ""
    readonly property int frame: 7
    property var settings: Plasmoid.configuration

    title: name
    flags: Qt.Dialog | Qt.FramelessWindowHint
    color: "transparent"
    width: sheet.width + 2 * frame
    height: sheet.height + 2 * frame

    function values() {
        const v = {};
        for (const key of settings.keys())
            if (!own || !key.endsWith("Default")) v["cfg_" + key] = settings[key];
        return v;
    }
    Component.onCompleted: {
        if (own) {
            pages = [{ name: name, source: options }];
        } else {
            const c = Qt.createComponent(model), list = [];
            const m = c.status === Component.Ready ? c.createObject(window) : null;
            for (let i = 0; m && i < m.count; ++i) {
                const p = m.get(i);
                if (p.visible !== false && p.source) list.push({ name: p.name, source: resolve(p.source) });
            }
            pages = list;
        }
    }
    function resolve(file) {
        const s = file.toString();
        return s.includes(":/") || s.startsWith("/") ? s : model.toString().replace("/config/config.qml", "/ui/") + s;
    }
    /// Writes what the pages changed and closes
    function save() {
        for (let i = 0; i < loaders.count; ++i) {
            const page = loaders.itemAt(i)?.item;
            if (!page) continue;
            if (page.saveConfig) page.saveConfig();
            for (const key of settings.keys())
                if (("cfg_" + key) in page && page["cfg_" + key] !== undefined) settings[key] = page["cfg_" + key];
        }
        settings.writeConfig();
        close();
    }

    Glass { anchors.fill: parent; blur: true; active: window.active; radius: 7; hole: Qt.rect(window.frame, window.frame, sheet.width, sheet.height) }

    FocusScope {
        id: sheet
        x: window.frame; y: window.frame
        focus: true
        Kirigami.Theme.inherit: false
        Kirigami.Theme.colorSet: Kirigami.Theme.Window
        width: window.own ? 286 : 520
        height: head.height + tabs.height + body.height + foot.height
        Keys.onEscapePressed: window.close()
        Keys.onReturnPressed: window.save()
        Keys.onEnterPressed: window.save()
        Rectangle { anchors.fill: parent; color: window.palette.window }

        Rectangle {
            id: head
            width: parent.width; height: 44
            gradient: Gradient {
                GradientStop { position: 0; color: "#4a5257" }
                GradientStop { position: .48; color: "#22282c" }
                GradientStop { position: .5; color: "#0a0e10" }
                GradientStop { position: .8; color: "#10292f" }
                GradientStop { position: 1; color: "#1d4a54" }
            }
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: "#7ea1a8" }
            Text { anchors { fill: parent; leftMargin: 16; rightMargin: 12 } verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight; text: window.name; color: "white"; font.pixelSize: 16 }
            DragHandler { target: null; onActiveChanged: if (active) window.startSystemMove() }
        }
        Q.TabBar {
            id: tabs
            y: head.height
            width: parent.width; height: visible ? implicitHeight : 0
            visible: window.pages.length > 1
            Repeater { model: window.pages; Q.TabButton { required property var modelData; text: modelData.name } }
            onCurrentIndexChanged: window.current = currentIndex
        }
        Item {
            id: body
            y: head.height + tabs.height
            width: parent.width
            height: window.own ? (loaders.count ? loaders.itemAt(0).height : 0) + 26 : 420
            Repeater {
                id: loaders
                model: window.pages
                Loader {
                    required property var modelData
                    required property int index
                    property bool asked: false
                    visible: index === window.current
                    x: window.own ? 13 : 0; y: window.own ? 13 : 0
                    width: body.width - 2 * x
                    height: window.own ? (item?.implicitHeight ?? 0) : body.height
                    onVisibleChanged: load()
                    Component.onCompleted: load()
                    function load() {
                        if (visible && !asked) {
                            asked = true;
                            setSource(modelData.source, window.own ? window.values() : Object.assign({ title: modelData.name }, window.values()));
                        }
                    }
                }
            }
        }
        Item {
            id: foot
            anchors.bottom: parent.bottom
            width: parent.width; height: 44
            Rectangle { width: parent.width; height: 1; color: window.palette.mid; opacity: .6 }
            Row {
                anchors { right: parent.right; rightMargin: 13; verticalCenter: parent.verticalCenter }
                spacing: 8
                Q.Button { text: "OK"; width: 78; highlighted: true; onClicked: window.save() }
                Q.Button { text: "Cancel"; width: 78; onClicked: window.close() }
            }
        }
    }
}
