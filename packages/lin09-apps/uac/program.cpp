// SPDX-License-Identifier: GPL-2.0-or-later
#include "program.h"
#include "system.h"
#include <KApplicationTrader>
#include <KFileMetaData/UserMetaData>
#include <KIO/DesktopExecParser>
#include <KService>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QStorageInfo>
#include <pwd.h>

using namespace Lin09;

static QString fileName(const QString &path) { return QFileInfo(path).fileName(); }

/// The command line of a process
static QStringList argumentsOf(const QString &pid)
{
    QFile f("/proc/" + pid + "/cmdline");
    if (pid.isEmpty() || !f.open(QIODevice::ReadOnly))
        return {};
    auto l = QString::fromLocal8Bit(f.readAll()).split(QChar(0));
    if (!l.isEmpty() && l.last().isEmpty())
        l.removeLast();
    return l;
}

static QString executableOf(const QString &pid)
{
    auto file = pid.isEmpty() ? QString() : QFileInfo("/proc/" + pid + "/exe").symLinkTarget();
    return file.remove(QRegularExpression(" \\(deleted\\)$")); // it was updated in the meantime
}

/// What a "pkexec [OPTIONS] [PROGRAM ARGUMENTS...]" starts. polkit does not tell it to us, so this reads the words as pkexec does.
static QStringList startedBy(const QStringList &pkexec)
{
    if (fileName(pkexec.value(0)) != "pkexec")
        return {};
    int i = 1;
    auto user = QByteArrayLiteral("root");
    for (; pkexec.value(i).startsWith('-'); ++i)
        if (pkexec[i] == "--user" || pkexec[i] == "-u")
            user = pkexec.value(++i).toLocal8Bit();
    if (fileName(pkexec.value(i)) == "env") // often used to pass the screen on: env DISPLAY=:0 PROGRAM
        for (int k = i + 1; k < pkexec.size(); ++k)
            if (!pkexec[k].contains('=') && !pkexec[k].startsWith('-')) {
                i = k;
                break;
            }
    auto command = pkexec.mid(i);
    if (command.isEmpty()) { // the shell of the user
        const auto *account = getpwnam(user.constData());
        command << (account ? QString::fromLocal8Bit(account->pw_shell) : QStringLiteral("/bin/bash"));
    }
    if (const auto found = findProgram(command[0]); !found.isEmpty())
        command[0] = found;
    return command;
}

/// The file that a process runs. For scripts that is the script and not its interpreter.
static QString fileOf(const QString &executable, const QStringList &command)
{
    static const QRegularExpression interpreters("^(python[0-9.]*|perl|ruby|node|bash|dash|sh|zsh|java|gjs.*|qml6?|electron.*)$");
    if (interpreters.match(fileName(executable)).hasMatch())
        for (const auto &a : command.mid(1)) {
            if (a.startsWith('/') && QFileInfo(a).isFile())
                return a;
            if (!a.startsWith('-'))
                break;
        }
    return executable;
}

/// The entry of the Start menu that starts this file
static KService::Ptr entryOf(const QString &file)
{
    const auto name = fileName(file);
    if (name.isEmpty())
        return {};
    if (name.startsWith("lin09-"))
        if (const auto s = KService::serviceByStorageId("org.lin09." + name.mid(6) + ".desktop"))
            return s;
    const auto found = KApplicationTrader::query([&](const KService::Ptr &s) {
        const auto program = KIO::DesktopExecParser::executablePath(s->exec());
        return program == file || fileName(program) == name;
    });
    for (const auto &s : found)
        if (!s->noDisplay())
            return s;
    return found.value(0);
}

/// Whoever made the package that a file belongs to. Its signature was checked when it was installed.
static QString publisherOf(const QString &file)
{
    if (!file.startsWith("/usr/") && !file.startsWith("/opt/") && !file.startsWith("/etc/"))
        return {};
    QProcess p;
    p.start("rpm", {"-qf", "--queryformat", "%{VENDOR}\n", file});
    if (!p.waitForFinished(4000) || p.exitCode() != 0)
        return {};
    const auto vendor = QString::fromUtf8(p.readAllStandardOutput()).section('\n', 0, 0).trimmed();
    return vendor == "(none)" ? QString() : vendor;
}

