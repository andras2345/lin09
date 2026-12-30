// SPDX-License-Identifier: GPL-2.0-or-later
#include "desktopmenus.h"
#include "gadgets.h"
#include "openwith.h"
#include <KApplicationTrader>
#include <KConfig>
#include <KConfigGroup>
#include <KConfigLoader>
#include <KDesktopFile>
#include <KFileItem>
#include <KFileItemListProperties>
#include <KIO/ApplicationLauncherJob>
#include <KIO/CommandLauncherJob>
#include <KIO/CopyJob>
#include <KIO/FileUndoManager>
#include <KIO/JobUiDelegateFactory>
#include <KIO/MkdirJob>
#include <KIO/OpenUrlJob>
#include <KIO/Paste>
#include <KIO/StoredTransferJob>
#include <KService>
#include <KServiceAction>
#include <KUrlMimeData>
#include <KWindowSystem>
#include <Plasma/Applet>
#include <Plasma/Containment>
#include <Plasma/Corona>
#include <PlasmaQuick/AppletQuickItem>
#include <PlasmaQuick/ContainmentView>
#include <QAbstractItemModel>
#include <QActionGroup>
#include <QApplication>
#include <QBuffer>
#include <QClipboard>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QImage>
#include <QMenu>
#include <QMimeData>
#include <QQuickItem>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QTimer>
#include <QWindow>
#include <Solid/Device>
#include <Solid/OpticalDisc>
#include <Solid/StorageAccess>
#include <Solid/StorageDrive>

using namespace Qt::StringLiterals;

static void command(const QString &program, const QStringList &args = {}) { (new KIO::CommandLauncherJob(program, args))->start(); }
/// Some programs of Lin09 can be turned off
static bool there(const QString &program) { return !QStandardPaths::findExecutable(program).isEmpty(); }
static QIcon icon(const QString &name, const QString &other = {}) { return QIcon::fromTheme(name, QIcon::fromTheme(other)); }
static void open(const KService::Ptr &program, const QList<QUrl> &urls)
{
    auto *job = program ? new KIO::ApplicationLauncherJob(program) : new KIO::ApplicationLauncherJob;
    job->setUrls(urls);
    job->setUiDelegate(KIO::createDefaultJobUiDelegate(KJobUiDelegate::AutoHandlingEnabled, nullptr));
    job->start();
}
static void line(QMenu *m)
{
    if (!m->isEmpty() && !m->actions().last()->isSeparator())
        m->addSeparator();
}
static QStringList texts(const QList<QUrl> &urls)
{
    QStringList l;
    for (const auto &u : urls)
        l << u.toString();
    return l;
}

// ---------------------------------------------------------------- pinned programs

