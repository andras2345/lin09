// SPDX-License-Identifier: GPL-2.0-or-later
// Explorer: one program for all windows. It stays in memory, so that a folder opens at once.
#include "admin.h"
#include "autoplay.h"
#include "browser.h"
#include "dialogs.h"
#include "jobs.h"
#include "panes.h"
#include "places.h"
#include "portal.h"
#include "rundialog.h"
#include <KIO/JobTracker>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <KService>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTimer>

using namespace Lin09;

/// What other programs call to show a file in its folder
class FileManager : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.FileManager1")
public:
    using QObject::QObject;

public Q_SLOTS:
    void ShowFolders(const QStringList &uris, const QString &)
    {
        for (const auto &u : uris)
            Browser::open(QUrl(u));
    }
    void ShowItems(const QStringList &uris, const QString &)
    {
        QMap<QUrl, QList<QUrl>> by;
        for (const auto &t : uris) {
            const QUrl u = Places::clean(QUrl(t));
            by[u.adjusted(QUrl::RemoveFilename)] << u;
        }
        for (auto i = by.cbegin(); i != by.cend(); ++i)
            Browser::open(i.key(), *i);
    }
    void ShowItemProperties(const QStringList &uris, const QString &)
    {
        KFileItemList l;
        for (const auto &u : uris)
            l << KFileItem(QUrl(u));
        Browser::properties(l, nullptr);
    }
};

/// What the menus of the desktop and of the Start menu ask for: "--do zip FILE..."
static void act(const QString &what, QStringList args)
{
    const auto address = [](const QString &t) { return t.startsWith('/') ? QUrl::fromLocalFile(t) : QUrl(t); };
    if (what == "admin")
        return void(runServiceAsAdmin(args.value(0)) || (error(nullptr, "Run as administrator", "The program could not be started", args.value(0).toHtmlEscaped()), false));
    if (what == "empty")
        return Files::emptyTrash(nullptr);
    if (what == "map")
        return Files::mapDrive(nullptr);
    if (what == "new-shortcut") {
        const auto f = QFileDialog::getOpenFileUrl(nullptr, "Create Shortcut: select the item", Places::home());
        return Files::transfer(Files::What::Link, {f}, Places::desktop(), nullptr);
    }
    if (what == "properties") { // of files, or of a program in the Start menu
        KFileItemList l;
        for (const auto &a : std::as_const(args)) {
            const auto s = a.contains('/') ? KService::Ptr() : KService::serviceByStorageId(a);
            const auto path = s ? s->entryPath() : QString();
            const auto u = s ? QUrl::fromLocalFile(path.startsWith('/') ? path : QStandardPaths::locate(QStandardPaths::ApplicationsLocation, path)) : address(a);
            if (!u.isLocalFile() || QFileInfo(u.toLocalFile()).exists() || QFileInfo(u.toLocalFile()).isSymLink())
                l << KFileItem(u);
        }
        return Browser::properties(l, nullptr);
    }
    if (what == "desktop") {
        const auto s = KService::serviceByStorageId(args.value(0));
        const QFileInfo f(s ? s->entryPath() : address(args.value(0)).toLocalFile());
        if (!f.exists())
            return;
        QString to;
        for (int n = 1; to.isEmpty() || QFileInfo::exists(to); ++n)
            to = Places::desktop().toLocalFile() + '/' + f.completeBaseName() + (n > 1 ? QStringLiteral(" (%1)").arg(n) : QString()) + ".desktop";
        if (QFile::copy(f.filePath(), to))
            QFile::setPermissions(to, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner | QFile::ReadGroup | QFile::ReadOther);
        return;
    }
    QUrl to;
    if (what == "copy" && !args.isEmpty())
        to = address(args.takeFirst());
    QList<QUrl> urls;
    QStringList files;
    for (const auto &a : args) {
        const auto u = address(a);
        urls << u;
        if (u.isLocalFile())
            files << u.toLocalFile();
    }
    if (urls.isEmpty())
        return;
    if (what == "zip")
        Files::compress(urls, nullptr);
    else if (what == "copy")
        Files::transfer(Files::What::Copy, urls, to, nullptr);
    else if (what == "link")
        Files::transfer(Files::What::Link, urls, Places::desktop(), nullptr);
    else if (what == "mail")
        sendMail(nullptr, files);
    else if (what == "extract")
        Files::extract(urls[0], nullptr);
    else if (what == "share")
        Browser::properties({KFileItem(urls[0])}, nullptr, "share");
    else if (what == "print")
        if (const auto c = Browser::printer(KFileItem(urls[0])); !c.isEmpty())
            run(c[0], c.mid(1));
}

