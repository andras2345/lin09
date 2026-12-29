// SPDX-License-Identifier: GPL-2.0-or-later
#include "admin.h"
#include <QUrl>
#include <KIO/DesktopExecParser>
#include <KService>
#include <KServiceAction>
#include <QDir>
#include <QFile>

namespace Lin09
{
bool runAsAdmin(const QString &program, const QStringList &args, const QString &dir)
{
    auto screen = qEnvironmentVariable("WAYLAND_DISPLAY", "wayland-0");
    if (!screen.startsWith('/'))
        screen = qEnvironmentVariable("XDG_RUNTIME_DIR") + "/" + screen;
    return run("pkexec", QStringList{"/usr/libexec/lin09-asadmin", screen, qEnvironmentVariable("DISPLAY"), qEnvironmentVariable("XAUTHORITY"), dir.isEmpty() ? QDir::homePath() : dir, program} + args);
}

Notify notifyLevel()
{
    QFile f("/etc/lin09/uac");
    bool ok = false;
    const int level = f.open(QIODevice::ReadOnly) ? f.readAll().trimmed().toInt(&ok) : 0;
    return ok && level >= 0 && level <= int(Notify::Always) ? Notify(level) : Notify::Programs;
}

bool runServiceAsAdmin(const QString &file)
{
    const KService::Ptr s = file.startsWith('/') ? KService::Ptr(new KService(file)) : KService::serviceByStorageId(file);
    if (!s || !s->isValid())
        return false;
    // some programs have their own way
    for (const auto &a : s->actions())
        if (a.name() == "admin")
            if (auto l = KIO::DesktopExecParser(*s, {}).resultingArguments(); !l.isEmpty())
                return run(l[0], a.exec().split(' ', Qt::SkipEmptyParts).mid(1));
    auto l = KIO::DesktopExecParser(*s, {}).resultingArguments();
    if (l.isEmpty())
        return false;
    if (s->terminal())
        return run("lin09-commandprompt", QStringList{"-e", "pkexec"} + l);
    const auto program = l.takeFirst();
    return runAsAdmin(program.startsWith('/') ? program : findProgram(program), l, s->workingDirectory());
}
}