namespace Pins
{
static const QString Taskbar = u"org.lin09.taskbar"_s, Agent = u"org.kde.plasma.favorites.applications"_s;

/// The browser that is set in Default Programs
static QString browser()
{
    const auto s = KService::serviceByStorageId(KSharedConfig::openConfig(u"mimeapps.list"_s, KConfig::NoGlobals, QStandardPaths::GenericConfigLocation)->group(u"Default Applications"_s).readXdgListEntry("x-scheme-handler/https").value(0));
    return s ? s->storageId() : u"org.mozilla.firefox.desktop"_s;
}

QString idOf(const QString &file)
{
    if (file == "preferred://browser"_L1)
        return browser();
    const auto name = QFileInfo(file.startsWith("applications:"_L1) ? file.mid(13) : file).fileName();
    if (const auto s = KService::serviceByStorageId(name))
        return s->storageId();
    return file;
}

static QString address(const QString &id) { return id.startsWith('/') ? QUrl::fromLocalFile(id).toString() : u"applications:"_s + id; }

static bool same(const QString &launcher, const QString &id)
{
    const auto l = launcher.section(u"?icon"_s, 0, 0);
    return l == address(id) || (l == "preferred://browser"_L1 && id == browser());
}

static QList<KConfigSkeletonItem *> lists(Plasma::Corona *corona, QList<KConfigLoader *> *of = nullptr)
{
    QList<KConfigSkeletonItem *> l;
    if (!corona)
        return l;
    for (auto *c : corona->containments())
        for (auto *a : c->applets())
            if (a->pluginMetaData().pluginId() == Taskbar && a->configScheme())
                if (auto *i = a->configScheme()->findItemByName(u"launchers"_s)) {
                    l << i;
                    if (of)
                        *of << a->configScheme();
                }
    return l;
}

bool onTaskbar(Plasma::Corona *corona, const QString &id)
{
    for (auto *i : lists(corona))
        for (const auto &l : i->property().toStringList())
            if (same(l, id))
                return true;
    return false;
}

void setOnTaskbar(Plasma::Corona *corona, const QString &id, bool on)
{
    QList<KConfigLoader *> of;
    const auto all = lists(corona, &of);
    for (int n = 0; n < all.size(); ++n) {
        auto l = all[n]->property().toStringList();
        const auto before = l;
        l.removeIf([&](const QString &x) { return same(x, id); });
        if (on)
            l = before.size() == l.size() ? l << address(id) : before;
        all[n]->setProperty(l);
        of[n]->save();
    }
}

static QDBusMessage linking(const QString &method, const QString &id)
{
    auto m = QDBusMessage::createMethodCall(u"org.kde.ActivityManager"_s, u"/ActivityManager/Resources/Linking"_s, u"org.kde.ActivityManager.ResourcesLinking"_s, method);
    m.setArguments({Agent, address(id), u":global"_s});
    return QDBusConnection::sessionBus().call(m, QDBus::Block, 1500);
}
bool inStartMenu(const QString &id) { return QDBusReply<bool>(linking(u"IsResourceLinkedToActivity"_s, id)).value(); }
void setInStartMenu(const QString &id, bool on) { linking(on ? u"LinkResourceToActivity"_s : u"UnlinkResourceFromActivity"_s, id); }
}

// ---------------------------------------------------------------- finding the menus

DesktopMenus::DesktopMenus() : QObject(qApp)
{
    qApp->installEventFilter(this);
}

void DesktopMenus::start()
{
    static bool done = false;
    if (std::exchange(done, true))
        return;
    new DesktopMenus;
    useOwnOpenWith();
}

/// The model behind KDE's desktop that an action belongs to
static QObject *modelOf(const QAction *a)
{
    for (QObject *o = a->parent(); o; o = o->parent())
        if (!qstrcmp(o->metaObject()->className(), "FolderModel"))
            return o;
    return nullptr;
}

bool DesktopMenus::eventFilter(QObject *o, QEvent *e)
{
    if (e->type() == QEvent::Polish)
        if (auto *m = qobject_cast<QMenu *>(o); m && !m->parent() && !m->property("lin09").toBool()) {
            m->setProperty("lin09", true);
            connect(m, &QMenu::aboutToShow, this, [this, m] { fill(m); });
        }
    return QObject::eventFilter(o, e);
}

void DesktopMenus::fill(QMenu *m)
{
    bool selection = false;
    QObject *model = nullptr;
    for (const auto *a : m->actions()) {
        if (auto *f = modelOf(a))
            model = f;
        if (a->objectName() == "rename"_L1)
            selection = true;
    }
    if (!model)
        return other(m);
    if (!model->property("usedByContainment").toBool())
        return;
    auto *applet = model->property("applet").value<Plasma::Applet *>();
    auto *desktop = qobject_cast<Plasma::Containment *>(applet);
    if (!desktop)
        return;
    m_folder = model;
    m_desktop = desktop;
    for (auto *a : m->findChildren<QMenu *>(QString(), Qt::FindDirectChildrenOnly)) // ours, from the last time
        a->deleteLater();
    m->clear();
    selection ? icons(m) : background(m);
}