static void start(const QStringList &args, const QString &dir)
{
    if (const int i = args.indexOf("--do"); i >= 0)
        return act(args.value(i + 1), args.mid(i + 2));
    bool select = false, opened = false;
    if (const int i = args.indexOf("--locations"); i >= 0 && i + 1 < args.size()) // the folders of a library, asked for by the Media Player
        return editLibrary(args[i + 1], nullptr, [] {});
    if (args.contains("--options"))
        return Browser::open(Places::librariesUrl())->options();
    if (args.contains("--search")) // Windows key + F
        return Browser::open(QUrl::fromLocalFile(QDir::homePath()))->startSearch();
    if (args.contains("--run")) // Windows key + R
        return runWindow();
    for (QString a : args) {
        if (a == "--background")
            return;
        if (a == "--select" || a == "/select") {
            select = true;
            continue;
        }
        if (a.startsWith("/select,"))
            a = a.mid(8), select = true;
        else if (a.startsWith("--"))
            continue;
        QUrl u = Places::fromText(a, {});
        if (!u.isValid())
            u = QUrl::fromUserInput(a, dir, QUrl::AssumeLocalFile);
        const bool file = u.isLocalFile() && QFileInfo(u.toLocalFile()).isFile();
        const QUrl in = file && !select ? Browser::inside(KFileItem(u)) : QUrl();
        if (in.isValid() && !in.isEmpty())
            Browser::open(in);
        else if (select || file)
            Browser::open(u.adjusted(QUrl::RemoveFilename), {Places::clean(u)});
        else
            Browser::open(u);
        opened = true;
        select = false;
    }
    if (!opened)
        Browser::open(Places::librariesUrl());
}

/// The process that shows "Open" and "Save As" for all programs. It is another one than the Explorer's, so that neither waits for the other.
static int fileWindows(int argc, char **argv)
{
    App app(argc, argv, {"explorer", "Explorer", "Shows the files and folders on your computer."});
    app.setProperty("filewindows", true);
    app.setQuitOnLastWindowClosed(false);
    app.setQuitLockEnabled(false);
    KIO::setJobTracker(JobTracker::self());
    return startPortal(&app) ? app.exec() : 1;
}

int main(int argc, char **argv)
{
    if (argc > 1 && !qstrcmp(argv[1], "--file-windows"))
        return fileWindows(argc, argv);
    App app(argc, argv, {"explorer", "Explorer", "Shows the files and folders on your computer.", true});
    app.setQuitOnLastWindowClosed(false);
    app.setQuitLockEnabled(false); // nor when a job is done while there is no window
    KIO::setJobTracker(JobTracker::self());
    auto bus = QDBusConnection::sessionBus();
    FileManager manager;
    bus.registerObject("/org/freedesktop/FileManager1", &manager, QDBusConnection::ExportAllSlots);
    bus.interface()->registerService("org.freedesktop.FileManager1", QDBusConnectionInterface::ReplaceExistingService, QDBusConnectionInterface::AllowReplacement);
    QObject::connect(&app, &App::started, &app, [](const QStringList &args, const QString &dir) { start(args, dir); });
    start(app.arguments().mid(1), QDir::currentPath());
    QTimer::singleShot(3000, &app, [&app] { new AutoPlayer(&app); }); // the drives can wait until the desktop is there
    return app.exec();
}
#include "main.moc"
