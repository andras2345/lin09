// SPDX-License-Identifier: GPL-2.0-or-later
#include "shellhelper.h"
#include "desktopmenus.h"
#include "gadgets.h"
#include <KDesktopFile>
#include <KFilePlacesModel>
#include <KIO/ApplicationLauncherJob>
#include <KIO/CommandLauncherJob>
#include <KIO/OpenUrlJob>
#include <KIO/Global>
#include <KService>
#include <KServiceAction>
#include <KUser>
#include <LayerShellQt/Window>
#include <Plasma/Applet>
#include <Plasma/Containment>
#include <PlasmaActivities/Stats/ResultSet>
#include <PlasmaActivities/Stats/Terms>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QJSEngine>
#include <QMenu>
#include <QPointer>
#include <QProcess>
#include <QQuickItem>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QTimer>
#include <QTimeZone>
#include <algorithm>
#include <memory>

using namespace Qt::StringLiterals;
namespace KAStats = KActivities::Stats;
using namespace KAStats;
using namespace KAStats::Terms;

void ShellHelper::peek(const QVariantList &windowIds)
{
    QStringList ids;
    for (const QVariant &v : windowIds)
        ids << v.toString();
    QDBusMessage m = QDBusMessage::createMethodCall(u"org.kde.KWin.HighlightWindow"_s, u"/org/kde/KWin/HighlightWindow"_s, u"org.kde.KWin.HighlightWindow"_s, u"highlightWindows"_s);
    m << ids;
    QDBusConnection::sessionBus().call(m, QDBus::NoBlock);
}

void ShellHelper::peekDesktop(bool on)
{
    // done by the KWin effect lin09-peek
    QDBusMessage m = QDBusMessage::createMethodCall(u"org.kde.kglobalaccel"_s, u"/component/kwin"_s, u"org.kde.kglobalaccel.Component"_s, u"invokeShortcut"_s);
    m << (on ? u"Lin09 Peek Start"_s : u"Lin09 Peek End"_s);
    QDBusConnection::sessionBus().call(m, QDBus::NoBlock);
}

QColor ShellHelper::iconColor(const QVariant &v) const
{
    QIcon icon = v.canConvert<QIcon>() ? v.value<QIcon>() : QIcon();
    if (icon.isNull())
        icon = QIcon::fromTheme(v.toString());
    const QImage img = icon.pixmap(32, 32).toImage().convertToFormat(QImage::Format_ARGB32);
    // the most common strong colour, by hue
    qreal weight[12] = {}, r[12] = {}, g[12] = {}, b[12] = {};
    for (int y = 0; y < img.height(); y++) {
        const QRgb *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        for (int x = 0; x < img.width(); x++) {
            const QColor c = QColor::fromRgba(line[x]);
            if (c.alphaF() < .5 || c.hsvHueF() < 0)
                continue;
            const qreal w = c.hsvSaturationF() * c.hsvSaturationF() * c.valueF() * c.alphaF();
            const int i = int(c.hsvHueF() * 12) % 12;
            weight[i] += w;
            r[i] += c.redF() * w;
            g[i] += c.greenF() * w;
            b[i] += c.blueF() * w;
        }
    }
    int best = 0;
    for (int i = 1; i < 12; i++)
        if (weight[i] > weight[best])
            best = i;
    if (weight[best] < 6)
        return QColor(150, 205, 255);
    QColor c = QColor::fromRgbF(r[best] / weight[best], g[best] / weight[best], b[best] / weight[best]);
    // light and vivid, so it shines through the glass
    return QColor::fromHsvF(c.hsvHueF(), qMin(1., c.hsvSaturationF() * .85), qMax(.96, c.valueF()));
}

