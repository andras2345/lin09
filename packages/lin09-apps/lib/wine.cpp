// SPDX-License-Identifier: GPL-2.0-or-later
#include "wine.h"
#include "system.h"
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QPointer>
#include <QProcess>
#include <QRegularExpression>
#include <QTimer>
#include <memory>
#include <utility>

namespace Lin09::Wine
{
namespace
{
constexpr char settings[] = "/usr/share/lin09/windowsprograms.reg";
QString mark() { return folder() + "/.lin09"; } ///< tells that the settings are in

/// "C:\Program Files\7-Zip\7zFM.exe,0" as a file of Lin09, whatever the case of its letters is
QString unixPath(QString path)
{
    static const QRegularExpression number(",-?\\d+$");
    path = path.remove('"').remove(number).replace('\\', '/').trimmed();
    if (path.size() < 3 || path[1] != ':')
        return {};
    QString at = folder() + "/dosdevices/" + path.left(2).toLower();
    for (const auto &part : path.mid(3).split('/', Qt::SkipEmptyParts)) {
        if (!QFileInfo::exists(at + "/" + part)) {
            const auto all = QDir(at).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot);
            const auto i = std::find_if(all.begin(), all.end(), [&part](const QString &x) { return x.compare(part, Qt::CaseInsensitive) == 0; });
            if (i == all.end())
                return {};
            at += "/" + *i;
        } else {
            at += "/" + part;
        }
    }
    return at;
}
/// The registry writes other letters as \x and their number
QString plain(const QString &s)
{
    QString r;
    for (int i = 0; i < s.size(); ++i) {
        if (s[i] != '\\' || i + 1 == s.size()) {
            r += s[i];
            continue;
        }
        const QChar c = s[++i];
        if (c == 'x') {
            int n = 0, digits = 0;
            for (bool ok = true; digits < 4 && i + 1 < s.size(); ++digits, ++i) {
                const int d = QStringView(s).mid(i + 1, 1).toInt(&ok, 16);
                if (!ok)
                    break;
                n = n * 16 + d;
            }
            r += QChar(n);
        } else {
            r += c == 'n' ? QChar('\n') : c == 'r' ? QChar('\r') : c == 't' ? QChar('\t') : c;
        }
    }
    return r;
}

void readPrograms(const QString &file, QList<Program> &l)
{
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly))
        return;
    static const QByteArray place = R"(Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\)";
    Program p;
    bool inside = false, hidden = false;
    const auto done = [&] {
        // Wine's own parts are not the user's
        if (inside && !hidden && !p.name.isEmpty() && !p.name.startsWith("Wine Mono") && !p.name.startsWith("Wine Gecko"))
            l << p;
        p = {}, inside = hidden = false;
    };
    while (!f.atEnd()) {
        const QByteArray line = f.readLine().trimmed();
        if (line.startsWith('[')) {
            done();
            const auto from = line.indexOf(place), to = line.lastIndexOf(']');
            if (from < 0 || to < 0)
                continue;
            const auto key = line.mid(from + place.size(), to - from - place.size());
            if (key.isEmpty() || key.contains(R"(\\)"))
                continue;
            inside = true;
            p.key = plain(QString::fromUtf8(key));
            p.date = QDateTime::fromSecsSinceEpoch(line.mid(to + 1).trimmed().toLongLong());
            continue;
        }
        const auto middle = line.indexOf("\"=");
        if (!inside || !line.startsWith('"') || middle < 0)
            continue;
        const auto name = QString::fromUtf8(line.mid(1, middle - 1)).toLower();
        const auto value = QString::fromUtf8(line.mid(middle + 2));
        const auto text = value.startsWith('"') ? plain(value.mid(1, value.size() - 2)) : QString();
        const qint64 count = value.startsWith("dword:") ? value.mid(6).toLongLong(nullptr, 16) : 0;
        if (name == "displayname")
            p.name = text;
        else if (name == "publisher")
            p.publisher = text;
        else if (name == "displayversion")
            p.version = text;
        else if (name == "comments")
            p.about = text;
        else if (name == "urlinfoabout" || (name == "helplink" && p.web.isEmpty()))
            p.web = text.startsWith("http") ? text : QString();
        else if (name == "displayicon")
            p.icon = unixPath(text);
        else if (name == "uninstallstring") {
            // Wine writes the registry only now and then, but without its uninstaller the program is gone
            static const QRegularExpression program("^\"?([a-z]:\\\\[^\"]*?\\.exe)", QRegularExpression::CaseInsensitiveOption);
            if (const auto m = program.match(text); m.hasMatch() && unixPath(m.captured(1)).isEmpty())
                hidden = true;
        }
        else if (name == "estimatedsize")
            p.size = count * 1024;
        else if (name == "windowsinstaller")
            p.package = count;
        else if ((name == "systemcomponent" && count) || name == "parentkeyname")
            hidden = true;
    }
    done();
}

