// SPDX-License-Identifier: GPL-2.0-or-later
#include "system.h"
#include "dialogs.h"
#include <KIO/ApplicationLauncherJob>
#include <KService>
#include <QDBusArgument>
#include <QDBusConnectionInterface>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QFile>
#include <QPointer>
#include <QProcess>
#include <QStandardPaths>
#include <QWidget>
#include <memory>

Q_DECLARE_METATYPE(Lin09::Interfaces)
Q_DECLARE_METATYPE(Lin09::Managed)

struct PolkitSubject {
    QString kind;
    QVariantMap details;
};
Q_DECLARE_METATYPE(PolkitSubject)
static QDBusArgument &operator<<(QDBusArgument &a, const PolkitSubject &s)
{
    a.beginStructure();
    a << s.kind << s.details;
    a.endStructure();
    return a;
}
static const QDBusArgument &operator>>(const QDBusArgument &a, PolkitSubject &s)
{
    a.beginStructure();
    a >> s.kind >> s.details;
    a.endStructure();
    return a;
}

namespace Lin09
{
bool Bus::there() const { return bus().interface() && bus().interface()->isServiceRegistered(service); }

/// Lists and tables arrive packed; the usual ones are unpacked here.
static QVariant open(const QVariant &v)
{
    if (v.canConvert<QDBusVariant>())
        return open(v.value<QDBusVariant>().variant());
    if (!v.canConvert<QDBusArgument>())
        return v;
    const auto a = v.value<QDBusArgument>();
    const auto s = a.currentSignature();
    if (s == "ao")
        return QVariant::fromValue(qdbus_cast<QList<QDBusObjectPath>>(a));
    if (s == "aay")
        return QVariant::fromValue(qdbus_cast<QByteArrayList>(a));
    if (s == "a{sv}")
        return qdbus_cast<QVariantMap>(a);
    if (s == "aa{sv}") {
        QVariantList l;
        for (const auto &m : qdbus_cast<QList<QVariantMap>>(a))
            l << m;
        return l;
    }
    return v;
}

QVariant Bus::ask(const QString &interface, const QString &method, const QVariantList &args, int ms) const
{
    auto m = QDBusMessage::createMethodCall(service, path, interface, method);
    m.setArguments(args);
    const auto r = bus().call(m, QDBus::Block, ms);
    return r.type() == QDBusMessage::ReplyMessage ? r.arguments().value(0) : QVariant();
}
QDBusMessage Bus::call(const QString &interface, const QString &method, const QVariantList &args, int ms) const
{
    auto m = QDBusMessage::createMethodCall(service, path, interface, method);
    m.setArguments(args);
    m.setInteractiveAuthorizationAllowed(true);
    return bus().call(m, QDBus::Block, ms);
}
QVariant Bus::get(const QString &interface, const QString &property) const
{
    const auto r = call("org.freedesktop.DBus.Properties", "Get", {interface, property}, 1500);
    return r.type() == QDBusMessage::ReplyMessage && !r.arguments().isEmpty() ? open(r.arguments()[0]) : QVariant();
}
QVariantMap Bus::all(const QString &interface) const
{
    const auto r = call("org.freedesktop.DBus.Properties", "GetAll", {interface}, 1500);
    QVariantMap m;
    if (r.type() == QDBusMessage::ReplyMessage && !r.arguments().isEmpty())
        m = qdbus_cast<QVariantMap>(r.arguments()[0].value<QDBusArgument>());
    for (auto &v : m)
        v = open(v);
    return m;
}
QString Bus::set(const QString &interface, const QString &property, const QVariant &value) const
{
    const auto r = call("org.freedesktop.DBus.Properties", "Set", {interface, property, QVariant::fromValue(QDBusVariant(value))}, 60000);
    return r.type() == QDBusMessage::ErrorMessage ? r.errorMessage() : QString();
}
void Bus::later(QObject *context, const QString &interface, const QString &method, const QVariantList &args, std::function<void(const QDBusMessage &)> then) const
{
    auto m = QDBusMessage::createMethodCall(service, path, interface, method);
    m.setArguments(args);
    m.setInteractiveAuthorizationAllowed(true);
    auto *w = new QDBusPendingCallWatcher(bus().asyncCall(m, 600000), context);
    QObject::connect(w, &QDBusPendingCallWatcher::finished, context, [then](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        if (then)
            then(w->reply());
    });
}
Managed Bus::managed(const QString &p) const
{
    static const bool once = [] {
        qDBusRegisterMetaType<Interfaces>();
        qDBusRegisterMetaType<Managed>();
        return true;
    }();
    Q_UNUSED(once)
    const auto r = Bus{service, p, session}.call("org.freedesktop.DBus.ObjectManager", "GetManagedObjects", {}, 3000);
    Managed all;
    if (r.type() == QDBusMessage::ReplyMessage && !r.arguments().isEmpty())
        all = qdbus_cast<Managed>(r.arguments()[0].value<QDBusArgument>());
    for (auto &o : all)
        for (auto &i : o)
            for (auto &v : i)
                v = open(v);
    return all;
}

void authorize(QObject *context, const QString &action, std::function<void(bool)> then)
{
    using Details = QMap<QString, QString>;
    qDBusRegisterMetaType<PolkitSubject>();
    qDBusRegisterMetaType<Details>();
    const Bus polkit{"org.freedesktop.PolicyKit1", "/org/freedesktop/PolicyKit1/Authority"};
    const PolkitSubject me{"system-bus-name", {{"name", polkit.bus().baseService()}}};
    polkit.later(context, "org.freedesktop.PolicyKit1.Authority", "CheckAuthorization", {QVariant::fromValue(me), action, QVariant::fromValue(Details()), 1u, QString()}, [then](const QDBusMessage &r) {
        bool yes = true; // without polkit the service itself has to say no
        if (r.type() == QDBusMessage::ReplyMessage) {
            const auto a = r.arguments().value(0).value<QDBusArgument>();
            a.beginStructure();
            a >> yes;
        }
        then(yes);
    });
}

void startPackageKit(QObject *context, std::function<void(const QString &)> then)
{
    Bus{"org.freedesktop.DBus", "/org/freedesktop/DBus"}.later(context, "org.freedesktop.DBus", "StartServiceByName", {"org.freedesktop.PackageKit", 0u}, [context, then](const QDBusMessage &r) {
        if (r.type() == QDBusMessage::ErrorMessage)
            return then(r.errorMessage());
        Bus{"org.freedesktop.PackageKit", "/org/freedesktop/PackageKit"}.later(context, "org.freedesktop.PackageKit", "GetDaemonState", {}, [then](const QDBusMessage &) { then({}); });
    });
}
bool noAnswer(const QString &error) { return error.contains("not receive a reply"); }
bool othersWork(const QString &error) { return error.contains("system repo lock") || error.contains("rpm transaction lock"); }
QString plainError(const QString &error) { return othersWork(error) ? atWork : error; }

namespace Units
{
static const Bus manager{"org.freedesktop.systemd1", "/org/freedesktop/systemd1"};
static const char face[] = "org.freedesktop.systemd1.Manager";

QString state(const QString &unit)
{
    const auto r = manager.call(face, "LoadUnit", {unit}, 1500);
    if (r.type() != QDBusMessage::ReplyMessage || r.arguments().isEmpty())
        return {};
    const Bus u{manager.service, r.arguments()[0].value<QDBusObjectPath>().path()};
    if (u.get("org.freedesktop.systemd1.Unit", "LoadState").toString() == "not-found")
        return {};
    return u.get("org.freedesktop.systemd1.Unit", "ActiveState").toString();
}
bool enabled(const QString &unit)
{
    const auto r = manager.call(face, "GetUnitFileState", {unit}, 1500);
    return r.type() == QDBusMessage::ReplyMessage && r.arguments().value(0).toString().startsWith("enabled");
}
void restart(QObject *context, const QString &unit, std::function<void(const QString &)> then)
{
    act(context, unit, "Restart", false, then);
}
void act(QObject *context, const QString &unit, const QString &verb, bool own, std::function<void(const QString &)> then)
{
    const auto go = [=] {
        const Bus m{manager.service, manager.path, own};
        m.later(context, face, verb + "Unit", {unit, "replace"}, [then](const QDBusMessage &r) { then(r.type() == QDBusMessage::ErrorMessage ? r.errorMessage() : QString()); });
    };
    if (own)
        return go();
    authorize(context, changeServices, [go, then](bool yes) { yes ? go() : then(cancelled); });
}
void setStartup(QObject *context, const QString &unit, Startup s, bool own, std::function<void(const QString &)> then)
{
    const Bus m{manager.service, manager.path, own};
    const QStringList files{unit};
    // the steps one after another; the last one makes systemd read the files again
    QList<QPair<QString, QVariantList>> steps;
    if (s == Startup::Disabled)
        steps << qMakePair(QString("DisableUnitFiles"), QVariantList{files, false}) << qMakePair(QString("MaskUnitFiles"), QVariantList{files, false, true});
    else {
        steps << qMakePair(QString("UnmaskUnitFiles"), QVariantList{files, false});
        if (s == Startup::Automatic)
            steps << qMakePair(QString("EnableUnitFiles"), QVariantList{files, false, true});
        else
            steps << qMakePair(QString("DisableUnitFiles"), QVariantList{files, false});
    }
    steps << qMakePair(QString("Reload"), QVariantList());
    auto next = std::make_shared<std::function<void(int)>>();
    *next = [=, me = std::weak_ptr(next)](int i) {
        if (i >= steps.size())
            return then({});
        m.later(context, face, steps[i].first, steps[i].second, [then, i, again = me.lock()](const QDBusMessage &r) {
            if (r.type() == QDBusMessage::ErrorMessage)
                then(r.errorMessage());
            else
                (*again)(i + 1);
        });
    };
    if (own)
        return (*next)(0);
    authorize(context, changeServices, [next, then](bool yes) { yes ? (*next)(0) : then(cancelled); });
}
void set(QWidget *window, const QString &unit, bool on, std::function<void(const QString &)> then)
{
    QVariantList files{QStringList{unit}, false};
    if (on)
        files << true;
    const auto end = [then](const QString &e) {
        if (then)
            then(e);
    };
    authorize(window, changeServices, [=](bool yes) {
        if (!yes)
            return end(cancelled);
        manager.later(window, face, on ? "EnableUnitFiles" : "DisableUnitFiles", files, [=](const QDBusMessage &r) {
            if (r.type() == QDBusMessage::ErrorMessage)
                return end(r.errorMessage());
            manager.later(window, face, "Reload", {}, [=](const QDBusMessage &) {
                manager.later(window, face, on ? "StartUnit" : "StopUnit", {unit, "replace"}, [end](const QDBusMessage &r) { end(r.type() == QDBusMessage::ErrorMessage ? r.errorMessage() : QString()); });
            });
        });
    });
}
}

Battery Battery::now()
{
    Battery b;
    const Bus d{"org.freedesktop.UPower", "/org/freedesktop/UPower/devices/DisplayDevice"};
    const auto m = d.all("org.freedesktop.UPower.Device");
    b.there = m.value("IsPresent").toBool() && m.value("Type").toUInt() == 2;
    if (!b.there)
        return b;
    const auto state = m.value("State").toUInt(); // 1 charging, 2 discharging, 4 full, 5 waiting to charge
    b.percent = qRound(m.value("Percentage").toDouble());
    b.charging = state == 1;
    b.full = state == 4 || b.percent >= 100;
    b.onMains = !Bus{"org.freedesktop.UPower", "/org/freedesktop/UPower"}.get("org.freedesktop.UPower", "OnBattery").toBool();
    b.seconds = m.value(b.charging ? "TimeToFull" : "TimeToEmpty").toLongLong();
    return b;
}
QString Battery::text() const
{
    if (!there)
        return "No battery is detected";
    const auto time = [](qint64 s) { return s >= 3600 ? QStringLiteral("%1 hr %2 min").arg(s / 3600).arg(s % 3600 / 60) : QStringLiteral("%1 min").arg(s / 60); };
    if (full && onMains)
        return QStringLiteral("Fully charged (%1%)").arg(percent);
    if (charging)
        return QStringLiteral("%1% available (plugged in, charging)").arg(percent);
    if (onMains)
        return QStringLiteral("%1% available (plugged in, not charging)").arg(percent);
    return seconds > 60 ? QStringLiteral("%1 (%2%) remaining").arg(time(seconds)).arg(percent) : QStringLiteral("%1% remaining").arg(percent);
}

/// The first screen that Plasma can dim: path and highest value
static QPair<QString, int> dimmable()
{
    const Bus b{"org.kde.ScreenBrightness", "/org/kde/ScreenBrightness", true};
    for (const auto &n : b.get("org.kde.ScreenBrightness", "DisplaysDBusNames").toStringList()) {
        const Bus d{b.service, b.path + "/" + n, true};
        const int max = d.get("org.kde.ScreenBrightness.Display", "MaxBrightness").toInt();
        if (max > 0)
            return {d.path, max};
    }
    return {{}, 0};
}
int brightness()
{
    const auto [path, max] = dimmable();
    if (!max)
        return -1;
    return qRound(Bus{"org.kde.ScreenBrightness", path, true}.get("org.kde.ScreenBrightness.Display", "Brightness").toInt() * 100. / max);
}
void setBrightness(int percent)
{
    static const auto d = dimmable();
    if (d.second)
        Bus{"org.kde.ScreenBrightness", d.first, true}.later(qApp, "org.kde.ScreenBrightness.Display", "SetBrightness", {qMax(1, qRound(percent * d.second / 100.)), uint(1)}, {});
}

Volume Volume::now()
{
    QProcess p;
    p.start("wpctl", {"get-volume", "@DEFAULT_AUDIO_SINK@"});
    Volume v;
    if (!p.waitForFinished(1500) || p.exitCode())
        return v;
    const auto words = QString::fromUtf8(p.readAllStandardOutput()).simplified().split(' ');
    v.there = words.value(0) == "Volume:";
    v.percent = qBound(0, qRound(words.value(1).toDouble() * 100), 150);
    v.muted = words.contains("[MUTED]");
    return v;
}
void Volume::set(int percent)
{
    QProcess::startDetached("wpctl", {"set-mute", "@DEFAULT_AUDIO_SINK@", "0"});
    QProcess::startDetached("wpctl", {"set-volume", "@DEFAULT_AUDIO_SINK@", QString::number(percent / 100., 'f', 2)});
}
void Volume::mute(bool on) { QProcess::startDetached("wpctl", {"set-mute", "@DEFAULT_AUDIO_SINK@", on ? "1" : "0"}); }

static const Bus plans{"org.freedesktop.UPower.PowerProfiles", "/org/freedesktop/UPower/PowerProfiles"};
QStringList powerPlans()
{
    QStringList l;
    for (const auto &p : plans.get("org.freedesktop.UPower.PowerProfiles", "Profiles").toList())
        l << p.toMap().value("Profile").toString();
    return l;
}
QString powerPlan() { return plans.get("org.freedesktop.UPower.PowerProfiles", "ActiveProfile").toString(); }
QString setPowerPlan(const QString &plan) { return plans.set("org.freedesktop.UPower.PowerProfiles", "ActiveProfile", plan); }

void launch(const QString &desktopFile, std::function<void()> then)
{
    QString file = desktopFile.endsWith(".desktop") ? desktopFile : desktopFile + ".desktop";
    if (!file.startsWith('/')) {
        const auto found = QStandardPaths::locate(QStandardPaths::ApplicationsLocation, file);
        file = found.isEmpty() ? "/var/lib/flatpak/exports/share/applications/" + file : found;
    }
    // from the file itself: KDE's list does not have a program yet that was installed just now
    const KService::Ptr service(new KService(file));
    auto *job = new KIO::ApplicationLauncherJob(service);
    QObject::connect(job, &KJob::result, qApp, [job, service, then] {
        if (job->error() && job->error() != KJob::KilledJobError)
            error(nullptr, service->name(), (service->name().isEmpty() ? QStringLiteral("The program") : service->name()) + " could not be started", job->errorString());
        if (then)
            then();
    });
    job->start();
}

QProcess *processOf(QObject *window)
{
    auto *p = new QProcess(window);
    // A process that is still running when it is deleted says that it has finished. By then the widgets of the window are gone.
    QObject::connect(window, &QObject::destroyed, p, [p] { p->disconnect(); });
    return p;
}

void runLater(QObject *context, const QString &program, const QStringList &args, std::function<void(int, const QString &)> then)
{
    auto *p = new QProcess; // of its own: "OK" closes a window at once, and what it has started has to be done
    p->setProcessChannelMode(QProcess::MergedChannels);
    QObject::connect(p, &QProcess::finished, p, &QObject::deleteLater);
    QObject::connect(p, &QProcess::errorOccurred, p, [p](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            p->deleteLater();
    });
    if (then) {
        QObject::connect(p, &QProcess::finished, context, [p, then](int code) { then(code, QString::fromUtf8(p->readAll()).trimmed()); });
        QObject::connect(p, &QProcess::errorOccurred, context, [p, then](QProcess::ProcessError e) {
            if (e == QProcess::FailedToStart)
                then(127, p->errorString());
        });
    }
    p->start(program, args);
}

QString output(const QString &program, const QStringList &args, int ms)
{
    QProcess p;
    auto env = QProcessEnvironment::systemEnvironment();
    env.insert("LC_ALL", "C.UTF-8");
    p.setProcessEnvironment(env);
    p.start(program, args);
    if (!p.waitForFinished(ms)) {
        p.kill();
        p.waitForFinished(500);
    }
    return QString::fromUtf8(p.readAllStandardOutput());
}

int secureBoot()
{
    QFile f("/sys/firmware/efi/efivars/SecureBoot-8be4df61-93ca-11d2-aa0d-00e098032b8c");
    const auto d = f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    return d.size() == 5 ? d[4] != 0 : -1; // four bytes of attributes come first
}

QString firstLine(const QString &file)
{
    QFile f(file);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readLine()).trimmed() : QString();
}
}
