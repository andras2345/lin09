// SPDX-License-Identifier: GPL-2.0-or-later
#include "updater.h"
#include "app.h"
#include "download.h"
#include "system.h"
#include <KConfigGroup>
#include <KOSRelease>
#include <KSharedConfig>
#include <PackageKit/Daemon>
#include <PackageKit/Details>
#include <PackageKit/Offline>
#include <PackageKit/Transaction>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>

using namespace Lin09;
using PackageKit::Daemon;
using PackageKit::Offline;
using PackageKit::Transaction;

// ---------------------------------------------------------------- settings and state

static KConfigGroup stateGroup()
{
    auto c = KSharedConfig::openConfig("lin09-updaterc", KConfig::SimpleConfig);
    c->reparseConfiguration();
    return c->group("State");
}
static KConfigGroup settingsGroup() { return KSharedConfig::openConfig("lin09-updaterc", KConfig::SimpleConfig)->group("Settings"); }
/// Discover, the program of KDE for this, uses the same file
static KConfigGroup sharedGroup() { return KSharedConfig::openConfig("PlasmaDiscoverUpdates")->group("Global"); }

namespace UpdateSettings
{
Mode mode()
{
    auto g = sharedGroup();
    g.config()->reparseConfiguration();
    if (g.readEntry("RequiredNotificationInterval", 86400) < 0)
        return Never;
    if (g.readEntry("UseUnattendedUpdates", false))
        return Automatic;
    return settingsGroup().readEntry("Download", false) ? Download : Ask;
}
void setMode(Mode m)
{
    auto g = sharedGroup();
    const int now = g.readEntry("RequiredNotificationInterval", 86400);
    if (m == Never)
        g.writeEntry("RequiredNotificationInterval", -1, KConfig::Notify);
    else if (now < 0)
        g.writeEntry("RequiredNotificationInterval", 86400, KConfig::Notify);
    g.writeEntry("UseUnattendedUpdates", m == Automatic, KConfig::Notify);
    g.config()->syncNow();
    auto s = settingsGroup();
    s.writeEntry("Download", m == Download, KConfig::Notify);
    s.config()->syncNow();
}
int days() { return qMax(1, sharedGroup().readEntry("RequiredNotificationInterval", 86400) / 86400); }
void setDays(int days)
{
    auto g = sharedGroup();
    g.writeEntry("RequiredNotificationInterval", days * 86400, KConfig::Notify);
    g.config()->syncNow();
}
bool flag(const QString &name) { return settingsGroup().readEntry(name, true); }
void setFlag(const QString &name, bool on)
{
    auto g = settingsGroup();
    g.writeEntry(name, on, KConfig::Notify);
    g.config()->syncNow();
}
}

// ---------------------------------------------------------------- names

QString Update::title() const
{
    const QString v = version.isEmpty() ? QString() : " (" + version + ")";
    switch (kind) {
    case Security: return "Security Update for " + name + v;
    case Fix: return "Update for " + name + v;
    case Feature: return "New version of " + name + v;
    case Firmware: return "Firmware for " + name + v;
    case App: return name + v;
    }
    return name;
}
QString Update::group() const { return kind == App ? "Apps from Flathub" : kind == Firmware ? "Firmware of devices" : "Lin09 and Fedora"; }
bool Update::important() const
{
    switch (kind) {
    case Security:
    case Fix: return true;
    case Feature: return UpdateSettings::flag("Recommended");
    case App: return UpdateSettings::flag("Apps");
    case Firmware: return false;
    }
    return true;
}

bool Update::failed() const { return !left.isEmpty() && !left.endsWith(PackageDownload::notSelected); }

