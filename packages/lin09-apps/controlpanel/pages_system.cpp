// SPDX-License-Identifier: GPL-2.0-or-later
// System, Action Center, Firewall, Administrative Tools, Troubleshooting, Power Options, User Accounts, Ease of Access, Lin09 Features
#include "firewall.h"
#include "pages.h"
#include "system.h"
#include "wine.h"
#include <KConfigGroup>
#include <KFormat>
#include <KSharedConfig>
#include <QCheckBox>
#include <QDBusConnectionInterface>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGridLayout>
#include <QInputDevice>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QPointingDevice>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QSlider>
#include <QStorageInfo>
#include <QSysInfo>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <unistd.h>

using namespace Lin09;

static QString osRelease(const QString &key)
{
    static const auto all = [] {
        QHash<QString, QString> h;
        QFile f("/etc/os-release");
        if (f.open(QIODevice::ReadOnly))
            for (const auto &l : QString::fromUtf8(f.readAll()).split('\n'))
                h[l.section('=', 0, 0)] = l.section('=', 1).remove('"');
        return h;
    }();
    return all.value(key);
}

/// -1 unknown or an old BIOS, 0 off, 1 on
static int secureBoot()
{
    const auto l = QDir("/sys/firmware/efi/efivars").entryList({"SecureBoot-*"});
    if (l.isEmpty())
        return -1;
    QFile f("/sys/firmware/efi/efivars/" + l[0]);
    const auto d = f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    return d.size() >= 5 ? d[4] != 0 : -1;
}

// ---------------------------------------------------------------- System

static const Bus hostname{"org.freedesktop.hostname1", "/org/freedesktop/hostname1"};

static QString machine()
{
    const auto vendor = firstLine("/sys/class/dmi/id/sys_vendor"), name = firstLine("/sys/class/dmi/id/product_name");
    return name.startsWith(vendor.section(' ', 0, 0)) ? name : (vendor + " " + name).trimmed();
}
static QString processor()
{
    QFile f("/proc/cpuinfo");
    if (f.open(QIODevice::ReadOnly))
        for (const auto &l : QString::fromUtf8(f.read(20000)).split('\n'))
            if (l.startsWith("model name"))
                return l.section(':', 1).trimmed();
    return QSysInfo::currentCpuArchitecture();
}
static QString graphics()
{
    QStringList l;
    for (const auto &x : plainText("lspci", {"-mm"}).split('\n'))
        if (x.contains("\"VGA compatible") || x.contains("\"3D controller") || x.contains("\"Display controller")) {
            const auto p = x.split('"');
            const auto name = p.value(5);
            const auto in = name.section('[', 1).section(']', 0, 0);
            l << (p.value(3).section(' ', 0, 0) + " " + (in.isEmpty() ? name : in));
        }
    return l.join("\n");
}