int filesIn(const QString &folder)
{
    int n = 0;
    for (QDirIterator i(folder, QDir::Files); i.hasNext(); i.next())
        ++n;
    return n;
}
/// Whether Wine has put all its parts into the folder. It goes by the alphabet, so the last one tells.
bool complete()
{
    const QString windows = folder() + "/drive_c/windows/";
    for (const auto &[place, kind] : {std::pair{"system32/", "x86_64-windows"}, std::pair{"syswow64/", "i386-windows"}})
        for (const QString wine : {"/usr/lib64/wine-wow64/wine/", "/usr/lib64/wine/", "/usr/lib/wine/"}) {
            const auto parts = QDir(wine + kind).entryList({"x*.dll"}, QDir::Files, QDir::Name);
            if (!parts.isEmpty() && !QFileInfo::exists(windows + place + parts.last()))
                return false;
        }
    return true;
}
/// Wine without its windows, and without a program of its own for every kind of file
QProcessEnvironment quiet()
{
    auto e = QProcessEnvironment::systemEnvironment();
    e.insert("WINEDEBUG", "-all");
    e.insert("WINEDLLOVERRIDES", "winemenubuilder.exe=d");
    e.remove("DISPLAY");
    e.remove("WAYLAND_DISPLAY");
    return e;
}
void runQuietly(QObject *context, const QStringList &args, std::function<void(int code, const QString &output)> then)
{
    auto *p = processOf(context);
    p->setProcessEnvironment(quiet());
    p->setProcessChannelMode(QProcess::MergedChannels);
    p->setWorkingDirectory(QDir::homePath());
    QObject::connect(p, &QProcess::finished, context, [p, then](int code) {
        p->deleteLater();
        then(code, QString::fromUtf8(p->readAll()).trimmed());
    });
    QObject::connect(p, &QProcess::errorOccurred, context, [p, then](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            p->deleteLater(), then(127, p->errorString());
    });
    p->start("wine", args);
}
/// Waits for the end of Wine's server, which comes a few seconds after its last program. While it runs without a screen, a
/// program that starts gets no window. The first start of Wine works on in the background when it takes more than five
/// minutes, so only a server that has nothing left to do is ended.
void settle(QObject *context, std::function<void()> then)
{
    static const QString script = "n=0; until timeout 30 wineserver -w; do n=$((n+1)); "
                                  "[ $n -lt 60 ] && pgrep -u $(id -u) -f '[s]etupapi,Install|[w]ineboot|[m]siexec|[a]ppwiz.cpl' > /dev/null && continue; "
                                  "wineserver -k; break; done";
    runLater(context, "sh", {"-c", script}, [then](int, const QString &) { then(); });
}
/// Makes the folder with drive C:, or makes it whole when that was cut off
void boot(QObject *context, bool again, std::function<void(const QString &output)> then)
{
    runQuietly(context, {"wineboot", again ? "--update" : "--init"}, [=](int, const QString &out) {
        settle(context, [=] {
            if (!again && !complete())
                return boot(context, true, then);
            then(out);
        });
    });
}
}

