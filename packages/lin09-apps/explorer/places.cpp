// SPDX-License-Identifier: GPL-2.0-or-later
#include "places.h"
#include "dialogs.h"
#include "system.h"
#include <KApplicationTrader>
#include <KConfig>
#include <KIO/Global>
#include <KIO/ListJob>
#include <KProtocolInfo>
#include <KProtocolManager>
#include <KService>
#include <KShell>
#include <KUser>
#include <QDir>
#include <QFileInfo>
#include <QPushButton>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QUrlQuery>
#include <Solid/Block>
#include <Solid/Camera>
#include <Solid/Device>
#include <Solid/DeviceNotifier>
#include <Solid/GenericInterface>
#include <Solid/NetworkShare>
#include <Solid/OpticalDisc>
#include <Solid/OpticalDrive>
#include <Solid/PortableMediaPlayer>
#include <Solid/StorageAccess>
#include <Solid/StorageDrive>
#include <Solid/StorageVolume>
#include <algorithm>
#include <memory>
#include <thread>

using namespace Lin09;

namespace Places
{
static QString xdg(QStandardPaths::StandardLocation l) { return QStandardPaths::writableLocation(l); }

static QList<Library> normal()
{
    const auto one = [](const char *id, const char *icon, const char *kind, QStandardPaths::StandardLocation l) {
        return Library{id, id, icon, kind, {QUrl::fromLocalFile(xdg(l))}};
    };
    return {one("Documents", "folder-documents", "documents", QStandardPaths::DocumentsLocation), one("Music", "folder-music", "music", QStandardPaths::MusicLocation),
            one("Pictures", "folder-pictures", "pictures", QStandardPaths::PicturesLocation), one("Videos", "folder-videos", "videos", QStandardPaths::MoviesLocation)};
}

static KConfigGroup group(const QString &id) { return App::config("Library " + id); }

QList<Library> libraries()
{
    const auto usual = normal();
    QStringList ids;
    for (const auto &l : usual)
        ids << l.id;
    ids = App::config("Libraries").readEntry("List", ids);
    QList<Library> r;
    for (const auto &id : std::as_const(ids)) {
        Library l{id, id, "folder-library", {}, {}};
        for (const auto &u : usual)
            if (u.id == id)
                l = u;
        const auto g = group(id);
        const auto folders = g.readPathEntry("Folders", QStringList());
        if (!folders.isEmpty()) {
            l.folders.clear();
            for (const auto &f : folders)
                l.folders << QUrl::fromUserInput(f);
        }
        l.kind = g.readEntry("Kind", l.kind);
        for (const auto &u : usual) // one that was renamed
            if (u.kind == l.kind)
                l.icon = u.icon;
        r << l;
    }
    return r;
}

Library library(const QString &id)
{
    for (const auto &l : libraries())
        if (l.id == id)
            return l;
    return {};
}

static void saveList(const QStringList &ids)
{
    auto g = App::config("Libraries");
    g.writeEntry("List", ids);
    g.config()->syncNow();
}

void save(const Library &l)
{
    auto g = group(l.id);
    QStringList f;
    for (const auto &u : l.folders)
        f << (u.isLocalFile() ? u.toLocalFile() : u.toString());
    g.writePathEntry("Folders", f);
    g.writeEntry("Kind", l.kind);
    g.config()->syncNow();
}

void addLibrary(const QString &name)
{
    QStringList ids;
    for (const auto &l : libraries())
        ids << l.id;
    if (!ids.contains(name))
        saveList(ids << name);
}

void removeLibrary(const QString &id)
{
    QStringList ids;
    for (const auto &l : libraries())
        if (l.id != id)
            ids << l.id;
    group(id).deleteGroup();
    saveList(ids);
}

bool renameLibrary(const QString &id, const QString &name)
{
    QStringList ids;
    for (const auto &l : libraries())
        ids << l.id;
    const int at = ids.indexOf(id);
    if (at < 0 || name.contains('/') || ids.contains(name, Qt::CaseInsensitive))
        return false;
    auto l = library(id);
    l.id = l.name = name;
    save(l);
    group(id).deleteGroup();
    ids[at] = name;
    saveList(ids);
    return true;
}

void restoreLibraries()
{
    QStringList ids;
    for (const auto &l : normal()) {
        ids << l.id;
        group(l.id).deleteGroup();
    }
    for (const auto &l : libraries())
        if (!ids.contains(l.id))
            ids << l.id;
    saveList(ids);
}

QString libraryOf(const QUrl &url)
{
    for (const auto &l : libraries())
        for (const auto &f : l.folders)
            if (same(f, url) || f.isParentOf(url))
                return l.id;
    return {};
}

QUrl libraryUrl(const QString &id)
{
    QUrl u;
    u.setScheme("libraries");
    u.setPath('/' + id);
    return u;
}

QUrl home() { return QUrl::fromLocalFile(QDir::homePath()); }
QUrl desktop() { return QUrl::fromLocalFile(xdg(QStandardPaths::DesktopLocation)); }
QUrl downloads() { return QUrl::fromLocalFile(xdg(QStandardPaths::DownloadLocation)); }
bool same(const QUrl &a, const QUrl &b) { return a.matches(b, QUrl::StripTrailingSlash | QUrl::NormalizePathSegments); }

QUrl clean(const QUrl &url)
{
    QUrl u = url.adjusted(QUrl::NormalizePathSegments);
    if (u.scheme() == "desktop")
        u = QUrl::fromLocalFile(QDir::cleanPath(desktop().toLocalFile() + '/' + u.path()));
    if (u.path().size() > 1)
        u = u.adjusted(QUrl::StripTrailingSlash);
    if (u.path().isEmpty())
        u.setPath("/");
    return u;
}

QString userName()
{
    static const QString n = [] {
        const KUser u;
        const auto full = u.property(KUser::FullName).toString();
        return full.isEmpty() ? u.loginName() : full;
    }();
    return n;
}

QString archiveFile(const QUrl &url)
{
    static const QStringList schemes{"zip", "tar", "ar", "sevenz", "rar"};
    if (!schemes.contains(url.scheme()))
        return {};
    for (QString p = url.path(); p.size() > 1; p = p.left(p.lastIndexOf('/')))
        if (QFileInfo(p).isFile())
            return p;
    return {};
}

bool ofDevice(const QUrl &u)
{
    static const QStringList schemes{"mtp", "afc", "camera", "gphoto2"};
    return schemes.contains(u.scheme());
}

/// The phone itself, not a folder in it: "mtp:/Name", "afc://number/", or an address that names only the device
static bool isDevice(const QUrl &u)
{
    return u.path().startsWith("udi=") || (u.host().isEmpty() ? u.path().count('/') <= 1 : u.path().size() <= 1);
}

/// The options of the file system at @p path hold "ro"
static bool readOnly(const QString &path)
{
    QFile f("/proc/self/mountinfo"); // 36 35 98:0 /root /place rw,noatime shared:1 - ext4 /dev/sda1 rw
    if (!f.open(QIODevice::ReadOnly))
        return false;
    static const QHash<QByteArray, QByteArray> signs{{"\\040", " "}, {"\\011", "\t"}, {"\\012", "\n"}, {"\\134", "\\"}};
    qsizetype length = 0;
    bool yes = false;
    for (const auto &line : f.readAll().split('\n')) {
        const auto w = line.split(' ');
        const auto dash = w.indexOf("-", 6);
        if (dash < 0 || w.size() < dash + 4)
            continue;
        auto place = w[4];
        for (const auto &[code, sign] : signs.asKeyValueRange())
            place.replace(code, sign);
        const auto p = QString::fromUtf8(place);
        if (p.size() < length || (p != "/" && path != p && !path.startsWith(p + '/')))
            continue;
        length = p.size();
        yes = w[5].split(',').contains("ro") || w[dash + 3].split(',').contains("ro");
    }
    return yes;
}

static KConfigGroup folderKinds() { return App::config("Folder Kinds"); }
QString folderKind(const QUrl &folder)
{
    const auto g = folderKinds();
    bool self = true;
    for (QString p = QDir::cleanPath(folder.toLocalFile()); p.size() > 1; p = QFileInfo(p).path(), self = false)
        if (const auto kind = g.readEntry(p, QString()); !kind.isEmpty() && (self || kind.endsWith("/*")))
            return kind.section('/', 0, 0);
    return {};
}
bool folderKindBelow(const QUrl &folder) { return folderKinds().readEntry(QDir::cleanPath(folder.toLocalFile()), QString()).endsWith("/*"); }
void setFolderKind(const QUrl &folder, const QString &kind, bool below)
{
    auto g = folderKinds();
    const auto p = QDir::cleanPath(folder.toLocalFile());
    kind.isEmpty() ? g.deleteEntry(p) : g.writeEntry(p, below ? kind + "/*" : kind);
    g.config()->syncNow();
}

bool writable(const QUrl &folder)
{
    if (folder.isLocalFile())
        return !readOnly(folder.toLocalFile());
    return KProtocolManager::supportsWriting(folder) && !(ofDevice(folder) && isDevice(folder)); // a phone takes files in its folders only
}

bool removable(const QUrl &file)
{
    return file.isLocalFile() ? !readOnly(file.toLocalFile()) : KProtocolManager::supportsDeleting(file) && !(ofDevice(file) && isDevice(file));
}

/// Cameras have numbers instead of names for their cards: "store_00010001"
static QString folderName(const QUrl &u)
{
    static const QRegularExpression card("^store_([0-9a-f]{4})[0-9a-f]{4}$");
    const auto name = u.fileName();
    if (u.scheme() != "camera")
        return name;
    const auto m = card.match(name);
    const int number = m.captured(1).toInt(nullptr, 16);
    return !m.hasMatch() ? name : number > 1 ? QStringLiteral("Memory Card %1").arg(number) : QStringLiteral("Memory Card");
}

QString name(const QUrl &raw)
{
    const QUrl u = clean(raw);
    const auto s = u.scheme();
    if (s == "computer")
        return "Computer";
    if (s == "libraries")
        return u.path().size() > 1 ? u.path().mid(1) : QStringLiteral("Libraries");
    if (s == "games")
        return "Games";
    if (s == "trash")
        return u.path().size() > 1 ? u.fileName() : QStringLiteral("Recycle Bin");
    if (s == "remote")
        return "Network";
    if (s == "recentlyused")
        return u.path().startsWith("/loc") ? "Recent Places" : "Recent Items";
    if (s == "filenamesearch" || s == "baloosearch")
        return "Search Results";
    if (s == "fonts")
        return "Fonts";
    if (u.isLocalFile()) {
        const auto p = u.toLocalFile();
        if (p == QDir::homePath())
            return userName();
        if (p == QDir::rootPath())
            return Drives::self()->forPath(p).name;
        const auto d = Drives::self()->forPath(p);
        if (d.mounted && d.url.isLocalFile() && QDir::cleanPath(d.url.toLocalFile()) == p)
            return d.name;
        return u.fileName();
    }
    if (ofDevice(u) && isDevice(u))
        if (const auto d = Drives::self()->of(u); !d.name.isEmpty())
            return d.name;
    if (u.path().size() > 1)
        return folderName(u);
    return u.host().isEmpty() ? s == "smb" ? QStringLiteral("Windows network") : s : u.host();
}

QString iconName(const QUrl &raw)
{
    const QUrl u = clean(raw);
    const auto s = u.scheme();
    if (s == "computer")
        return "computer";
    if (s == "libraries")
        return u.path().size() > 1 ? library(u.path().mid(1)).icon : QStringLiteral("folder-library");
    if (s == "games")
        return "applications-games";
    if (s == "trash")
        return u.path().size() > 1 ? QStringLiteral("folder") : KIO::iconNameForUrl(trash());
    if (s == "remote")
        return "network-workgroup";
    if (s == "recentlyused")
        return "document-open-recent";
    if (s == "filenamesearch" || s == "baloosearch")
        return "folder-saved-search";
    if (s == "fonts")
        return "preferences-desktop-font";
    if (s == "smb" && u.path().size() <= 1)
        return u.host().isEmpty() ? "network-workgroup" : "computer";
    if (u.isLocalFile()) {
        const auto p = u.toLocalFile();
        static const QHash<QString, QString> known{{QDir::homePath(), "user-home"},
                                                   {xdg(QStandardPaths::DesktopLocation), "user-desktop"},
                                                   {xdg(QStandardPaths::DownloadLocation), "folder-download"},
                                                   {xdg(QStandardPaths::DocumentsLocation), "folder-documents"},
                                                   {xdg(QStandardPaths::MusicLocation), "folder-music"},
                                                   {xdg(QStandardPaths::PicturesLocation), "folder-pictures"},
                                                   {xdg(QStandardPaths::MoviesLocation), "folder-videos"}};
        const auto k = known.constFind(p);
        if (k != known.cend() && !(p == QDir::homePath() && *k != "user-home"))
            return *k;
        if (p == "/")
            return Drives::self()->forPath(p).icon;
        const auto d = Drives::self()->forPath(p);
        if (d.mounted && d.url.isLocalFile() && QDir::cleanPath(d.url.toLocalFile()) == p)
            return d.icon;
    }
    if (ofDevice(u)) {
        const auto d = isDevice(u) ? Drives::self()->of(u) : Drive();
        return d.icon.isEmpty() ? isDevice(u) ? QStringLiteral("phone") : QStringLiteral("folder") : d.icon;
    }
    if (!archiveFile(u).isEmpty() && archiveFile(u) == u.path())
        return "application-zip";
    const auto n = KIO::iconNameForUrl(u);
    return n.isEmpty() || n == "unknown" || n == "application-octet-stream" ? QStringLiteral("folder") : n;
}

static void walk(QList<Crumb> &r, QUrl base, const QString &rest)
{
    for (const auto &part : rest.split('/', Qt::SkipEmptyParts)) {
        base.setPath((base.path() == "/" ? QString() : base.path()) + '/' + part);
        r << Crumb{folderName(base), base};
    }
}

QList<Crumb> crumbs(const QUrl &raw, const QString &lib)
{
    const QUrl u = clean(raw);
    QList<Crumb> r;
    if (u.scheme() == "libraries") {
        r << Crumb{"Libraries", librariesUrl()};
        if (u.path().size() > 1)
            r << Crumb{u.path().mid(1), u};
        return r;
    }
    if (u.scheme() == "filenamesearch" || u.scheme() == "baloosearch") {
        const QUrl where = u.userInfo().isEmpty() ? QUrl(QUrlQuery(u).queryItemValue("url", QUrl::FullyDecoded)) : u;
        return {Crumb{"Search Results in " + name(where), u}};
    }
    const auto archive = archiveFile(u);
    if (!archive.isEmpty()) {
        const QFileInfo f(archive);
        r = crumbs(QUrl::fromLocalFile(f.path()), lib);
        QUrl base = u;
        base.setPath(archive);
        r << Crumb{f.fileName(), base};
        walk(r, base, u.path().mid(archive.size()));
        return r;
    }
    if (u.isLocalFile()) {
        const auto p = u.toLocalFile();
        if (!lib.isEmpty()) {
            for (const auto &f : library(lib).folders) {
                if (!same(f, u) && !f.isParentOf(u))
                    continue;
                r << Crumb{"Libraries", librariesUrl()} << Crumb{lib, libraryUrl(lib)};
                walk(r, f, p.mid(f.toLocalFile().size()));
                return r;
            }
        }
        const auto h = QDir::homePath();
        if (p == h || p.startsWith(h + '/')) {
            r << Crumb{userName(), home()};
            walk(r, home(), p.mid(h.size()));
            return r;
        }
        const auto d = Drives::self()->forPath(p);
        const auto root = d.url.isLocalFile() ? QDir::cleanPath(d.url.toLocalFile()) : QStringLiteral("/");
        r << Crumb{"Computer", computer()} << Crumb{d.name, QUrl::fromLocalFile(root)};
        walk(r, QUrl::fromLocalFile(root), root == "/" ? p : p.mid(root.size()));
        return r;
    }
    if (u.scheme() == "computer" || u.scheme() == "games" || u.scheme() == "remote")
        return {Crumb{name(u), u}};
    if (u.scheme() == "trash" || u.scheme() == "recentlyused" || u.scheme() == "fonts") {
        QUrl base = u;
        base.setPath(u.scheme() == "recentlyused" ? u.path() : QStringLiteral("/"));
        r << Crumb{name(base), base};
        if (u.scheme() != "recentlyused")
            walk(r, base, u.path());
        return r;
    }
    if (ofDevice(u)) {
        r << Crumb{"Computer", computer()};
        const auto rest = u.host().isEmpty() ? u.path().section('/', 2) : u.path().mid(1);
        QUrl device = u;
        if (!isDevice(u))
            device.setPath(u.host().isEmpty() ? u.path().section('/', 0, 1) : QStringLiteral("/"));
        r << Crumb{name(device), device};
        if (!isDevice(u))
            walk(r, device, rest);
        return r;
    }
    r << Crumb{"Network", network()};
    QUrl base = u;
    base.setPath("/");
    r << Crumb{u.host().isEmpty() ? name(base) : u.host(), base};
    walk(r, base, u.path());
    return r;
}

QString toText(const QUrl &url)
{
    const QUrl u = clean(url);
    if (u.isLocalFile())
        return u.toLocalFile();
    static const QStringList own{"computer", "libraries", "games", "trash", "remote", "recentlyused"};
    if (own.contains(u.scheme()) && (u.path().size() <= 1 || u.scheme() == "libraries" || u.scheme() == "recentlyused"))
        return u.scheme() == "libraries" && u.path().size() > 1 ? "Libraries/" + u.path().mid(1) : name(u);
    const auto a = archiveFile(u);
    return a.isEmpty() ? u.toString(QUrl::PreferLocalFile) : u.path();
}

QUrl fromText(const QString &raw, const QUrl &current)
{
    QString t = raw.trimmed();
    if (t.size() > 1 && t.startsWith('"') && t.endsWith('"'))
        t = t.mid(1, t.size() - 2);
    if (t.isEmpty())
        return {};
    static const QHash<QString, QUrl> known{{"computer", computer()}, {"my computer", computer()}, {"libraries", librariesUrl()}, {"network", network()}, {"games", games()}, {"recycle bin", trash()}, {"trash", trash()}, {"recent places", recent()}, {"desktop", desktop()}, {"downloads", downloads()}};
    const auto low = t.toLower();
    if (known.contains(low))
        return known[low];
    if (low == userName().toLower())
        return home();
    for (const auto &l : libraries())
        if (low == l.name.toLower() || low == "libraries/" + l.name.toLower())
            return libraryUrl(l.id);
    if (t == "~" || t.startsWith("~/"))
        t = QDir::homePath() + t.mid(1);
    if (t.startsWith('$')) {
        const auto n = t.mid(1).section('/', 0, 0);
        const auto v = qEnvironmentVariable(n.toUtf8().constData());
        if (!v.isEmpty())
            t = v + t.mid(n.size() + 1);
    }
    if (t.startsWith("\\\\")) // \\server\share
        return QUrl("smb:" + QString(t).replace('\\', '/'));
    if (t.startsWith('/'))
        return QUrl::fromLocalFile(QDir::cleanPath(t));
    const QUrl u(t);
    if (!u.scheme().isEmpty() && (KProtocolInfo::isKnownProtocol(u.scheme()) || u.scheme() == "libraries" || u.scheme() == "computer" || u.scheme() == "games"))
        return u;
    if (current.isLocalFile() && QFileInfo::exists(current.toLocalFile() + '/' + t))
        return QUrl::fromLocalFile(QDir::cleanPath(current.toLocalFile() + '/' + t));
    if (t.contains('.') && !t.contains(' '))
        return QUrl::fromUserInput(t);
    return {};
}

QUrl search(const QUrl &where, const QString &text, bool contents)
{
    QUrl u("filenamesearch:/");
    QUrlQuery q;
    q.addQueryItem("search", QString::fromUtf8(QUrl::toPercentEncoding(text)));
    q.addQueryItem("url", QString::fromUtf8(QUrl::toPercentEncoding(where.url())));
    q.addQueryItem("title", "Search");
    if (contents)
        q.addQueryItem("checkContent", "yes");
    u.setQuery(q);
    return u;
}
}