/// Packages whose own name says little
static QString knownName(const QString &source)
{
    static const QHash<QString, QString> names{
        {"kernel", "the Linux kernel"}, {"linux-firmware", "device firmware"}, {"glibc", "the C library"}, {"systemd", "the system services"}, {"mesa", "the graphics drivers"},
        {"openssl", "OpenSSL"}, {"gnutls", "GnuTLS"}, {"nss", "the network security services"}, {"ca-certificates", "the certificates of websites"}, {"NetworkManager", "network connections"},
        {"wpa_supplicant", "Wi-Fi security"}, {"bluez", "Bluetooth"}, {"cups", "printing"}, {"cups-filters", "printing filters"}, {"hplip", "HP printers"}, {"gutenprint", "printer drivers"},
        {"pipewire", "sound"}, {"wireplumber", "sound devices"}, {"alsa-lib", "the sound library"}, {"gstreamer1", "media playback"}, {"ffmpeg", "media formats"}, {"flatpak", "Flatpak apps"},
        {"selinux-policy", "the security policy"}, {"dnf5", "the package manager"}, {"PackageKit", "the update service"}, {"rpm", "the package system"}, {"grub2", "the boot loader"},
        {"shim", "Secure Boot"}, {"microcode_ctl", "Intel processors"}, {"dracut", "the start of the system"}, {"plymouth", "the start screen"}, {"polkit", "permissions"}, {"fwupd", "the firmware updater"},
        {"git", "Git"}, {"curl", "curl"}, {"tzdata", "time zones"}, {"hwdata", "the names of devices"}, {"samba", "Windows file sharing"}, {"firewalld", "the firewall"}, {"openssh", "OpenSSH"},
        {"webkitgtk", "WebKit"}, {"qt6-qtwebengine", "the web page viewer"}, {"xorg-x11-server-Xwayland", "older X11 programs"}, {"vim", "Vim"}, {"perl", "Perl"}, {"expat", "Expat"}, {"tpm2-tss", "the TPM"},
        {"openh264", "the H.264 video decoder"}, {"mozilla-openh264", "H.264 video in Firefox"}, {"dbus", "D-Bus"},
        {"lin09-aero", "Lin09's windows"}, {"lin09-shell", "Lin09's desktop"}, {"lin09-apps", "Lin09's apps"}, {"lin09-icons", "Lin09's icons and sounds"}, {"lin09-artwork", "Lin09's pictures"},
        {"lin09-desktop", "Lin09's settings"}, {"lin09-signin", "Lin09's sign-in screen"}, {"lin09-release", "Lin09"}, {"lin09-wine-gecko", "web pages in Windows programs"}, {"fedora-release", "Fedora"}, {"fedora-repos", "the update sources"},
    };
    if (names.contains(source))
        return names[source];
    static const QRegularExpression python("^python3?(\\.\\d+)?$"), java("^java-.*openjdk$");
    if (python.match(source).hasMatch())
        return "Python";
    if (java.match(source).hasMatch())
        return "Java";
    return source;
}

static bool isOwn(const QString &source) { return source.startsWith("lin09-"); }
/// The parts of NVIDIA's driver have sources of their own, but only work together
static bool isNvidia(const QString &source) { return source.contains("nvidia"); }

QString Updater::kbNumber(const QStringList &texts)
{
    static const QRegularExpression kb("\\bKB\\d{7}\\b");
    QString highest;
    for (const auto &t : texts)
        for (auto i = kb.globalMatch(t); i.hasNext();)
            highest = qMax(highest, i.next().captured());
    return highest;
}

/// Program names and pictures of packages that have an entry in the Start menu
static QHash<QString, QPair<QString, QString>> menuNames(const QString &owners, const QStringList &files)
{
    QHash<QString, QPair<QString, QString>> h;
    const auto l = owners.split('\n');
    for (int i = 0; i < files.size() && i < l.size(); ++i) {
        const KConfig c(files[i], KConfig::SimpleConfig);
        const auto g = c.group("Desktop Entry");
        if (!g.readEntry("NoDisplay", false) && !g.readEntry("Hidden", false) && !h.contains(l[i]))
            h.insert(l[i], {g.readEntry("Name"), g.readEntry("Icon")});
    }
    return h;
}

// ---------------------------------------------------------------- the search

/// The program that searches has this name on the bus. The icon in the taskbar and the Control Panel are two programs, and when
/// both search at once, PackageKit answers neither of them for a while.
static const QString searching = QStringLiteral("org.lin09.UpdateSearch");
static constexpr int patience = 20 * 60000; ///< a search waits so long for another program that changes packages

Updater *Updater::self()
{
    static auto *u = new Updater;
    return u;
}
Updater::Updater() : QObject(qApp)
{
    packagesMayAsk();
    if (auto *bus = QDBusConnection::sessionBus().interface())
        connect(bus, &QDBusConnectionInterface::serviceRegistered, this, [this](const QString &name) {
            if (name == searching && m_turn)
                std::exchange(m_turn, {})();
        });
    connect(Daemon::global()->offline(), &Offline::changed, this, [this] {
        if (Daemon::global()->offline()->updateTriggered() && (m_state == Unknown || m_state == UpToDate || m_state == Available)) {
            readLeft();
            set(Restart);
        } else if (!Daemon::global()->offline()->updateTriggered() && m_state == Restart)
            check(false);
    });
}
void Updater::set(State s)
{
    if (auto *bus = QDBusConnection::sessionBus().interface(); bus && m_state == Checking && s != Checking)
        m_turn = {}, bus->unregisterService(searching);
    m_state = s;
    Q_EMIT changed();
}
QDateTime Updater::checked() const { return stateGroup().readEntry("Checked", QDateTime()); }
QDateTime Updater::installed() const { return stateGroup().readEntry("Installed", QDateTime()); }

QList<Update *> Updater::list(bool important, bool withHidden)
{
    QList<Update *> l;
    for (auto &u : updates)
        if (u.important() == important && (withHidden || !u.hidden))
            l << &u;
    return l;
}

void Updater::fail(const QString &what, const QString &text, bool checking)
{
    error = what, errorText = plainError(text.trimmed()), failedChecking = checking;
    static const QList<int> network{Transaction::ErrorNoNetwork, Transaction::ErrorPackageDownloadFailed, Transaction::ErrorRepoNotAvailable, Transaction::ErrorNoMoreMirrorsToTry, Transaction::ErrorCannotFetchSources, Transaction::ErrorNoCache};
    if (Daemon::global()->networkState() == Daemon::NetworkOffline && (network.contains(m_code) || text.contains("cacheonly")))
        errorText = "Your computer is not connected to the Internet. Connect it and try again.";
    set(Failed);
}

