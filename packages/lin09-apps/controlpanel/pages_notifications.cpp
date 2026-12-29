// SPDX-License-Identifier: GPL-2.0-or-later
// Notifications: which programs may show messages near the clock. Plasma keeps this in "plasmanotifyrc".
#include "pages.h"
#include "choices.h"
#include <KApplicationTrader>
#include <KConfigGroup>
#include <KSharedConfig>
#include <QCheckBox>
#include <QCollator>
#include <QDir>
#include <QSpinBox>
#include <QStandardPaths>

using namespace Lin09;

namespace
{
/// Programs that show messages, and parts of the system that do
struct Sender : Choices::Row {
    bool part = false; ///< of the system: it has no program of its own

    KConfigGroup group() const { return KSharedConfig::openConfig("plasmanotifyrc")->group(part ? "Services" : "Applications").group(key); }
    int now() const
    {
        const auto g = group();
        return g.readEntry("ShowPopups", true) ? 0 : g.readEntry("ShowInHistory", true) ? 1 : 2;
    }
    void set(int to) const
    {
        auto g = group();
        g.writeEntry("ShowPopups", to == 0, KConfig::Notify);
        g.writeEntry("ShowInHistory", to < 2, KConfig::Notify);
    }

    static QList<Sender> all()
    {
        QHash<QString, Sender> l;
        const auto add = [&l](const KService::Ptr &s) {
            if (s && !s->noDisplay())
                l[s->desktopEntryName()] = {{s->desktopEntryName(), s->name(), s->comment(), s->icon()}, false};
        };
        // parts of the desktop, with the names that they have in the Control Panel
        static const QList<Choices::Row> parts{
            {"bluedevil", "Bluetooth", "Devices that want to connect or send a file", "lin09-bluetooth"}, {"ksecretd", "Credential Manager", "Programs that want to read saved passwords", "kwalletmanager"},
            {"plasma_workspace", "Desktop", "The desktop and the taskbar", "user-desktop"}, {"org.kde.kded.smart", "Drive Health", "A drive that may fail soon", "drive-harddisk"}, {"kaccess", "Ease of Access", "Sticky Keys and lock keys", "lin09-cat-access"},
            {"freespacenotifier", "Low Disk Space", "A drive that is almost full", "drive-harddisk"}, {"oom_notifier", "Memory", "Programs that were ended because the memory was full", "lin09-chip"}, {"networkmanagement", "Network", "Connections that begin or end", "lin09-network"},
            {"powerdevil", "Power", "Battery and sleep", "lin09-power"}, {"printmanager", "Printers", "New printers and finished documents", "printer"}, {"devicenotifications", "Safely Remove Hardware", "Devices that are plugged in or taken out", "drive-removable-media"},
            {"kded_bolt", "Thunderbolt", "Devices that want to connect", "lin09-chip"},
        };
        // for people who write programs, or without a message that anybody could miss
        static const QStringList inner{"donationmessage", "gdrive", "ksmserver", "kwin", "kwrited", "libnotificationmanager", "org.kde.kded.inotify", "polkit-kde-authentication-agent-1", "plasma_applet_timer", "xdg-desktop-portal-kde"};
        for (const auto &dir : QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, "knotifications6", QStandardPaths::LocateDirectory))
            for (const auto &f : QDir(dir).entryInfoList({"*.notifyrc"}, QDir::Files)) {
                const auto id = f.completeBaseName();
                if (inner.contains(id) || l.contains(id))
                    continue;
                const auto g = KSharedConfig::openConfig(f.filePath(), KConfig::SimpleConfig)->group("Global");
                const auto entry = g.readEntry("DesktopEntry");
                const auto part = std::find_if(parts.begin(), parts.end(), [&id](const Choices::Row &p) { return p.key == id; });
                if (const auto service = entry.isEmpty() ? KService::Ptr() : KService::serviceByDesktopName(entry); service && !service->noDisplay())
                    add(service);
                else if (part != parts.end())
                    l[id] = {*part, true};
                else if (!g.readEntry("Name").isEmpty())
                    l[id] = {{id, g.readEntry("Name"), g.readEntry("Comment"), g.readEntry("IconName")}, true};
            }
        for (const auto &s : KApplicationTrader::query([](const KService::Ptr &s) { return s->property<bool>("X-GNOME-UsesNotifications"); }))
            add(s);
        for (const auto &seen : KSharedConfig::openConfig("plasmanotifyrc")->group("Applications").groupList())
            add(KService::serviceByDesktopName(seen));
        auto list = l.values();
        QCollator c;
        c.setCaseSensitivity(Qt::CaseInsensitive);
        std::sort(list.begin(), list.end(), [&c](const Sender &a, const Sender &b) { return a.part != b.part ? b.part : c.compare(a.name, b.name) < 0; });
        return list;
    }
};
}

