// SPDX-License-Identifier: GPL-2.0-or-later
// User Account Control: asks for the password of an administrator before a program may change the computer.
// It takes the place of KDE's program for the questions of polkit, see plasma-polkit-agent.conf.
#include "agent.h"
#include <PolkitQt1/Subject>
#include <QDBusConnection>
#include <QDebug>

/// KDE's programs tell its agent about their windows, and wait for the answer. Our window needs none.
class Windows : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.Polkit1AuthAgent")
public:
    using QObject::QObject;

public Q_SLOTS:
    Q_SCRIPTABLE void setWIdForAction(const QString &, qulonglong) {}
    Q_SCRIPTABLE void setWindowHandleForAction(const QString &, const QString &) {}
    Q_SCRIPTABLE void setActivationTokenForAction(const QString &, const QString &) {}
};

int main(int argc, char **argv)
{
    Lin09::App app(argc, argv, {"uac", "User Account Control", "Asks before a program changes this computer"});
    app.setWindowIcon(Lin09::icon("lin09-shield"));
    app.setQuitOnLastWindowClosed(false);
    app.setQuitLockEnabled(false);
    Agent agent;
    if (const auto words = app.arguments(); words.value(1) == "--try") {
        // lin09-uac --try [PROGRAM]: only shows the window, as if this program had asked. No password is checked.
        agent.show(words.value(2, "/usr/bin/lin09-disks"));
        return app.exec();
    }
    PolkitQt1::UnixSessionSubject session(app.applicationPid());
    if (!agent.registerListener(session, "/org/lin09/UserAccountControl")) {
        qWarning("polkit does not accept this program for the questions of this session. Is there another one?");
        return 1;
    }
    auto bus = QDBusConnection::sessionBus();
    bus.registerObject("/org/kde/Polkit1AuthAgent", new Windows(&app), QDBusConnection::ExportScriptableSlots);
    bus.registerService("org.kde.polkit-kde-authentication-agent-1"); // systemd takes this as "ready"
    return app.exec();
}
#include "main.moc"