/// A menu of the taskbar, of a tray icon or of a gadget
void DesktopMenus::other(QMenu *m)
{
    const auto all = m->actions();
    if (const auto *corona = Gadgets::self()->corona())
        for (const auto *panel : corona->containments())
            for (const auto *part : panel->applets())
                if (const auto *icons = qobject_cast<const Plasma::Containment *>(part)) // the tray
                    for (auto *a : icons->applets()) {
                        auto its = a->contextualActions();
                        its << a->internalAction(u"configure"_s);
                        if (std::any_of(its.cbegin(), its.cend(), [&all](QAction *x) { return x && all.contains(x); }))
                            return tray(m, a);
                    }
    const auto *view = qobject_cast<PlasmaQuick::ContainmentView *>(m->windowHandle() ? m->windowHandle()->transientParent() : nullptr);
    auto *place = view ? view->containment() : nullptr;
    if (!place || place->corona()->isEditMode())
        return;
    const auto from = [&all](Plasma::Containment *c, const QString &name) {
        auto *a = c->corona()->action(name);
        auto *b = c->internalAction(name);
        return (a && all.contains(a)) || (b && all.contains(b));
    };
    if (!from(place, u"edit mode"_s) && !from(place, u"add widgets"_s) && !from(place, u"configure"_s))
        return;
    Plasma::Applet *under = nullptr;
    const auto at = view->contentItem()->mapFromGlobal(QCursor::pos());
    for (auto *a : place->applets())
        if (const auto *i = PlasmaQuick::AppletQuickItem::itemForApplet(a); i && i->isVisible() && i->contains(i->mapFromScene(at)))
            under = a;
    if (place->containmentType() == Plasma::Containment::Type::Panel) {
        m->clear();
        taskbar(m, under);
    } else if (under) {
        m->clear();
        Gadgets::self()->menu(m, under);
    }
}

QAction *DesktopMenus::kde(const char *name) const
{
    QAction *a = nullptr;
    if (m_folder)
        QMetaObject::invokeMethod(m_folder, "action", Q_RETURN_ARG(QAction *, a), Q_ARG(QString, QLatin1String(name)));
    return a;
}

QUrl DesktopMenus::folder() const
{
    const auto u = m_folder ? m_folder->property("resolvedUrl").toUrl() : QUrl();
    if (u.scheme() == "desktop"_L1 || u.isEmpty())
        return QUrl::fromLocalFile(QDir::cleanPath(QStandardPaths::writableLocation(QStandardPaths::DesktopLocation) + '/' + u.path()));
    return u;
}

QList<QUrl> DesktopMenus::selected() const
{
    QList<QUrl> l;
    const auto *model = qobject_cast<QAbstractItemModel *>(m_folder.data());
    if (!model)
        return l;
    const int role = model->roleNames().key("url"), marked = model->roleNames().key("selected");
    for (int i = 0; i < model->rowCount(); ++i) {
        const auto x = model->index(i, 0);
        if (!x.data(marked).toBool())
            continue;
        auto u = x.data(role).toUrl();
        if (u.scheme() == "desktop"_L1)
            u = QUrl::fromLocalFile(QDir::cleanPath(QStandardPaths::writableLocation(QStandardPaths::DesktopLocation) + '/' + u.path()));
        l << u;
    }
    return l;
}

QVariant DesktopMenus::get(const char *key) const
{
    const auto *i = m_desktop && m_desktop->configScheme() ? m_desktop->configScheme()->findItemByName(QLatin1String(key)) : nullptr;
    return i ? i->property() : QVariant();
}
void DesktopMenus::set(const char *key, const QVariant &value)
{
    if (!m_desktop || !m_desktop->configScheme())
        return;
    if (auto *i = m_desktop->configScheme()->findItemByName(QLatin1String(key))) {
        i->setProperty(value);
        m_desktop->configScheme()->save();
    }
}

QMenu *DesktopMenus::sub(QMenu *m, const QString &text, const QString &pic)
{
    auto *s = new QMenu(text, m);
    s->setProperty("lin09", true);
    if (!pic.isEmpty())
        s->setIcon(icon(pic));
    m->addMenu(s);
    connect(s, &QMenu::aboutToShow, m, [m, s] { // a window of its own else
        if (s->winId() && m->windowHandle())
            s->windowHandle()->setTransientParent(m->windowHandle());
    });
    return s;
}

// ---------------------------------------------------------------- the empty desktop