// ---------------------------------------------------------------- drives

Drives *Drives::self()
{
    static Drives *d = new Drives;
    return d;
}

Drives::Drives() : m_model(new KFilePlacesModel(this))
{
    m_later.setSingleShot(true);
    m_later.setInterval(60);
    connect(&m_later, &QTimer::timeout, this, [this] {
        for (int n = m_waits.size() - 1; n >= 0; --n)
            if (m_waits[n].late && m_waits[n].index.isValid() && !m_model->setupNeeded(m_waits[n].index))
                ready(n);
        ejected();
        measure();
        Q_EMIT changed();
    });
    m_later.start();
    const auto touch = [this] {
        m_fresh = false;
        m_later.start();
    };
    connect(m_model, &QAbstractItemModel::rowsInserted, this, touch);
    connect(m_model, &QAbstractItemModel::rowsRemoved, this, touch);
    connect(m_model, &QAbstractItemModel::dataChanged, this, touch);
    connect(m_model, &KFilePlacesModel::reloaded, this, touch);
    // drives without a disc and cameras are not in the model
    connect(Solid::DeviceNotifier::instance(), &Solid::DeviceNotifier::deviceAdded, this, touch);
    connect(Solid::DeviceNotifier::instance(), &Solid::DeviceNotifier::deviceRemoved, this, [this, touch](const QString &id) {
        m_found.remove(id);
        touch();
    });
    connect(m_model, &KFilePlacesModel::errorMessage, this, [this](const QString &text) {
        if (m_stays) {
            stays(text);
        } else if (text.contains("Did not receive a reply")) { // D-Bus gives up after 25 seconds; a slow drive says itself when it is ready
            for (auto &w : m_waits)
                w.late = true;
            QTimer::singleShot(120000, this, [this, text] { giveUp(true, text); });
        } else {
            giveUp(false, text);
        }
    });
    connect(m_model, &KFilePlacesModel::setupDone, this, [this](const QModelIndex &i, bool ok) {
        m_fresh = false;
        for (int n = m_waits.size() - 1; n >= 0; --n)
            if (m_waits[n].index == i && !m_waits[n].late) {
                if (ok)
                    ready(n);
                else
                    drop(n);
            }
    });
    connect(m_model, &KFilePlacesModel::teardownDone, this, [this](const QModelIndex &i, Solid::ErrorType e) {
        m_fresh = false;
        if (e == Solid::NoError)
            return;
        Ejecting stays;
        const auto id = m_model->deviceForIndex(i).udi();
        for (const auto &d : list())
            for (int n = m_ejecting.size() - 1; n >= 0; --n)
                if (d.id == id && m_ejecting[n].disk == d.disk)
                    stays = m_ejecting.takeAt(n);
        if (e != Solid::UserCanceled)
            m_stays = stays;
    });
}

