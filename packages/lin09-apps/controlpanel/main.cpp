// SPDX-License-Identifier: GPL-2.0-or-later
// Control Panel: everything that can be set, sorted as in Windows 7
#include "panel.h"
#include <KColorScheme>
#include <KConfigGroup>
#include <KConfigWatcher>
#include <KSharedConfig>
#include <QDBusConnection>
#include <QFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <cstdio>

using namespace Lin09;

/// KConfigGroup::copyTo would write the value of /etc/xdg as well as the user's own, and the last one in the file counts.
static void copy(const KConfigGroup &from, KConfigGroup to)
{
    const auto entries = from.entryMap();
    for (auto i = entries.cbegin(); i != entries.cend(); ++i)
        to.writeEntry(i.key(), i.value());
    for (const auto &g : from.groupList())
        copy(from.group(g), to.group(g));
}

/// The pages of KDE get the background of a document, like the rest of the window.
static void documentPages(App &app)
{
    static QTemporaryDir dir;
    static int count = 0;
    static QByteArray last;
    const auto name = dir.filePath(QString("pages-%1.colors").arg(++count));
    KConfig all(name, KConfig::SimpleConfig);
    const KConfig global("kdeglobals", KConfig::NoGlobals); // its entries must not be marked as "global", or they don't get into the file
    for (const auto &g : global.groupList())
        if (g.startsWith("Colors:") || g.startsWith("ColorEffects:") || g == "WM" || g == "General" || g == "KDE")
            copy(global.group(g), all.group(g));
    all.group("Colors:Window").writeEntry("BackgroundNormal", global.group("Colors:View").readEntry("BackgroundNormal", QColor(Qt::white)));
    all.syncNow();
    QFile f(name);
    const auto now = f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    if (now == last) {
        f.remove();
        return;
    }
    last = now;
    app.setProperty("KDE_COLOR_SCHEME_PATH", name); // for the pages written in QML
    app.setPalette(KColorScheme::createApplicationPalette(KSharedConfig::openConfig(name, KConfig::SimpleConfig)));
}

int main(int argc, char **argv)
{
    // for scripts/check-image.sh: "--modules" tells every settings module and where it is, "--missing TARGET..." which of these links lead nowhere
    const bool list = argc > 1 && !qstrcmp(argv[1], "--modules"), missing = argc > 1 && !qstrcmp(argv[1], "--missing");
    App app(argc, argv, {"controlpanel", "Control Panel", "Settings of this computer.", !list && !missing});
    const auto args = app.arguments().mid(1);
    if (missing) {
        for (const auto &t : args.mid(1))
            if (!Panel::isPage(t))
                printf("%s\n", qPrintable(t));
        return 0;
    }
    if (list) {
        for (const auto &m : Catalog::allModules()) {
            int tab = 0;
            const auto *i = Catalog::itemOf(m, &tab);
            const auto own = Catalog::replacement(m);
            printf("%s\t%s\n", qPrintable(m), !own.isEmpty() ? qPrintable("own page " + own) : i ? qPrintable(i->name + " > " + i->tabs[tab].text) : "MISSING");
        }
        return 0;
    }
    documentPages(app);
    // another theme: the same again with its colors
    const auto watcher = KConfigWatcher::create(KSharedConfig::openConfig("kdeglobals"));
    QTimer again;
    again.setSingleShot(true);
    again.setInterval(120);
    QDBusConnection::sessionBus().connect({}, "/KGlobalSettings", "org.kde.KGlobalSettings", "notifyChange", &again, SLOT(start()));
    QObject::connect(&again, &QTimer::timeout, &app, [&app] { documentPages(app); });
    QObject::connect(watcher.data(), &KConfigWatcher::configChanged, &again, [&again](const KConfigGroup &g) {
        if (g.name() == "General" || g.name().startsWith("Colors:"))
            again.start();
    });
    Panel *w = nullptr;
    const auto open = [&w](QStringList a) {
        a.removeAll("--args"); // KDE's parts put it before what is meant for the page
        QString t = a.value(0);
        while (t.startsWith('-'))
            t.remove(0, 1);
        if (!t.contains(':') && !Catalog::item(t.section('/', 0, 0)) && (Catalog::itemOf(t) || !Catalog::replacement(t).isEmpty())) // the name of a KDE module
            t = "kcm:" + t;
        if (t == "recyclebin" || t == "locations")
            t = t == "recyclebin" ? "kcm:kcm_trash" : "kcm:kcm_desktoppaths";
        if (t.isEmpty() || !Panel::isPage(t))
            t = "home";
        // some settings are windows of their own: the Control Panel does not come up for them
        if (const auto program = Panel::resolved(t); program.startsWith("run:")) {
            Panel::start(program.mid(4));
            return;
        }
        const auto more = a.mid(1).join(' ');
        if (!more.isEmpty() && !t.contains('?'))
            t += "?" + more;
        if (!w) {
            w = new Panel;
            QObject::connect(w, &QObject::destroyed, qApp, [&w] { w = nullptr; });
        }
        w->go(t);
        w->show();
        w->raise();
        w->activateWindow();
    };
    open(args);
    if (!w)
        return 0;
    QObject::connect(&app, &App::started, &app, [&](const QStringList &a) { open(a); });
    return app.exec();
}