void DesktopMenus::background(QMenu *m)
{
    const auto choice = [](QMenu *to, QActionGroup *g, const QString &text, bool on, auto then) {
        auto *a = to->addAction(text, to, then);
        a->setCheckable(true);
        a->setChecked(on);
        if (g)
            g->addAction(a);
        return a;
    };
    auto *view = sub(m, u"View"_s);
    auto *sizes = new QActionGroup(view);
    const int size = get("iconSize").toInt();
    choice(view, sizes, u"Large icons"_s, size >= 4, [this] { set("iconSize", 4); });
    choice(view, sizes, u"Medium icons"_s, size == 3, [this] { set("iconSize", 3); });
    choice(view, sizes, u"Small icons"_s, size <= 2, [this] { set("iconSize", 2); });
    view->addSeparator();
    const int sort = get("sortMode").toInt();
    choice(view, nullptr, u"Auto arrange icons"_s, sort != -1, [this](bool on) { set("sortMode", on ? 0 : -1); });
    choice(view, nullptr, u"Lock icons in place"_s, get("locked").toBool(), [this](bool on) { set("locked", on); });
    view->addSeparator();
    choice(view, nullptr, u"Show desktop icons"_s, get("filterMode").toInt() == 0, [this](bool on) {
        set("filterPattern", u"*"_s);
        set("filterMimeTypes", QStringList{u"all/all"_s});
        set("filterMode", on ? 0 : 2); // hides what matches, and all match
    });
    choice(view, nullptr, u"Show desktop gadgets"_s, Gadgets::shown(), [](bool on) { Gadgets::self()->show(on); });

    auto *by = sub(m, u"Sort by"_s);
    auto *modes = new QActionGroup(by);
    for (const auto &[text, mode] : {std::pair(u"Name"_s, 0), {u"Size"_s, 1}, {u"Item type"_s, 6}, {u"Date modified"_s, 2}})
        choice(by, modes, text, sort == mode, [this, mode, sort] {
            set("sortDesc", sort == mode && !get("sortDesc").toBool());
            set("sortMode", mode);
        });
    m->addAction(u"Refresh"_s, m, [this] {
        if (m_folder)
            QMetaObject::invokeMethod(m_folder, "refresh");
    });
    m->addSeparator();

    const auto *clip = QApplication::clipboard()->mimeData();
    auto *paste = kde("paste");
    auto *p = m->addAction(u"Paste"_s, m, [paste] { paste->trigger(); });
    p->setEnabled(paste && paste->isEnabled());
    const auto links = clip ? KUrlMimeData::urlsFromMimeData(clip) : QList<QUrl>();
    m->addAction(u"Paste shortcut"_s, m, [links] { command(u"lin09-explorer"_s, QStringList{u"--do"_s, u"link"_s} + texts(links)); })->setEnabled(!links.isEmpty());
    if (auto *undo = kde("undo"); undo && undo->isEnabled())
        m->addAction(undo->text().remove('&').remove(':'), QKeySequence(), m, [undo] { undo->trigger(); });
    m->addSeparator();

    auto *neu = sub(m, u"New"_s);
    neu->addAction(icon(u"folder"_s), u"Folder"_s, m, [this] { create(u"New folder"_s, {}, true); });
    neu->addAction(icon(u"emblem-symbolic-link"_s, u"insert-link"_s), u"Shortcut"_s, m, [] { command(u"lin09-explorer"_s, {u"--do"_s, u"new-shortcut"_s}); });
    neu->addSeparator();
    neu->addAction(icon(u"text-plain"_s), u"Text Document"_s, m, [this] { create(u"New Text Document.txt"_s, {}, false); });
    neu->addAction(icon(u"application-rtf"_s), u"Rich Text Document"_s, m, [this] { create(u"New Rich Text Document.rtf"_s, "{\\rtf1}", false); });
    neu->addAction(icon(u"image-bmp"_s), u"Bitmap Image"_s, m, [this] {
        QImage i(640, 480, QImage::Format_RGB32);
        i.fill(Qt::white);
        QBuffer b;
        b.open(QIODevice::WriteOnly);
        i.save(&b, "PNG");
        create(u"New Bitmap Image.png"_s, b.data(), false);
    });
    neu->addAction(icon(u"application-zip"_s), u"Compressed (zipped) Folder"_s, m, [this] { create(u"New Compressed (zipped) Folder.zip"_s, QByteArray("PK\x05\x06", 4) + QByteArray(18, '\0'), false); });
    const QDir own(QStandardPaths::writableLocation(QStandardPaths::TemplatesLocation));
    if (own.path() != QDir::homePath())
        if (const auto l = own.entryInfoList(QDir::Files, QDir::Name); !l.isEmpty()) {
            neu->addSeparator();
            for (const auto &f : l)
                neu->addAction(icon(KFileItem(QUrl::fromLocalFile(f.filePath())).iconName()), f.completeBaseName().replace('&', "&&"_L1), m, [this, f] {
                    QFile x(f.filePath());
                    if (x.open(QIODevice::ReadOnly))
                        create(f.fileName(), x.readAll(), false);
                });
        }
    m->addSeparator();
    m->addAction(icon(u"video-display"_s), u"Screen resolution"_s, m, [] { command(u"lin09-controlpanel"_s, {u"display/1"_s}); });
    if (there(u"lin09-gadgets"_s))
        m->addAction(icon(u"lin09-gadgets"_s), u"Gadgets"_s, m, [] {
            Gadgets::self()->show(true);
            command(u"lin09-gadgets"_s, {});
        });
    m->addAction(icon(u"lin09-cat-appearance"_s), u"Personalize"_s, m, [] { command(u"lin09-controlpanel"_s, {u"personalization"_s}); });
}