bool there() { return !findProgram("wine").isEmpty(); }
QString folder()
{
    const auto other = qEnvironmentVariable("WINEPREFIX");
    return other.isEmpty() ? QDir::homePath() + "/.wine" : other;
}
bool ready() { return QFileInfo::exists(mark()) && QFileInfo::exists(folder() + "/system.reg"); }

void install(QObject *context, Progress progress, Then then)
{
    installPackages(context, {"wine"}, [progress](qreal v, const QString &t) { progress(.95 * v, t); }, [=](const QString &e) {
        if (!there())
            return then(e.isEmpty() ? QStringLiteral("The package manager has not installed it.") : e);
        prepare(context, [progress](qreal v, const QString &) { progress(.95 + .05 * v, "Preparing it for the first use"); }, then);
    });
}

void prepare(QObject *context, Progress progress, Then then)
{
    if (ready())
        return then({});
    const auto begun = folder() + "/.lin09-begun"; // there while the folder is only half made
    const auto finish = [=](const QString &e) {
        if (e.isEmpty()) {
            QFile::remove(begun);
            if (QFile f(mark()); f.open(QIODevice::WriteOnly))
                f.write("Lin09 has set this folder up. The settings are in /usr/share/lin09/windowsprograms.reg.\n");
            progress(1, {});
        }
        then(e);
    };
    const auto lastLines = [](const QString &out, const QString &instead) { return out.isEmpty() ? instead : out.section('\n', -3); };
    if (QFileInfo::exists(folder() + "/system.reg") && !QFileInfo::exists(begun)) {
        // The user had it before. Programs may be running in it, so only the settings are added.
        progress(.5, "Setting it up");
        runLater(context, "wine", {"regedit", "/S", settings}, [=](int code, const QString &out) { finish(code ? lastLines(out, "Wine did not take its settings.") : QString()); });
        return;
    }
    const bool again = QFileInfo::exists(begun);
    QDir().mkpath(folder());
    if (QFile f(begun); !f.open(QIODevice::WriteOnly))
        return then(folder() + ": " + f.errorString());
    progress(0, "Making drive C:");
    // Wine puts a file for each of its parts there, so their number tells how far it is
    auto *watch = new QTimer(context);
    static constexpr int all = 1650;
    QObject::connect(watch, &QTimer::timeout, context, [progress] {
        const auto windows = folder() + "/drive_c/windows/";
        progress(qMin(.9, .9 * (filesIn(windows + "system32") + filesIn(windows + "syswow64")) / all), "Making drive C:");
    });
    if (!again)
        watch->start(400);
    boot(context, again, [=](const QString &out) {
        watch->deleteLater();
        if (!QFileInfo(folder() + "/drive_c/windows").isDir())
            return finish(lastLines(out, QStringLiteral("Wine could not make its folder %1.").arg(folder())));
        progress(.93, "Setting it up");
        runQuietly(context, {"regedit", "/S", settings}, [=](int code, const QString &out) {
            if (code)
                return finish(lastLines(out, "Wine did not take its settings."));
            progress(.97, "Setting it up");
            settle(context, [=] { finish({}); });
        });
    });
}

QStringList command(const QString &file, const QStringList &args)
{
    // "start" opens a file in the way of the Windows Explorer: programs, installation files, batch files and shortcuts
    return QStringList{"wine", "start", "/unix", file} + args;
}

QList<Program> programs()
{
    QList<Program> l;
    readPrograms(folder() + "/system.reg", l);
    readPrograms(folder() + "/user.reg", l);
    return l;
}

void uninstall(QObject *context, const Program &p, Then then)
{
    // The registry has a command for packages too, but it opens their setup once more
    runLater(context, "wine", p.package ? QStringList{"msiexec", "/x", p.key, "/qn"} : QStringList{"uninstaller", "--remove", p.key}, [then](int code, const QString &out) {
        then(!code ? QString() : out.isEmpty() ? QStringLiteral("Wine reports the error %1.").arg(code) : out.section('\n', -3));
    });
}

// Wine does it by itself too, but only when it starts for the next time
void tidyMenu(QObject *context) { runLater(context, "wine", {"winemenubuilder.exe", "-r"}); }
}