PageView *systemPage(Panel *panel, const QString &)
{
    auto *s = new Sheet(panel, "View basic information about your computer");
    s->left = {{"Device Manager", "devicemanager"}, {"Remote settings", "remote"}, {"Advanced system settings", "run:lin09-properties system 2"}};
    s->section("Lin09 edition");
    auto *row = new QHBoxLayout;
    row->setContentsMargins(12, 0, 30, 0);
    auto *words = new QVBoxLayout;
    words->addWidget(label(QString("%1 (Build %2)").arg(osRelease("PRETTY_NAME"), osRelease("LIN09_BUILD")), 1.08));
    words->addWidget(label(QString("Built from Fedora %1 and KDE Plasma. Every part is free software.").arg(osRelease("VERSION_ID"))));
    auto *licence = new Link("Get to know Lin09", nullptr, [] { help("index"); });
    licence->wrap = false;
    words->addWidget(licence, 0, Qt::AlignLeft);
    words->addStretch(1);
    row->addLayout(words, 1);
    auto *logo = new QLabel;
    logo->setPixmap(icon("lin09-logo-icon", "start-here").pixmap(QSize(96, 96), panel->devicePixelRatio()));
    row->addWidget(logo);
    s->add(row);
    s->section("System");
    if (!machine().isEmpty())
        s->fact("Model:", machine());
    s->fact("Processor:", processor() + QString(" (%1 threads)").arg(sysconf(_SC_NPROCESSORS_ONLN)));
    qint64 kb = 0;
    QFile mem("/proc/meminfo");
    if (mem.open(QIODevice::ReadOnly))
        kb = QString::fromUtf8(mem.readLine()).section(':', 1).trimmed().section(' ', 0, 0).toLongLong();
    s->fact("Installed memory (RAM):", QString::number(std::ceil(kb / 1048576. * 2) / 2, 'f', 2) + " GB (" + sizeText(kb * 1024) + " usable)");
    if (const auto g = graphics(); !g.isEmpty())
        s->fact("Graphics:", g);
    s->fact("System type:", QSysInfo::WordSize == 64 ? "64-bit Operating System" : "32-bit Operating System");
    QStringList touch;
    int points = 0;
    for (const auto *d : QInputDevice::devices()) {
        if (d->type() == QInputDevice::DeviceType::Stylus && !touch.contains("Pen"))
            touch.prepend("Pen");
        if (d->type() == QInputDevice::DeviceType::TouchScreen) {
            points = qMax(points, static_cast<const QPointingDevice *>(d)->maximumPoints());
            if (!touch.contains("Touch"))
                touch << "Touch";
        }
    }
    s->fact("Pen and Touch:", touch.isEmpty() ? QStringLiteral("No Pen or Touch Input is available for this Display") : touch.join(" and ") + " Input Available" + (points > 1 ? QString(" with %1 Touch Points").arg(points) : QString()));
    s->section("Computer name");
    const auto name = QSysInfo::machineHostName();
    auto *line = new QWidget;
    auto *h = new QHBoxLayout(line);
    h->setContentsMargins(0, 0, 0, 0);
    auto *shown = label(name, 1, {}, false);
    h->addWidget(shown);
    h->addStretch(1);
    auto *change = new Link("Change settings", nullptr, [panel, shown] {
        Dialog d(panel, "Computer Name");
        d.setInstruction("Give this computer a name", icon("computer"));
        d.body()->addWidget(label("Other computers on your network see it. Use letters, digits and hyphens."));
        auto *e = new QLineEdit(shown->text());
        e->selectAll();
        d.body()->addWidget(e);
        auto *ok = d.addButton("OK", true);
        d.addButton("Cancel");
        static const QRegularExpression good("^[A-Za-z0-9]([A-Za-z0-9-]{0,61}[A-Za-z0-9])?$");
        QObject::connect(e, &QLineEdit::textChanged, ok, [ok](const QString &t) { ok->setEnabled(good.match(t).hasMatch()); });
        d.setMinimumWidth(420);
        e->setFocus();
        if (d.choose() != 0 || e->text() == shown->text())
            return;
        authorize(shown, "org.freedesktop.hostname1.set-static-hostname", [panel, shown, name = e->text()](bool yes) {
            if (!yes)
                return;
            hostname.later(shown, "org.freedesktop.hostname1", "SetStaticHostname", {name, true}, [panel, shown, name](const QDBusMessage &r) {
                if (r.type() == QDBusMessage::ErrorMessage)
                    return error(panel, "Computer Name", "The name could not be changed", r.errorMessage());
                hostname.later(shown, "org.freedesktop.hostname1", "SetPrettyHostname", {name, true}, {});
                shown->setText(name);
            });
        });
    });
    change->setIcon(icon("lin09-shield", "security-high"));
    change->wrap = false;
    h->addWidget(change);
    s->factRow("Computer name:", line);
    s->section("Versions");
    s->fact("Kernel:", QSysInfo::kernelVersion());
    s->fact("KDE Plasma:", Bus{"org.kde.plasmashell", "/MainApplication", true}.get("org.qtproject.Qt.QCoreApplication", "applicationVersion").toString());
    s->fact("Qt:", qVersion());
    if (const auto b = firstLine("/sys/class/dmi/id/bios_version"); !b.isEmpty())
        s->fact("Firmware:", b + " (" + firstLine("/sys/class/dmi/id/bios_date") + ")");
    s->section("Lin09 activation");
    s->fact("Status:", "Lin09 is free. There is nothing to activate.");
    s->stretch();
    return s;
}