/// A drive for discs in the words of Windows: by what it can write, or else read
static QString discDrive(const Solid::Device &device)
{
    using O = Solid::OpticalDrive;
    const auto *drive = device.as<O>();
    const auto can = drive ? drive->supportedMedia() : O::MediumTypes();
    if (can & (O::Bdr | O::Bdre))
        return "BD-RE Drive";
    if (can & O::Bd)
        return "BD-ROM Drive";
    if (can & (O::Dvdr | O::Dvdrw | O::Dvdram | O::Dvdplusr | O::Dvdplusrw))
        return "DVD RW Drive";
    const bool writes = can & (O::Cdr | O::Cdrw);
    if (can & O::Dvd)
        return writes ? "DVD/CD-RW Drive" : "DVD Drive";
    return writes ? "CD-RW Drive" : "CD Drive";
}

QList<Drive> Drives::list()
{
    if (m_fresh)
        return m_list;
    m_fresh = true;
    m_list.clear();
    bool root = false;
    for (int r = 0; r < m_model->rowCount(); ++r) {
        const auto i = m_model->index(r, 0);
        if (!m_model->isDevice(i) || m_model->isHidden(i))
            continue;
        const auto dev = m_model->deviceForIndex(i);
        const auto *volume = dev.as<Solid::StorageVolume>();
        const auto *access = dev.as<Solid::StorageAccess>();
        if (volume && (volume->isIgnored() || volume->encryptedContainer().isValid())) // an encrypted drive has one line, not a second one for its inside
            continue;
        const bool encrypted = volume && volume->usage() == Solid::StorageVolume::Encrypted;
        Drive d;
        d.index = i;
        d.id = dev.udi();
        d.mounted = access && access->isAccessible();
        d.locked = encrypted && !d.mounted;
        d.url = m_model->url(i);
        d.icon = "drive-harddisk";
        if (d.mounted && (access->filePath() + '/').startsWith("/boot/"))
            continue; // the files that start Lin09; Windows hides its own, too
        const bool isRoot = d.mounted && access->filePath() == "/";
        root |= isRoot;
        auto label = volume ? volume->label() : QString();
        if (encrypted && d.mounted)
            for (const auto &x : Solid::Device::listFromType(Solid::DeviceInterface::StorageVolume))
                if (const auto *inside = x.as<Solid::StorageVolume>(); inside->encryptedContainer().udi() == d.id)
                    label = inside->label();
        d.name = isRoot ? QStringLiteral("Local Disk (/)") : !label.isEmpty() ? label : QStringLiteral("Local Disk");
        d.type = "Local Disk";
        Solid::Device p = dev;
        const Solid::StorageDrive *drive = nullptr;
        while (p.isValid() && !(drive = p.as<Solid::StorageDrive>()))
            p = p.parent();
        d.disk = drive ? p.udi() : d.id;
        if (dev.is<Solid::OpticalDisc>()) {
            d.kind = Drive::Optical;
            d.icon = "media-optical";
            d.type = "CD Drive";
            d.name = discDrive(p) + (label.isEmpty() ? QString() : ' ' + label);
        } else if (dev.is<Solid::PortableMediaPlayer>()) { // most phones say that they are a camera, too
            d.kind = Drive::Device;
            d.name = m_model->text(i);
            d.icon = "phone";
            d.type = "Portable Device";
        } else if (dev.is<Solid::NetworkShare>()) {
            d.kind = Drive::Network;
            d.name = m_model->text(i);
            d.icon = "folder-remote";
            d.type = "Network Drive";
        } else if (drive && (drive->isRemovable() || drive->isHotpluggable())) {
            d.kind = Drive::Removable;
            d.icon = drive->driveType() == Solid::StorageDrive::HardDisk ? "drive-removable-media-usb" : drive->driveType() == Solid::StorageDrive::Floppy ? "media-floppy" : "drive-removable-media";
            d.type = "Removable Disk";
            if (label.isEmpty())
                d.name = "Removable Disk";
        } else if (!volume && !access) {
            d.name = m_model->text(i);
            d.icon = dev.icon();
            d.kind = Drive::Device;
            d.type = "Device";
        }
        d.ejectable = d.kind != Drive::Disk && (m_model->isTeardownAllowed(i) || m_model->isEjectAllowed(i));
        m_list << d;
    }
    const auto more = [this](Solid::DeviceInterface::Type type, auto fill) {
        for (const auto &dev : Solid::Device::listFromType(type))
            if (std::none_of(m_list.cbegin(), m_list.cend(), [&dev](const Drive &d) { return d.id == dev.udi() || d.disk == dev.udi(); })) {
                Drive d;
                d.id = d.disk = dev.udi();
                fill(d, dev);
                m_list << d;
            }
    };
    more(Solid::DeviceInterface::OpticalDrive, [](Drive &d, const Solid::Device &dev) {
        d.kind = Drive::Optical;
        d.name = discDrive(dev);
        d.icon = "drive-optical";
        d.type = "CD Drive";
        d.empty = d.ejectable = true;
    });
    more(Solid::DeviceInterface::Camera, [](Drive &d, const Solid::Device &dev) {
        d.kind = Drive::Device;
        d.name = dev.product().isEmpty() ? QStringLiteral("Digital Camera") : dev.product();
        d.icon = "camera-photo";
        d.type = "Digital Camera";
        d.url = QUrl("camera:udi=" + dev.udi());
    });
    for (auto &d : m_list)
        if (const auto at = m_found.value(d.id); at.isValid()) {
            d.url = at;
            d.mounted = true;
        }
    std::stable_sort(m_list.begin(), m_list.end(), [](const Drive &a, const Drive &b) {
        static const QList<Drive::Kind> order{Drive::Disk, Drive::Optical, Drive::Removable, Drive::Device, Drive::Network};
        return order.indexOf(a.kind) < order.indexOf(b.kind);
    });
    if (!root) {
        Drive d;
        d.name = "Local Disk (/)";
        d.icon = "drive-harddisk";
        d.type = "Local Disk";
        d.url = QUrl("file:///");
        d.mounted = true;
        m_list.prepend(d);
    }
    // network folders that the user added
    for (int r = 0; r < m_model->rowCount(); ++r) {
        const auto i = m_model->index(r, 0);
        const auto u = m_model->url(i);
        if (m_model->isDevice(i) || m_model->isHidden(i) || u.isLocalFile() || m_model->groupType(i) != KFilePlacesModel::RemoteType || u.scheme() == "remote")
            continue;
        Drive d;
        d.name = m_model->text(i);
        d.icon = "folder-remote";
        d.type = "Network Location";
        d.kind = Drive::Network;
        d.url = u;
        d.mounted = true;
        d.index = i;
        m_list << d;
    }
    const auto known = std::exchange(m_space, {});
    for (auto &d : m_list)
        if (const auto path = d.url.toLocalFile(); d.mounted && known.contains(path))
            m_space[path] = d.space = known[path];
    m_measured.removeIf([this](const auto &x) { return !m_space.contains(x.key()); });
    return m_list;
}

