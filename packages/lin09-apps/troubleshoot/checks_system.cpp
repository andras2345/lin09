// SPDX-License-Identifier: GPL-2.0-or-later
// Taskbar, Start menu, Windows programs, Aero, power, speed and maintenance
#include "checks.h"
#include "system.h"
#include "wine.h"
#include <KApplicationTrader>
#include <KConfigGroup>
#include <KDesktopFile>
#include <KService>
#include <KSharedConfig>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QTimer>
#include <QUrl>
#include <algorithm>
#include <memory>
#include <unistd.h>

using namespace Lin09;

// ---------------------------------------------------------------- the desktop

/// Asks a program of the user's desktop, but not for longer than a few seconds
static void quick(QObject *context, const Bus &b, const QString &interface, const QString &method, const QVariantList &args, std::function<void(bool ok, const QString &answer)> then)
{
    auto m = QDBusMessage::createMethodCall(b.service, b.path, interface, method);
    m.setArguments(args);
    auto *w = new QDBusPendingCallWatcher(b.bus().asyncCall(m, 6000), context);
    QObject::connect(w, &QDBusPendingCallWatcher::finished, context, [w, then] {
        w->deleteLater();
        const auto r = w->reply();
        const bool ok = r.type() == QDBusMessage::ReplyMessage;
        then(ok, ok ? r.arguments().value(0).toString() : r.errorMessage());
    });
}
static const Bus &shell()
{
    static const Bus b{"org.kde.plasmashell", "/PlasmaShell", true};
    return b;
}
/// Runs a script in the desktop program; @p then gets what it prints
static void script(QObject *context, const QString &code, std::function<void(bool ok, const QString &answer)> then) { quick(context, shell(), "org.kde.PlasmaShell", "evaluateScript", {code}, then); }

static Check desktopAnswers()
{
    return {
        .doing = "Checking the program that shows the desktop",
        .problem = "The desktop and the taskbar do not react",
        .look = [](QObject *o, Answer answer, Progress) {
            quick(o, shell(), "org.kde.PlasmaShell", "color", {}, [=](bool ok, const QString &) { answer(ok ? QString() : QStringLiteral("The program that shows them does not answer.")); });
        },
        .fixing = "Starting the desktop again",
        .fix = [](QObject *o, Answer answer, Progress) {
            Units::act(o, "plasma-plasmashell.service", "Restart", true, [=](const QString &e) { QTimer::singleShot(4000, o, [=] { answer(e); }); });
        },
        .advice = "Save your work, log off and log on again.",
        .essential = true,
    };
}
/// Runs only when it is the user's wish: it helps against something that no program can see
static Check offer(const QString &problem, const QString &question, const QString &fixing, Work fix)
{
    return {.doing = {}, .problem = problem, .look = now([] { return QStringLiteral("-"); }), .fixing = fixing, .fix = fix, .question = question, .offer = true};
}
static Check freshPictures()
{
    return offer("Icons that look wrong or are missing", "If icons look wrong or are missing, Lin09 can throw away its store of small pictures and make them again. New ones are made when programs start.", "Throwing away the store of small pictures", now([] {
                     const auto dir = QDir(QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation));
                     const auto all = dir.entryList({"icon-cache.kcache", "plasma_theme_*.kcache", "ksvg-elements"}, QDir::Files);
                     for (const auto &f : all)
                         QFile::remove(dir.filePath(f));
                     return QString();
                 }));
}

// ---------------------------------------------------------------- taskbar

static constexpr char taskbarParts[] = R"(
const need = ["org.lin09.startmenu", "org.lin09.taskbar", "org.lin09.tray", "org.lin09.clock", "org.lin09.showdesktop"];
const types = p => p.widgets().map(w => w.type);
const all = panels(), bar = all.find(p => types(p).includes("org.lin09.taskbar")) || all[0];
)";

QList<Check> taskbarChecks()
{
    QList<Check> l{desktopAnswers()};
    l << Check{
        .doing = "Checking the parts of the taskbar",
        .problem = "Parts of the taskbar are missing",
        .look = [](QObject *o, Answer answer, Progress) {
            script(o, QString::fromLatin1(taskbarParts) + R"(print(bar ? need.filter(n => !types(bar).includes(n)).join(" ") : "all");)", [=](bool ok, const QString &r) {
                static const QHash<QString, QString> names{{"org.lin09.startmenu", "the Start button"}, {"org.lin09.taskbar", "the buttons of the programs"}, {"org.lin09.tray", "the notification area"}, {"org.lin09.clock", "the clock"}, {"org.lin09.showdesktop", "the Show desktop button"}};
                if (!ok || r.trimmed().isEmpty())
                    return answer({});
                if (r.trimmed() == "all")
                    return answer("There is no taskbar.");
                QStringList missing;
                for (const auto &n : r.simplified().split(' '))
                    missing << names.value(n, n);
                answer("Missing: " + missing.join(", "));
            });
        },
        .fixing = "Putting the missing parts back",
        .fix = [](QObject *o, Answer answer, Progress) {
            script(o, QString::fromLatin1(taskbarParts) + R"(
let to = bar;
if (!to) {
    to = new Panel;
    to.location = "bottom"; to.height = 40; to.floating = false; to.floatingApplets = true;
    to.lengthMode = "fill"; to.opacity = "translucent"; to.hiding = "none";
}
for (const n of need)
    if (!types(to).includes(n))
        to.addWidget(n);
// in their usual order, with what the user has added behind the programs
const place = w => { const i = need.indexOf(w.type); return i < 0 ? 1.5 : i; };
to.widgets().sort((a, b) => place(a) - place(b) || a.index - b.index).forEach((w, i) => { w.index = i; });
)",
                   [=](bool ok, const QString &r) { QTimer::singleShot(1500, o, [=] { answer(ok ? QString() : r); }); });
        },
        .question = "Lin09 puts the missing parts back in their usual places. Everything else on the taskbar stays as it is.",
        .advice = "Right-click the taskbar to see its settings.",
        .link = "taskbar",
        .linkText = "Open Taskbar and Start Menu",
    };
    l << Check{
        .doing = "Checking where the taskbar is",
        .problem = "The taskbar hides itself",
        .look = [](QObject *o, Answer answer, Progress) {
            script(o, QString::fromLatin1(taskbarParts) + R"(print(bar && bar.hiding !== "none" ? "hides" : "");)", [=](bool ok, const QString &r) {
                answer(ok && r.contains("hides") ? QStringLiteral("It shows only when the pointer is at the edge of the screen.") : QString());
            });
        },
        .fixing = "Showing the taskbar all the time",
        .fix = [](QObject *o, Answer answer, Progress) { script(o, QString::fromLatin1(taskbarParts) + R"(bar.hiding = "none";)", [=](bool ok, const QString &r) { answer(ok ? QString() : r); }); },
        .question = "The taskbar stays visible all the time.",
        .link = "taskbar",
        .linkText = "Open Taskbar and Start Menu",
    };
    static constexpr char pins[] = R"(