void Updater::check(bool lookOnline)
{
    if (m_state == Checking || m_state == Working)
        return;
    m_found.clear(), m_packages.clear(), m_apps.clear(), m_firmware.clear();
    error.clear(), errorText.clear(), m_code = 0;
    phase = "Checking for updates...";
    percent = -1;
    m_cancelled = false;
    m_open = 3;
    note.clear();
    m_others = false;
    m_since.start();
    QTimer::singleShot(20000, this, [this, round = ++m_round] {
        if (round != m_round || m_state != Checking || m_others)
            return;
        note = "The lists of all packages are downloaded first. This can take a few minutes.";
        Q_EMIT progress();
    });
    set(Checking);
    takeTurn([this, lookOnline, begun = QDateTime::currentDateTime()] {
        if (!lookOnline || checked() > begun) // another program has just looked on the Internet
            return findPackages();
        ask([] { return Daemon::refreshCache(true); }, [this](bool ok) {
            if (!ok)
                return fail("Lin09 could not search for new updates", errorText, true);
            auto g = stateGroup();
            g.writeEntry("Checked", QDateTime::currentDateTime(), KConfig::Notify);
            g.config()->deleteGroup("Left"); // these are tried again
            g.config()->syncNow();
            findPackages();
        });
    });
    findApps();
    findFirmware(lookOnline);
}

/// Calls @p then when no other program of this user searches for updates
void Updater::takeTurn(std::function<void()> then)
{
    m_turn = std::move(then);
    auto *bus = QDBusConnection::sessionBus().interface();
    if (!bus || bus->registerService(searching, QDBusConnectionInterface::QueueService) != QDBusConnectionInterface::ServiceQueued)
        std::exchange(m_turn, {})();
}

/// The page says when this waits for another program that is changing packages
void Updater::setWaits(bool on)
{
    if (on == m_others)
        return;
    m_others = on;
    note = on ? "Another program is installing or removing programs. Lin09 Update waits until it has finished." : "";
    Q_EMIT progress();
}

/// Asks PackageKit something that changes no packages, again when other work keeps it from answering in time
void Updater::ask(std::function<Transaction *()> question, std::function<void(bool)> then, int times)
{
    startPackageKit(this, [=, this](const QString &wrong) {
        m_code = 0, errorText = wrong;
        if (!wrong.isEmpty())
            return then(false);
        auto *t = question();
        connect(t, &Transaction::errorCode, this, [this](Transaction::Error e, const QString &d) { m_code = e, errorText = d; });
        connect(t, &Transaction::finished, this, [=, this](Transaction::Exit e) {
            const bool failed = e != Transaction::ExitSuccess, others = failed && othersWork(errorText) && m_since.elapsed() < patience;
            setWaits(others);
            if (others)
                return QTimer::singleShot(5000, this, [=, this] { ask(question, then, times); });
            if (failed && times > 1 && noAnswer(errorText))
                return ask(question, then, times - 1);
            then(!failed);
        });
    });
}

void Updater::findPackages()
{
    const auto list = [this] {
        auto *t = Daemon::getUpdates();
        connect(t, &Transaction::package, this, [this](Transaction::Info info, const QString &id, const QString &summary) { m_found[id] = {id, summary, {}, int(info), 0, {}, {}}; });
        return t;
    };
    const auto sizes = [this] {
        auto *t = Daemon::getDetails(m_found.keys());
        connect(t, &Transaction::details, this, [this](const PackageKit::Details &v) {
            if (m_found.contains(v.packageId()))
                m_found[v.packageId()].size = v.value("download-size", v.value("size")).toLongLong();
        });
        return t;
    };
    const auto texts = [this] {
        auto *t = Daemon::getUpdatesDetails(m_found.keys());
        connect(t, &Transaction::updateDetail, this, [this](const QString &id, const QStringList &, const QStringList &, const QStringList &vendor, const QStringList &bugs, const QStringList &cves, Transaction::Restart, const QString &text, const QString &, Transaction::UpdateState, const QDateTime &issued, const QDateTime &) {
            if (!m_found.contains(id))
                return;
            auto &f = m_found[id];
            f.text = text.trimmed(), f.date = issued.date(), f.links = cves + vendor + bugs;
        });
        return t;
    };
    // which packages belong together
    const auto group = [this] {
        errorText.clear();
        runLater(this, "rpm", {"-qa", "--qf", "%{NAME}\\t%{SOURCERPM}\\n"}, [this](int, const QString &out) {
            QHash<QString, QString> sources;
            static const QRegularExpression tail("-[^-]+-[^-]+\\.src\\.rpm$");
            for (const auto &l : out.split('\n'))
                if (const int i = l.indexOf('\t'); i > 0)
                    sources.insert(l.left(i), l.mid(i + 1).remove(tail));
            groupPackages(sources);
        });
    };
    ask(list, [=, this](bool ok) {
        if (!ok)
            return fail("Lin09 could not search for new updates", errorText, true);
        if (m_found.isEmpty())
            return nothingNew();
        ask(sizes, [=, this](bool) { ask(texts, [=, this](bool) { readPrepared(group); }); });
    });
}