/// In threads of their own: a slow or broken stick answers after minutes, and the windows must not wait for it.
void Drives::measure()
{
    for (const auto &d : list()) {
        const auto path = d.url.toLocalFile();
        const auto last = m_measured.value(path);
        if (!d.mounted || path.isEmpty() || m_measuring.contains(path) || (last.isValid() && last.elapsed() < 2000))
            continue;
        m_measuring << path;
        std::thread([path] {
            static const QHash<QString, QString> names{{"vfat", "FAT32"}, {"exfat", "exFAT"}, {"ntfs", "NTFS"}, {"ntfs3", "NTFS"}, {"fuseblk", "NTFS"}, {"btrfs", "Btrfs"}, {"iso9660", "CDFS"}, {"ext4", "Ext4"}};
            const QStorageInfo s(path);
            const auto type = QString::fromUtf8(s.fileSystemType());
            const Drive::Space now{s.bytesTotal(), s.bytesAvailable(), names.value(type, type.toUpper()), QString::fromUtf8(s.device())};
            QMetaObject::invokeMethod(qApp, [path, now] {
                auto *drives = self();
                drives->m_measuring.remove(path);
                drives->m_measured[path].start();
                const auto before = std::exchange(drives->m_space[path], now);
                if (sizeText(before.free) != sizeText(now.free) || before.total != now.total || before.device != now.device) {
                    drives->m_fresh = false;
                    drives->m_later.start();
                }
                Q_EMIT drives->measured(path);
            }, Qt::QueuedConnection);
        }).detach();
    }
}
void Drives::measure(const Drive &d, QObject *context, std::function<void(const Drive &)> then)
{
    const auto path = d.url.toLocalFile();
    auto *wait = new QTimer(context);
    wait->setSingleShot(true);
    connect(wait, &QTimer::timeout, context, [=, this] {
        wait->deleteLater();
        auto now = d;
        now.space = m_space.value(path);
        then(now);
    });
    connect(this, &Drives::measured, wait, [wait, path](const QString &p) {
        if (p == path)
            wait->start(0);
    });
    wait->start(1000);
    m_measured.remove(path);
    measure();
}