const w = bar && bar.widgets().find(w => w.type === "org.lin09.taskbar");
if (w) w.currentConfigGroup = ["General"];
)";
    const auto gone = [](const QString &list) {
        QStringList bad;
        for (const auto &e : list.trimmed().split(',', Qt::SkipEmptyParts)) {
            const auto name = e.section('?', 0, 0);
            const bool there = name.startsWith("applications:") ? KService::serviceByStorageId(name.mid(13)) != nullptr : name.startsWith("file:") ? QFileInfo::exists(QUrl(name).toLocalFile()) : true;
            if (!there)
                bad << e;
        }
        return bad;
    };
    const auto list = [gone](QObject *o, std::function<void(bool, const QString &)> then) {
        script(o, QString::fromLatin1(taskbarParts) + pins + R"(print(w ? [].concat(w.readConfig("launchers", "")).join(",") : "");)", then);
    };
    l << Check{
        .doing = "Checking the pinned programs",
        .problem = "The taskbar has buttons of programs that are gone",
        .look = [=](QObject *o, Answer answer, Progress) {
            list(o, [=](bool ok, const QString &r) {
                QStringList names;
                for (const auto &e : ok ? gone(r) : QStringList())
                    names << e.section('/', -1).section(':', -1).remove(".desktop");
                answer(names.join(", "));
            });
        },
        .fixing = "Removing the empty buttons",
        .fix = [=](QObject *o, Answer answer, Progress) {
            list(o, [=](bool ok, const QString &r) {
                if (!ok)
                    return answer(r);
                auto keep = r.trimmed().split(',', Qt::SkipEmptyParts);
                for (const auto &e : gone(r))
                    keep.removeAll(e);
                for (auto &e : keep)
                    e = '"' + QString(e).replace('\\', "\\\\").replace('"', "\\\"") + '"';
                script(o, QString::fromLatin1(taskbarParts) + pins + "if (w) { w.writeConfig(\"launchers\", [" + keep.join(", ") + "]); w.reloadConfig(); }", [=](bool ok, const QString &r) { answer(ok ? QString() : r); });
            });
        },
        .advice = "Right-click such a button and click \"Unpin this program from taskbar\".",
    };
    l << freshPictures();
    return l;
}

// ---------------------------------------------------------------- Start menu

/// Files of programs that the Start menu should show, and that KDE's list of programs does not have
static QStringList unknownPrograms()
{
    QStringList missing, seen;
    for (const auto &dir : QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation))
        for (QDirIterator i(dir, {"*.desktop"}, QDir::Files, QDirIterator::Subdirectories); i.hasNext();) {
            const auto file = i.next();
            const auto id = QDir(dir).relativeFilePath(file).replace('/', '-');
            if (seen.contains(id)) // one in an earlier folder counts
                continue;
            seen << id;
            const KDesktopFile f(file);
            if (f.desktopGroup().readEntry("Hidden", false) || f.noDisplay() || !f.hasApplicationType() || !f.tryExec())
                continue;
            if (!KService::serviceByMenuId(id))
                missing << f.readName();
        }
    return missing;
}
/// Own entries of the user whose program is gone
static QHash<QString, QString> deadEntries(const QString &folder)
{
    QHash<QString, QString> dead; // file and name
    for (QDirIterator i(folder, {"*.desktop"}, QDir::Files, QDirIterator::Subdirectories); i.hasNext();) {
        const auto file = i.next();
        const KDesktopFile f(file);
        if (f.hasLinkType()) {
            const QUrl to(f.readUrl());
            if (to.isLocalFile() && !QFileInfo::exists(to.toLocalFile()))
                dead[file] = f.readName();
            continue;
        }
        if (!f.hasApplicationType())
            continue;
        auto program = f.desktopGroup().readEntry("Exec", QString()).trimmed();
        program = program.startsWith('"') ? program.section('"', 1, 1) : program.section(' ', 0, 0);
        if (!program.isEmpty() && (program.startsWith('/') ? !QFileInfo::exists(program) : findProgram(program).isEmpty()))
            dead[file] = f.readName().isEmpty() ? QFileInfo(file).completeBaseName() : f.readName();
    }
    return dead;
}
static Work toRecycleBin(std::function<QStringList()> files)
{
    return [files](QObject *o, Answer answer, Progress) {
        const auto l = files();
        if (l.isEmpty())
            return answer({});
        ask(o, "gio", QStringList{"trash"} + l, [=](int code, const QString &out) { answer(code ? out : QString()); });
    };
}
static Work rebuildLists()
{
    return [](QObject *o, Answer answer, Progress) {
        ask(o, "kbuildsycoca6", {"--noincremental"}, [=](int code, const QString &out) {
            KSharedConfig::openConfig()->reparseConfiguration();
            QTimer::singleShot(500, o, [=] { answer(code ? out.section('\n', -1) : QString()); });
        });
    };
}
static KConfigGroup defaults() { return KSharedConfig::openConfig("mimeapps.list", KConfig::NoGlobals, QStandardPaths::GenericConfigLocation)->group("Default Applications"); }