/// There are no updates, or PackageKit sees no packages at all
void Updater::nothingNew()
{
    wakePackageKit(this, {}, [this](bool again) {
        setWaits(false);
        again ? findPackages() : partDone();
    }, [this] { setWaits(true); });
}

/// What PackageKit has ready to install. (The question of its library would never end when the answer takes long.)
void Updater::readPrepared(std::function<void()> then)
{
    Bus{"org.freedesktop.PackageKit", "/org/freedesktop/PackageKit"}.later(this, "org.freedesktop.PackageKit.Offline", "GetPrepared", {}, [this, then](const QDBusMessage &m) {
        m_ready = m.type() == QDBusMessage::ReplyMessage ? m.arguments().value(0).toStringList() : QStringList();
        then();
    });
}

void Updater::groupPackages(const QHash<QString, QString> &sources)
{
    const QDir dir("/usr/share/applications");
    QStringList files;
    for (const auto &f : dir.entryList({"*.desktop"}, QDir::Files))
        files << dir.filePath(f);
    runLater(this, "rpm", QStringList{"-qf", "--qf", "%{NAME}\\n"} + files, [this, sources, files](int, const QString &owners) {
        const auto menu = menuNames(owners, files);
        // the package lin09-release carries the number of the build: "1.0-3.fc45" is build 3
        QString release;
        for (const auto &f : std::as_const(m_found))
            if (Daemon::packageName(f.id) == "lin09-release")
                release = Daemon::packageVersion(f.id).section(':', -1);
        // what was released together belongs together, and so do all parts of Lin09
        QHash<QString, QStringList> groups;
        for (const auto &f : std::as_const(m_found)) {
            const auto package = Daemon::packageName(f.id), source = sources.value(package, package);
            groups[isOwn(source) ? QStringLiteral("\nlin09") : isNvidia(source) ? QStringLiteral("\nnvidia") : f.text.isEmpty() ? "\n" + source : f.date.toString(Qt::ISODate) + f.text] << f.id;
        }
        for (const auto &ids : std::as_const(groups)) {
            Update u;
            u.ids = ids;
            std::sort(u.ids.begin(), u.ids.end());
            u.extra = std::none_of(ids.cbegin(), ids.cend(), [&](const QString &id) { return sources.contains(Daemon::packageName(id)); });
            QHash<QString, QStringList> bySource;
            QMap<QString, QString> texts; // by source
            int level = 9;
            for (const auto &id : std::as_const(u.ids)) {
                const auto &f = m_found[id];
                const auto package = Daemon::packageName(id);
                const auto source = sources.value(package, package);
                bySource[source] << id;
                if (!f.text.isEmpty()) // see scripts/update-texts.py
                    texts[source] = f.text;
                u.packages << package + " " + Daemon::packageVersion(id).section(':', -1);
                u.size += f.size;
                const int k = f.info == Transaction::InfoSecurity || f.info == Transaction::InfoCritical ? Update::Security : f.info == Transaction::InfoBugfix || f.info == Transaction::InfoImportant ? Update::Fix : Update::Feature;
                level = qMin(level, k);
                u.text = f.text, u.date = u.date.isValid() ? qMax(u.date, f.date) : f.date;
                for (const auto &l : f.links)
                    if (!u.links.contains(l))
                        u.links << l;
            }
            u.kind = Update::Kind(level);
            // the source that says best what this is: with a program, then with the most packages
            QString main;
            int best = -1;
            for (auto i = bySource.cbegin(); i != bySource.cend(); ++i) {
                bool program = false;
                for (const auto &id : i.value())
                    program |= menu.contains(Daemon::packageName(id));
                const int points = (program ? 1000 : 0) + (knownName(i.key()) != i.key() ? 500 : 0) + i.value().size();
                if (points > best || (points == best && i.key() < main))
                    best = points, main = i.key();
            }
            // of its packages the one that carries its name, or a program, or the shortest name
            const auto rank = [&](const QString &id) {
                const auto n = Daemon::packageName(id);
                return n == main ? 0 : menu.contains(n) ? 1 : 2 + int(n.size());
            };
            const auto first = *std::min_element(bySource[main].cbegin(), bySource[main].cend(), [&](const QString &a, const QString &b) { return rank(a) < rank(b); });
            const auto package = Daemon::packageName(first);
            const bool kde = bySource.size() > 3 && (bySource.contains("kwin") || bySource.contains("plasma-workspace") || bySource.contains("kf6-kio") || bySource.contains("qt6-qtbase"));
            const auto program = menu.value(package);
            u.name = kde ? QStringLiteral("the KDE desktop and its programs") : !program.first.isEmpty() && bySource[main].size() < 12 ? program.first : knownName(main);
            u.icon = kde ? QString() : program.second;
            if (!kde && bySource.size() > 1)
                u.name += bySource.size() == 2 ? " and 1 more" : QString(" and %1 more").arg(bySource.size() - 1);
            u.version = kde ? QString() : Daemon::packageVersion(first).section(':', -1).section('-', 0, 0);
            u.summary = m_found[first].summary;
            if (isOwn(main)) {
                const auto number = release.section('-', -1).section('.', 0, 0);
                const bool newBuild = number.toInt() > KOSRelease().extraValue("LIN09_BUILD").toInt();
                if (u.kind != Update::Security)
                    u.kind = newBuild ? Update::Feature : Update::Fix;
                main = "lin09-release", u.name = "Lin09", u.icon = "lin09-logo-icon";
                const auto article = kbNumber(u.links);
                u.version = newBuild ? release.section('-', 0, 0) + ", build " + number : article;
                // "More information" opens the first one
                std::stable_partition(u.links.begin(), u.links.end(), [&](const QString &l) { return !article.isEmpty() && l.contains(article); });
                u.summary = "Lin09's own programs, desktop and settings";
                // the text for the whole build comes first, then what is new in each part
                u.text = texts.take(main);
                for (auto i = texts.cbegin(); i != texts.cend(); ++i)
                    if (!i.value().isEmpty())
                        u.text += (u.text.isEmpty() ? "**" : "\n\n**") + knownName(i.key()) + "**\n\n" + i.value();
            } else if (isNvidia(main)) {
                main = "nvidia", u.name = "NVIDIA's graphics driver", u.icon = "lin09-chip";
                u.summary = "The official driver for graphics cards from NVIDIA";
            }
            u.key = "package:" + (kde ? QStringLiteral("kde") : main);
            m_packages << u;
        }
        partDone();
    });
}