QVariant ShellHelper::onLight(const QVariant &icon, const QColor &ink) const
{
    QImage img = icon.value<QIcon>().pixmap(QSize(16, 16), qApp->devicePixelRatio()).toImage().convertToFormat(QImage::Format_ARGB32);
    const auto alpha = [&img](int x, int y) { return img.valid(x, y) ? qAlpha(img.pixel(x, y)) / 255. : 0.; };
    qreal area = 0, white = 0, edge = 0, whiteEdge = 0;
    for (int y = 0; y < img.height(); ++y)
        for (int x = 0; x < img.width(); ++x) {
            const QRgb c = img.pixel(x, y);
            const qreal a = alpha(x, y), open = a * (4 - alpha(x - 1, y) - alpha(x + 1, y) - alpha(x, y - 1) - alpha(x, y + 1));
            const qreal w = std::clamp((std::min({qRed(c), qGreen(c), qBlue(c)}) - 150) / 60., 0., 1.);
            area += a, edge += open;
            white += a * w, whiteEdge += open * w;
        }
    if (white <= area * .6 || whiteEdge <= edge * .6)
        return icon;
    for (int y = 0; y < img.height(); ++y)
        for (int x = 0; x < img.width(); ++x) {
            const QRgb c = img.pixel(x, y);
            const int high = std::max({qRed(c), qGreen(c), qBlue(c), 1}), low = std::min({qRed(c), qGreen(c), qBlue(c)});
            const qreal grey = std::max(0., 1 - 2. * (high - low) / high);
            const auto turned = [grey, high](int now, int dark) { return qRound(now * (1 - grey) + (dark + (255 - dark) * (255 - high) / 255.) * grey); };
            img.setPixel(x, y, qRgba(turned(qRed(c), ink.red()), turned(qGreen(c), ink.green()), turned(qBlue(c), ink.blue()), qAlpha(c)));
        }
    return QIcon(QPixmap::fromImage(img));
}

static KService::Ptr serviceFor(const QUrl &launcher)
{
    if (launcher.scheme() == "applications"_L1)
        return KService::serviceByMenuId(launcher.path());
    if (launcher.isLocalFile() && KDesktopFile::isDesktopFile(launcher.toLocalFile()))
        return KService::serviceByDesktopPath(launcher.toLocalFile());
    return {};
}

QVariantList ShellHelper::jumpList(const QUrl &launcher)
{
    m_jumps.clear();
    QVariantList sections;
    const KService::Ptr service = serviceFor(launcher);
    if (!service)
        return sections;
    int n = 0;
    auto add = [&](QVariantList &list, const QString &text, const QString &icon, const QString &tip, std::function<void()> run) {
        const QString key = QString::number(n++);
        m_jumps[key] = std::move(run);
        list << QVariantMap{{u"text"_s, text}, {u"icon"_s, icon}, {u"key"_s, key}, {u"tip"_s, tip}};
    };
    auto openWith = [service](const QUrl &url) {
        return [service, url] {
            auto job = new KIO::ApplicationLauncherJob(service);
            job->setUrls({url});
            job->start();
        };
    };

    if (service->categories().contains(u"FileManager"_s)) {
        // the file manager offers the places; the Recycle Bin is one of its tasks
        QVariantList list;
        KFilePlacesModel places;
        const KUser me;
        const QString full = me.property(KUser::FullName).toString();
        for (int i = 0; i < places.rowCount() && list.size() < 10; i++) {
            const QModelIndex idx = places.index(i, 0);
            const QUrl url = places.url(idx);
            if (places.isHidden(idx) || url.scheme().startsWith("recently"_L1) || url.scheme() == "trash"_L1 || !url.isValid())
                continue;
            const bool home = url.isLocalFile() && QDir::cleanPath(url.toLocalFile()) == QDir::homePath();
            add(list, !home ? places.text(idx) : full.isEmpty() ? me.loginName() : full, idx.data(KFilePlacesModel::IconNameRole).toString(), url.toDisplayString(QUrl::PreferLocalFile), openWith(url));
        }
        sections << QVariantMap{{u"title"_s, u"frequent"_s}, {u"items"_s, list}};
    } else {
        QVariantList list;
        QString agent = service->desktopEntryName();
        const ResultSet results(UsedResources | RecentlyUsedFirst | Agent(agent) | Type::any() | Activity::any() | Limit(12));
        for (const auto &r : results) {
            const QUrl url = r.url();
            if (!url.isValid() || (url.isLocalFile() && !QFileInfo::exists(url.toLocalFile())))
                continue;
            add(list, url.fileName().isEmpty() ? url.toDisplayString() : url.fileName(), KIO::iconNameForUrl(url), url.toDisplayString(QUrl::PreferLocalFile), openWith(url));
            if (list.size() >= 10)
                break;
        }
        if (!list.isEmpty())
            sections << QVariantMap{{u"title"_s, u"recent"_s}, {u"items"_s, list}};
    }

    QVariantList tasks;
    const auto actions = service->actions();
    for (const KServiceAction &a : actions) {
        if (a.noDisplay() || a.isSeparator())
            continue;
        add(tasks, a.text(), a.icon().isEmpty() ? service->icon() : a.icon(), {}, [a] { (new KIO::ApplicationLauncherJob(a))->start(); });
    }
    if (!tasks.isEmpty())
        sections << QVariantMap{{u"title"_s, u"tasks"_s}, {u"items"_s, tasks}};
    return sections;
}