// ---------------------------------------------------------------- Action Center

/// One message with a colored bar at the left
class Notice : public QWidget
{
public:
    Notice(int level, const QString &title, const QString &text, const QString &button, std::function<void()> f) : m_level(level)
    {
        auto *g = new QGridLayout(this);
        g->setContentsMargins(20, 9, 12, 10);
        g->setHorizontalSpacing(14);
        auto *t = label(title);
        QFont b = t->font();
        b.setBold(true);
        t->setFont(b);
        g->addWidget(t, 0, 0);
        g->addWidget(label(text), 1, 0);
        g->setColumnStretch(0, 1);
        if (!button.isEmpty()) {
            auto *x = new QPushButton(button);
            x->setMinimumWidth(130);
            QObject::connect(x, &QPushButton::clicked, this, f);
            g->addWidget(x, 0, 1, 2, 1, Qt::AlignVCenter);
        }
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const bool dark = isDark(this);
        p.setPen(dark ? QColor(255, 255, 255, 45) : QColor(0xc9d3df));
        p.setBrush(dark ? QColor(255, 255, 255, 12) : QColor(0xfbfcfe));
        p.drawRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5));
        QLinearGradient l(0, 0, 9, 0);
        const QColor c = m_level > 1 ? QColor(0xd2322d) : QColor(0xf2c12e);
        l.setColorAt(0, c.lighter(118)), l.setColorAt(1, c);
        p.fillRect(QRect(1, 1, 8, height() - 2), l);
    }

private:
    int m_level;
};