static QString originOf(const QString &file)
{
    if (!KFileMetaData::UserMetaData(file).originUrl().isEmpty())
        return "Downloaded from the Internet";
    const QStorageInfo drive(file);
    const auto system = QString::fromLatin1(drive.fileSystemType());
    if (system.startsWith("nfs") || system.startsWith("cifs") || system.startsWith("smb") || system.contains("fuse.sshfs") || system.contains("kio-fuse"))
        return "Network drive";
    auto device = QFileInfo("/sys/class/block/" + fileName(QString::fromLocal8Bit(drive.device()))).canonicalFilePath();
    for (; device.startsWith("/sys/devices/"); device = QFileInfo(device).path())
        if (firstLine(device + "/removable") == "1")
            return "Removable media on this computer";
    return "Hard drive on this computer";
}

Program programOf(const QString &action, const QHash<QString, QString> &details, const QString &iconName)
{
    Program p;
    const auto asker = details.value("polkit.subject-pid"), caller = details.value("polkit.caller-pid");
    const auto executable = executableOf(asker);
    // One of our programs asks for itself, also when it uses pkexec: Command Prompt starts a shell that way.
    const bool own = executable.startsWith("/usr/bin/lin09-") || executable.startsWith("/usr/libexec/lin09-");
    QString file;
    if (action == "org.lin09.asadmin") {
        // lin09-asadmin WAYLAND DISPLAY XAUTHORITY FOLDER PROGRAM ARGS...
        const auto all = argumentsOf(caller);
        p.command = all.mid(all.indexOf("/usr/libexec/lin09-asadmin") + 5);
        file = fileOf(p.command.value(0), p.command);
    } else if (action == "org.freedesktop.policykit.exec" && !own) {
        p.command = caller.isEmpty() ? QStringList{details.value("program")} : startedBy(argumentsOf(caller)); // empty: lin09-uac --try
        file = fileOf(p.command.value(0), p.command);
    } else {
        p.command = argumentsOf(asker);
        file = fileOf(executable, p.command);
        // A shell between a program and pkexec says nothing. What it starts does.
        if (const auto started = startedBy(argumentsOf(caller)); !started.isEmpty() && (file.isEmpty() || QStringList{"sh", "bash", "systemd"}.contains(fileName(file))))
            p.command = started, file = fileOf(started[0], started);
        // the desktop itself, for example the notification area
        if (fileName(file) == "plasmashell")
            p.name = "Lin09 Desktop", p.icon = icon("user-desktop");
    }

    // a program from Flathub in its sandbox
    const QSettings sandbox("/proc/" + asker + "/root/.flatpak-info", QSettings::IniFormat);
    if (const auto id = sandbox.value("Application/name").toString(); !id.isEmpty()) {
        if (const auto s = KService::serviceByStorageId(id + ".desktop"))
            p.name = s->name(), p.icon = QIcon::fromTheme(s->icon());
        p.publisher = "Flathub";
        p.origin = "Hard drive on this computer";
    } else {
        // Wine shows the Windows program as the name of its process
        const bool windows = fileName(file).startsWith("wine");
        if (windows && !p.command.isEmpty())
            p.name = p.command[0].section(QRegularExpression("[\\\\/]"), -1);
        else if (p.name.isEmpty())
            if (const auto s = entryOf(file))
                p.name = s->name(), p.icon = QIcon::fromTheme(s->icon());
        p.publisher = windows ? QString() : publisherOf(file);
        p.origin = originOf(file);
    }
    if (p.name.isEmpty())
        p.name = file.isEmpty() ? QStringLiteral("Unknown") : fileName(file);
    if (p.icon.isNull())
        p.icon = icon(iconName, "application-x-executable");
    return p;
}