void Updater::findApps()
{
    if (findProgram("flatpak").isEmpty())
        return partDone();
    runLater(this, "flatpak", {"remote-ls", "--updates", "--columns=ref,name,application,version,branch,download-size,description"}, [this, round = m_round](int code, const QString &out) {
        if (round != m_round)
            return; // the answer to an earlier search, which had failed
        Update shared;
        shared.kind = Update::App, shared.name = "Parts that apps share", shared.key = "app:shared";
        shared.summary = "Libraries that several apps from Flathub use.";
        const auto bytes = [](const QString &s) {
            static const QRegularExpression e("([\\d.,]+)\\s*(\\w*)");
            const auto m = e.match(s);
            const QString unit = m.captured(2).toUpper();
            return qint64(m.captured(1).replace(',', '.').toDouble() * (unit.startsWith('G') ? 1e9 : unit.startsWith('M') ? 1e6 : unit.startsWith('K') ? 1e3 : 1));
        };
        for (const auto &l : code == 0 ? out.split('\n', Qt::SkipEmptyParts) : QStringList()) {
            const auto p = l.split('\t');
            if (p.size() < 6)
                continue;
            const auto ref = p[0];
            if (!ref.startsWith("app/")) {
                shared.ids << ref, shared.packages << p[1] + " " + p[4], shared.size += bytes(p[5]);
                continue;
            }
            Update u;
            u.kind = Update::App, u.key = "app:" + p[2], u.name = p[1].isEmpty() ? p[2] : p[1], u.version = p[3], u.icon = p[2], u.ids = {ref}, u.packages = {ref}, u.size = bytes(p[5]), u.summary = p.value(6);
            u.links = {"https://flathub.org/apps/" + p[2]};
            m_apps << u;
        }
        if (!shared.ids.isEmpty())
            m_apps << shared;
        partDone();
    });
}

bool Updater::wantsFirmware()
{
    QFile f("/etc/lin09/firmware-updates"); // written by lin09-settings-helper. There is none before the first change.
    return !f.open(QIODevice::ReadOnly) || f.readAll().trimmed() != "no";
}
void Updater::findFirmware(bool lookOnline)
{
    if (!wantsFirmware() || findProgram("fwupdmgr").isEmpty())
        return partDone();
    const auto ask = [this, round = m_round] {
        if (round != m_round)
            return;
        runLater(this, "fwupdmgr", {"get-updates", "--json", "--no-unreported-check"}, [this, round](int, const QString &out) {
            if (round != m_round)
                return;
            const auto l = QJsonDocument::fromJson(out.mid(qMax(0, out.indexOf('{'))).toUtf8()).object()["Devices"].toArray();
            for (const auto &x : l) {
                const auto d = x.toObject(), r = d["Releases"].toArray().first().toObject();
                if (r.isEmpty())
                    continue;
                Update u;
                static const QRegularExpression tags("<[^>]*>");
                u.kind = Update::Firmware, u.key = "firmware:" + d["DeviceId"].toString(), u.name = d["Name"].toString(), u.version = r["Version"].toString(), u.ids = {d["DeviceId"].toString()};
                u.summary = r["Summary"].toString(), u.text = r["Description"].toString().replace("</p>", "\n").replace("</li>", "\n").remove(tags).trimmed(), u.size = r["Size"].toInteger();
                u.packages = {d["Name"].toString() + ": " + d["Version"].toString() + " to " + u.version};
                u.links = {r["DetailsUrl"].toString(r["Homepage"].toString())};
                u.links.removeAll(QString());
                m_firmware << u;
            }
            partDone();
        });
    };
    if (lookOnline)
        runLater(this, "fwupdmgr", {"refresh"}, [ask](int, const QString &) { ask(); });
    else
        ask();
}