PageView *notificationsPage(Panel *panel, const QString &)
{
    auto *s = new Sheet(panel, "Choose which programs show messages near the clock", "Messages that you hide are lost unless the program is set to \"Only keep in the list\". The list opens with a click on the flag beside the clock.");
    s->tabs = false;
    s->left = {{"Taskbar and Start Menu", "taskbar"}, {"Notification Area Icons", "trayicons"}, {"Change system sounds", "sound/2"}};
    const auto rc = KSharedConfig::openConfig("plasmanotifyrc");
    rc->reparseConfiguration();
    const auto quiet = rc->group("DoNotDisturb"), usual = rc->group("Notifications");

    s->section("Do not disturb");
    const auto until = quiet.readEntry("Until", QDateTime());
    auto *off = new QCheckBox("Show no messages until I turn them on again");
    off->setChecked(until > QDateTime::currentDateTime());
    auto *full = new QCheckBox("Show no messages while a program fills the whole screen");
    full->setChecked(quiet.readEntry("WhenFullscreen", true));
    auto *mirrored = new QCheckBox("Show no messages while the screen is shown to others (projector, shared screen)");
    mirrored->setChecked(quiet.readEntry("WhenScreensMirrored", true));
    auto *important = new QCheckBox("Show important messages anyway");
    important->setChecked(usual.readEntry("CriticalInDndMode", true));
    for (auto *c : {off, full, mirrored, important})
        s->add(c, 8);

    s->section("Messages");
    auto *w = new QWidget;
    auto *h = new QHBoxLayout(w);
    h->setContentsMargins(0, 0, 0, 0);
    auto *time = new QSpinBox;
    time->setRange(2, 60);
    time->setSuffix(" seconds");
    time->setValue(usual.readEntry("PopupTimeout", 5000) / 1000);
    auto *l = label("How long messages stay open:", 1, {}, false);
    l->setBuddy(time);
    h->addWidget(l), h->addWidget(time), h->addStretch(1);
    s->add(w, 8);
    auto *badges = new QCheckBox("Show the number of unread messages on the buttons of the taskbar");
    badges->setChecked(rc->group("Badges").readEntry("InTaskManager", true));
    s->add(badges, 8);
    s->gap(8);

    const auto senders = Sender::all();
    auto *list = new Choices("Programs", "Behaviors");
    for (const auto &x : senders)
        list->addRow(x, {"Show messages", "Only keep in the list", "Hide messages"}, x.now());
    s->add(list);
    s->gap(6);
    s->action("Restore default behaviors", [list] {
        for (const auto &row : list->rows())
            row.second->setCurrentIndex(0);
    });
    s->stretch();

    auto *foot = static_cast<QHBoxLayout *>(s->foot()->layout());
    foot->addStretch(1);
    auto *ok = new QPushButton("OK"), *cancel = new QPushButton("Cancel");
    for (auto *b : {ok, cancel})
        b->setMinimumWidth(84), foot->addWidget(b);
    const auto back = [panel] { panel->go("taskbar"); };
    QObject::connect(cancel, &QPushButton::clicked, s, back);
    QObject::connect(ok, &QPushButton::clicked, s, [=] {
        auto d = rc->group("DoNotDisturb"), n = rc->group("Notifications"), b = rc->group("Badges");
        if (off->isChecked() != (until > QDateTime::currentDateTime()))
            off->isChecked() ? d.writeEntry("Until", QDateTime::currentDateTime().addYears(1), KConfig::Notify) : d.deleteEntry("Until", KConfig::Notify);
        d.writeEntry("WhenFullscreen", full->isChecked(), KConfig::Notify);
        d.writeEntry("WhenScreensMirrored", mirrored->isChecked(), KConfig::Notify), d.writeEntry("WhenScreenSharing", mirrored->isChecked(), KConfig::Notify);
        n.writeEntry("CriticalInDndMode", important->isChecked(), KConfig::Notify), n.writeEntry("PopupTimeout", time->value() * 1000, KConfig::Notify);
        b.writeEntry("InTaskManager", badges->isChecked(), KConfig::Notify);
        for (int i = 0; i < senders.size(); ++i)
            if (const int to = list->rows()[i].second->currentIndex(); to != senders[i].now())
                senders[i].set(to);
        rc->syncNow();
        back();
    });
    return s;
}