void ShellHelper::runJump(const QString &key)
{
    if (auto run = m_jumps.value(key))
        run();
}

void ShellHelper::launch(const QString &desktopId, const QStringList &urls)
{
    const KService::Ptr s = KService::serviceByStorageId(desktopId);
    if (!s)
        return;
    auto job = new KIO::ApplicationLauncherJob(s);
    QList<QUrl> list;
    for (const QString &u : urls)
        list << QUrl::fromUserInput(u);
    job->setUrls(list);
    job->start();
}
void ShellHelper::open(const QUrl &url) { (new KIO::OpenUrlJob(url))->start(); }
void ShellHelper::command(const QString &program, const QStringList &args) { (new KIO::CommandLauncherJob(program, args))->start(); }
bool ShellHelper::exists(const QString &desktopId) const { return KService::serviceByStorageId(desktopId); }
QString ShellHelper::name(const QString &desktopId) const
{
    const auto s = KService::serviceByStorageId(desktopId);
    return s ? s->name() : QString();
}
QString ShellHelper::icon(const QString &desktopId) const
{
    const auto s = KService::serviceByStorageId(desktopId);
    return s ? s->icon() : QString();
}

QUrl ShellHelper::folder(const QString &name) const
{
    static const QHash<QString, QStandardPaths::StandardLocation> dirs{{u"documents"_s, QStandardPaths::DocumentsLocation}, {u"pictures"_s, QStandardPaths::PicturesLocation}, {u"music"_s, QStandardPaths::MusicLocation},
        {u"videos"_s, QStandardPaths::MoviesLocation}, {u"downloads"_s, QStandardPaths::DownloadLocation}, {u"home"_s, QStandardPaths::HomeLocation}, {u"desktop"_s, QStandardPaths::DesktopLocation}};
    if (!dirs.contains(name))
        return QUrl::fromLocalFile(QDir::homePath() + u'/' + name);
    return QUrl::fromLocalFile(QStandardPaths::writableLocation(dirs[name]));
}

void ShellHelper::place(QWindow *window, qreal left, qreal bottom, bool keyboard, const QString &scope)
{
    if (!window)
        return;
    auto l = LayerShellQt::Window::get(window);
    if (!l)
        return;
    l->setAnchors({LayerShellQt::Window::AnchorLeft, LayerShellQt::Window::AnchorBottom});
    l->setLayer(LayerShellQt::Window::LayerTop);
    l->setExclusiveZone(-1); // measured from the edge of the screen, not from the taskbar
    l->setKeyboardInteractivity(keyboard ? LayerShellQt::Window::KeyboardInteractivityOnDemand : LayerShellQt::Window::KeyboardInteractivityNone);
    l->setActivateOnShow(keyboard);
    l->setScope(scope);
    l->setMargins(QMargins(qRound(left), 0, 0, qRound(bottom)));
    if (const auto *parent = window->transientParent()) // the screen that the taskbar is on
        window->setScreen(parent->screen());
}
void ShellHelper::move(QWindow *window, qreal left, qreal bottom)
{
    if (auto l = window ? LayerShellQt::Window::get(window) : nullptr) {
        l->setMargins(QMargins(qRound(left), 0, 0, qRound(bottom)));
        window->requestUpdate();
    }
}

void ShellHelper::toScreenOf(QWindow *window, QQuickItem *item) const
{
    if (window && item && item->window())
        window->setScreen(item->window()->screen());
}

