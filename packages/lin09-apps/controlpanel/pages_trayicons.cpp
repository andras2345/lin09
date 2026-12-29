// SPDX-License-Identifier: GPL-2.0-or-later
// Notification Area Icons: which signs are beside the clock, and which signs of the system are there at all.
// The settings are those of the widget org.lin09.tray; its file contents/config/main.xml explains them.
#include "pages.h"
#include "choices.h"
#include "look.h"
#include <KApplicationTrader>
#include <QCheckBox>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPushButton>

using namespace Lin09;

namespace
{
using TrayIcon = Choices::Row;
const QList<TrayIcon> systemSigns{
    {"clock", "Clock", "Time and date", "lin09-datetime"},
    {"lin09.volume", "Volume", "Speakers and headphones", "lin09-speakers"},
    {"lin09.network", "Network", "Networks and Internet access", "lin09-network"},
    {"lin09.power", "Power", "Battery and power plan", "lin09-battery-plugged"},
    {"lin09.actioncenter", "Action Center", "Messages and tasks", "lin09-actioncenter"},
    {"lin09.language", "Input Indicator", "Language of the keyboard", "input-keyboard"},
    {"lin09.bluetooth", "Bluetooth Devices", "Headphones, mice and phones", "lin09-bluetooth"},
    {"lin09.devices", "Safely Remove Hardware", "Drives that can be taken out", "drive-removable-media"},
    {"lin09.printer", "Printer", "Documents that are being printed", "printer"},
};
const QStringList shownAtFirst{"lin09.actioncenter", "lin09.power", "lin09.network", "lin09.volume", "lin09.language"};

const char widget[] = "function widget(t) { for (const p of panels()) for (const w of p.widgets()) if (w.type == t) { w.currentConfigGroup = ['General']; return w; } return null; }";

/// What the notification area has been told
struct Settings {
    QStringList shown, hidden, off, seen;
    bool all = false;