PageView *actionCenterPage(Panel *panel, const QString &)
{
    auto *s = new Sheet(panel, "Review recent messages and resolve problems", "Messages appear here when something needs your attention.");
    int found = 0;
    const auto notice = [&](int level, const QString &title, const QString &text, const QString &button, std::function<void()> f) {
        s->add(new Notice(level, title, text, button, std::move(f)));
        ++found;
    };
    const auto updates = KSharedConfig::openConfig("lin09-updaterc")->group("State");
    const int pending = updates.readEntry("Important", 0) + updates.readEntry("Optional", 0);
    const auto checked = updates.readEntry("Checked", QDateTime());
    if (!firewallOn())
        notice(2, "Firewall (Important)", "The firewall is turned off.", "Turn on now", [s, panel] { turnOnFirewall(s, [panel] { panel->go("actioncenter", false); }); });
    // security updates that could not be downloaded
    const auto left = updates.config()->group("Left");
    const auto hidden = updates.readEntry("Hidden", QStringList());
    const auto all = left.keyList();
    const int missing = std::count_if(all.cbegin(), all.cend(), [&](const QString &key) { return !hidden.contains(key) && left.readEntry(key, QStringList()).value(2) == "security"; });
    if (missing)
        notice(2, "Lin09 Update (Important)", QString("%1 security update%2 could not be downloaded.").arg(missing).arg(missing == 1 ? "" : "s"), "See what is missing...", [panel] { panel->go("update?important"); });
    if (pending)
        notice(1, "Lin09 Update", QString("%1 update%2 can be installed.").arg(pending).arg(pending == 1 ? "" : "s"), "Install updates...", [panel] { panel->go("update"); });
    else if (!checked.isValid() || checked.daysTo(QDateTime::currentDateTime()) > 14)
        notice(1, "Lin09 Update", "Lin09 has not looked for updates for a while.", "Check for updates", [panel] { panel->go("update?check"); });
    QStringList seen;
    for (const auto &v : QStorageInfo::mountedVolumes()) {
        if (v.isReadOnly() || seen.contains(v.device()) || !v.device().startsWith("/dev/") || v.rootPath().startsWith("/boot") || v.bytesTotal() < (1ll << 30))
            continue;
        seen << v.device();
        if (v.bytesAvailable() < qMin(v.bytesTotal() / 12, 12ll << 30))
            notice(v.bytesAvailable() < (2ll << 30) ? 2 : 1, "Low disk space", QString("Only %1 of %2 are free on %3.").arg(sizeText(v.bytesAvailable()), sizeText(v.bytesTotal()), v.rootPath()), "Free up disk space", [v] { run("lin09-cleanup", {v.rootPath()}); });
    }
    const Managed disks = Bus{"org.freedesktop.UDisks2", "/"}.managed("/org/freedesktop/UDisks2");
    bool health = false;
    for (const auto &o : disks) {
        const auto name = o.value("org.freedesktop.UDisks2.Drive").value("Model").toString();
        const bool ata = o.contains("org.freedesktop.UDisks2.Drive.Ata"), nvme = o.contains("org.freedesktop.UDisks2.NVMe.Controller");
        health |= ata || nvme;
        if ((ata && o["org.freedesktop.UDisks2.Drive.Ata"]["SmartFailing"].toBool()) || (nvme && !o["org.freedesktop.UDisks2.NVMe.Controller"]["SmartCriticalWarning"].toStringList().isEmpty()))
            notice(2, "Drive health (Important)", name + " reports that it may fail soon. Copy your files to another drive.", "See details", [panel] { panel->go("run:lin09-systeminfo storage"); });
    }
    if (!found) {
        auto *ok = new QHBoxLayout;
        auto *pic = new QLabel;
        pic->setPixmap(icon("dialog-ok", "security-high").pixmap(QSize(32, 32), panel->devicePixelRatio()));
        pic->setFixedWidth(40);
        ok->addWidget(pic);
        ok->addWidget(label("No current issues detected by Action Center.", 1.08), 1);
        s->add(ok);
    }
    s->section("Security");
    s->fact("Network firewall:", firewallOn() ? "On" : "Off");
    s->fact("Lin09 Update:", checked.isValid() ? "Last check: " + dateText(checked) : QStringLiteral("Not checked yet"));
    const int sb = secureBoot();
    s->fact("Secure Boot:", sb < 0 ? "Not available on this computer" : sb ? "On" : "Off");
    s->fact("Drive encryption:", plainText("lsblk", {"-rno", "TYPE"}).contains("crypt") ? "On" : "Off");
    s->fact("Screen lock:", KSharedConfig::openConfig("kscreenlockerrc")->group("Daemon").readEntry("Autolock", true) ? "On" : "Off");
    s->fact("Program permissions:", QString::number(qMax(0, int(plainText("flatpak", {"list", "--app", "--columns=application"}).split('\n', Qt::SkipEmptyParts).size()))) + " programs from Flathub run in their own space");
    s->section("Maintenance");
    s->fact("Drive health:", health ? "No problems were reported" : "This computer's drives report nothing");
    s->fact("Running since:", [] {
        const auto t = firstLine("/proc/uptime").section(' ', 0, 0).toDouble();
        return dateText(QDateTime::currentDateTime().addSecs(-qint64(t)));
    }());
    s->gap(10);
    s->text("If you don't see your problem listed, try one of these:");
    s->bigLink("Troubleshooting", "Find and fix problems", "lin09-troubleshoot", "troubleshooting");
    s->bigLink("Event Viewer", "See what programs and the system have reported", icon("org.lin09.events"), [] { run("lin09-events"); });
    s->stretch();
    return s;
}