Drive Drives::forPath(const QString &path)
{
    Drive best;
    int len = -1;
    for (const auto &d : list()) {
        if (!d.mounted || !d.url.isLocalFile())
            continue;
        const auto m = QDir::cleanPath(d.url.toLocalFile());
        if ((m == "/" || path == m || path.startsWith(m + '/')) && m.size() > len) {
            best = d;
            len = m.size();
        }
    }
    return best;
}

Drive Drives::of(const QUrl &u)
{
    if (u.isLocalFile())
        return forPath(u.toLocalFile());
    QList<Drive> same;
    for (const auto &d : list()) {
        if (d.kind != Drive::Device || d.url.scheme() != u.scheme())
            continue;
        if (Places::same(d.url, u) || d.url.isParentOf(u))
            return d;
        same << d;
    }
    return same.size() == 1 ? same[0] : Drive(); // its address is not known before it was opened
}

void Drives::found(const QUrl &asked, const QUrl &real)
{
    for (const auto &d : list())
        if (d.kind == Drive::Device && !d.mounted && Places::same(d.url, asked)) {
            m_found[d.id] = Places::clean(real);
            m_fresh = false;
            m_later.start();
            return;
        }
}

void Drives::open(const Drive &d, QWidget *window, std::function<void(const QUrl &)> then)
{
    if (d.empty)
        return askForDisc(d, window, then);
    if (d.kind == Drive::Device && !d.mounted && d.url.scheme() == "camera")
        return findCamera(d, window, then);
    if (d.mounted || !d.index.isValid() || !m_model->setupNeeded(d.index)) {
        then(d.index.isValid() && d.kind != Drive::Device ? m_model->url(d.index) : d.url);
        return;
    }
    for (auto &w : m_waits)
        if (w.index == d.index) { // it is on its way already, and the last click counts
            w.then = then;
            w.window = window;
            return;
        }
    if (m_waits.isEmpty())
        QGuiApplication::setOverrideCursor(Qt::BusyCursor);
    m_waits << Wait{d.index, then, window};
    m_model->requestSetup(d.index);
}