void DesktopMenus::create(const QString &wanted, const QByteArray &data, bool isFolder)
{
    const auto in = folder();
    auto u = in;
    const auto base = isFolder ? wanted : QFileInfo(wanted).completeBaseName(), end = isFolder ? QString() : '.' + QFileInfo(wanted).suffix();
    auto name = wanted;
    for (int n = 2; in.isLocalFile() && QFileInfo::exists(in.toLocalFile() + '/' + name); ++n)
        name = u"%1 (%2)%3"_s.arg(base).arg(n).arg(end);
    u.setPath(in.path() + '/' + name);
    KIO::Job *job = isFolder ? static_cast<KIO::Job *>(KIO::mkdir(u)) : KIO::storedPut(data, u, -1, KIO::HideProgressInfo);
    KIO::FileUndoManager::self()->recordJob(isFolder ? KIO::FileUndoManager::Mkdir : KIO::FileUndoManager::Put, {}, u, job);
    connect(job, &KJob::result, this, [this, job, u] {
        if (job->error())
            return;
        // puts it where the menu was
        if (auto *neu = kde("newMenu"))
            QMetaObject::invokeMethod(neu, "fileCreated", Q_ARG(QUrl, QUrl(u"desktop:/"_s + u.fileName())));
        renameWhenThere(u, 25);
    });
}

/// A new item gets its name on the desktop itself, as soon as it is there
void DesktopMenus::renameWhenThere(const QUrl &url, int tries)
{
    if (!m_folder || tries < 1)
        return;
    const auto *model = qobject_cast<QAbstractItemModel *>(m_folder.data());
    auto *adapter = m_folder->property("viewAdapter").value<QObject *>();
    auto *grid = adapter ? qobject_cast<QQuickItem *>(adapter->property("adapterView").value<QObject *>()) : nullptr;
    if (!model || !grid)
        return;
    int row = -1;
    const int role = model->roleNames().key("url");
    for (int i = 0; i < model->rowCount() && row < 0; ++i)
        if (model->index(i, 0).data(role).toUrl().fileName() == url.fileName())
            row = i;
    if (row < 0)
        return QTimer::singleShot(80, this, [this, url, tries] { renameWhenThere(url, tries - 1); });
    int place = -1;
    if (auto *positioner = adapter->property("adapterModel").value<QObject *>(); positioner && positioner->property("enabled").toBool())
        QMetaObject::invokeMethod(positioner, "indexForUrl", Q_RETURN_ARG(int, place), Q_ARG(QUrl, url));
    QMetaObject::invokeMethod(m_folder, "setSelected", Q_ARG(int, row));
    grid->setProperty("currentIndex", place < 0 ? row : place);
    QMetaObject::invokeMethod(m_folder, "updateActions");
    for (QQuickItem *i = grid; i; i = i->parentItem())
        if (i->metaObject()->indexOfMethod("rename()") >= 0) {
            i->window()->requestActivate();
            QTimer::singleShot(60, i, [i] { QMetaObject::invokeMethod(i, "rename"); });
            return;
        }
}