QList<Check> startMenuChecks()
{
    QList<Check> l{desktopAnswers()};
    l << Check{
        .doing = "Checking the list of programs",
        .problem = "Programs are missing in the Start menu",
        .look = now([] { return unknownPrograms().join(", "); }),
        .fixing = "Building the list of programs again",
        .fix = rebuildLists(),
        .advice = "Log off and log on again. If the program is still missing, install it again with Get Programs.",
        .link = "run:lin09-getprograms",
        .linkText = "Open Get Programs",
    };
    const auto own = QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation);
    l << Check{
        .doing = "Looking for entries without a program",
        .problem = "The Start menu has entries whose program is gone",
        .look = now([own] { return QStringList(deadEntries(own).values()).join(", "); }),
        .fixing = "Removing the empty entries",
        .fix = [own](QObject *o, Answer answer, Progress p) {
            toRecycleBin([own] { return QStringList(deadEntries(own).keys()); })(o, [=](const QString &e) { e.isEmpty() ? rebuildLists()(o, answer, p) : answer(e); }, p);
        },
        .question = "The entries go to the Recycle Bin.",
    };
    const auto gone = [] {
        QStringList kinds;
        const auto g = defaults();
        for (const auto &kind : g.keyList()) {
            const auto programs = g.readXdgListEntry(kind);
            if (!programs.isEmpty() && std::none_of(programs.begin(), programs.end(), [](const QString &p) { return KService::serviceByStorageId(p) != nullptr; }))
                kinds << kind;
        }
        return kinds;
    };
    l << Check{
        .doing = "Checking which programs open your files",
        .problem = "Files are set to open with a program that is gone",
        .look = now([gone] {
            const auto n = gone().size();
            return n ? plural(n, "kind of file", "kinds of files") : QString();
        }),
        .fixing = "Giving these files another program",
        .fix = [gone](QObject *o, Answer answer, Progress p) {
            auto g = defaults();
            for (const auto &kind : gone())
                g.deleteEntry(kind);
            g.config()->sync();
            rebuildLists()(o, answer, p);
        },
        .advice = "Choose the programs yourself.",
        .link = "defaults",
        .linkText = "Open Default Programs",
    };
    l << offer("Programs or kinds of files that the desktop shows wrongly", "If a new program does not show in the Start menu, or files have a wrong icon or kind, Lin09 can build its lists of programs and kinds of files again.", "Building the lists again", rebuildLists());
    l << freshPictures();
    return l;
}

// ---------------------------------------------------------------- Windows programs

