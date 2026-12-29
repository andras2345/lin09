// SPDX-License-Identifier: GPL-2.0-or-later
// "System Configuration": what starts together with the desktop, how signing in and out works, and a list of tools
#include "sheets.h"
#include "../openwith/window.h"
#include "system.h"
#include <KDesktopFile>
#include <KService>
#include <QCheckBox>
#include <QDir>
#include <QFileDialog>
#include <QHeaderView>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTreeWidget>

using namespace Lin09;

namespace
{
QString ownFolder() { return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/autostart"; }

/// A file in one of the folders "autostart". The user's folder wins over those of the system; "Hidden" in it switches a file of the system off.
struct Starter {
    QString id, name, icon, command, from; ///< from: where the system has it; empty for one of the user
    bool on = true;
    QString own() const { return ownFolder() + '/' + id; }

    static QList<Starter> all()
    {
        // these have no name for the user, but switching them off is a choice that somebody can want
        static const QStringList wanted{"org.lin09.welcome.desktop", "org.lin09.stickynotes.desktop", "org.kde.kdeconnect.daemon.desktop"};
        static const QStringList machines{"vboxclient.desktop", "vmware-user.desktop", "spice-vdagent.desktop"}; // they end by themselves on a real computer
        QMap<QString, Starter> l;
        auto dirs = QStandardPaths::standardLocations(QStandardPaths::GenericConfigLocation);
        dirs.removeAll(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation));
        std::reverse(dirs.begin(), dirs.end());
        const auto desktop = qEnvironmentVariable("XDG_CURRENT_DESKTOP", "KDE").split(':');
        const auto fits = [&desktop](const KConfigGroup &g) {
            const auto any = [&desktop](const QStringList &names) { return std::any_of(names.begin(), names.end(), [&](const QString &n) { return desktop.contains(n); }); };
            const auto only = g.readXdgListEntry("OnlyShowIn");
            return (only.isEmpty() || any(only)) && !any(g.readXdgListEntry("NotShowIn"));
        };
        for (const auto &d : std::as_const(dirs))
            for (const auto &f : QDir(d + "/autostart").entryInfoList({"*.desktop"}, QDir::Files)) {
                const KDesktopFile file(f.filePath());
                const auto g = file.desktopGroup();
                if (!machines.contains(f.fileName()) && (!g.readEntry("NoDisplay", false) || wanted.contains(f.fileName())) && !g.readEntry("Hidden", false) && fits(g) && file.tryExec())
                    l[f.fileName()] = {f.fileName(), file.readName(), file.readIcon(), g.readEntry("Exec"), f.filePath()};
            }
        for (const auto &f : QDir(ownFolder()).entryInfoList({"*.desktop"}, QDir::Files)) {
            const KDesktopFile file(f.filePath());
            const auto g = file.desktopGroup();
            const bool on = !g.readEntry("Hidden", false);
            if (l.contains(f.fileName()))
                l[f.fileName()].on = on;
            else if (!g.readEntry("Exec").isEmpty() && !g.readEntry("NoDisplay", false))
                l[f.fileName()] = {f.fileName(), file.readName(), file.readIcon(), g.readEntry("Exec"), {}, on};
        }
        auto all = l.values();
        std::sort(all.begin(), all.end(), [](const Starter &a, const Starter &b) { return QString::localeAwareCompare(a.name, b.name) < 0; });
        return all;
    }
    void turn(bool to) const
    {
        QDir().mkpath(ownFolder());
        if (!from.isEmpty() && to)
            QFile::remove(own()); // the file of the system counts again
        else {
            if (!from.isEmpty() && !QFile::exists(own()))
                QFile::copy(from, own()), QFile::setPermissions(own(), QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);
            KDesktopFile f(own());
            auto g = f.desktopGroup();
            to ? g.deleteEntry("Hidden") : g.writeEntry("Hidden", true);
            f.sync();
        }
    }
};

void startupPage(PropertySheet *d)
{
    auto *v = d->page("Startup");
    v->addWidget(label("These programs start when you sign in. Clear the box of a program that you do not need: Lin09 is then ready sooner."));
    v->addSpacing(4);
    auto *t = new QTreeWidget;
    t->setRootIsDecorated(false);
    t->setHeaderLabels({"Startup Item", "Command", "Location"});
    t->header()->setStretchLastSection(true);
    t->header()->resizeSection(0, 210), t->header()->resizeSection(1, 190);
    t->setMinimumSize(520, 250);
    v->addWidget(t, 1);
    const auto add = [t](const Starter &s) {
        auto *i = new QTreeWidgetItem(t, {s.name, s.command, s.from.isEmpty() ? QStringLiteral("Your startup folder") : QStringLiteral("All users")});
        i->setIcon(0, icon(s.icon, "application-x-executable"));
        i->setCheckState(0, s.on ? Qt::Checked : Qt::Unchecked);
        i->setToolTip(1, s.command);
        i->setData(0, Qt::UserRole, s.id);
        i->setData(0, Qt::UserRole + 1, s.from.isEmpty());
        return i;
    };
    const auto load = [t, add, d] {
        d->quietly([&] {
            t->clear();
            for (const auto &s : Starter::all())
                add(s);
        });
    };
    load();
    const auto all = [t](bool on) {
        for (int i = 0; i < t->topLevelItemCount(); ++i)
            t->topLevelItem(i)->setCheckState(0, on ? Qt::Checked : Qt::Unchecked);
    };
    auto *remove = PropertySheet::button("&Remove", [t, d] {
        auto *i = t->currentItem();
        const auto file = ownFolder() + '/' + i->data(0, Qt::UserRole).toString();
        if (ask(d, d->windowTitle(), "Do you want to remove " + i->text(0) + " from this list?", "The program itself stays on your computer.", {"Remove", "Cancel"}) == 0 && QFile::remove(file))
            delete i;
    });
    remove->setEnabled(false);
    QObject::connect(t, &QTreeWidget::currentItemChanged, remove, [remove](QTreeWidgetItem *i) { remove->setEnabled(i && i->data(0, Qt::UserRole + 1).toBool()); });
    QObject::connect(t, &QTreeWidget::itemChanged, d, [d, t] { d->setChanged(t); });
    PropertySheet::row(v, {PropertySheet::button("&Add...", [d, t, add] {
        const auto s = OpenWith::choose({}, {}, d);
        if (!s)
            return;
        QDir().mkpath(ownFolder());
        const auto id = s->desktopEntryName().isEmpty() ? QString(s->name()).replace(QRegularExpression("[^A-Za-z0-9._-]"), "-") + ".desktop" : s->desktopEntryName() + ".desktop";
        const auto file = ownFolder() + '/' + id;
        QFile::remove(file);
        if (s->entryPath().isEmpty() || !QFile::copy(s->entryPath().startsWith('/') ? s->entryPath() : QStandardPaths::locate(QStandardPaths::ApplicationsLocation, s->entryPath()), file)) {
            KDesktopFile f(file);
            auto g = f.desktopGroup();
            g.writeEntry("Type", "Application"), g.writeEntry("Name", s->name()), g.writeEntry("Exec", s->exec()), g.writeEntry("Icon", s->icon());
            f.sync();
        }
        QFile::setPermissions(file, QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);
        for (const auto &x : Starter::all())
            if (x.id == id)
                d->quietly([&] { t->setCurrentItem(add(x)); });
    }), remove, nullptr, PropertySheet::button("&Enable all", [all] { all(true); }), PropertySheet::button("&Disable all", [all] { all(false); })});
    d->whenSaved([t, load] {
        const auto now = Starter::all();
        for (int i = 0; i < t->topLevelItemCount(); ++i)
            for (const auto &s : now)
                if (s.id == t->topLevelItem(i)->data(0, Qt::UserRole).toString() && s.on != (t->topLevelItem(i)->checkState(0) == Qt::Checked))
                    s.turn(!s.on);
        return true;
    });
}

void signingPage(PropertySheet *d)
{
    auto *v = d->page("Signing In");
    const Settings k("ksmserverrc", "General");
    auto *b = PropertySheet::box(v, "When you sign in");
    const auto mode = k.get<QString>("loginMode", "restorePreviousLogout");
    auto *empty = PropertySheet::radio(b, "Start with an &empty desktop", mode == "emptySession");
    auto *again = PropertySheet::radio(b, "Open the &programs again that were open when you signed out", mode != "emptySession");
    b->addWidget(label("Except these programs:"));
    auto *except = new QLineEdit(k.get<QString>("excludeApps", {}));
    except->setPlaceholderText("Names with commas between them, for example: firefox, lin09-notepad");
    b->addWidget(except);
    except->setEnabled(again->isChecked());
    QObject::connect(again, &QRadioButton::toggled, except, &QWidget::setEnabled);
    b = PropertySheet::box(v, "When you sign out");
    auto *sure = PropertySheet::check(b, "&Ask before Lin09 signs out, restarts or shuts down", k.get("confirmLogout", true));
    b->addWidget(label("Without this, \"Shut down\" in the Start menu works at once. Programs with unsaved work ask in any case."));
    b = PropertySheet::box(v, "When the computer starts");
    b->addWidget(label("The list of operating systems and how long it is shown are in \"Startup and Recovery\"."));
    PropertySheet::row(b, {PropertySheet::button("&Startup and Recovery...", [] { run("lin09-properties", {"system", "2"}); }), nullptr});
    v->addStretch(1);
    d->whenSaved([=] {
        Settings k("ksmserverrc", "General");
        k.set("loginMode", QString(empty->isChecked() ? "emptySession" : "restorePreviousLogout"));
        k.set("excludeApps", except->text().trimmed());
        k.set("confirmLogout", sure->isChecked());
        return true;
    });
}

void toolsPage(PropertySheet *d)
{
    auto *v = d->page("Tools");
    auto *t = new QTreeWidget;
    t->setRootIsDecorated(false);
    t->setHeaderLabels({"Tool Name", "Description"});
    t->header()->resizeSection(0, 190);
    t->setMinimumHeight(260);
    static const QList<QStringList> tools{
        {"About Lin09", "Display the version of Lin09.", "lin09-help --about"},
        {"Change UAC Settings", "Change User Account Control settings.", "lin09-controlpanel users/10"},
        {"Action Center", "Open the Action Center.", "lin09-controlpanel actioncenter"},
        {"Troubleshooting", "Troubleshoot problems with your computer.", "lin09-controlpanel troubleshooting"},
        {"System Information", "View hardware and software of this computer.", "lin09-systeminfo"},
        {"Event Viewer", "View messages of programs and of the system.", "lin09-events"},
        {"Programs", "Start, add or remove programs and Lin09 features.", "lin09-controlpanel programs"},
        {"System Properties", "Name, hardware, advanced settings and remote access.", "lin09-properties system"},
        {"Internet Options", "Proxy server and programs for the Internet.", "lin09-properties internet"},
        {"Device Manager", "View the devices of this computer and their drivers.", "lin09-controlpanel devicemanager"},
        {"Disk Management", "Create and format partitions.", "lin09-disks"},
        {"Services", "Start, stop and switch off services.", "lin09-taskmanager --services"},
        {"Resource Monitor", "See what uses the processor, memory, drives and network.", "lin09-resourcemonitor"},
        {"Task Manager", "End programs that do not react.", "lin09-taskmanager"},
        {"Command Prompt", "Open a Command Prompt window.", "lin09-commandprompt"},
    };
    auto *line = new QLineEdit;
    line->setReadOnly(true);
    auto *go = PropertySheet::button("&Launch", {});
    go->setEnabled(false);
    for (const auto &x : tools)
        if (!QStandardPaths::findExecutable(x[2].section(' ', 0, 0)).isEmpty())
            (new QTreeWidgetItem(t, {x[0], x[1]}))->setData(0, Qt::UserRole, x[2]);
    v->addWidget(t, 1);
    v->addWidget(PropertySheet::caption("Selected c&ommand:", line));
    v->addWidget(line);
    PropertySheet::row(v, {nullptr, go});
    const auto start = [t] {
        auto a = t->currentItem()->data(0, Qt::UserRole).toString().split(' ');
        const auto p = a.takeFirst();
        run(p, a);
    };
    QObject::connect(t, &QTreeWidget::currentItemChanged, line, [line, go](QTreeWidgetItem *i) {
        line->setText(i ? i->data(0, Qt::UserRole).toString() : QString());
        go->setEnabled(i);
    });
    QObject::connect(go, &QPushButton::clicked, t, start);
    QObject::connect(t, &QTreeWidget::itemActivated, t, start);
    line->setProperty("quiet", true);
}
}

QDialog *systemConfiguration()
{
    auto *d = new PropertySheet(nullptr, "System Configuration", icon("lin09-tools"));
    startupPage(d);
    signingPage(d);
    toolsPage(d);
    return d;
}