    Settings()
    {
        const auto now = QJsonDocument::fromJson(desktopScript(QString(widget) + QString(R"(
            const t = widget('org.lin09.tray'), c = widget('org.lin09.clock'), read = (key, other) => String(t ? t.readConfig(key, other) : other);
            print(JSON.stringify({shown: read('shownItems', '%1'), hidden: read('hiddenItems', ''), off: read('off', ''), seen: read('seen', ''), all: read('showAllItems', false),
                clock: String(c ? c.readConfig('off', false) : false)})))").arg(shownAtFirst.join(','))).toUtf8()).object();
        const auto list = [now](const char *key) { return now[key].toString().split(',', Qt::SkipEmptyParts); };
        shown = list("shown"), hidden = list("hidden"), off = list("off"), seen = list("seen");
        all = now["all"].toString() == "true";
        if (now["clock"].toString() == "true")
            off << "clock";
    }
    void save() const
    {
        const auto list = [](QStringList l) {
            for (auto &s : l)
                s = '\'' + s.replace('\\', "\\\\").replace('\'', "\\'") + '\'';
            return '[' + l.join(',') + ']';
        };
        auto signs = off;
        signs.removeAll("clock");
        desktopScript(QString(widget) + QString(R"(
            const t = widget('org.lin09.tray'), c = widget('org.lin09.clock');
            if (t) { t.writeConfig('shownItems', %1); t.writeConfig('hiddenItems', %2); t.writeConfig('off', %3); t.writeConfig('showAllItems', %4); t.reloadConfig(); }
            if (c) { c.writeConfig('off', %5); c.reloadConfig(); })").arg(list(shown), list(hidden), list(signs), all ? "true" : "false", off.contains("clock") ? "true" : "false"));
    }
};

/// OK and Cancel at the bottom; both lead back to where the user came from
void addButtons(Sheet *s, Panel *panel, std::function<void()> save)
{
    auto *foot = static_cast<QHBoxLayout *>(s->foot()->layout());
    foot->addStretch(1);
    auto *ok = new QPushButton("OK"), *cancel = new QPushButton("Cancel");
    for (auto *b : {ok, cancel})
        b->setMinimumWidth(84), foot->addWidget(b);
    const auto back = [panel] { panel->go("taskbar"); };
    QObject::connect(ok, &QPushButton::clicked, s, [save, back] { save(); back(); });
    QObject::connect(cancel, &QPushButton::clicked, s, back);
}

/// A program by the name that it gave its sign
TrayIcon program(const QString &entry)
{
    const auto part = entry.split('=');
    TrayIcon s{part[0], part.value(1), {}, part.value(2)};
    const auto found = KApplicationTrader::query([&s](const KService::Ptr &p) { return p->name() == s.name || s.key.startsWith(p->desktopEntryName() + '_'); });
    if (!found.isEmpty()) {
        s.name = found[0]->name(), s.text = found[0]->comment();
        if (s.icon.isEmpty())
            s.icon = found[0]->icon();
    }
    return s;
}
}

PageView *trayIconsPage(Panel *panel, const QString &)
{
    auto *s = new Sheet(panel, "Select which icons and notifications appear on the taskbar",
                        "If you choose to hide icons and notifications, you won't be notified about changes or updates. To view hidden icons at any time, click the arrow next to the notification area on the taskbar.");
    s->tabs = false;
    s->left = {{"Taskbar and Start Menu", "taskbar"}, {"Choose which programs show messages", "notifications"}};
    const Settings now;
    auto *list = new Choices("Icons", "Behaviors");
    const auto add = [list, now](const TrayIcon &sign) {
        list->addRow(sign, {"Show icon and notifications", "Hide icon and notifications", "Only show notifications"}, now.shown.contains(sign.key) ? 0 : now.hidden.contains(sign.key) ? 1 : 2);
    };
    for (const auto &entry : now.seen)
        add(program(entry));
    for (const auto &key : {"lin09.actioncenter", "lin09.power", "lin09.network", "lin09.volume", "lin09.bluetooth", "lin09.devices", "lin09.language", "lin09.printer"})
        for (const auto &sign : systemSigns)
            if (sign.key == QLatin1String(key) && !now.off.contains(sign.key))
                add(sign);
    s->add(list);
    s->gap(6);
    s->link("Turn system icons on or off", "trayicons/1");
    s->action("Restore default icon behaviors", [list] {
        for (const auto &[key, choice] : list->rows())
            choice->setCurrentIndex(shownAtFirst.contains(key) ? 0 : 2);
    });
    s->gap(6);
    auto *all = new QCheckBox("Always show all icons and notifications on the taskbar");
    all->setChecked(now.all);
    list->setEnabled(!now.all);
    QObject::connect(all, &QCheckBox::toggled, list, [list](bool on) { list->setEnabled(!on); });
    s->add(all);
    s->stretch();
    addButtons(s, panel, [list, all] {
        Settings to;
        for (const auto &[key, choice] : list->rows()) {
            to.shown.removeAll(key), to.hidden.removeAll(key);
            if (choice->currentIndex() < 2)
                (choice->currentIndex() ? to.hidden : to.shown) << key;
        }
        to.all = all->isChecked();
        to.save();
    });
    return s;
}

PageView *systemIconsPage(Panel *panel, const QString &)
{
    auto *s = new Sheet(panel, "Turn system icons on or off",
                        "If you choose to turn an icon off, the icon is removed. To choose whether an icon is on the taskbar or behind the arrow, use \"Customize icon behaviors\".");
    s->tabs = false;
    s->left = {{"Taskbar and Start Menu", "taskbar"}, {"Choose which programs show messages", "notifications"}};
    const Settings now;
    auto *list = new Choices("System Icons", "Behaviors");
    for (const auto &sign : systemSigns)
        list->addRow(sign, {"On", "Off"}, now.off.contains(sign.key));
    s->add(list);
    s->gap(6);
    s->link("Customize icon behaviors", "trayicons");
    s->action("Restore default icon behaviors", [list] {
        for (const auto &row : list->rows())
            row.second->setCurrentIndex(0);
    });
    s->stretch();
    addButtons(s, panel, [list] {
        Settings to;
        to.off.clear();
        for (const auto &[key, choice] : list->rows())
            if (choice->currentIndex())
                to.off << key;
        to.save();
    });
    return s;
}