void Updater::partDone()
{
    if (--m_open > 0 || m_state != Checking)
        return;
    const auto hidden = stateGroup().readEntry("Hidden", QStringList());
    updates = m_packages + m_apps + m_firmware;
    // when the installation is planned already, its updates are the chosen ones
    const bool triggered = Daemon::global()->offline()->updateTriggered();
    const bool planned = triggered && std::any_of(updates.cbegin(), updates.cend(), [this](const Update &u) { return isReady(u); });
    for (auto &u : updates)
        u.hidden = hidden.contains(u.key), u.chosen = planned && u.kind < Update::App ? isReady(u) : u.important();
    readLeft();
    std::stable_sort(updates.begin(), updates.end(), [](const Update &a, const Update &b) { return a.kind != b.kind ? a.kind < b.kind : a.name.localeAwareCompare(b.name) < 0; });
    remember();
    if (triggered && prepared())
        set(Restart);
    else
        set(count(true) + count(false) ? Available : UpToDate);
}
void Updater::remember()
{
    auto g = stateGroup();
    g.writeEntry("Important", count(true), KConfig::Notify);
    g.writeEntry("Optional", count(false), KConfig::Notify);
    g.config()->syncNow();
}
void Updater::hide(const QString &key, bool on)
{
    auto g = stateGroup();
    auto l = g.readEntry("Hidden", QStringList());
    l.removeAll(key);
    if (on)
        l << key;
    g.writeEntry("Hidden", l);
    g.config()->syncNow();
    for (auto &u : updates)
        if (u.key == key)
            u.hidden = on;
    remember();
    if (m_state == Available || m_state == UpToDate)
        set(count(true) + count(false) ? Available : UpToDate);
}

// ---------------------------------------------------------------- what was left out

QList<Update *> Updater::leftOut()
{
    QList<Update *> l;
    for (auto &u : updates)
        if (!u.hidden && !u.left.isEmpty())
            l << &u;
    return l;
}
QString Updater::leftOutTitle(const QList<Update *> &l)
{
    const int n = l.size(), security = std::count_if(l.cbegin(), l.cend(), [](const Update *u) { return u->kind == Update::Security; });
    const bool failed = std::all_of(l.cbegin(), l.cend(), [](const Update *u) { return u->failed(); });
    const auto text = QString("%1 %2 %3").arg(n).arg(QString(security == n ? "security update" : "update") + (n == 1 ? "" : "s"), failed ? "could not be downloaded" : n == 1 ? "was left out" : "were left out");
    return security && security < n ? text + QString(", %1 of them for security").arg(security) : text;
}
bool Updater::leftOutIsNew()
{
    QStringList now;
    for (const auto *u : leftOut())
        now << u->key + " " + u->version;
    auto g = stateGroup();
    const auto told = g.readEntry("Told", QStringList());
    if (now.isEmpty() || now == told)
        return false;
    g.writeEntry("Told", now);
    g.config()->syncNow();
    return std::any_of(now.cbegin(), now.cend(), [&](const QString &u) { return !told.contains(u); });
}
/// The taskbar icon and the Control Panel are two programs, so the reasons are kept in a file. The next search on the Internet
/// forgets them.
void Updater::saveLeft()
{
    auto state = stateGroup(); // the file stays open as long as this is there
    state.config()->deleteGroup("Left");
    auto g = state.config()->group("Left");
    for (const auto &u : std::as_const(updates))
        if (u.failed())
            g.writeEntry(u.key, QStringList{u.version, u.left, u.kind == Update::Security ? "security" : ""}); // the Action Center reads this too
    g.config()->syncNow();
}
void Updater::readLeft()
{
    const auto g = stateGroup().config()->group("Left");
    for (auto &u : updates) {
        const auto l = g.readEntry(u.key, QStringList());
        u.left = l.value(0) == u.version ? l.value(1) : QString();
    }
}

// ---------------------------------------------------------------- the installation

bool Updater::isReady(const Update &u) const
{
    return u.kind < Update::App && std::all_of(u.ids.cbegin(), u.ids.cend(), [this](const QString &id) { return m_ready.contains(id); });
}
bool Updater::prepared() const
{
    bool any = false;
    for (const auto &u : updates)
        if (!u.hidden && u.chosen && u.left.isEmpty() && u.kind < Update::App) {
            any = true;
            if (!isReady(u))
                return false;
        }
    return any;
}
void Updater::install() { work(true); }
void Updater::prepare() { work(false); }

void Updater::counted(bool plan)
{
    total = 0, number = 0;
    for (const auto &u : std::as_const(updates))
        if (!u.hidden && u.chosen && u.left.isEmpty() && (plan || u.kind < Update::App))
            ++number, total += u.size;
}