QList<Check> windowsChecks()
{
    static const QStringList kinds{"application/vnd.microsoft.portable-executable", "application/vnd.ms-msi", "application/x-ms-dos-executable"};
    static constexpr char starter[] = "org.lin09.windowsprograms.desktop";
    QList<Check> l;
    l << Check{
        .doing = "Checking whether Windows programs are turned on",
        .problem = "Windows programs are turned off",
        .look = now([] { return Wine::there() ? QString() : QStringLiteral("Wine, which runs them, is not installed."); }),
        .fixing = "Turning on Windows programs",
        .fix = [](QObject *o, Answer answer, Progress progress) { Wine::install(o, [progress](qreal v, const QString &) { progress(v); }, answer); },
        .question = "Lin09 downloads and installs Wine. This might take several minutes.",
        .admin = true,
        .advice = "Check the connection to the Internet, and try again.",
        .link = "windowsprograms",
        .linkText = "Open Windows Programs",
        .essential = true,
        .seconds = 3600,
    };
    l << Check{
        .doing = "Checking drive C:",
        .problem = "Drive C: is not ready",
        .look = now([] { return Wine::ready() ? QString() : QStringLiteral("Windows programs need a folder for themselves and their settings."); }),
        .fixing = "Making drive C:",
        .fix = [](QObject *o, Answer answer, Progress progress) { Wine::prepare(o, [progress](qreal v, const QString &) { progress(v); }, answer); },
        .advice = "Check whether there is enough space on the drive.",
        .link = "run:lin09-cleanup",
        .linkText = "Open Disk Cleanup",
        .essential = true,
        .seconds = 900,
    };
    l << Check{
        .doing = "Checking what opens .exe and .msi files",
        .problem = "Windows programs don't open with a double-click",
        .look = now([] {
            for (const auto &k : kinds) {
                const auto s = KApplicationTrader::preferredService(k);
                if (!s)
                    return QStringLiteral("No program opens them.");
                if (s->storageId() != starter)
                    return "They open with " + s->name() + ".";
            }
            return QString();
        }),
        .fixing = "Opening them with Wine",
        .fix = [](QObject *o, Answer answer, Progress p) {
            auto g = defaults();
            for (const auto &k : kinds)
                g.writeXdgListEntry(k, {starter});
            g.config()->sync();
            rebuildLists()(o, answer, p);
        },
        .link = "defaults",
        .linkText = "Open Default Programs",
    };
    // "timeout" ends it when it hangs, and says so with 124
    const auto test = command("timeout", {"40", "wine", "cmd", "/c", "exit"}, [](int code, const QString &) {
        return code == 124 ? QStringLiteral("A small test program did not end.") : code ? QStringLiteral("A small test program ended with the error %1.").arg(code) : QString();
    });
    l << Check{
        .doing = "Starting a small Windows program",
        .problem = "Windows programs do not start",
        .look = test,
        .fixing = "Ending all Windows programs and setting up Wine again",
        .fix = [](QObject *o, Answer answer, Progress) {
            ask(o, "wineserver", {"-k"}, [=](int, const QString &) {
                ask(o, "timeout", {"600", "wineboot", "--update"}, [=](int code, const QString &out) { answer(code ? out.section('\n', -1) : QString()); });
            });
        },
        .question = "Lin09 ends all Windows programs and sets up Wine again. What is not saved in these programs is lost. Installed programs and their settings stay.",
        .advice = "Start over with an empty drive C: in Windows Programs. Installed Windows programs are removed by that.",
        .link = "windowsprograms",
        .linkText = "Open Windows Programs",
        .seconds = 660,
    };
    l << Check{
        .doing = "Checking the graphics for games",
        .problem = "Games can't use the graphics card",
        .look = now([] {
            if (!QDir("/dev/dri").entryList({"renderD*"}, QDir::System).isEmpty())
                return QString();
            return QStringLiteral("Lin09 found no driver for it.");
        }),
        .advice = "Simple programs work without it. For a graphics card from NVIDIA there is a driver in Get Programs.",
        .link = "run:lin09-getprograms",
        .linkText = "Open Get Programs",
    };
    return l;
}

// ---------------------------------------------------------------- Aero

static const Bus &windows()
{
    static const Bus b{"org.kde.KWin", "/KWin", true};
    return b;
}
static const Bus &effects()
{
    static const Bus b{"org.kde.KWin", "/Effects", true};
    return b;
}
static KSharedConfig::Ptr kwinrc() { return KSharedConfig::openConfig("kwinrc"); }
static Work readAgain(std::function<void()> change)
{
    return [change](QObject *o, Answer answer, Progress) {
        change();
        quick(o, windows(), "org.kde.KWin", "reconfigure", {}, [=](bool ok, const QString &r) { QTimer::singleShot(1200, o, [=] { answer(ok ? QString() : r); }); });
    };
}
static Check drawnByProcessor()
{
    return {
        .doing = "Checking the graphics card",
        .problem = "The processor draws the desktop",
        .look = [](QObject *o, Answer answer, Progress) {
            quick(o, windows(), "org.kde.KWin", "supportInformation", {}, [=](bool ok, const QString &r) {
                static const QRegularExpression name("OpenGL renderer string: (.*)");
                const auto card = name.match(r).captured(1);
                answer(ok && (card.contains("llvmpipe") || card.contains("softpipe") || r.contains("Compositing Type: QPainter")) ? QStringLiteral("Lin09 found no driver for the graphics card, or this is a virtual machine.") : QString());
            });
        },
        .advice = "Lin09 works, but animations are off, and films and games are slow. Install all updates. For a graphics card from NVIDIA there is a driver in Get Programs.",
        .link = "update",
        .linkText = "Open Lin09 Update",
    };
}