// ---------------------------------------------------------------- Administrative Tools

PageView *toolsPage(Panel *panel, const QString &)
{
    auto *s = new Sheet(panel, "Look after your computer", "These programs show and change the inner parts of Lin09.");
    struct Tool {
        const char *program, *name, *text, *pic;
    };
    static const Tool tools[] = {
        {"lin09-taskmanager", "Task Manager", "Shows running programs and what they use, and ends them", "org.lin09.taskmanager"},
        {"lin09-resourcemonitor", "Resource Monitor", "Shows which programs use the processor, the memory, the drives and the network", "org.lin09.resourcemonitor"},
        {"lin09-events", "Event Viewer", "Shows what the system and programs have reported", "org.lin09.events"},
        {"lin09-disks", "Disk Management", "Creates, shrinks, formats and deletes volumes on your drives", "org.lin09.disks"},
        {"lin09-cleanup", "Disk Cleanup", "Deletes files that you don't need any more", "org.lin09.cleanup"},
        {"lin09-commandprompt", "Command Prompt", "Runs commands", "utilities-terminal"},
    };
    for (const auto &t : tools)
        if (!findProgram(t.program).isEmpty())
            s->bigLink(t.name, t.text, icon(t.pic, "preferences-system"), [p = t.program] { run(p); });
    s->bigLink("Services", "Starts and stops the programs that run in the background", icon("applications-system", "preferences-system"), [] { run("lin09-taskmanager", {"--services"}); });
    s->bigLink("System Configuration", "Chooses which programs start when you sign in", "lin09-tools", "startup");
    s->bigLink("System Information", "Shows details of all parts of this computer", "lin09-systeminfo", "info");
    s->bigLink("Credential Manager", "Looks after saved passwords", "kwalletmanager", "credentials");
    s->stretch();
    return s;
}

// ---------------------------------------------------------------- Windows Programs

PageView *windowsProgramsPage(Panel *panel, const QString &)
{
    const bool on = Wine::there();
    auto *s = new Sheet(panel, "Run programs that were made for Windows", on ? "Wine runs them. To open a program or an installation file for Windows, double-click it." : "Lin09 can run many Windows programs. The part of Lin09 that does this is Wine. It is turned off.");
    const auto open = [](const QString &program, const QStringList &args) {
        if (Wine::ready())
            run(program, args);
        else
            run("lin09-windowsprograms", {"--turn-on"}); // it also prepares Wine for this user
    };
    if (!on) {
        s->bigLink("Turn on Windows programs", "Downloads and installs Wine. After that, .exe and .msi files open with a double-click", "lin09-windowsprograms", "run:lin09-windowsprograms --turn-on");
        s->bigLink("Which Windows programs work?", "Help about Windows programs, games and other ways to run them", "help-contents", "run:lin09-help windowsprograms");
        s->stretch();
        return s;
    }
    const auto l = Wine::programs();
    s->section("Your Windows programs");
    if (l.isEmpty())
        s->text("No Windows program is installed yet. Programs that need no installation are not shown here.");
    for (const auto &p : l.mid(0, 8))
        s->text(p.name + (p.publisher.isEmpty() ? QString() : " (" + p.publisher + ")"));
    if (l.size() > 8)
        s->text(QStringLiteral("... and %1 more").arg(l.size() - 8));
    s->bigLink("Uninstall a Windows program", "They are in the same list as all other programs", "org.lin09.programs", "programs");
    s->section("Settings");
    s->bigLink("Open drive C:", "The folder where Windows programs are installed", icon("drive-harddisk"), [open] { open("lin09-explorer", {Wine::folder() + "/drive_c"}); });
    s->bigLink("Change how Windows programs run", "The version of Windows that they see, graphics, letters of drives, sound", icon("lin09-features"), [open] { open("wine", {"winecfg"}); });
    s->bigLink("Edit the registry", "For people who know what they are doing", icon("lin09-tools"), [open] { open("wine", {"regedit"}); });
    s->section("If something goes wrong");
    s->bigLink("Troubleshoot Windows programs", "Finds the cause and repairs it if possible", "lin09-troubleshoot", "run:lin09-troubleshoot windowsprograms");
    s->bigLink("End all Windows programs", "Helps when one of them does not react any more", icon("process-stop"), [s] {
        if (ask(s->window(), "Windows Programs", "Do you want to end all Windows programs?", "What is not saved in them is lost.", {"End all", "Cancel"}, 1) == 0)
            runLater(s, "wineserver", {"-k"});
    });
    s->bigLink("Start over with an empty drive C:", "Moves all installed Windows programs and their settings to the Recycle Bin", icon("user-trash"), [s, panel] {
        if (ask(s->window(), "Windows Programs", "Do you want to start over with an empty drive C:?", "All installed Windows programs, their settings and the files on drive C: go to the Recycle Bin. Your own folders, such as Documents, are not touched.", {"Start over", "Cancel"}, 1) != 0)
            return;
        runLater(s, "wineserver", {"-k"}, [s, panel](int, const QString &) {
            QFile::remove(Wine::folder() + "/.lin09");
            runLater(s, "gio", {"trash", Wine::folder()}, [s, panel](int code, const QString &out) {
                if (code)
                    return error(s->window(), "Windows Programs", "Drive C: could not be moved to the Recycle Bin", out);
                run("lin09-windowsprograms", {"--turn-on"});
                panel->go("windowsprograms");
            });
        });
    });
    s->stretch();
    return s;
}

