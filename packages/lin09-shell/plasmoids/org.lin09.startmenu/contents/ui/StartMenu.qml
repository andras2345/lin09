// SPDX-License-Identifier: GPL-2.0-or-later
// The Start menu: pinned and often used programs, All Programs and search at the left, places at the right.
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as Controls
import org.kde.coreaddons as KCoreAddons
import org.kde.kirigami as Kirigami
import org.kde.kitemmodels as KItemModels
import org.kde.plasma.plasmoid
import org.kde.plasma.private.kicker as Kicker
import org.kde.plasma.private.sessions as Sessions
import org.lin09.aero

AeroPopup {
    id: menu
    property var applet
    property int maxHeight: 800
    property bool justClosed: false
    readonly property int over: 40 // the user's picture stands above the glass
    readonly property int row: Plasmoid.configuration.largeIcons ? 36 : 26
    property bool all: false       // "All Programs" is open
    readonly property bool searching: search.text.trim() !== ""
    scope: "lin09-startmenu"
    slide: 16
    width: 428
    height: Math.min(maxHeight, Math.max(over + 14 + 10 * 36 + 12 + 38 + 52, over + 32 + places.height + 62))
    onOpenChanged: if (open) reset()
    onDismissed: { justClosed = true; guard.restart(); }
    Timer { id: guard; interval: 220; onTriggered: menu.justClosed = false }

    function reset() {
        search.text = "";
        all = false;
        hoveredIcon = "";
        main.currentIndex = -1;
        search.forceActiveFocus();
        usage.refresh();
    }
    function done() { open = false; }
    property var hoveredIcon: ""

    KCoreAddons.KUser { id: user }
    Sessions.SessionManagement { id: session }
    readonly property var powerActions: ({
        shutdown: ["Shut down", () => session.requestShutdown()], restart: ["Restart", () => session.requestReboot()], logoff: ["Log off", () => session.requestLogout()],
        "switch": ["Switch user", () => session.switchUser()], lock: ["Lock", () => session.lock()], sleep: ["Sleep", () => session.suspend()]
    })
    readonly property string powerChoice: powerActions?.[Plasmoid.configuration.powerButton] ? Plasmoid.configuration.powerButton : "shutdown"
    Kicker.RootModel {
        id: rootModel
        autoPopulate: true
        appNameFormat: 0
        flat: false
        sorted: true
        showSeparators: false
        appletInterface: menu.applet
        showAllApps: false
        showTopLevelItems: true
        showRecentApps: false
        showRecentDocs: false
        showRecentFolders: false
        showPowerSession: false
        onRefreshed: if (menu.all) tree.fill()
        Component.onCompleted: {
            favoritesModel.initForClient("org.lin09.startmenu.favorites");
            if (!Plasmoid.configuration.favoritesDone) {
                if (favoritesModel.count < 1) favoritesModel.portOldFavorites(Plasmoid.configuration.favorites);
                Plasmoid.configuration.favoritesDone = true;
            }
        }
    }
    readonly property var favorites: rootModel.favoritesModel
    Kicker.RecentUsageModel { id: usage; ordering: 1; shownItems: Kicker.RecentUsageModel.OnlyApps }
    Kicker.RunnerModel {
        id: runner
        appletInterface: menu.applet
        favoritesModel: menu.favorites
        mergeResults: false
        runners: ["krunner_services", "krunner_lin09settings", "krunner_recentdocuments", "krunner_places", "baloosearch", "calculator", "unitconverter", "krunner_sessions"]
        query: search.text
    }
    /// The names of the groups of results as Windows has them
    function kindTitle(name) { return {"Applications": "Programs", "Recent Files": "Recent Items", "Places": "Folders", "File Search": "Files"}[name] ?? name; }

    // ---- entries used on both sides
    component Entry: Item {
        id: entry
        property string text
        property string note
        property var icon
        property int iconSize: 24
        property bool arrow: false
        property bool fresh: false
        property bool current: false
        property int indent: 0
        signal picked()
        signal context(real x, real y)
        signal entered()
        width: ListView.view ? ListView.view.width : parent ? parent.width : 0
        height: menu.row
        Rectangle {
            anchors.fill: parent; radius: 3
            visible: mouse.containsMouse || entry.current
            border.color: "#aecff7"
            gradient: Gradient { GradientStop { position: 0; color: entry.fresh ? "#fff8e0" : "#f7fbfe" } GradientStop { position: .5; color: entry.fresh ? "#ffefb8" : "#e9f3fd" } GradientStop { position: 1; color: entry.fresh ? "#ffe9a0" : "#d6e8fb" } }
        }
        Rectangle { anchors.fill: parent; radius: 3; visible: entry.fresh && !mouse.containsMouse && !entry.current; color: "#fff4cf" }
        Kirigami.Icon { x: 5 + entry.indent; anchors.verticalCenter: parent.verticalCenter; width: entry.iconSize; height: width; source: entry.icon || "application-x-executable"; animated: false }
        Text {
            anchors { left: parent.left; leftMargin: entry.iconSize + 13 + entry.indent; right: parent.right; rightMargin: entry.arrow ? 18 : 6; verticalCenter: parent.verticalCenter }
            text: entry.text; elide: Text.ElideRight; textFormat: Text.PlainText
            color: "#101820"; font.pixelSize: 12
        }
        Text { visible: entry.arrow; anchors { right: parent.right; rightMargin: 7; verticalCenter: parent.verticalCenter } text: "▸"; color: "#3a4a5e"; font.pixelSize: 11 }
        MouseArea {
            id: mouse
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            onEntered: entry.entered()
            onClicked: m => m.button === Qt.RightButton ? entry.context(m.x, m.y) : entry.picked()
            onPressAndHold: m => entry.context(m.x, m.y)
        }
        Accessible.role: Accessible.MenuItem
        Accessible.name: text
    }

    function run(model, i) { model.trigger(i, "", null); done(); }

    // right button on a program: place in the list, or none if only the program itself is known
    function programMenu(entry, x, y, model, i, favoriteId) {
        const id = Shell.program(favoriteId || ""), program = id !== "";
        const bar = program && Shell.onTaskbar(Plasmoid, id), pin = favoriteId && favorites.isFavorite(favoriteId);
        const open = () => { if (model) run(model, i); else { Shell.launch(id); done(); } };
        const entries = [{ text: "Open", bold: true }];
        if (program) {
            Shell.actions(id).forEach(a => entries.push({ text: a.text, icon: a.icon, key: "action:" + a.name }));
            entries.push({ text: "Run as administrator", icon: "lin09-shield" }, null, { text: bar ? "Unpin from Taskbar" : "Pin to Taskbar", key: "taskbar" });
        }
        if (favoriteId)
            entries.push({ text: pin ? "Unpin from Start Menu" : "Pin to Start Menu", key: "start" });
        if (program)
            entries.push(null, { text: "Send to desktop (create shortcut)", icon: "user-desktop", key: "desktop" }, null, { text: "Uninstall", icon: "lin09-shield" }, { text: "Properties" });
        menuAt(entry, x, y, entries, key => {
            switch (key) {
            case "Open": open(); break;
            case "taskbar": Shell.setOnTaskbar(Plasmoid, id, !bar); break;
            case "start": pin ? favorites.removeFavorite(favoriteId) : favorites.addFavorite(favoriteId); break;
            case "desktop": Shell.command("lin09-explorer", ["--do", "desktop", id]); break;
            case "Run as administrator": Shell.command("lin09-explorer", ["--do", "admin", id]); done(); break;
            case "Uninstall": Shell.command("lin09-controlpanel", [id.startsWith("org.lin09.") ? "features?" + id : "programs"]); done(); break;
            case "Properties": Shell.command("lin09-explorer", ["--do", "properties", id]); done(); break;
            default: Shell.runAction(id, key.slice(7)); done();
            }
        });
    }

    // right button on a place at the right side
    function placeMenu(entry, x, y, place) {
        const what = place[3], settings = page => Shell.launch("org.lin09.controlpanel.desktop", [page]);
        const folder = ["home", "documents", "pictures", "music", "videos", "downloads"].includes(what) ? Shell.folder(what) : "";
        const more = {
            computer: [{ text: "Manage", icon: "lin09-shield" }, null, { text: "Map network drive..." }, null, { text: "Properties" }],
            network: [null, { text: "Map network drive..." }, null, { text: "Properties" }]
        };
        const entries = [{ text: "Open", bold: true }].concat(more[what] || (folder ? [null, { text: "Properties" }] : []));
        entries.push(null, { text: "Remove from this list" }, { text: "Customize..." });
        menuAt(entry, x, y, entries, key => {
            switch (key) {
            case "Open": place[2](); break;
            case "Manage": settings("tools"); break;
            case "Map network drive...": Shell.command("lin09-explorer", ["--do", "map"]); break;
            case "Properties":
                if (folder) Shell.command("lin09-explorer", ["--do", "properties", folder.toString()]);
                else settings(what === "computer" ? "system" : "network");
                break;
            case "Remove from this list": Plasmoid.configuration.places = Plasmoid.configuration.places.filter(p => p !== what); return;
            case "Customize...": settings("taskbar"); break;
            }
            done();
        });
    }

    // the arrow beside "Shut down": everything that the big button does not do
    function powerMenu(entry) {
        const entries = [], add = (key, on) => { if (key !== powerChoice) entries.push({ text: powerActions[key][0], key: key, enabled: on }); };
        add("switch", session.canSwitchUser); add("logoff", session.canLogout); add("lock", session.canLock);
        entries.push(null);
        add("restart", session.canReboot); add("shutdown", session.canShutdown);
        entries.push(null);
        add("sleep", session.canSuspend);
        if (session.canHibernate) entries.push({ text: "Hibernate", key: "hibernate" });
        menuAt(entry, entry.width, 0, entries, key => { done(); key === "hibernate" ? session.hibernate() : powerActions[key][1](); });
    }

    Item {
        anchors.fill: parent
        focus: true

        Glass {
            id: sheet
            y: menu.over; width: parent.width; height: parent.height - menu.over
            kind: "menu"; radius: 7; blur: true
        }

        // ---- left side
        Rectangle {
            id: leftSide
            x: 8; y: menu.over + 8; width: 250; height: parent.height - menu.over - 16
            radius: 4; color: "white"; border.color: Qt.rgba(.03, .12, .28, .7)

            Item {
                id: lists
                anchors { fill: parent; margins: 5; bottomMargin: 47 }
                clip: true

                // programs: pinned ones, a line, often used ones
                Item {
                    id: home
                    width: parent.width; height: parent.height
                    visible: opacity > 0
                    opacity: menu.all || menu.searching ? 0 : 1
                    x: menu.all ? -26 : 0
                    Behavior on x { NumberAnimation { duration: 190; easing.type: Easing.OutCubic } }
                    Behavior on opacity { NumberAnimation { duration: 140 } }
                    Column {
                        id: main
                        property int currentIndex: -1
                        width: parent.width
                        readonly property int room: Math.floor((home.height - 38 - 9) / menu.row)
                        readonly property int pins: Math.min(pinned.count, room)
                        readonly property var used: Array.from({length: often.count}, (_, i) => often.itemAt(i)?.program ?? "").filter(id => id && pinned.count >= 0 && !menu.favorites.isFavorite("applications:" + id))
                        Repeater {
                            id: pinned
                            model: menu.favorites
                            Entry {
                                required property var model
                                required property int index
                                visible: index < main.room
                                width: main.width; iconSize: menu.row - 8
                                text: model.display; icon: model.decoration
                                current: main.currentIndex === index
                                onPicked: menu.run(menu.favorites, index)
                                onContext: (x, y) => menu.programMenu(this, x, y, menu.favorites, index, model.favoriteId)
                            }
                        }
                        Item { width: parent.width; height: 9; MenuLine { anchors.centerIn: parent; width: parent.width - 10 } }
                        Repeater {
                            id: often
                            model: usage
                            Entry {
                                required property var model
                                required property int index
                                readonly property string program: Shell.program(model.favoriteId || "")
                                visible: Plasmoid.configuration.recentPrograms && main.used.slice(0, main.room - main.pins).includes(program)
                                width: main.width; iconSize: menu.row - 8
                                text: model.display; icon: model.decoration
                                onPicked: menu.run(usage, index)
                                onContext: (x, y) => menu.programMenu(this, x, y, usage, index, model.favoriteId)
                            }
                        }
                        Repeater { // on a new system nothing was used yet
                            model: menu.visible && pinned.count >= 0 ? Plasmoid.configuration.suggestions.filter(id => Shell.exists(id) && !menu.favorites.isFavorite("applications:" + id) && !main.used.includes(id)) : []
                            Entry {
                                required property string modelData
                                required property int index
                                visible: Plasmoid.configuration.recentPrograms && index < main.room - main.pins - main.used.length
                                width: main.width; iconSize: menu.row - 8
                                text: Shell.name(modelData); icon: Shell.icon(modelData)
                                onPicked: { Shell.launch(modelData); menu.done(); }
                                onContext: (x, y) => menu.programMenu(this, x, y, null, 0, "applications:" + modelData)
                            }
                        }
                    }
                    Entry {
                        id: allButton
                        anchors.bottom: parent.bottom
                        width: parent.width; height: 30
                        iconSize: 16; icon: "go-next-view"
                        text: "All Programs"
                        onPicked: menu.all = true
                        Timer { interval: 650; running: allButton.hoveredNow && !menu.all; onTriggered: menu.all = true }
                        property bool hoveredNow: false
                        HoverHandler { onHoveredChanged: allButton.hoveredNow = hovered }
                        MenuLine { y: -3; width: parent.width - 10; x: 5 }
                    }
                }

                // All Programs: programs, then folders that open in place
                Item {
                    width: parent.width; height: parent.height
                    visible: opacity > 0
                    opacity: menu.all && !menu.searching ? 1 : 0
                    x: menu.all ? 0 : 26
                    Behavior on x { NumberAnimation { duration: 190; easing.type: Easing.OutCubic } }
                    Behavior on opacity { NumberAnimation { duration: 140 } }
                    ListView {
                        id: tree
                        anchors { fill: parent; bottomMargin: 38 }
                        clip: true
                        boundsBehavior: Flickable.StopAtBounds
                        model: ListModel { id: rows }
                        property var origin: [] // for each row: the model that it comes from and its place there
                        currentIndex: -1
                        Controls.ScrollBar.vertical: Controls.ScrollBar {}
                        displaced: Transition { NumberAnimation { property: "y"; duration: 130; easing.type: Easing.OutCubic } }
                        NumberAnimation { id: scroll; target: tree; property: "contentY"; duration: 160; easing.type: Easing.OutCubic }
                        Connections {
                            target: menu
                            function onAllChanged() { if (menu.all) tree.fill(); }
                        }

                        function fill() {
                            rows.clear();
                            origin = [];
                            insert(0, rootModel, 0);
                            currentIndex = -1;
                            positionViewAtBeginning();
                        }

                        /// Puts everything of a folder into the list, programs before folders. Returns the number of rows.
                        function insert(at, model, level) {
                            const names = model.KItemModels.KRoleNames, found = [];
                            const [name, symbol, folder, separator, fresh, favorite] =
                                ["display", "decoration", "isParent", "isSeparator", "isNewlyInstalled", "favoriteId"].map(n => names.role(n));
                            const take = from => {
                                for (let i = 0; i < from.count; i++) {
                                    const at = from.index(i, 0), title = from.data(at, name), isFolder = from.data(at, folder) === true;
                                    if (from.data(at, separator) === true)
                                        continue;
                                    // Wine puts the entries of Windows programs into "Programs" in "Wine". They belong here.
                                    if (level === 0 && isFolder && title === (from === model ? "Wine" : "Programs")) {
                                        take(from.modelForRow(i));
                                        continue;
                                    }
                                    found.push({ origin: [from, i], row: { name: title, symbol: from.data(at, symbol), level: level, opened: false, folder: isFolder,
                                                 fresh: from.data(at, fresh) === true, favorite: from.data(at, favorite) || "" } });
                                }
                            };
                            take(model);
                            found.sort((a, b) => a.row.folder - b.row.folder || a.row.name.localeCompare(b.row.name));
                            found.forEach((f, n) => rows.insert(at + n, f.row));
                            origin.splice(at, 0, ...found.map(f => f.origin));
                            return found.length;
                        }

                        function toggle(i) {
                            const { level, opened } = rows.get(i), [model, place] = origin[i], before = contentY;
                            rows.setProperty(i, "opened", !opened);
                            if (opened) {
                                let end = i + 1;
                                while (end < rows.count && rows.get(end).level > level) end++;
                                rows.remove(i + 1, end - i - 1);
                                origin.splice(i + 1, end - i - 1);
                                return;
                            }
                            const count = insert(i + 1, model.modelForRow(place), level + 1);
                            // shows as much of the folder as fits, and the folder itself
                            forceLayout();
                            positionViewAtIndex(i + count, ListView.Contain);
                            positionViewAtIndex(i, ListView.Contain);
                            if (contentY !== before) {
                                scroll.from = before; scroll.to = contentY;
                                contentY = before;
                                scroll.start();
                            }
                        }

                        function pick(i) {
                            if (rows.get(i).folder) toggle(i);
                            else menu.run(...origin[i]);
                        }

                        /// Closes the folder, or the one around the program
                        function leave() {
                            const { level, opened } = rows.get(currentIndex);
                            if (!opened)
                                while (currentIndex > 0 && rows.get(currentIndex).level >= Math.max(1, level)) currentIndex--;
                            if (rows.get(currentIndex).opened) toggle(currentIndex);
                        }

                        Keys.onReturnPressed: pick(currentIndex)
                        Keys.onEnterPressed: pick(currentIndex)
                        Keys.onRightPressed: if (rows.get(currentIndex).folder && !rows.get(currentIndex).opened) toggle(currentIndex)
                        Keys.onLeftPressed: leave()
                        Keys.onUpPressed: { if (currentIndex > 0) currentIndex--; else { currentIndex = -1; search.forceActiveFocus(); } }
                        Keys.onPressed: event => {
                            if (event.text.trim() === "" || event.modifiers & (Qt.ControlModifier | Qt.AltModifier)) return;
                            search.text += event.text;
                            search.forceActiveFocus();
                            event.accepted = true;
                        }

                        delegate: Entry {
                            required property var model
                            required property int index
                            height: 23; iconSize: 16
                            indent: model.level * 16
                            text: model.name; icon: model.symbol
                            fresh: model.fresh
                            current: ListView.isCurrentItem && tree.activeFocus
                            onPicked: tree.pick(index)
                            onContext: (x, y) => {
                                if (!model.folder) menu.programMenu(this, x, y, ...tree.origin[index], model.favorite);
                                else menu.menuAt(this, x, y, [{ text: model.opened ? "Collapse" : "Expand", bold: true }], () => tree.toggle(index));
                            }
                        }
                    }
                    Entry {
                        anchors.bottom: parent.bottom
                        width: parent.width; height: 30
                        iconSize: 16; icon: "go-previous-view"
                        text: "Back"
                        onPicked: menu.all = false
                        MenuLine { y: -3; width: parent.width - 10; x: 5 }
                    }
                }

                // search results in groups
                ListView {
                    id: results
                    anchors.fill: parent
                    clip: true
                    visible: menu.searching
                    boundsBehavior: Flickable.StopAtBounds
                    Controls.ScrollBar.vertical: Controls.ScrollBar { id: bar }
                    cacheBuffer: 4000
                    model: menu.searching ? runner : null
                    property int round: 0
                    readonly property var first: { // the first group with rows. There is a group for everything that is searched
                        for (let i = 0; round >= 0 && i < count; ++i)
                            if (itemAtIndex(i)?.shown.length)
                                return itemAtIndex(i);
                        return null;
                    }
                    property int currentRow: 0 // in the first group
                    delegate: Column {
                        id: group
                        required property int index
                        required property var model
                        readonly property var matches: runner.modelForRow(index)
                        property int round: 0
                        // The search takes letters that are spread over a name or a description, too. If a word of a name begins with the text, only such names
                        // are shown: always for programs, which come first, and up to three letters for everything else.
                        readonly property var shown: {
                            const all = Array.from({length: round >= 0 ? rows.count : 0}, (_, i) => rows.itemAt(i)).filter(e => e && e.index >= 0);
                            const named = index === 0 || search.text.trim().length < 4 ? all.filter(e => e.named) : [];
                            return (named.length ? named : all).map(e => e.index);
                        }
                        onShownChanged: results.round++
                        width: results.width - (results.contentHeight > results.height ? bar.width : 0)
                        visible: shown.length > 0
                        height: visible ? implicitHeight : 0
                        Item {
                            width: parent.width; height: 24
                            Text { id: groupName; x: 6; anchors.verticalCenter: parent.verticalCenter; text: menu.kindTitle(group.matches ? group.matches.description : "") + " (" + group.shown.length + ")"; color: "#1e4fa3"; font.pixelSize: 12 }
                            Rectangle { anchors { left: groupName.right; leftMargin: 6; right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter } height: 1; color: "#cfdcec" }
                        }
                        Repeater {
                            id: rows
                            model: group.matches
                            onItemAdded: group.round++ // new results can be as many as the old ones
                            Entry {
                                required property var model
                                required property int index
                                readonly property bool named: (" " + model.display.toLowerCase()).replace(/[-(]/g, " ").includes(" " + search.text.trim().toLowerCase())
                                visible: group.shown.includes(index)
                                width: group.width; height: 28; iconSize: 20
                                text: model.display; icon: model.decoration
                                current: group === results.first && index === group.shown[results.currentRow]
                                onPicked: menu.run(group.matches, index)
                                onContext: (x, y) => menu.programMenu(this, x, y, group.matches, index, model.favoriteId)
                            }
                        }
                    }
                }
                Text {
                    anchors { top: parent.top; topMargin: 16; horizontalCenter: parent.horizontalCenter }
                    visible: menu.searching && !results.first && !runner.querying
                    text: "No items match your search."; color: "#5a6675"; font.pixelSize: 12
                }
            }

            // search field on a pale blue strip
            Rectangle {
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 1 }
                height: 42
                gradient: Gradient { GradientStop { position: 0; color: "#f5f9fe" } GradientStop { position: 1; color: "#dfe9f5" } }
                Rectangle { width: parent.width; height: 1; color: "#c4d4e6" }
                Rectangle {
                    anchors { fill: parent; leftMargin: 8; rightMargin: 8; topMargin: 9; bottomMargin: 8 }
                    radius: 2
                    color: "white"; border.color: search.activeFocus && menu.searching ? "#3d7bad" : "#9fb2c9"
                    TextInput {
                        id: search
                        anchors { fill: parent; leftMargin: 7; rightMargin: 26 }
                        verticalAlignment: TextInput.AlignVCenter
                        clip: true; focus: true; selectByMouse: true
                        font { pixelSize: 12; italic: text === "" }
                        color: "#111"; selectionColor: "#3399ff"
                        onTextChanged: results.currentRow = 0
                        Keys.onReturnPressed: {
                            if (menu.searching && results.first) menu.run(results.first.matches, results.first.shown[results.currentRow]);
                            else if (main.currentIndex >= 0) menu.run(menu.favorites, main.currentIndex);
                        }
                        Keys.onDownPressed: {
                            if (menu.searching) results.currentRow = Math.max(0, Math.min((results.first?.shown.length ?? 0) - 1, results.currentRow + 1));
                            else if (menu.all) { tree.forceActiveFocus(); tree.currentIndex = 0; }
                            else main.currentIndex = Math.min(main.pins - 1, main.currentIndex + 1);
                        }
                        Keys.onUpPressed: {
                            if (menu.searching) results.currentRow = Math.max(0, results.currentRow - 1);
                            else if (main.currentIndex > -1) main.currentIndex--;
                            else menu.all = !menu.all;
                        }
                        Keys.onRightPressed: event => { if (!menu.searching) places.first.forceActiveFocus(); else event.accepted = false; }
                        Keys.onEscapePressed: event => { if (text === "") event.accepted = false; else text = ""; } // the second time it closes the menu
                        Text { anchors.verticalCenter: parent.verticalCenter; visible: search.text === ""; text: "Search programs and files"; color: "#6d7b8d"; font { pixelSize: 12; italic: true } }
                    }
                    Kirigami.Icon { anchors { right: parent.right; rightMargin: 5; verticalCenter: parent.verticalCenter } width: 16; height: 16; source: "edit-find"; visible: !menu.searching }
                    Text { // clears the box
                        anchors { right: parent.right; rightMargin: 7; verticalCenter: parent.verticalCenter }
                        visible: menu.searching
                        text: "✕"; font.pixelSize: 12; color: clear.hovered ? "#c42b1c" : "#50617a"
                        HoverHandler { id: clear }
                        TapHandler { onTapped: search.text = "" }
                    }
                }
            }
        }

        // ---- the picture above the right side: the user, or the icon of the place under the pointer
        Item {
            id: portrait
            x: 258 + (menu.width - 258 - width) / 2; y: 0
            width: 64; height: 64
            Item {
                anchors.fill: parent
                opacity: menu.hoveredIcon === "" ? 1 : 0
                Behavior on opacity { NumberAnimation { duration: 170 } }
                Rectangle {
                    anchors.fill: parent; radius: 6
                    border.color: Qt.rgba(.03, .12, .28, .75)
                    gradient: Gradient { GradientStop { position: 0; color: Qt.rgba(1, 1, 1, .95) } GradientStop { position: .5; color: Qt.rgba(.86, .93, 1, .82) } GradientStop { position: 1; color: Qt.rgba(1, 1, 1, .9) } }
                }
                Rectangle { anchors { fill: parent; margins: 1 } radius: 5; color: "transparent"; border.color: Qt.rgba(1, 1, 1, .8) }
                Rectangle {
                    anchors { fill: parent; margins: 7 }
                    border.color: Qt.rgba(0, .1, .25, .5)
                    gradient: Gradient { GradientStop { position: 0; color: "#ffb347" } GradientStop { position: 1; color: "#e2560c" } }
                    Image { id: face; anchors { fill: parent; margins: 1 } source: user.faceIconUrl; fillMode: Image.PreserveAspectCrop; sourceSize: Qt.size(100, 100); cache: false }
                    Text { anchors.centerIn: parent; visible: face.status !== Image.Ready; text: (user.fullName || user.loginName).charAt(0).toUpperCase(); color: "white"; font { pixelSize: 28; weight: Font.Light } }
                }
                TapHandler { onTapped: { Shell.launch("org.lin09.controlpanel.desktop", ["users"]); menu.done(); } }
            }
            Kirigami.Icon {
                anchors.fill: parent
                source: menu.hoveredIcon
                opacity: menu.hoveredIcon === "" ? 0 : 1
                Behavior on opacity { NumberAnimation { duration: 170 } }
                animated: false
            }
        }

        // ---- right side: places
        Column {
            id: places
            readonly property var first: names.itemAt(0)
            x: 262; y: menu.over + 32
            width: menu.width - 262 - 8
            Repeater {
                id: names
                // name, icon, what it opens; in groups with lines between them
                readonly property var all: [
                    { home: [user.fullName || user.loginName, "user-home", () => Shell.open(Shell.folder("home"))],
                      documents: ["Documents", "folder-documents", () => Shell.open(Shell.folder("documents"))],
                      pictures: ["Pictures", "folder-pictures", () => Shell.open(Shell.folder("pictures"))],
                      music: ["Music", "folder-music", () => Shell.open(Shell.folder("music"))],
                      videos: ["Videos", "folder-videos", () => Shell.open(Shell.folder("videos"))],
                      downloads: ["Downloads", "folder-download", () => Shell.open(Shell.folder("downloads"))] },
                    { games: ["Games", "applications-games", () => Shell.launch("org.lin09.explorer.desktop", ["games:/"])],
                      recent: ["Recent Items", "folder-recent", () => Shell.launch("org.lin09.explorer.desktop", ["recentlyused:/files"])],
                      computer: ["Computer", "computer", () => Shell.launch("org.lin09.explorer.desktop", ["computer:/"])],
                      network: ["Network", "network-workgroup", () => Shell.launch("org.lin09.explorer.desktop", ["remote:/"])] },
                    { controlpanel: ["Control Panel", "preferences-system", () => Shell.launch("org.lin09.controlpanel.desktop")],
                      devices: ["Devices and Printers", "printer", () => Shell.launch("org.lin09.controlpanel.desktop", ["devices"])],
                      defaults: ["Default Programs", "preferences-desktop-default-applications", () => Shell.launch("org.lin09.controlpanel.desktop", ["defaults"])],
                      tools: ["Administrative Tools", "lin09-tools", () => Shell.launch("org.lin09.controlpanel.desktop", ["tools"])],
                      help: ["Help and Support", "help-contents", () => Shell.launch("org.lin09.help.desktop")],
                      run: ["Run...", "system-run", () => Shell.command("lin09-explorer", ["--run"])] }]
                model: {
                    const wanted = Plasmoid.configuration.places, out = [];
                    for (const group of all) {
                        const l = Object.keys(group).filter(k => wanted.includes(k)).map(k => group[k].concat(k));
                        if (l.length && out.length) out.push(null);
                        out.push(...l);
                    }
                    return out;
                }
                Item {
                    id: place
                    required property var modelData
                    required property int index
                    width: places.width; height: modelData ? 33 : 7
                    function forceActiveFocus() { entry.forceActiveFocus(); }
                    MenuLine { visible: !place.modelData; anchors.centerIn: parent; width: parent.width - 8; dark: true }
                    GlassButton {
                        id: entry
                        visible: !!place.modelData
                        anchors.fill: parent
                        text: place.modelData ? place.modelData[0] : ""
                        onHoveredChanged: menu.hoveredIcon = hovered && place.modelData[1] !== "user-home" ? place.modelData[1] : ""
                        onClicked: { place.modelData[2](); menu.done(); }
                        TapHandler { acceptedButtons: Qt.RightButton; onTapped: point => menu.placeMenu(entry, point.position.x, point.position.y, place.modelData) }
                        Keys.onDownPressed: nextItemInFocusChain(true).forceActiveFocus()
                        Keys.onUpPressed: nextItemInFocusChain(false).forceActiveFocus()
                        Keys.onLeftPressed: search.forceActiveFocus()
                    }
                }
            }
        }

        // ---- shut down, with more choices at the arrow
        Item {
            anchors { right: parent.right; rightMargin: 12; bottom: parent.bottom; bottomMargin: 17 }
            width: 118; height: 27
            component Half: Item {
                id: half
                property bool leftEnd: true
                property bool on: halfArea.containsMouse || activeFocus
                property alias down: halfArea.pressed
                signal picked()
                activeFocusOnTab: true
                Keys.onReturnPressed: picked()
                Rectangle {
                    anchors.fill: parent
                    topLeftRadius: half.leftEnd ? 3 : 0; bottomLeftRadius: half.leftEnd ? 3 : 0; topRightRadius: half.leftEnd ? 0 : 3; bottomRightRadius: half.leftEnd ? 0 : 3
                    border.color: Qt.rgba(.02, .08, .2, .8)
                    gradient: Gradient {
                        GradientStop { position: 0; color: half.on ? Qt.rgba(.86, .96, 1, .85) : Qt.rgba(1, 1, 1, .46) }
                        GradientStop { position: .48; color: half.on ? Qt.rgba(.5, .8, 1, .7) : Qt.rgba(1, 1, 1, .18) }
                        GradientStop { position: .52; color: half.on ? Qt.rgba(.12, .5, .85, .75) : Qt.rgba(0, .05, .15, .16) }
                        GradientStop { position: 1; color: half.on ? Qt.rgba(.42, .82, 1, .8) : Qt.rgba(1, 1, 1, .22) }
                    }
                }
                Rectangle { anchors { fill: parent; margins: 1 } radius: 2; color: half.down ? Qt.rgba(0, .1, .25, .35) : "transparent"; border.color: Qt.rgba(1, 1, 1, .5) }
                MouseArea { id: halfArea; anchors.fill: parent; hoverEnabled: true; onClicked: half.picked() }
            }
            Half {
                width: 92; height: parent.height
                onPicked: { menu.done(); menu.powerActions[menu.powerChoice][1](); }
                Text { anchors.centerIn: parent; text: menu.powerActions?.[menu.powerChoice][0] ?? ""; color: "white"; font.pixelSize: 12; style: Text.Raised; styleColor: Qt.rgba(0, .05, .12, .6) }
            }
            Half {
                x: 91; leftEnd: false; width: 27; height: parent.height
                onPicked: menu.powerMenu(this)
                Text { anchors.centerIn: parent; text: "▸"; color: "white"; font.pixelSize: 13; style: Text.Raised; styleColor: Qt.rgba(0, .05, .12, .6) }
            }
        }
    }
}