QList<Check> aeroChecks()
{
    QList<Check> l;
    l << Check{
        .doing = "Checking the window manager",
        .problem = "The program that shows the windows does not answer",
        .look = [](QObject *o, Answer answer, Progress) { quick(o, windows(), "org.kde.KWin", "supportInformation", {}, [=](bool ok, const QString &r) { answer(ok ? QString() : r); }); },
        .advice = "Save your work, log off and log on again.",
        .essential = true,
    };
    l << drawnByProcessor();
    static const QList<std::pair<QString, QString>> parts{{"blur", "the glass"}, {"lin09-steady", "the glass"}, {"lin09-motion", "the movements of the windows"}, {"lin09-peek", "Aero Peek"}};
    const auto off = [](QObject *o, std::function<void(const QStringList &)> then) {
        auto missing = std::make_shared<QStringList>();
        auto left = std::make_shared<int>(parts.size());
        for (const auto &[effect, name] : parts) {
            const auto m = [&] {
                auto m = QDBusMessage::createMethodCall(effects().service, effects().path, "org.kde.kwin.Effects", "isEffectLoaded");
                m.setArguments({effect});
                return m;
            }();
            auto *w = new QDBusPendingCallWatcher(effects().bus().asyncCall(m, 6000), o);
            QObject::connect(w, &QDBusPendingCallWatcher::finished, o, [=] {
                w->deleteLater();
                const auto r = w->reply();
                if (r.type() == QDBusMessage::ReplyMessage && !r.arguments().value(0).toBool())
                    *missing << effect;
                if (!--*left)
                    then(*missing);
            });
        }
    };
    l << Check{
        .doing = "Checking glass, movements and Aero Peek",
        .problem = "Parts of Aero are turned off",
        .look = [off](QObject *o, Answer answer, Progress) {
            off(o, [=](const QStringList &l) {
                QStringList names;
                for (const auto &[effect, name] : parts)
                    if (l.contains(effect) && !names.contains(name))
                        names << name;
                answer(names.join(", "));
            });
        },
        .fixing = "Turning them on",
        .fix = [off](QObject *o, Answer answer, Progress) {
            off(o, [=](const QStringList &l) {
                auto g = kwinrc()->group("Plugins");
                for (const auto &e : l)
                    g.writeEntry(e + "Enabled", true);
                g.sync();
                for (const auto &e : l)
                    quick(o, effects(), "org.kde.kwin.Effects", "loadEffect", {e}, [](bool, const QString &) {});
                QTimer::singleShot(1500, o, [=] { answer({}); });
            });
        },
        .advice = "Lin09 turns glass off by itself when the computer is too slow for it.",
        .link = "windowcolor",
        .linkText = "Open Window Color and Appearance",
    };
    l << Check{
        .doing = "Checking the frames of the windows",
        .problem = "The windows have frames of another style",
        .look = now([] {
            const auto g = kwinrc()->group("org.kde.kdecoration2");
            return g.readEntry("library", "org.lin09.aero") == "org.lin09.aero" ? QString() : g.readEntry("theme", g.readEntry("library"));
        }),
        .fixing = "Turning on the frames of Lin09",
        .fix = readAgain([] {
            auto g = kwinrc()->group("org.kde.kdecoration2");
            g.writeEntry("library", "org.lin09.aero");
            g.writeEntry("theme", "Lin09");
            g.sync();
        }),
        .question = "The windows get the glass frames of Lin09 again.",
        .link = "personalization",
        .linkText = "Open Personalization",
    };
    l << Check{
        .doing = "Checking transparency",
        .problem = "Transparency is turned off",
        .look = now([] { return KSharedConfig::openConfig("lin09glassrc", KConfig::SimpleConfig)->group("Glass").readEntry("Transparency", true) ? QString() : QStringLiteral("Frames, taskbar and Start menu show only their color."); }),
        .fixing = "Turning transparency on",
        .fix = now([] {
            auto g = KSharedConfig::openConfig("lin09glassrc", KConfig::SimpleConfig)->group("Glass");
            g.writeEntry("Transparency", true);
            g.sync();
            return QString();
        }),
        .question = "Frames, taskbar and Start menu are glass again.",
        .link = "windowcolor",
        .linkText = "Open Window Color and Appearance",
    };
    l << Check{
        .doing = "Checking the movements",
        .problem = "The animations are turned off",
        .look = now([] { return KSharedConfig::openConfig("kdeglobals")->group("KDE").readEntry("AnimationDurationFactor", 1.) > 0 ? QString() : QStringLiteral("Windows and menus appear at once."); }),
        .fixing = "Turning the animations on",
        .fix = readAgain([] {
            auto g = KSharedConfig::openConfig("kdeglobals")->group("KDE");
            g.deleteEntry("AnimationDurationFactor", KConfig::Notify);
            g.sync();
        }),
        .question = "Windows open, close and move with the animations of Lin09 again.",
        .link = "effects",
        .linkText = "Open Visual Effects",
    };
    return l;
}

// ---------------------------------------------------------------- power

static KConfigGroup powerSettings(const QString &when, const QString &part) { return KSharedConfig::openConfig("powerdevilrc")->group(when).group(part); }
static Work changePower(std::function<void()> change)
{
    return [change](QObject *o, Answer answer, Progress) {
        change();
        quick(o, {"org.kde.Solid.PowerManagement", "/org/kde/Solid/PowerManagement", true}, "org.kde.Solid.PowerManagement", "refreshStatus", {}, [=](bool, const QString &) { answer({}); });
    };
}