// ---------------------------------------------------------------- Lin09 Features

namespace
{
struct Feature {
    QString name, text, unit;
    QStringList packages;
    QString program; ///< there when the packages are
    QString service = {}; ///< other computers use it, so the firewall lets it through
};
const QList<Feature> &features()
{
    static const QList<Feature> l{
        {"Bluetooth", "Wireless headphones, mice, phones", "bluetooth.service", {}, {}},
        {"Printing", "The print service (CUPS)", "cups.service", {}, {}},
        {"Network discovery", "Finds printers, computers and shared folders on your network", "avahi-daemon.service", {}, {}, "mdns"},
        {"File sharing (Samba)", "Lets Windows computers open folders that you share", "smb.service", {"samba"}, "smbd", "samba"},
        {"Secure Shell server", "Lets you sign in from another computer with a command line", "sshd.service", {"openssh-server"}, "sshd", "ssh"},
        {"Mobile broadband", "Modems and SIM cards", "ModemManager.service", {}, {}},
        {"Firmware updates", "Updates for the parts of the computer, from their makers", "fwupd-refresh.timer", {}, {}},
        {"Windows programs (Wine)", "Runs many programs that were made for Windows", {}, {"wine"}, "wine"},
        {"Virtual machines", "Runs other operating systems in a window", {}, {"virt-manager"}, "virt-manager"},
        {"Containers (Podman)", "For software developers", {}, {"podman"}, "podman"},
    };
    return l;
}
}

