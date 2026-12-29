// SPDX-License-Identifier: GPL-2.0-or-later
// The options of Feed Headlines
import QtQuick
import QtQuick.Controls as Q
import "feeds.js" as Feeds

Column {
    id: page
    property string cfg_feed
    property bool cfg_own
    property int cfg_count
    spacing: 4
    function saveConfig() {
        if (!cfg_own) return;
        const t = address.text.trim();
        cfg_feed = t === "" || /^https?:\/\//.test(t) ? t : "https://" + t;
    }

    Q.Label { text: "Display this feed:" }
    Q.ComboBox {
        id: feed
        width: parent.width
        readonly property var urls: [""].concat(Feeds.list.map(f => f.url))
        model: ["All feeds"].concat(Feeds.list.map(f => f.name), ["Other address"])
        Component.onCompleted: currentIndex = page.cfg_own ? count - 1 : Math.max(0, urls.indexOf(page.cfg_feed))
        onActivated: { page.cfg_own = currentIndex === count - 1; if (!page.cfg_own) page.cfg_feed = urls[currentIndex]; }
    }
    Q.TextField { id: address; width: parent.width; enabled: page.cfg_own; placeholderText: "https://…"; Component.onCompleted: if (page.cfg_own) text = page.cfg_feed }
    Item { width: 1; height: 4 }
    Q.Label { text: "Number of recent headlines to show:" }
    Q.ComboBox {
        width: parent.width
        readonly property var numbers: [20, 40, 100]
        model: ["20 headlines", "40 headlines", "100 headlines"]
        Component.onCompleted: currentIndex = Math.max(0, numbers.indexOf(page.cfg_count))
        onActivated: page.cfg_count = numbers[currentIndex]
    }
    Item { width: 1; height: 4 }
    Q.Label { width: parent.width; wrapMode: Text.Wrap; font.pixelSize: 11; opacity: .75; text: "The address of a feed ends often in “rss” or “xml”. News pages have a link to it." }
}