// ---------------------------------------------------------------- the taskbar

/// An entry that opens a page of the Control Panel
static void page(QMenu *m, const QString &text, const QString &id, const QString &pic = {})
{
    m->addAction(icon(pic), text, m, [id] { command(u"lin09-controlpanel"_s, {id}); });
}
static void kwin(const QString &shortcut)
{
    auto c = QDBusMessage::createMethodCall(u"org.kde.kglobalaccel"_s, u"/component/kwin"_s, u"org.kde.kglobalaccel.Component"_s, u"invokeShortcut"_s);
    c << shortcut;
    QDBusConnection::sessionBus().call(c, QDBus::NoBlock);
}

void DesktopMenus::taskbar(QMenu *m, Plasma::Applet *a)
{
    const auto id = a ? a->pluginMetaData().pluginId() : QString();
    if (a) {
        for (auto *x : a->contextualActions())
            if (x)
                m->addAction(x);
        if (id == "org.lin09.clock"_L1) {
            page(m, u"Adjust date/time"_s, u"datetime"_s, u"lin09-datetime"_s);
            page(m, u"Customize notification icons"_s, u"trayicons"_s);
        } else if (auto *x = a->internalAction(u"configure"_s); x && x->isEnabled() && !id.startsWith("org.lin09."_L1)) { // the taskbar's own settings are in "Properties"
            m->addAction(x);
        }
        line(m);
    }
    m->addAction(u"Cascade windows"_s, m, [] { kwin(u"lin09-cascade"_s); });
    m->addAction(u"Show windows stacked"_s, m, [] { kwin(u"lin09-stacked"_s); });
    m->addAction(u"Show windows side by side"_s, m, [] { kwin(u"lin09-side"_s); });
    m->addAction(KWindowSystem::showingDesktop() ? u"Show open windows"_s : u"Show the desktop"_s, m, [] { KWindowSystem::setShowingDesktop(!KWindowSystem::showingDesktop()); });
    line(m);
    m->addAction(icon(u"org.lin09.taskmanager"_s), u"Start Task Manager"_s, m, [] { command(u"lin09-taskmanager"_s); });
    line(m);
    page(m, u"Properties"_s, u"taskbar"_s, u"lin09-taskbar"_s);
}

/// Signs beside the clock that were added by the user; Lin09's own bring their menus themselves
void DesktopMenus::tray(QMenu *m, Plasma::Applet *a)
{
    m->clear();
    for (auto *x : a->contextualActions())
        if (x && x->isVisible())
            m->addAction(x);
    line(m);
    page(m, u"Customize notification icons"_s, u"trayicons"_s);
}

// ---------------------------------------------------------------- icons on the desktop