void Updater::work(bool plan)
{
    if (m_state == Checking || m_state == Working)
        return;
    const bool ready = prepared();
    bool packages = false;
    for (auto &u : updates)
        if (!u.hidden && u.chosen && u.kind < Update::App) {
            packages = true;
            if (!ready)
                u.left.clear(); // a new try for all
        }
    counted(plan);
    if (!number)
        return;
    m_cancelled = m_needRestart = m_planned = false;
    error.clear(), errorText.clear(), m_nothing.clear(), m_code = 0;
    percent = 0;
    canCancel = true;
    phase = "Preparing to install...";
    set(Working);
    if (!packages)
        return appsNow();
    startPackageKit(this, [this, ready, plan](const QString &wrong) {
        if (!wrong.isEmpty())
            return fail("Updates were not installed", wrong, false);
        if (m_cancelled) {
            m_state = Unknown;
            return check(false);
        }
        ready ? planNow(plan) : packagesNow(plan);
    });
}

void Updater::packagesNow(bool plan)
{
    QList<int> which;
    QList<PackageDownload::Part> parts, others;
    for (int i = 0; i < updates.size(); ++i)
        if (const auto &u = updates[i]; u.kind < Update::App) {
            const bool wanted = !u.hidden && u.chosen;
            (wanted ? parts : others) << PackageDownload::Part{u.title(), u.ids, u.extra};
            if (wanted)
                which << i;
        }
    QHash<QString, qint64> sizes;
    for (const auto &f : std::as_const(m_found))
        sizes.insert(f.id, f.size);
    auto *d = new PackageDownload(parts, others, sizes, this);
    m_download = d;
    downloading = true;
    const auto take = [this, d, which, plan] {
        for (int i = 0; i < which.size(); ++i)
            updates[which[i]].left = d->parts[i].left;
        counted(plan);
    };
    const auto say = [this, take](bool searching) {
        take();
        phase = searching ? "Looking for the updates that can't be downloaded..." : "Downloading updates...";
        Q_EMIT progress();
    };
    say(false);
    connect(d, &PackageDownload::searching, this, say);
    connect(d, &PackageDownload::waiting, this, [this, was = QString()](bool on) mutable {
        if (on)
            was = std::exchange(phase, "Waiting for another program to finish...");
        else if (!was.isEmpty())
            phase = std::exchange(was, {});
        Q_EMIT progress();
    });
    connect(d, &PackageDownload::progress, this, [this](int p, bool c) {
        percent = p, canCancel = c;
        Q_EMIT progress();
    });
    connect(d, &PackageDownload::newKey, this, &Updater::newKey);
    connect(d, &PackageDownload::finished, this, [this, d, take, plan](PackageDownload::Result r) {
        d->deleteLater();
        downloading = false;
        m_code = d->code;
        if (r == PackageDownload::Cancelled) {
            m_state = Unknown;
            return check(false);
        }
        if (r == PackageDownload::Failed) {
            readLeft();
            return fail("Updates were not installed", d->error, false);
        }
        take();
        saveLeft();
        if (r == PackageDownload::Done)
            return packagesReady(d->ids(), plan);
        // apps and firmware have sources of their own
        m_nothing = d->error;
        if (plan && std::any_of(updates.cbegin(), updates.cend(), [](const Update &u) { return !u.hidden && u.chosen && u.kind >= Update::App; }))
            return appsNow();
        fail("Updates were not installed", m_nothing, false);
    });
    d->start();
}

/// PackageKit installs what it has ready. That must be what was downloaded now, not less and not more.
void Updater::packagesReady(const QStringList &ids, bool plan)
{
    readPrepared([this, ids, plan] {
        if (QSet<QString>(ids.cbegin(), ids.cend()) != QSet<QString>(m_ready.cbegin(), m_ready.cend()))
            return fail("Updates were not installed", "The update service has other packages ready than the chosen ones.", false);
        planNow(plan);
    });
}

/// The downloaded packages get installed while the computer restarts.
void Updater::planNow(bool plan)
{
    if (!plan) {
        m_state = Unknown;
        return set(Available);
    }
    phase = "Preparing to install...";
    canCancel = false;
    percent = -1;
    Q_EMIT progress();
    Bus{"org.freedesktop.PackageKit", "/org/freedesktop/PackageKit"}.later(this, "org.freedesktop.PackageKit.Offline", "Trigger", {"reboot"}, [this](const QDBusMessage &m) {
        if (m.type() == QDBusMessage::ErrorMessage)
            return fail("Updates were not installed", m.errorMessage(), false);
        m_needRestart = m_planned = true;
        appsNow();
    });
}