void ShellHelper::keyboard(QWindow *window)
{
    if (auto l = window ? LayerShellQt::Window::get(window) : nullptr) {
        l->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityOnDemand);
        window->requestUpdate();
        window->requestActivate();
    }
}

void ShellHelper::setPopup(QObject *popup)
{
    if (m_popup == popup)
        return;
    if (m_popup)
        m_popup->setProperty("open", false);
    m_popup = popup;
    Q_EMIT popupChanged();
}

void ShellHelper::networkSettings(const QString &connection, const QJSValue &then)
{
    if (connection.isEmpty())
        return;
    const auto ask = QDBusMessage::createMethodCall(u"org.freedesktop.NetworkManager"_s, connection, u"org.freedesktop.NetworkManager.Settings.Connection"_s, u"GetSettings"_s);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(ask), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, then](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        QVariantMap about;
        if (!w->isError())
            about = qdbus_cast<QMap<QString, QVariantMap>>(w->reply().arguments().value(0).value<QDBusArgument>())[u"connection"_s];
        const auto place = about[u"zone"_s].toString();
        auto answer = qjsEngine(this)->newObject();
        answer.setProperty(u"place"_s, place == "home"_L1 || place == "work"_L1 ? place : u"public"_s);
        answer.setProperty(u"automatic"_s, about.value(u"autoconnect"_s, true).toBool());
        then.call({answer});
    });
}

void ShellHelper::play(const QString &sound)
{
    QProcess::startDetached(u"canberra-gtk-play"_s, {u"-i"_s, sound});
}

void ShellHelper::showVolume(int percent)
{
    auto m = QDBusMessage::createMethodCall(u"org.kde.plasmashell"_s, u"/org/kde/osdService"_s, u"org.kde.osdService"_s, u"volumeChanged"_s);
    m << percent;
    QDBusConnection::sessionBus().call(m, QDBus::NoBlock);
}

void ShellHelper::soundKey(const QString &, const QString &key)
{
    if (key == "mute"_L1 || key.startsWith("increase_volume"_L1) || key.startsWith("decrease_volume"_L1))
        Q_EMIT volumeKeyPressed();
}

QString ShellHelper::program(const QString &launcher) const
{
    const auto id = Pins::idOf(launcher);
    return exists(id) ? id : QString();
}
QVariantList ShellHelper::actions(const QString &desktopId) const
{
    QVariantList l;
    if (const auto s = KService::serviceByStorageId(desktopId))
        for (const auto &a : s->actions())
            if (!a.isSeparator() && !a.noDisplay() && a.name() != "admin"_L1) // every program has "Run as administrator"
                l << QVariantMap{{u"text"_s, a.text().replace(u'&', "&&"_L1)}, {u"icon"_s, a.icon()}, {u"name"_s, a.name()}};
    return l;
}
void ShellHelper::runAction(const QString &desktopId, const QString &name)
{
    if (const auto s = KService::serviceByStorageId(desktopId))
        for (const auto &a : s->actions())
            if (a.name() == name)
                (new KIO::ApplicationLauncherJob(a))->start();
}

void ShellHelper::fill(QMenu *menu, const QVariantList &entries, QString *chosen)
{
    for (const auto &v : entries) {
        const auto e = v.toMap();
        const auto text = e.value(u"text"_s).toString();
        if (text.isEmpty()) {
            if (!menu->isEmpty() && !menu->actions().last()->isSeparator())
                menu->addSeparator();
            continue;
        }
        const auto pic = e.value(u"icon"_s).toString();
        const auto i = pic.isEmpty() ? QIcon() : QIcon::fromTheme(pic);
        if (const auto more = e.value(u"items"_s).toList(); !more.isEmpty()) {
            auto *sub = new QMenu(text, menu);
            sub->setIcon(i);
            connect(sub, &QMenu::aboutToShow, menu, [menu, sub] {
                if (sub->winId() && menu->windowHandle())
                    sub->windowHandle()->setTransientParent(menu->windowHandle());
            });
            menu->addMenu(sub);
            fill(sub, more, chosen);
            continue;
        }
        const auto key = e.value(u"key"_s, text).toString();
        auto *a = menu->addAction(i, text, menu, [chosen, key] { *chosen = key; });
        a->setEnabled(e.value(u"enabled"_s, true).toBool());
        if (e.contains(u"checked"_s)) {
            a->setCheckable(true);
            a->setChecked(e.value(u"checked"_s).toBool());
        }
        if (e.value(u"bold"_s).toBool())
            menu->setDefaultAction(a);
    }
}