void DesktopMenus::icons(QMenu *m)
{
    const auto urls = selected();
    if (urls.isEmpty())
        return;
    const bool one = urls.size() == 1;
    const auto path = one && urls[0].isLocalFile() ? urls[0].toLocalFile() : QString();
    KFileItemList items;
    for (const auto &u : urls)
        items << KFileItem(u);
    const KFileItemListProperties props(items);
    const bool dirs = props.isDirectory();

    QString link, id;
    bool program = false;
    if (!path.isEmpty() && KDesktopFile::isDesktopFile(path)) {
        const KDesktopFile f(path);
        link = f.hasLinkType() ? f.readUrl() : f.desktopGroup().readEntry("X-Lin09-Place"); // "home:/" in the icon of the user's folder
        program = f.hasApplicationType() && link.isEmpty();
        id = Pins::idOf(path);
    }
    const auto separate = [m] { line(m); };

    m->setDefaultAction(m->addAction(u"Open"_s, m, [this, link] {
        if (link.startsWith("computer:"_L1)) // only the file manager of Lin09 knows this place
            command(u"lin09-explorer"_s, {link});
        else if (m_folder)
            QMetaObject::invokeMethod(m_folder, "runSelected");
    }));

    if (program) {
        if (const auto s = KService::Ptr(new KService(path)); s->isValid())
            for (const auto &a : s->actions())
                if (!a.isSeparator() && !a.noDisplay() && a.name() != "admin"_L1) // that one follows below
                    m->addAction(icon(a.icon()), a.text().replace('&', "&&"_L1), m, [a] { (new KIO::ApplicationLauncherJob(a))->start(); });
        m->addAction(icon(u"lin09-shield"_s, u"security-high"_s), u"Run as administrator"_s, m, [path] { command(u"lin09-explorer"_s, {u"--do"_s, u"admin"_s, path}); });
        separate();
        auto *corona = m_desktop->corona();
        const bool bar = Pins::onTaskbar(corona, id), start = Pins::inStartMenu(id);
        m->addAction(bar ? u"Unpin from Taskbar"_s : u"Pin to Taskbar"_s, m, [corona, id, bar] { Pins::setOnTaskbar(corona, id, !bar); });
        m->addAction(start ? u"Unpin from Start Menu"_s : u"Pin to Start Menu"_s, m, [id, start] { Pins::setInStartMenu(id, !start); });
    } else if (link.startsWith("computer:"_L1)) {
        m->addAction(icon(u"lin09-shield"_s), u"Manage"_s, m, [] { command(u"lin09-controlpanel"_s, {u"tools"_s}); });
        separate();
        m->addAction(u"Map network drive..."_s, m, [] { command(u"lin09-explorer"_s, {u"--do"_s, u"map"_s}); });
    } else if (link.startsWith("home:"_L1)) {
        m->addAction(u"Open in Command Prompt"_s, m, [] { command(u"lin09-commandprompt"_s, {u"--workdir"_s, QDir::homePath()}); });
    } else if (link.startsWith("trash:"_L1)) {
        if (auto *empty = kde("emptyTrash"))
            m->addAction(u"Empty Recycle Bin"_s, m, [] { command(u"lin09-explorer"_s, {u"--do"_s, u"empty"_s}); })->setEnabled(empty->isEnabled());
    } else if (dirs) {
        if (!path.isEmpty()) {
            m->addAction(u"Open in Command Prompt"_s, m, [path] { command(u"lin09-commandprompt"_s, {u"--workdir"_s, path}); });
            separate();
            m->addAction(icon(u"system-users"_s), u"Share with people on this network..."_s, m, [path] { command(u"lin09-explorer"_s, {u"--do"_s, u"share"_s, path}); });
        }
    } else if (link.isEmpty()) {
        const auto mime = items[0].determineMimeType();
        if (!path.isEmpty()) {
            const bool picture = mime.name().startsWith("image/"_L1), text = mime.inherits(u"text/plain"_s);
            const bool document = mime.inherits(u"application/rtf"_s) || mime.name().endsWith("wordprocessingml.document"_L1) || mime.name() == "application/vnd.oasis.opendocument.text"_L1;
            if (picture && mime.name() != "image/svg+xml"_L1 && there(u"lin09-paint"_s))
                m->addAction(u"Edit"_s, m, [path] { command(u"lin09-paint"_s, {path}); });
            else if (text)
                m->addAction(u"Edit"_s, m, [path] { command(u"lin09-notepad"_s, {path}); });
            m->addAction(u"Print"_s, m, [path] { command(u"lin09-explorer"_s, {u"--do"_s, u"print"_s, path}); })->setVisible(text || mime.name() == "application/pdf"_L1 || (picture && there(u"lin09-photoviewer"_s)) || (document && there(u"lin09-wordpad"_s)));
            if (picture)
                m->addAction(u"Set as desktop background"_s, m, [path] { command(u"plasma-apply-wallpaperimage"_s, {path}); });
            if (mime.inherits(u"application/zip"_s) || mime.inherits(u"application/x-tar"_s) || mime.inherits(u"application/x-7z-compressed"_s) || mime.name() == "application/vnd.rar"_L1 || mime.name().endsWith("-compressed-tar"_L1))
                m->addAction(u"Extract All..."_s, m, [path] { command(u"lin09-explorer"_s, {u"--do"_s, u"extract"_s, path}); });
        }
        separate();
        if (!props.mimeType().isEmpty()) { // all of one kind
            auto *with = sub(m, u"Open with"_s);
            for (const auto &p : KApplicationTrader::queryByMimeType(props.mimeType()))
                with->addAction(icon(p->icon()), p->name().replace('&', "&&"_L1), m, [p, urls] { open(p, urls); });
            line(with);
            with->addAction(u"Choose default program..."_s, m, [urls] { open({}, urls); }); // KDE asks which one
        }
    }
    if (one && items[0].isLink())
        m->addAction(u"Open file location"_s, m, [path] { command(u"lin09-explorer"_s, {u"--select"_s, QFileInfo(path).canonicalFilePath()}); });
    separate();

    // to other places
    const auto away = [urls](const QStringList &what) { command(u"lin09-explorer"_s, QStringList{u"--do"_s} + what + texts(urls)); };
    if (link.isEmpty() || !one) {
        auto *send = sub(m, u"Send to"_s);
        send->addAction(icon(u"application-zip"_s), u"Compressed (zipped) folder"_s, m, [away] { away({u"zip"_s}); });
        send->addAction(icon(u"folder-documents"_s), u"Documents"_s, m, [away] { away({u"copy"_s, QUrl::fromLocalFile(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).toString()}); });
        send->addAction(icon(u"internet-mail"_s), u"Mail recipient"_s, m, [away] { away({u"mail"_s}); });
        bool line = false;
        for (const auto &d : Solid::Device::listFromType(Solid::DeviceInterface::StorageAccess)) {
            const auto *a = d.as<Solid::StorageAccess>();
            const Solid::StorageDrive *drive = nullptr;
            for (auto x = d; x.isValid() && !drive; x = x.parent())
                drive = x.as<Solid::StorageDrive>();
            if (!a->isAccessible() || !drive || !(drive->isRemovable() || drive->isHotpluggable()) || d.is<Solid::OpticalDisc>())
                continue;
            if (!std::exchange(line, true))
                send->addSeparator();
            send->addAction(icon(d.icon()), d.displayName().replace('&', "&&"_L1), m, [away, to = a->filePath()] { away({u"copy"_s, QUrl::fromLocalFile(to).toString()}); });
        }
        separate();
        for (const auto &[name, text] : {std::pair("cut", u"Cut"_s), {"copy", u"Copy"_s}})
            if (auto *a = kde(name))
                m->addAction(text, m, [a] { a->trigger(); })->setEnabled(a->isEnabled());
        if (auto *a = kde("pasteto"); one && dirs && a && a->isEnabled())
            m->addAction(u"Paste"_s, m, [a] { a->trigger(); });
        separate();
    }
    m->addAction(u"Create shortcut"_s, m, [away] { away({u"link"_s}); });
    if (auto *a = kde("trash"))
        m->addAction(u"Delete"_s, m, [a] { a->trigger(); })->setEnabled(a->isEnabled());
    if (auto *a = kde("rename"))
        m->addAction(u"Rename"_s, m, [a] { a->trigger(); })->setEnabled(a->isEnabled() && one);
    separate();
    m->addAction(u"Properties"_s, m, [away, link] {
        if (link.startsWith("computer:"_L1))
            command(u"lin09-controlpanel"_s, {u"system"_s});
        else if (link.startsWith("remote:"_L1))
            command(u"lin09-controlpanel"_s, {u"network"_s});
        else if (link.startsWith("home:"_L1))
            command(u"lin09-explorer"_s, {u"--do"_s, u"properties"_s, QDir::homePath()});
        else if (link.startsWith("trash:"_L1))
            command(u"lin09-controlpanel"_s, {u"recyclebin"_s});
        else
            away({u"properties"_s});
    });
}
#include "moc_desktopmenus.cpp"
