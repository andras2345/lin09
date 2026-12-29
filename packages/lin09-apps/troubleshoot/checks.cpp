// SPDX-License-Identifier: GPL-2.0-or-later
#include "checks.h"
#include "system.h"
#include <QHash>
#include <QProcess>

QList<Check> checksOf(const QString &id)
{
    static const QHash<QString, std::function<QList<Check>()>> all{
        {"sound", [] { return audioChecks(false); }}, {"recording", [] { return audioChecks(true); }}, {"printer", printerChecks}, {"devices", deviceChecks}, {"bluetooth", bluetoothChecks},
        {"internet", internetChecks}, {"sharing", sharingChecks}, {"update", updateChecks}, {"taskbar", taskbarChecks}, {"startmenu", startMenuChecks}, {"windowsprograms", windowsChecks},
        {"aero", aeroChecks}, {"power", powerChecks}, {"performance", performanceChecks}, {"maintenance", maintenanceChecks}, {"search", searchChecks},
    };
    const auto f = all.value(id);
    return f ? f() : QList<Check>();
}

Work now(std::function<QString()> f)
{
    return [f](QObject *, Answer answer, Progress) { answer(f()); };
}

void ask(QObject *context, const QString &program, const QStringList &args, std::function<void(int, const QString &)> then)
{
    auto *p = Lin09::processOf(context);
    auto e = QProcessEnvironment::systemEnvironment();
    e.insert("LC_ALL", "C.UTF-8");
    p->setProcessEnvironment(e);
    p->setProcessChannelMode(QProcess::MergedChannels);
    QObject::connect(p, &QProcess::finished, context, [p, then](int code, QProcess::ExitStatus s) {
        p->deleteLater();
        then(s == QProcess::CrashExit ? 128 : code, QString::fromUtf8(p->readAll()).trimmed());
    });
    QObject::connect(p, &QProcess::errorOccurred, context, [p, then](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            p->deleteLater(), then(127, p->errorString());
    });
    p->start(program, args);
}

Work command(const QString &program, const QStringList &args, std::function<QString(int, const QString &)> judge)
{
    return [=](QObject *context, Answer answer, Progress) {
        ask(context, program, args, [=](int code, const QString &out) {
            if (judge)
                answer(judge(code, out));
            else
                answer(!code ? QString() : out.isEmpty() ? QStringLiteral("Error %1").arg(code) : out.section('\n', -1).left(300));
        });
    };
}

QString plural(int n, const QString &one, const QString &many) { return QString::number(n) + ' ' + (n == 1 ? one : many.isEmpty() ? one + 's' : many); }