/// "Please insert a disc into DVD Drive." The window goes away by itself when there is one.
void Drives::askForDisc(const Drive &d, QWidget *window, std::function<void(const QUrl &)> then)
{
    for (const auto &disc : Solid::Device::listFromType(Solid::DeviceInterface::OpticalDisc, d.disk))
        if (disc.as<Solid::OpticalDisc>()->isBlank())
            return message(window, "Explorer", "The disc in " + d.name + " is blank", "There are no files on it. Programs that write discs are in Get Programs.");
    auto *w = new Dialog(window, "Insert disc");
    w->setAttribute(Qt::WA_DeleteOnClose);
    w->setInstruction("Please insert a disc into " + d.name + '.', icon(d.icon));
    w->setMinimumWidth(400);
    auto *tray = w->addButton("Eject");
    tray->disconnect();
    connect(tray, &QPushButton::clicked, w, [this, d, w] { eject(d, w); });
    w->addButton("Cancel", true);
    m_expected << d.disk;
    connect(w, &QObject::destroyed, this, [this, disk = d.disk] { m_expected.removeOne(disk); });
    connect(this, &Drives::changed, w, [this, disk = d.disk, w, window = QPointer(window), then] {
        for (const auto &now : list())
            if (now.disk == disk && !now.empty) {
                w->close();
                if (window)
                    open(now, window, then);
                return;
            }
    });
    w->open();
}