void Updater::appsNow()
{
    QStringList refs;
    for (const auto &u : std::as_const(updates))
        if (u.kind == Update::App && u.chosen && !u.hidden)
            refs << u.ids;
    if (refs.isEmpty())
        return firmwareNow();
    phase = "Installing updates for apps...";
    percent = refs.size() > 1 ? 0 : -1;
    canCancel = true;
    Q_EMIT progress();
    auto *p = processOf(this);
    m_process = p;
    p->setProcessChannelMode(QProcess::MergedChannels);
    auto out = std::make_shared<QString>();
    connect(p, &QProcess::readyRead, this, [this, p, out, n = refs.size()] {
        *out += QString::fromUtf8(p->readAll());
        if (n > 1) {
            percent = int(qMin<qsizetype>(99, (out->count("Updating ") + out->count("Installing ")) * 100 / n));
            Q_EMIT progress();
        }
    });
    connect(p, &QProcess::finished, this, [this, p, out](int code) {
        p->deleteLater();
        if (m_cancelled) {
            m_state = Unknown;
            return check(false);
        }
        if (code && !m_nothing.isEmpty())
            return fail("Updates were not installed", m_nothing, false);
        if (code)
            return fail("Some updates were not installed", out->section('\n', -4).trimmed(), false);
        firmwareNow();
    });
    p->start("flatpak", QStringList{"update", "-y", "--noninteractive"} + refs);
}

void Updater::firmwareNow()
{
    for (auto &u : updates)
        if (u.kind == Update::Firmware && u.chosen && !u.hidden) {
            phase = "Installing firmware for " + u.name + "... Do not turn off your computer.";
            percent = -1;
            canCancel = false;
            Q_EMIT progress();
            const auto id = u.ids.first();
            u.chosen = false; // one after another
            m_done << u;
            runLater(this, "fwupdmgr", {"update", id, "--assume-yes", "--no-reboot-check"}, [this](int code, const QString &out) {
                if (code && !out.contains("reboot", Qt::CaseInsensitive))
                    return fail("The firmware was not installed", out.section('\n', -4).trimmed(), false);
                m_needRestart |= out.contains("reboot", Qt::CaseInsensitive);
                firmwareNow();
            });
            return;
        }
    finish();
}

static QString logFile()
{
    const auto dir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/lin09";
    QDir().mkpath(dir);
    return dir + "/updates.json";
}
QJsonArray Updater::log()
{
    QFile f(logFile());
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).array() : QJsonArray();
}
static void saveLog(QJsonArray l)
{
    while (l.size() > 400)
        l.removeFirst();
    QSaveFile f(logFile());
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(l).toJson(QJsonDocument::Compact));
        f.commit();
    }
}

void Updater::finish()
{
    // what was planned replaces an earlier plan
    auto l = log();
    for (int i = l.size() - 1; i >= 0; --i)
        if (l[i].toObject()["state"] == "waiting")
            l.removeAt(i);
    const auto now = QDateTime::currentDateTime().toString(Qt::ISODate);
    bool atOnce = false;
    for (const auto &u : updates + m_done)
        if (u.kind < Update::App ? m_planned && isReady(u) : (u.chosen && !u.hidden) || m_done.contains(u)) {
            const bool waits = u.kind < Update::App;
            atOnce |= !waits;
            l << QJsonObject{{"title", u.title()}, {"kind", int(u.kind)}, {"important", u.important()}, {"time", now}, {"state", waits ? "waiting" : "done"}, {"text", u.text}, {"summary", u.summary}, {"packages", QJsonArray::fromStringList(u.packages)}, {"icon", u.icon}, {"links", QJsonArray::fromStringList(u.links)}};
        }
    m_done.clear();
    saveLog(l);
    if (atOnce) {
        auto g = stateGroup();
        g.writeEntry("Installed", QDateTime::currentDateTime(), KConfig::Notify);
        g.config()->syncNow();
    }
    m_state = Unknown;
    if (m_needRestart)
        set(Restart);
    else
        check(false);
}

void Updater::cancel()
{
    m_cancelled = true;
    canCancel = false;
    phase = "Stopping...";
    Q_EMIT progress();
    if (m_download)
        m_download->cancel();
    if (m_process)
        m_process->terminate();
}
void Updater::restart() { Bus{"org.kde.Shutdown", "/Shutdown", true}.later(this, "org.kde.Shutdown", "logoutAndReboot", {}, [](const QDBusMessage &) {}); }

void Updater::lastResult(std::function<void(bool, int, const QString &)> then)
{
    Bus{"org.freedesktop.PackageKit", "/org/freedesktop/PackageKit"}.later(this, "org.freedesktop.PackageKit.Offline", "GetResults", {}, [then](const QDBusMessage &m) {
        if (m.type() != QDBusMessage::ReplyMessage || m.arguments().size() < 6)
            return; // nothing was installed at the last start
        const bool ok = m.arguments()[0].toBool();
        const auto ids = m.arguments()[1].toStringList();
        const auto when = QDateTime::fromSecsSinceEpoch(m.arguments()[3].toLongLong());
        const auto text = m.arguments()[5].toString();
        auto g = stateGroup();
        if (g.readEntry("Result", QDateTime()) == when)
            return;
        g.writeEntry("Result", when);
        if (ok)
            g.writeEntry("Installed", when, KConfig::Notify);
        g.config()->syncNow();
        auto l = log();
        int n = 0;
        for (int i = 0; i < l.size(); ++i) {
            auto o = l[i].toObject();
            if (o["state"] != "waiting")
                continue;
            o["state"] = ok ? "done" : "failed", o["time"] = when.toString(Qt::ISODate), o["error"] = text;
            l[i] = o;
            ++n;
        }
        saveLog(l);
        then(ok, n ? n : ids.size(), text);
    });
}