PageView *featuresPage(Panel *panel, const QString &)
{
    auto *s = new Sheet(panel, "Turn Lin09 features on or off", "To turn a feature on, select its check box. To turn a feature off, clear its check box. Some are downloaded first.");
    auto *tree = new QTreeWidget;
    tree->setColumnCount(2);
    tree->setHeaderLabels({"Feature", "What it does"});
    tree->setRootIsDecorated(false);
    tree->setMinimumHeight(290);
    const auto isThere = [](const Feature &f) {
        return f.program.isEmpty() || !findProgram(f.program).isEmpty() || QFileInfo::exists("/usr/sbin/" + f.program) || QFileInfo::exists("/usr/bin/" + f.program);
    };
    const auto isOn = [isThere](const Feature &f) {
        return isThere(f) && (f.unit.isEmpty() || Units::enabled(f.unit) || Units::state(f.unit) == "active");
    };
    for (const auto &f : features()) {
        auto *i = new QTreeWidgetItem(tree, {f.name, f.text});
        i->setCheckState(0, isOn(f) ? Qt::Checked : Qt::Unchecked);
        i->setData(0, Qt::UserRole, i->checkState(0));
    }
    tree->resizeColumnToContents(0);
    s->add(tree);
    auto *wait = new QProgressBar;
    wait->setTextVisible(false);
    wait->hide();
    const QString please = "Please wait while Lin09 makes changes to features. This might take several minutes.";
    auto *what = label(please);
    what->hide();
    s->add(what);
    s->add(wait);
    s->stretch();
    auto *foot = static_cast<QHBoxLayout *>(s->foot()->layout());
    foot->addStretch(1);
    auto *ok = new QPushButton("Apply");
    ok->setMinimumWidth(90);
    ok->setIcon(icon("lin09-shield", "security-high"));
    ok->setEnabled(false);
    foot->addWidget(ok);
    QObject::connect(tree, &QTreeWidget::itemChanged, s, [tree, ok] {
        bool any = false;
        for (int i = 0; i < tree->topLevelItemCount(); ++i)
            any |= tree->topLevelItem(i)->checkState(0) != tree->topLevelItem(i)->data(0, Qt::UserRole).value<Qt::CheckState>();
        ok->setEnabled(any);
    });
    QObject::connect(ok, &QPushButton::clicked, s, [=] {
        tree->setEnabled(false), ok->setEnabled(false), what->show(), wait->show();
        auto todo = std::make_shared<QList<int>>();
        for (int i = 0; i < tree->topLevelItemCount(); ++i)
            if (tree->topLevelItem(i)->checkState(0) != tree->topLevelItem(i)->data(0, Qt::UserRole).value<Qt::CheckState>())
                *todo << i;
        auto next = std::make_shared<std::function<void()>>();
        const std::weak_ptr<std::function<void()>> again = next;
        *next = [=] {
            const auto self = again.lock();
            if (todo->isEmpty() || !self) {
                tree->setEnabled(true), what->hide(), wait->hide();
                return;
            }
            wait->setRange(0, 0);
            what->setText(please);
            const int i = todo->takeFirst();
            auto *item = tree->topLevelItem(i);
            const auto f = features()[i];
            const bool on = item->checkState(0) == Qt::Checked;
            const auto done = [=, keep = self](const QString &e) {
                const auto real = isOn(f) ? Qt::Checked : Qt::Unchecked;
                if (!e.isEmpty() && e != cancelled)
                    error(s, "Lin09 Features", "\"" + f.name + "\" could not be changed", e);
                item->setData(0, Qt::UserRole, e.isEmpty() ? item->checkState(0) : real);
                if (!e.isEmpty())
                    item->setCheckState(0, real);
                (*keep)();
            };
            const auto unit = [=] {
                if (f.unit.isEmpty())
                    done({});
                else
                    Units::set(s, f.unit, on, [=](const QString &e) {
                        if (!e.isEmpty() || f.service.isEmpty())
                            return done(e);
                        Firewall::letThrough(s, f.service, on, done);
                    });
            };
            if (on ? isThere(f) : !f.unit.isEmpty() || !isThere(f)) // nothing to download or to remove
                return unit();
            const auto show = [=](qreal v, const QString &t) {
                wait->setRange(0, v > 0 ? 1000 : 0); // moves while nobody knows how long it takes
                wait->setValue(qRound(v * 1000));
                what->setText(please + "<br>" + f.name + ": " + t + "...");
            };
            if (on && f.program == "wine")
                return Wine::install(s, show, done);
            const auto then = [=](const QString &e) { e.isEmpty() ? unit() : done(e); };
            on ? installPackages(s, f.packages, show, then) : removePackages(s, f.packages, show, then);
        };
        (*next)();
    });
    return s;
}