/// The address of a camera has the name in it by which its driver knows it, "camera:/NAME@usb:001,005"
void Drives::findCamera(const Drive &d, QWidget *window, std::function<void(const QUrl &)> then)
{
    const Solid::Device device(d.id);
    const auto *more = device.as<Solid::GenericInterface>();
    const auto node = more ? more->property("DEVNAME").toString() : QString(); // /dev/bus/usb/001/005
    const auto port = "@usb:" + node.section('/', -2, -2) + ',' + node.section('/', -1);
    QGuiApplication::setOverrideCursor(Qt::BusyCursor);
    auto *all = KIO::listDir(QUrl("camera:/"), KIO::HideProgressInfo);
    auto at = std::make_shared<QUrl>();
    connect(all, &KIO::ListJob::entries, this, [at, port](KIO::Job *, const KIO::UDSEntryList &l) {
        for (const auto &e : l)
            if (const auto name = e.stringValue(KIO::UDSEntry::UDS_NAME); name.endsWith(port)) {
                at->setScheme("camera");
                at->setPath('/' + name, QUrl::DecodedMode);
            }
    });
    connect(all, &KJob::result, this, [this, all, at, d, window = QPointer(window), then] {
        QGuiApplication::restoreOverrideCursor();
        if (at->isEmpty())
            return error(window, "Explorer", d.name + " is not available", all->error() ? all->errorString() : QStringLiteral("Turn the camera on and choose \"PTP\" or \"PC connection\" in its menu if there is one, and then try again."));
        found(d.url, *at);
        if (window)
            then(*at);
    });
}