void ShellHelper::menu(QQuickItem *item, qreal x, qreal y, const QVariantList &entries, const QJSValue &then)
{
    if (!item || !item->window())
        return;
    auto *m = new QMenu;
    m->setProperty("lin09", true); // DesktopMenus leaves it alone
    auto chosen = std::make_shared<QString>();
    fill(m, entries, chosen.get());
    connect(m, &QMenu::aboutToHide, this, [m, chosen, then] {
        // the choice comes after the menu has closed
        QTimer::singleShot(0, m, [m, chosen, then] {
            m->deleteLater();
            if (then.isCallable())
                then.call({QJSValue(*chosen)});
        });
    });
    // the menu takes over the pointer, so that the item must not wait for its release
    if (auto *g = item->window()->mouseGrabberItem())
        g->ungrabMouse();
    m->winId();
    m->windowHandle()->setTransientParent(item->window());
    m->popup(item->mapToGlobal(QPointF(x, y)).toPoint());
}

ShellHelper::ShellHelper(QObject *parent) : QObject(parent)
{
    if (qApp->applicationName() != "plasmashell"_L1)
        return;
    DesktopMenus::start();
    for (const auto &name : {u"globalShortcutPressed"_s, u"globalShortcutRepeated"_s})
        QDBusConnection::sessionBus().connect(u"org.kde.kglobalaccel"_s, u"/component/kmix"_s, u"org.kde.kglobalaccel.Component"_s, name, this, SLOT(soundKey(QString,QString)));
}

static Plasma::Corona *coronaOf(QObject *applet)
{
    const auto *a = qobject_cast<Plasma::Applet *>(applet);
    return a && a->containment() ? a->containment()->corona() : nullptr;
}
QVariantList ShellHelper::timeZones() const
{
    struct Zone {
        int offset;
        QString id, text;
    };
    QList<Zone> all;
    const auto now = QDateTime::currentDateTimeUtc();
    static const QStringList regions{u"Africa"_s, u"America"_s, u"Antarctica"_s, u"Asia"_s, u"Atlantic"_s, u"Australia"_s, u"Europe"_s, u"Indian"_s, u"Pacific"_s};
    for (const auto &id : QTimeZone::availableTimeZoneIds()) {
        const auto name = QString::fromLatin1(id);
        if (!regions.contains(name.section('/', 0, 0)) || !name.contains('/') || QTimeZone(id).territory() == QLocale::AnyTerritory)
            continue;
        const int offset = QTimeZone(id).standardTimeOffset(now), minutes = qAbs(offset) / 60;
        all << Zone{offset, name, u"(UTC%1%2:%3) %4"_s.arg(offset < 0 ? u'-' : u'+').arg(minutes / 60, 2, 10, QChar('0')).arg(minutes % 60, 2, 10, QChar('0')).arg(name.section('/', -1).replace('_', ' '))};
    }
    std::sort(all.begin(), all.end(), [](const Zone &a, const Zone &b) { return a.offset != b.offset ? a.offset < b.offset : a.text < b.text; });
    QVariantList l;
    for (const auto &z : std::as_const(all))
        l << QVariantMap{{u"id"_s, z.id}, {u"text"_s, z.text}};
    return l;
}

void ShellHelper::ready(QObject *applet) { Gadgets::self()->watch(coronaOf(applet)); }
bool ShellHelper::onTaskbar(QObject *applet, const QString &id) const { return Pins::onTaskbar(coronaOf(applet), Pins::idOf(id)); }
void ShellHelper::setOnTaskbar(QObject *applet, const QString &id, bool on) { Pins::setOnTaskbar(coronaOf(applet), Pins::idOf(id), on); }

#include "moc_shellhelper.cpp"
