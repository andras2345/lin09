// SPDX-License-Identifier: GPL-2.0-or-later
#include "app.h"
#include <KDBusService>
#include <KIconTheme>
#include <KSharedConfig>
#include <KWaylandExtras>
#include <QDateTime>
#include <QDir>
#include <QLocale>
#include <QRegularExpression>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QUrl>
#include <QWidget>
#include <wayland-client.h>

namespace Lin09
{
QObject *dialogFrames(QObject *parent);

App::App(int &argc, char **argv, const AppInfo &info) : QApplication((KIconTheme::initTheme(), argc), argv), m_info(info)
{
    setOrganizationDomain("lin09.org");
    setApplicationName("lin09-" + info.id);
    setApplicationVersion("1.0");
    setDesktopFileName("org.lin09." + info.id);
    setWindowIcon(icon("org.lin09." + info.id));
    installEventFilter(dialogFrames(this));
    // The session names org.lin09.screens here, for the lock screen and the screen of Ctrl+Alt+Del. Whoever starts
    // plasmashell from one of our programs, such as the Command Prompt, needs Plasma's own package.
    qputenv("PLASMA_DEFAULT_SHELL", "org.kde.plasma.desktop");
    if (info.unique) {
        // the service name comes from domain and name: org.lin09.<id>
        setApplicationName(info.id);
        auto service = new KDBusService(KDBusService::Unique | KDBusService::NoExitOnFailure, this);
        setApplicationName("lin09-" + info.id);
        connect(service, &KDBusService::activateRequested, this, [this](const QStringList &args, const QString &dir) { Q_EMIT started(args.mid(1), dir); });
        connect(service, &KDBusService::openRequested, this, [this](const QList<QUrl> &urls) {
            QStringList l;
            for (const QUrl &u : urls)
                l << u.toString();
            Q_EMIT started(l, {});
        });
    }
}

QStringList App::files(const QStringList &args, const QString &dir) const
{
    QStringList l;
    for (const QString &a : args) {
        if (a.startsWith('-') && a.size() > 1)
            continue;
        const QUrl u = QUrl::fromUserInput(a, dir.isEmpty() ? QDir::currentPath() : dir, QUrl::AssumeLocalFile);
        l << (u.isLocalFile() ? u.toLocalFile() : u.toString());
    }
    return l;
}

KConfigGroup App::config(const QString &group) { return KSharedConfig::openConfig(applicationName() + "rc")->group(group); }

QIcon icon(const QString &name, const QString &other)
{
    QIcon i = QIcon::fromTheme(name);
    return i.isNull() && !other.isEmpty() ? QIcon::fromTheme(other) : i;
}

QString sizeText(qint64 b)
{
    static const char *u[] = {"bytes", "KB", "MB", "GB", "TB", "PB"};
    double v = b;
    int i = 0;
    while (v >= 1024 && i < 5)
        v /= 1024, i++;
    return (i == 0 ? QString::number(b) : QString::number(v, 'f', v < 10 ? 2 : v < 100 ? 1 : 0)) + " " + u[i];
}

QString dateText(const QDate &d)
{
    static const QRegularExpression two("(?<!y)yy(?!y)");
    QString f = QLocale().dateFormat(QLocale::ShortFormat);
    return d.isValid() ? QLocale().toString(d, f.replace(two, "yyyy")) : QString();
}
QString dateText(const QDateTime &t)
{
    const QDateTime l = t.toLocalTime();
    return l.isValid() ? dateText(l.date()) + " " + QLocale().toString(l.time(), QLocale::ShortFormat) : QString();
}

bool isDark(const QWidget *w) { return (w ? w->palette() : QApplication::palette()).color(QPalette::Window).lightness() < 110; }
QColor blue() { return isDark(nullptr) ? QColor(0x9cc8ff) : QColor(0x003399); }
QColor linkBlue() { return isDark(nullptr) ? QColor(0x7db8f5) : QColor(0x0066cc); }

QFont big(qreal factor, bool bold)
{
    QFont f = QApplication::font();
    if (f.pointSizeF() > 0)
        f.setPointSizeF(f.pointSizeF() * factor);
    else
        f.setPixelSize(qRound(f.pixelSize() * factor));
    f.setBold(bold);
    return f;
}

QString findProgram(const QString &name) { return QStandardPaths::findExecutable(name); }

/// The right to bring a window to the front, for the program that is started next: its window may be open already, behind
/// others. KWin gives this right only to the window in use. Without it the program's button in the taskbar flashes instead.
static QString rightToFront()
{
    auto *wayland = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    if (!wayland || !qGuiApp->focusWindow())
        return {};
    const auto token = KWaylandExtras::xdgActivationToken(qGuiApp->focusWindow(), QString());
    wl_display_roundtrip(wayland->display()); // some programs end right after run(): so wait for the answer here
    return token.isResultReadyAt(0) ? token.result() : QString();
}

bool run(const QString &program, const QStringList &args)
{
    QProcess p;
    if (program == "pkexec") { // it refuses to work without a living parent
        p.setProgram("/bin/sh");
        p.setArguments(QStringList{"-c", "pkexec \"$@\"; exit $?", "sh"} + args);
    } else {
        p.setProgram(program);
        p.setArguments(args);
        if (const auto right = rightToFront(); !right.isEmpty()) {
            auto e = QProcessEnvironment::systemEnvironment();
            e.insert("XDG_ACTIVATION_TOKEN", right);
            p.setProcessEnvironment(e);
        }
    }
    p.setWorkingDirectory(QDir::homePath());
    p.setStandardOutputFile(QProcess::nullDevice());
    p.setStandardErrorFile(QProcess::nullDevice());
    return p.startDetached();
}
}