Drives::Wait Drives::drop(int n)
{
    const auto w = m_waits.takeAt(n);
    if (m_waits.isEmpty())
        QGuiApplication::restoreOverrideCursor();
    return w;
}

void Drives::giveUp(bool late, const QString &why)
{
    QWidget *window = nullptr;
    bool any = !late;
    for (int n = m_waits.size() - 1; n >= 0; --n)
        if (m_waits[n].late == late) {
            window = drop(n).window;
            any = true;
        }
    if (any)
        QTimer::singleShot(0, this, [window = QPointer(window), why] { // AutoPlay waits with a hidden window
            error(window && window->isVisible() ? window.data() : nullptr, "Explorer", "The drive is not available", why);
        });
}

void Drives::ready(int n)
{
    const auto w = drop(n);
    if (w.window)
        w.then(m_model->url(w.index));
}

void Drives::eject(const Drive &d, QWidget *window)
{
    if (d.empty) // opens the tray
        return Bus{"org.freedesktop.UDisks2", d.disk}.later(this, "org.freedesktop.UDisks2.Drive", "Eject", {QVariantMap()}, [d, window = QPointer(window)](const QDBusMessage &m) {
            if (m.type() == QDBusMessage::ErrorMessage)
                error(window, "Problem Ejecting Device", d.name + " can't be opened", m.errorMessage());
        });
    if (!d.index.isValid())
        return;
    const bool stick = d.kind == Drive::Removable;
    m_ejecting << Ejecting{d.disk, d.name, window, stick};
    if (stick) {
        for (const auto &part : list())
            if (part.disk == d.disk && part.mounted)
                m_model->requestTeardown(part.index);
    } else if (m_model->isEjectAllowed(d.index)) {
        m_model->requestEject(d.index);
    } else {
        m_model->requestTeardown(d.index);
    }
    ejected();
}

/// Tells which sticks can be pulled out now, in the words of the sign near the clock
void Drives::ejected()
{
    if (m_ejecting.isEmpty())
        return;
    QSet<QString> open;
    for (const auto &d : list())
        if (d.mounted)
            open << d.disk;
    for (int n = m_ejecting.size() - 1; n >= 0; --n) {
        if (open.contains(m_ejecting[n].disk))
            continue;
        const auto x = m_ejecting.takeAt(n);
        if (x.stick)
            Bus{"org.freedesktop.Notifications", "/org/freedesktop/Notifications", true}.later(this, "org.freedesktop.Notifications", "Notify",
                {"Safely Remove Hardware", 0u, "drive-removable-media-usb-pendrive", "Safe To Remove Hardware",
                 QString("The \"%1\" device can now be safely removed from the computer.").arg(x.name), QStringList(), QVariantMap(), -1}, {});
    }
}

/// The drive could not be closed; KIO's text names the processes that use it
void Drives::stays(const QString &why)
{
    const auto x = *m_stays;
    m_stays.reset();
    if (x.name.isEmpty())
        return;
    static const QStringList helpers{"env", "sh", "bash", "python3", "flatpak", "pkexec"};
    auto text = why;
    if (const int names = why.indexOf("application"); names > 0) {
        const auto programs = KApplicationTrader::query([](const KService::Ptr &s) { return !s->noDisplay(); });
        for (const auto &s : programs) {
            const auto file = QFileInfo(KShell::splitArgs(s->exec()).value(0)).fileName();
            if (!file.isEmpty() && !helpers.contains(file)) // the name of a process ends after 15 letters
                text = text.left(names) + text.mid(names).replace(QRegularExpression(QString("\\b%1(%2)?\\b").arg(QRegularExpression::escape(file.left(15)), QRegularExpression::escape(file.mid(15)))), s->name());
        }
    }
    text = "Close any programs or windows that might be using \"" + x.name + "\", and then try again.\n\n" + text;
    QTimer::singleShot(0, this, [x, text] { error(x.window, "Problem Ejecting Device", "This device is currently in use", text); });
}

void Drives::add(const QString &name, const QUrl &folder) { m_model->addPlace(name, folder, "folder-remote"); }
void Drives::remove(const Drive &d)
{
    if (d.index.isValid())
        m_model->removePlace(d.index);
}