QList<Check> powerChecks()
{
    QList<Check> l;
    l << Check{
        .doing = "Checking the power plan",
        .problem = "The power plan \"High performance\" is on",
        .look = now([] { return powerPlan() == "performance" ? QStringLiteral("The computer uses more energy than it needs for most work.") : QString(); }),
        .fixing = "Choosing the plan \"Balanced\"",
        .fix = now([] { return setPowerPlan("balanced"); }),
        .link = "power",
        .linkText = "Open Power Options",
    };
    static constexpr int longest = 15 * 60;
    const auto late = [](const QString &when) {
        const auto g = powerSettings(when, "Display");
        return !g.readEntry("TurnOffDisplayWhenIdle", true) || g.readEntry("TurnOffDisplayIdleTimeoutSec", 300) > longest;
    };
    l << Check{
        .doing = "Checking when the display turns off",
        .problem = "The display stays on for a long time",
        .look = now([late] { return late("Battery") || late("AC") ? QStringLiteral("It is the part that uses the most energy.") : QString(); }),
        .fixing = "Turning the display off earlier",
        .fix = changePower([late] {
            for (const QString when : {"Battery", "AC"})
                if (late(when)) {
                    auto g = powerSettings(when, "Display");
                    g.writeEntry("TurnOffDisplayWhenIdle", true);
                    g.writeEntry("TurnOffDisplayIdleTimeoutSec", when == "AC" ? 600 : 300);
                    g.sync();
                }
        }),
        .link = "power/1",
        .linkText = "Change when the display turns off",
    };
    if (Battery::now().there) {
        l << Check{
            .doing = "Checking when the computer sleeps",
            .problem = "The computer never sleeps on battery power",
            .look = now([] { return powerSettings("Battery", "SuspendAndShutdown").readEntry("AutoSuspendAction", 1) ? QString() : QStringLiteral("The battery runs empty while nobody uses the computer."); }),
            .fixing = "Letting it sleep after 15 minutes",
            .fix = changePower([] {
                auto g = powerSettings("Battery", "SuspendAndShutdown");
                g.writeEntry("AutoSuspendAction", 1);
                g.writeEntry("AutoSuspendIdleTimeoutSec", 900);
                g.sync();
            }),
            .link = "power/1",
            .linkText = "Change when the computer sleeps",
        };
        l << Check{
            .doing = "Checking the brightness of the display",
            .problem = "The display is very bright",
            .look = now([] { return !Battery::now().onMains && brightness() > 80 ? QStringLiteral("Brightness: %1 percent, on battery power.").arg(brightness()) : QString(); }),
            .fixing = "Making the display darker",
            .fix = now([] {
                setBrightness(60);
                return QString();
            }),
            .link = "power",
            .linkText = "Open Power Options",
        };
    }
    l << Check{
        .doing = "Looking for programs that keep the computer awake",
        .problem = "A program keeps the computer awake",
        .look = [](QObject *o, Answer answer, Progress) {
            ask(o, "busctl", {"--user", "call", "org.kde.Solid.PowerManagement.PolicyAgent", "/org/kde/Solid/PowerManagement/PolicyAgent", "org.kde.Solid.PowerManagement.PolicyAgent", "ListInhibitions"}, [=](int code, const QString &out) {
                // a(ss) 1 "Firefox" "Playing a film"
                static const QRegularExpression text("\"((?:[^\"\\\\]|\\\\.)*)\" \"((?:[^\"\\\\]|\\\\.)*)\"");
                QStringList names;
                for (auto i = text.globalMatch(out); !code && i.hasNext();) {
                    const auto m = i.next();
                    const auto name = m.captured(1).section('/', -1);
                    if (!names.contains(name))
                        names << name;
                }
                answer(names.join(", "));
            });
        },
        .advice = "It lets the computer sleep again when the film or its work is over, or when it is closed.",
    };
    l << Check{
        .doing = "Checking the battery",
        .problem = "The battery is worn out",
        .look = now([] {
            const QDir dir("/sys/class/power_supply");
            for (const auto &b : dir.entryList({"BAT*", "CMB*"}, QDir::Dirs | QDir::NoDotAndDotDot)) {
                for (const QString unit : {"energy", "charge"}) {
                    const double full = firstLine(dir.filePath(b + '/' + unit + "_full")).toDouble(), made = firstLine(dir.filePath(b + '/' + unit + "_full_design")).toDouble();
                    if (made > 0 && full > 0 && full / made < .6)
                        return QStringLiteral("It holds only %1 percent of what it held when it was new.").arg(qRound(100 * full / made));
                }
            }
            return QString();
        }),
        .advice = "A new battery brings back the old running time.",
    };
    return l;
}

// ---------------------------------------------------------------- speed

/// The time that each program has used the processor, in ticks
static QHash<int, std::pair<QString, qint64>> usedTimes()
{
    QHash<int, std::pair<QString, qint64>> r;
    const auto all = QDir("/proc").entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const auto &d : all) {
        bool number = false;
        const int pid = d.toInt(&number);
        if (!number)
            continue;
        // 1234 (name with spaces) S 1 …
        const auto line = firstLine("/proc/" + d + "/stat");
        const auto from = line.indexOf('('), to = line.lastIndexOf(')');
        const auto rest = line.mid(to + 2).split(' ');
        if (from > 0 && rest.size() > 13)
            r[pid] = {line.mid(from + 1, to - from - 1), rest[11].toLongLong() + rest[12].toLongLong()};
    }
    return r;
}
static qint64 memory(const char *what)
{
    QFile f("/proc/meminfo");
    if (!f.open(QIODevice::ReadOnly))
        return 0;
    for (const auto &line : f.readAll().split('\n'))
        if (line.startsWith(QByteArray(what) + ':'))
            return line.mid(line.indexOf(':') + 1).simplified().split(' ').first().toLongLong() * 1024;
    return 0;
}

