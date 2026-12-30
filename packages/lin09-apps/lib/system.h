// SPDX-License-Identifier: GPL-2.0-or-later
// Talking to the services of the system, and to the hardware
#pragma once
#include "app.h"
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QMap>
#include <QVariantMap>
#include <functional>

class QProcess;
class QWidget;

namespace Lin09
{
using Interfaces = QMap<QString, QVariantMap>;
using Managed = QMap<QDBusObjectPath, Interfaces>;

/// One object of a service on the system bus (or the user's own one)
struct LIN09UI Bus {
    QString service, path;
    bool session = false;
    QDBusConnection bus() const { return session ? QDBusConnection::sessionBus() : QDBusConnection::systemBus(); }
    bool there() const; ///< the service is running
    QVariant get(const QString &interface, const QString &property) const;
    QVariantMap all(const QString &interface) const;
    QString set(const QString &interface, const QString &property, const QVariant &value) const; ///< empty, or what went wrong
    /// The answer to a question, and nothing when the service refuses or fails. Never asks for the password. (The arguments
    /// of a failed call hold the text of the error, and such a text would count as "true".)
    QVariant ask(const QString &interface, const QString &method, const QVariantList &args = {}, int ms = 25000) const;
    /// Asks for the password when that is needed. Waits for the answer.
    QDBusMessage call(const QString &interface, const QString &method, const QVariantList &args = {}, int ms = 25000) const;
    /// Does not wait. @p then gets the answer.
    void later(QObject *context, const QString &interface, const QString &method, const QVariantList &args, std::function<void(const QDBusMessage &)> then) const;
    Managed managed(const QString &path = "/") const; ///< all objects of a service
};

/// Asks for the password when polkit wants one for @p action, and tells whether it is allowed; that is good for five minutes.
/// The services of systemd wait only 25 seconds for a password, so this comes before calls that need one.
LIN09UI void authorize(QObject *context, const QString &action, std::function<void(bool)> then);
/// Starts the service that installs packages, and waits until it answers. First it reads all package lists, or even downloads
/// them, and later it can be silent while it works for another program: that can take minutes, and its own library gives up
/// after 25 seconds. @p then gets what went wrong, or nothing.
LIN09UI void startPackageKit(QObject *context, std::function<void(const QString &error)> then);
/// Whether an error of its library only means that it was silent for so long. Then the same can be asked again.
LIN09UI bool noAnswer(const QString &error);
/// Whether PackageKit could not begin, because another program is changing packages at this moment, for example the one that
/// installs a driver. It does not wait for that by itself, so the same has to be asked again later.
LIN09UI bool othersWork(const QString &error);
/// Whether a program is changing packages at this moment
LIN09UI bool packagesInWork();
/// PackageKit doesn't wait for a program that is changing packages, and it can see no packages at all after that, without any
/// error. So call this when it failed with @p error or found nothing. It waits until the other program has finished, for
/// 20 minutes at most, and starts PackageKit again if it needs that. @p then gets true if it was so: then begin again.
/// @p waits is called first when it has to wait.
LIN09UI void wakePackageKit(QObject *context, const QString &error, std::function<void(bool again)> then, std::function<void()> waits = {});
/// The words for the user when an error of PackageKit only means that
inline constexpr char atWork[] = "Another program is installing or removing programs at the moment. Wait until it has finished, and then try again.";
LIN09UI QString plainError(const QString &error);
/// PackageKit refuses every change at once until the program has said that somebody is sitting there. Then it opens the
/// question for the password. Call this before the first change that is made with PackageKitQt.
LIN09UI void packagesMayAsk();
/// Whether an error of PackageKit or Flatpak only means that nobody typed the password. Then there is nothing to report.
LIN09UI bool noPassword(const QString &error);
/// Downloads packages and installs them, or removes them with everything that only they needed. @p progress gets a value from
/// 0 to 1 and what is done right now; @p then what went wrong, or nothing.
LIN09UI void installPackages(QObject *context, const QStringList &names, std::function<void(qreal value, const QString &text)> progress, std::function<void(const QString &error)> then);
LIN09UI void removePackages(QObject *context, const QStringList &names, std::function<void(qreal value, const QString &text)> progress, std::function<void(const QString &error)> then);
/// This one covers the services of systemd and the firewall, so that both together are one question
inline constexpr char changeServices[] = "org.lin09.services";
/// What is reported as the error when the user closed the question for the password
inline constexpr char cancelled[] = "-";

/// Services of systemd
namespace Units
{
LIN09UI QString state(const QString &unit);   ///< "active", "inactive", "failed"; empty when there is no such unit
LIN09UI bool enabled(const QString &unit);
LIN09UI void set(QWidget *window, const QString &unit, bool on, std::function<void(const QString &error)> then = {}); ///< now and at every start
LIN09UI void restart(QObject *context, const QString &unit, std::function<void(const QString &error)> then);
/// @p verb is "Start", "Stop" or "Restart"; @p own means the services of the user instead of those of the system
LIN09UI void act(QObject *context, const QString &unit, const QString &verb, bool own, std::function<void(const QString &error)> then);
enum class Startup { Automatic, Manual, Disabled };
LIN09UI void setStartup(QObject *context, const QString &unit, Startup s, bool own, std::function<void(const QString &error)> then);
}

struct LIN09UI Battery {
    bool there = false, charging = false, onMains = true, full = false;
    int percent = 100;
    qint64 seconds = 0; ///< until empty or full
    static Battery now();
    QString text() const; ///< "80% available (plugged in, charging)"
};

/// Brightness of the built-in screen, 0 to 100; -1 when it can't be set
LIN09UI int brightness();
LIN09UI void setBrightness(int percent);

/// The loudness of the speakers
struct LIN09UI Volume {
    bool there = false, muted = false;
    int percent = 0;
    static Volume now();
    static void set(int percent); ///< also ends the muting
    static void mute(bool on);
};

/// Power plans: "power-saver", "balanced", "performance"
LIN09UI QStringList powerPlans();
LIN09UI QString powerPlan();
LIN09UI QString setPowerPlan(const QString &plan);

/// A process that belongs to a window (or another object) and is stopped with it. A window that is half gone hears nothing of that any more.
LIN09UI QProcess *processOf(QObject *window);
/// Runs a program and tells how it ended; the window stays usable. When the window is closed, the program goes on with its work.
LIN09UI void runLater(QObject *context, const QString &program, const QStringList &args, std::function<void(int code, const QString &output)> then = {});
/// Starts a program of the Start menu: the path or the name of its desktop file, or the id of a Flatpak app. @p then is called when it is there or has failed;
/// a program that ends at once has to wait for that, or programs that start through D-Bus don't come up.
LIN09UI void launch(const QString &desktopFile, std::function<void()> then = {});
LIN09UI QString firstLine(const QString &file); ///< of a small system file
LIN09UI int secureBoot();                       ///< -1 unknown or an old BIOS, 0 off, 1 on
LIN09UI QString output(const QString &program, const QStringList &args = {}, int ms = 4000); ///< what a program prints, in plain English
}