QList<Check> performanceChecks()
{
    QList<Check> l;
    l << Check{
        .doing = "Checking the power plan",
        .problem = "The power plan \"Power saver\" is on",
        .look = now([] { return powerPlan() == "power-saver" && Battery::now().onMains ? QStringLiteral("It makes the computer slower.") : QString(); }),
        .fixing = "Choosing the plan \"Balanced\"",
        .fix = now([] { return setPowerPlan("balanced"); }),
        .link = "power",
        .linkText = "Open Power Options",
    };
    l << Check{
        .doing = "Looking for a program that keeps the processor busy",
        .problem = "A program uses a processor all the time",
        .look = [](QObject *o, Answer answer, Progress progress) {
            static constexpr int steps = 15;
            auto *t = new QTimer(o);
            const auto before = usedTimes();
            auto clock = std::make_shared<QElapsedTimer>();
            clock->start();
            auto step = std::make_shared<int>(0);
            QObject::connect(t, &QTimer::timeout, o, [=] {
                progress(qreal(++*step) / steps);
                if (*step < steps)
                    return;
                t->deleteLater();
                const auto after = usedTimes();
                const double ticks = clock->elapsed() / 1000. * sysconf(_SC_CLK_TCK);
                QStringList names;
                for (auto i = after.begin(); i != after.end(); ++i) {
                    const auto old = before.constFind(i.key());
                    if (old == before.constEnd() || i.key() == getpid())
                        continue;
                    if (const int share = qRound(100 * (i->second - old->second) / ticks); share >= 80)
                        names << QStringLiteral("%1 (%2 percent of a processor)").arg(i->first).arg(share);
                }
                answer(names.join(", "));
            });
            t->start(200);
        },
        .advice = "If this is not work that you have started, end the program in the Task Manager.",
        .link = "run:lin09-taskmanager",
        .linkText = "Open Task Manager",
    };
    l << Check{
        .doing = "Checking the memory",
        .problem = "The memory is almost full",
        .look = now([] {
            const auto all = memory("MemTotal"), free = memory("MemAvailable");
            return all && free < all / 10 ? QStringLiteral("%1 of %2 are free.").arg(sizeText(free), sizeText(all)) : QString();
        }),
        .advice = "Close programs and pages in Firefox that you don't need.",
        .link = "run:lin09-taskmanager",
        .linkText = "Open Task Manager",
    };
    l << Check{
        .doing = "Checking the space on the drive",
        .problem = "The drive is almost full",
        .look = now([] {
            const QStorageInfo d(QDir::homePath());
            return d.isValid() && (d.bytesAvailable() < d.bytesTotal() / 20 || d.bytesAvailable() < (qint64(3) << 30)) ? QStringLiteral("%1 of %2 are free.").arg(sizeText(d.bytesAvailable()), sizeText(d.bytesTotal())) : QString();
        }),
        .advice = "Delete files that are not needed any more.",
        .link = "run:lin09-cleanup",
        .linkText = "Open Disk Cleanup",
    };
    l << Check{
        .doing = "Counting the programs that start with the desktop",
        .problem = "Many programs start when you log on",
        .look = now([] {
            QStringList names;
            for (const auto &f : QDir(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/autostart").entryInfoList({"*.desktop"}, QDir::Files)) {
                const KDesktopFile d(f.filePath());
                if (!d.desktopGroup().readEntry("Hidden", false) && d.desktopGroup().readEntry("X-GNOME-Autostart-enabled", true))
                    names << d.readName();
            }
            return names.size() > 3 ? names.join(", ") : QString();
        }),
        .advice = "Turn off those that you don't need at once. They still open from the Start menu.",
        .link = "startup",
        .linkText = "Choose the programs that start with Lin09",
    };
    l << Check{
        .doing = "Checking who is logged on",
        .problem = "Other people are logged on, too",
        .look = [](QObject *o, Answer answer, Progress) {
            ask(o, "loginctl", {"list-sessions", "--no-legend"}, [=](int, const QString &out) {
                // 2 1000 anna seat0 2345 user tty2 no -
                QStringList names;
                for (const auto &line : out.split('\n', Qt::SkipEmptyParts)) {
                    const auto p = line.simplified().split(' ');
                    if (const auto id = p.value(1).toUInt(); id >= 1000 && id < 60000 && id != getuid() && p.value(3).startsWith("seat") && !names.contains(p.value(2)))
                        names << p.value(2);
                }
                answer(names.join(", "));
            });
        },
        .advice = "Their programs use memory and time of the processor. Ask them to log off when they are done.",
    };
    l << drawnByProcessor();
    return l;
}

// ---------------------------------------------------------------- maintenance

/// Services that have ended with an error; the user's own ones have "own:" in front
static void failedServices(QObject *o, std::function<void(const QStringList &)> then)
{
    const auto names = [](const QString &out, const QString &front) {
        QStringList l;
        for (const auto &line : out.split('\n', Qt::SkipEmptyParts))
            if (const auto unit = line.simplified().section(' ', 0, 0); unit.endsWith(".service"))
                l << front + unit;
        return l;
    };
    static const QStringList args{"--failed", "--plain", "--no-legend", "--type=service"};
    ask(o, "systemctl", args, [=](int, const QString &a) {
        ask(o, "systemctl", QStringList{"--user"} + args, [=](int, const QString &b) { then(names(a, {}) + names(b, "own:")); });
    });
}
static void startServices(QObject *o, QStringList l, Answer answer, const QString &error = {})
{
    if (l.isEmpty())
        return answer(error);
    const auto unit = l.takeFirst();
    const bool own = unit.startsWith("own:");
    Units::act(o, own ? unit.mid(4) : unit, "Restart", own, [=](const QString &e) { startServices(o, l, answer, e.isEmpty() ? error : e); });
}

QList<Check> maintenanceChecks()
{
    QList<Check> l;
    const auto desktop = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    const auto broken = [desktop] {
        auto l = deadEntries(desktop);
        for (const auto &f : QDir(desktop).entryInfoList(QDir::AllEntries | QDir::System | QDir::NoDotAndDotDot))
            if (f.isSymLink() && !f.exists())
                l[f.filePath()] = f.fileName();
        return l;
    };
    l << Check{
        .doing = "Checking the shortcuts on the desktop",
        .problem = "The desktop has broken shortcuts",
        .look = now([broken] { return QStringList(broken().values()).join(", "); }),
        .fixing = "Removing the broken shortcuts",
        .fix = toRecycleBin([broken] { return QStringList(broken().keys()); }),
        .question = "The shortcuts go to the Recycle Bin.",
    };
    l << Check{
        .doing = "Checking the clock",
        .problem = "The clock is not compared with the Internet",
        .look = command("timedatectl", {"show", "-p", "NTP", "--value"}, [](int code, const QString &out) { return !code && out == "no" ? QStringLiteral("It can go wrong by some seconds each day.") : QString(); }),
        .fixing = "Setting the clock with the Internet",
        .fix = command("timedatectl", {"set-ntp", "true"}),
        .admin = true,
        .link = "datetime",
        .linkText = "Open Date and Time",
    };
    l << Check{
        .doing = "Checking the services",
        .problem = "A service has stopped with an error",
        .look = [](QObject *o, Answer answer, Progress) {
            failedServices(o, [=](const QStringList &l) {
                QStringList names;
                for (auto s : l)
                    names << s.remove("own:").remove(".service");
                answer(names.join(", "));
            });
        },
        .fixing = "Starting it again",
        .fix = [](QObject *o, Answer answer, Progress) { failedServices(o, [=](const QStringList &l) { startServices(o, l, answer); }); },
        .admin = true,
        .advice = "Read what it has reported.",
        .link = "run:lin09-events",
        .linkText = "Open Event Viewer",
        .seconds = 120,
    };
    l << Check{
        .doing = "Checking the care of the drives",
        .problem = "Drives are not told which space is free",
        .look = now([] { return Units::state("fstrim.timer").isEmpty() || Units::enabled("fstrim.timer") ? QString() : QStringLiteral("Drives without moving parts get slower by that."); }),
        .fixing = "Turning on the weekly care",
        .fix = [](QObject *o, Answer answer, Progress) {
            Units::setStartup(o, "fstrim.timer", Units::Startup::Automatic, false, [=](const QString &e) { e.isEmpty() ? Units::act(o, "fstrim.timer", "Start", false, answer) : answer(e); });
        },
        .admin = true,
    };
    l << Check{
        .doing = "Looking for files that are not needed",
        .problem = "Lin09 can free some space",
        .look = [](QObject *o, Answer answer, Progress) {
            ask(o, "du", {"-sbc", QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/Trash/files", QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/thumbnails", "/var/log/journal", "/var/lib/systemd/coredump"}, [=](int, const QString &out) {
                const auto total = out.section('\n', -1).section('\t', 0, 0).toLongLong();
                answer(total > (qint64(2) << 30) ? "The Recycle Bin, old reports and small pictures use " + sizeText(total) + "." : QString());
            });
        },
        .advice = "Disk Cleanup shows what can be deleted.",
        .link = "run:lin09-cleanup",
        .linkText = "Open Disk Cleanup",
    };
    for (const auto &c : deviceChecks())
        if (c.link == "run:lin09-disks")
            l << c;
    return l;
}

// ---------------------------------------------------------------- search

QList<Check> searchChecks()
{
    static const QString details = "run:lin09-properties indexing", open = "Open Indexing Options";
    QList<Check> l;
    l << Check{
        .doing = "Checking whether your files are indexed",
        .problem = "Indexing is turned off",
        .look = now([] {
            return KSharedConfig::openConfig("baloofilerc", KConfig::SimpleConfig)->group("Basic Settings").readEntry("Indexing-Enabled", true) ? QString() : QStringLiteral("Searches look through every folder. That takes longer.");
        }),
        .fixing = "Turning indexing on",
        .fix = command("balooctl6", {"enable"}),
        .link = details,
        .linkText = open,
        .essential = true,
    };
    l << Check{
        .doing = "Checking the program that keeps the index",
        .problem = "The index is not kept up to date",
        .look = command("balooctl6", {"status"}, [](int, const QString &out) { return out.contains("not running", Qt::CaseInsensitive) ? QStringLiteral("The program that does this is not running.") : QString(); }),
        .fixing = "Starting it again",
        .fix = command("systemctl", {"--user", "restart", "kde-baloo.service"}),
        .advice = "Log off and log on again.",
    };
    l << Check{
        .doing = "Checking the index",
        .problem = "The index is damaged",
        .look = command("balooctl6", {"indexSize"}, [](int code, const QString &out) { return code || out.contains("could not be opened") ? QStringLiteral("It can't be read.") : QString(); }),
        .fixing = "Building the index again",
        .fix = command("balooctl6", {"purge"}),
        .question = "The index is deleted and built again from your files. Until that is done, a search might not find everything.",
        .link = details,
        .linkText = open,
    };
    l << Check{
        .doing = "Checking the indexed places",
        .problem = "Your own files are not in the index",
        .look = now([] {
            const auto g = KSharedConfig::openConfig("baloofilerc", KConfig::SimpleConfig)->group("General");
            const auto home = QDir::homePath();
            const auto in = g.readPathEntry("folders", QStringList{home}), out = g.readPathEntry("exclude folders", QStringList());
            const auto has = [&home](const QStringList &l) { return std::any_of(l.begin(), l.end(), [&home](const QString &f) { return QDir::cleanPath(f) == home; }); };
            return has(out) || !(has(in) || in.contains("/") || in.contains("/home")) ? QStringLiteral("Searches find them more slowly.") : QString();
        }),
        .advice = "Choose which folders are indexed.",
        .link = details,
        .linkText = open,
    };
    l << offer("Files that a search does not find", "If a search does not find files that are there, Lin09 can delete the index and build it again. This can take some time.", "Building the index again", command("balooctl6", {"purge"}));
    return l;
}
