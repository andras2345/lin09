// SPDX-License-Identifier: GPL-2.0-or-later
#include "model.h"
#include "folder.h"
#include "windowsfile.h"
#include <KDesktopFile>
#include <KFileMetaData/ExtractorCollection>
#include <KFileMetaData/SimpleExtractionResult>
#include <KIO/CopyJob>
#include <KIO/FileUndoManager>
#include <KIO/JobUiDelegateFactory>
#include <KIO/PreviewJob>
#include <KIO/StatJob>
#include <KIO/UDSEntry>
#include <KJobUiDelegate>
#include <KService>
#include <KUrlMimeData>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QLocale>
#include <QMimeData>
#include <QMimeDatabase>
#include <QThreadPool>

using namespace Lin09;

QString columnTitle(int c)
{
    static const char *t[] = {"Name", "Date modified", "Type", "Size", "Date created", "Date accessed", "Owner", "Permissions", "Folder", "Original location", "Date deleted", "Title", "Contributing artists", "Album", "#", "Genre", "Year", "Length", "Dimensions", "Date taken", "Total size", "Free space"};
    return c >= 0 && c < Columns ? t[c] : "";
}
bool columnIsMeta(int c) { return c >= Title && c <= Taken; }

QString kindText(const QMimeType &type, const QString &name)
{
    const auto suffix = QFileInfo(name).suffix();
    // Windows calls these kinds by other names than the list of file types
    static const QHash<QString, const char *> own{
        {"bat", "Windows Batch File"}, {"cmd", "Windows Command Script"}, {"cpl", "Control panel item"}, {"dll", "Application extension"},
        {"exe", "Application"}, {"lnk", "Shortcut"}, {"msi", "Windows Installer Package"}, {"scr", "Screen saver"},
        {"txt", "Text Document"}, {"zip", "Compressed (zipped) Folder"}};
    if (const auto *text = type.isValid() && !type.isDefault() ? own.value(suffix.toLower()) : nullptr)
        return text;
    if (!type.isValid() || type.isDefault() || type.comment().isEmpty())
        return suffix.isEmpty() ? QStringLiteral("File") : suffix.toUpper() + " File";
    return type.comment().left(1).toUpper() + type.comment().mid(1);
}

// ---------------------------------------------------------------- titles and lengths

void MetaLoader::read(const QUrl &url, const QString &path, const QString &mime)
{
    namespace M = KFileMetaData;
    static thread_local M::ExtractorCollection collection;
    M::SimpleExtractionResult r(path, mime, M::ExtractionResult::ExtractMetaData);
    for (auto *e : collection.fetchExtractors(mime))
        e->extract(&r);
    const auto p = r.properties();
    QHash<int, QVariant> v;
    const auto text = [&](M::Property::Property k) {
        QStringList l;
        for (const auto &x : p.values(k))
            l.prepend(x.toString());
        return l.join("; ");
    };
    const auto put = [&](Column c, const QVariant &x) {
        if (x.isValid() && !x.toString().isEmpty())
            v[c] = x;
    };
    put(Title, text(M::Property::Title));
    put(Artist, text(M::Property::Artist).isEmpty() ? text(M::Property::Author) : text(M::Property::Artist));
    put(Album, text(M::Property::Album));
    put(Genre, text(M::Property::Genre));
    if (p.value(M::Property::TrackNumber).toInt())
        v[Track] = p.value(M::Property::TrackNumber).toInt();
    if (p.value(M::Property::ReleaseYear).toInt())
        v[Year] = p.value(M::Property::ReleaseYear).toInt();
    if (p.value(M::Property::Duration).toInt())
        v[Length] = p.value(M::Property::Duration).toInt();
    if (p.value(M::Property::Width).toInt())
        v[Dimensions] = QSize(p.value(M::Property::Width).toInt(), p.value(M::Property::Height).toInt());
    if (p.contains(M::Property::PhotoDateTimeOriginal))
        v[Taken] = p.value(M::Property::PhotoDateTimeOriginal).toDateTime();
    else if (p.contains(M::Property::ImageDateTime))
        v[Taken] = p.value(M::Property::ImageDateTime).toDateTime();
    Q_EMIT done(url, v);
}

// ---------------------------------------------------------------- the rows

Model::Model(QObject *parent) : QAbstractTableModel(parent), m_lister(new KCoreDirLister(this))
{
    m_lister->setDelayedMimeTypes(true);
    m_lister->setAutoErrorHandlingEnabled(false);
    connect(m_lister, &KCoreDirLister::newItems, this, &Model::add);
    connect(m_lister, &KCoreDirLister::itemsDeleted, this, [this](const KFileItemList &gone) {
        QSet<QUrl> s;
        for (const auto &i : gone)
            s << i.url();
        for (int r = m_rows.size() - 1; r >= 0; --r) {
            if (!s.contains(m_rows[r].url))
                continue;
            int from = r;
            while (from > 0 && s.contains(m_rows[from - 1].url))
                --from;
            beginRemoveRows({}, from, r);
            m_rows.remove(from, r - from + 1);
            m_indexed = false;
            endRemoveRows();
            r = from;
        }
    });
    m_settle.setSingleShot(true);
    connect(&m_settle, &QTimer::timeout, this, &Model::settled);
    connect(m_lister, &KCoreDirLister::refreshItems, this, [this](const QList<std::pair<KFileItem, KFileItem>> &l) {
        int wait = 1500; // a file that is being downloaded changes all the time
        for (const auto &[old, now] : l) {
            const int r = rowOf(old.url());
            if (r < 0)
                continue;
            Entry e;
            e.item = now;
            e.url = now.url();
            e.name = shown(now);
            e.cut = m_rows[r].cut;
            const bool moved = old.url() != now.url();
            if (!moved && old.time(KFileItem::ModificationTime) == now.time(KFileItem::ModificationTime) && old.size() == now.size())
                e.thumb = m_rows[r].thumb, e.thumbAsked = m_rows[r].thumbAsked, e.meta = m_rows[r].meta, e.metaAsked = m_rows[r].metaAsked;
            m_rows[r] = e;
            m_indexed = m_indexed && !moved;
            if (moved) {
                wait = 50; // it was copied and has got its real name now
                Q_EMIT renamed(old.url(), now.url());
            }
            Q_EMIT dataChanged(index(r, 0), index(r, Columns - 1));
        }
        m_settle.start(wait);
    });
    connect(m_lister, &KCoreDirLister::clear, this, &Model::clear);
    connect(m_lister, &KCoreDirLister::redirection, this, [this](const QUrl &, const QUrl &to) {
        m_url = to;
        Q_EMIT redirected(to);
    });
    connect(m_lister, &KCoreDirLister::percent, this, &Model::loading);
    const auto end = [this] {
        if (!m_loading)
            return;
        m_loading = false;
        Q_EMIT loaded();
    };
    connect(m_lister, &KCoreDirLister::completed, this, end);
    connect(m_lister, &KCoreDirLister::canceled, this, end);
    connect(m_lister, &KCoreDirLister::jobError, this, [this](KIO::Job *job) {
        if (job->error() != KJob::KilledJobError)
            Q_EMIT failed(job->errorString());
    });
    connect(Drives::self(), &Drives::changed, this, [this] {
        if (m_url.scheme() == "computer")
            openComputer();
    });

    auto *loader = new MetaLoader;
    loader->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, loader, &QObject::deleteLater);
    connect(this, &Model::readMeta, loader, &MetaLoader::read);
    connect(loader, &MetaLoader::done, this, [this](const QUrl &url, const QHash<int, QVariant> &v) {
        const int r = rowOf(url);
        if (r < 0)
            return;
        m_rows[r].meta = v;
        Q_EMIT dataChanged(index(r, 0), index(r, Columns - 1), {EntryRole});
    });
}

Model::~Model()
{
    stopThumbs();
    m_thread.quit();
    m_thread.wait(3000);
}

void Model::clear()
{
    if (m_rows.isEmpty())
        return;
    beginResetModel();
    m_rows.clear();
    m_index.clear();
    m_indexed = false;
    endResetModel();
}

void Model::openFolders(const QList<QUrl> &urls, bool reload)
{
    stopThumbs();
    if (!reload)
        clear();
    m_url = urls.value(0);
    m_fixed = m_url.scheme() != "filenamesearch" && !Places::writable(m_url);
    m_loading = true;
    if (m_rows.size() && m_rows[0].place)
        clear();
    bool firstOne = true;
    for (const auto &u : urls) {
        m_lister->openUrl(u, (firstOne ? KCoreDirLister::NoFlags : KCoreDirLister::Keep) | (reload ? KCoreDirLister::Reload : KCoreDirLister::NoFlags));
        firstOne = false;
    }
    if (urls.isEmpty()) // a library without folders
        QTimer::singleShot(0, this, [this] {
            if (m_loading && m_url.isEmpty()) {
                m_loading = false;
                Q_EMIT loaded();
            }
        });
}

void Model::stop() { m_lister->stop(); }

void Model::setHidden(bool on)
{
    if (m_lister->showHiddenFiles() == on)
        return;
    m_lister->setShowHiddenFiles(on);
    m_lister->emitChanges();
}

QString Model::shown(const KFileItem &i) const
{
    if (i.isDesktopFile() && i.isLocalFile()) {
        const KDesktopFile f(i.localPath());
        if (!f.readName().isEmpty())
            return f.readName();
    }
    if (i.isDir() && Places::ofDevice(i.url()))
        return Places::name(i.url());
    const auto t = i.text();
    if (!m_noEndings || i.isDir())
        return t;
    const auto s = QMimeDatabase().suffixForFileName(t);
    return s.isEmpty() || s.size() + 1 >= t.size() ? t : t.left(t.size() - s.size() - 1);
}

void Model::add(const KFileItemList &items)
{
    const bool results = m_url.scheme() == "filenamesearch";
    QList<Entry> l;
    l.reserve(items.size());
    for (const auto &i : items) {
        if (i.url().scheme() == "camera" && !i.isDir() && i.url().path().count('/') < 3)
            continue; // "about.txt" and "summary.txt" come from the driver, not from the camera
        Entry e;
        e.item = i;
        e.url = results ? i.targetUrl() : i.url();
        e.name = results ? e.url.fileName() : shown(i);
        l << e;
    }
    if (l.isEmpty())
        return;
    beginInsertRows({}, m_rows.size(), m_rows.size() + l.size() - 1);
    m_rows << l;
    m_indexed = false;
    endInsertRows();
}

void Model::setPlaces(QList<Entry> rows)
{
    m_lister->stop();
    stopThumbs();
    beginResetModel();
    for (auto &e : rows)
        e.place = true;
    m_rows = std::move(rows);
    m_indexed = false;
    m_loading = false;
    endResetModel();
    Q_EMIT loaded();
}

void Model::openComputer()
{
    m_url = Places::computer();
    Drives::self()->measure();
    QList<Entry> l;
    for (const auto &d : Drives::self()->list()) {
        Entry e;
        e.drive = d;
        e.name = d.name;
        e.type = d.type;
        e.url = d.url;
        e.icon = icon(d.icon, "drive-harddisk");
        static const char *groups[] = {"Hard Disk Drives", "Devices with Removable Storage", "Devices with Removable Storage", "Portable Devices", "Network Location"};
        e.group = groups[d.kind];
        e.groupOrder = d.kind == Drive::Optical ? int(Drive::Removable) : int(d.kind);
        if (d.mounted && d.url.isLocalFile()) {
            if (d.space.total > 0) {
                e.total = d.space.total;
                e.free = d.space.free;
                if (d.kind != Drive::Optical) {
                    e.used = 1 - double(e.free) / e.total;
                    e.line3 = QStringLiteral("%1 free of %2").arg(sizeText(e.free), sizeText(e.total));
                } else {
                    e.line2 = sizeText(e.total);
                }
            }
        } else if (d.kind == Drive::Network) {
            e.line2 = d.url.toDisplayString();
        } else if (d.kind == Drive::Device) {
            e.line2 = d.type;
        } else if (!d.mounted && !d.empty) {
            e.line2 = "Not opened yet";
        }
        l << e;
    }
    setPlaces(l);
}

void Model::openLibraries()
{
    m_url = Places::librariesUrl();
    QList<Entry> l;
    for (const auto &x : Places::libraries()) {
        Entry e;
        e.name = x.name;
        e.type = "Library";
        e.line2 = "Library";
        e.url = Places::libraryUrl(x.id);
        e.icon = icon(x.icon, "folder");
        l << e;
    }
    setPlaces(l);
}

void Model::openGames()
{
    m_url = Places::games();
    QList<Entry> l;
    for (const auto &s : KService::allServices()) {
        if (!s->categories().contains("Game") || s->noDisplay())
            continue;
        Entry e;
        e.name = s->name();
        e.type = "Game";
        e.line2 = s->comment().isEmpty() ? s->genericName() : s->comment();
        e.url = QUrl::fromLocalFile(s->entryPath());
        e.icon = icon(s->icon(), "applications-games");
        l << e;
    }
    setPlaces(l);
}

int Model::rowOf(const QUrl &url) const
{
    if (!m_indexed) {
        m_index.clear();
        m_index.reserve(m_rows.size());
        for (int r = 0; r < m_rows.size(); ++r)
            m_index.insert(m_rows[r].url, r);
        m_indexed = true;
    }
    return m_index.value(url, -1);
}

QIcon Model::iconOf(int row) const
{
    const auto &e = m_rows[row];
    if (!e.icon.isNull())
        return e.icon;
    const auto special = e.item.isDir() && e.item.isLocalFile() ? Places::iconName(e.url) : QString();
    return icon(special.isEmpty() ? e.item.iconName() : special, e.item.isDir() ? "folder" : "text-x-generic");
}

void Model::markCut(const QList<QUrl> &urls)
{
    const QSet<QUrl> s(urls.begin(), urls.end());
    for (int r = 0; r < m_rows.size(); ++r) {
        const bool cut = s.contains(m_rows[r].url);
        if (cut != m_rows[r].cut) {
            m_rows[r].cut = cut;
            Q_EMIT dataChanged(index(r, 0), index(r, 0));
        }
    }
}

void Model::prepare(const QList<int> &rows)
{
    QElapsedTimer t;
    t.start();
    for (int r : rows) {
        if (r < 0 || r >= m_rows.size() || !m_rows[r].isFile() || m_rows[r].prepared)
            continue;
        auto &e = m_rows[r];
        e.prepared = true;
        if (!e.item.isMimeTypeKnown()) {
            e.item.determineMimeType();
            e.type.clear();
        }
        // a program for Windows has its icon in itself
        if (e.item.isLocalFile() && !e.item.isDir() && WindowsFile::fits(e.item.mimetype()))
            e.icon = WindowsFile::read(e.item.localPath()).icon;
        Q_EMIT dataChanged(index(r, 0), index(r, Type));
        if (t.elapsed() > 10) {
            QTimer::singleShot(0, this, [this, rows] { prepare(rows); });
            return;
        }
    }
}

void Model::wantMeta(int row)
{
    auto &e = m_rows[row];
    if (e.metaAsked || !e.isFile() || e.item.isDir() || !e.item.isLocalFile())
        return;
    e.metaAsked = true;
    if (!m_thread.isRunning())
        m_thread.start(QThread::LowPriority);
    Q_EMIT readMeta(e.url, e.item.localPath(), e.item.mimetype());
}

// ---------------------------------------------------------------- small pictures

void Model::stopThumbs()
{
    m_thumbQueue.clear();
    if (m_job)
        m_job->kill();
    m_job = nullptr;
}

void Model::wantThumbs(const QList<int> &rows, int px, qreal dpr)
{
    m_thumbPx = px;
    m_dpr = dpr;
    const int size = qRound(px * dpr);
    QList<QUrl> l;
    for (int r : rows) {
        if (r < 0 || r >= m_rows.size())
            continue;
        const auto &e = m_rows[r];
        if (e.isFile() && e.thumbAsked < size && !(e.item.isOnRemoteStorage() && e.item.size() > 20 * 1024 * 1024))
            l << e.url;
    }
    if (l == m_thumbQueue)
        return;
    m_thumbQueue = l;
    if (!m_job)
        nextThumbs();
}

void Model::nextThumbs()
{
    KFileItemList items;
    const int size = qRound(m_thumbPx * m_dpr);
    while (!m_thumbQueue.isEmpty() && items.size() < 12) {
        const int r = rowOf(m_thumbQueue.takeFirst());
        if (r < 0 || m_rows[r].thumbAsked >= size)
            continue;
        m_rows[r].thumbAsked = size;
        const auto &i = m_rows[r].item;
        if (!i.isDir())
            items << i;
        else if (i.isLocalFile() && m_thumbPx >= 48 && QStringList{"folder", "inode-directory"}.contains(Places::iconName(m_rows[r].url)))
            lookInto(m_rows[r].url, i.localPath());
    }
    if (items.isEmpty())
        return;
    static const QStringList plugins = KIO::PreviewJob::availablePlugins();
    auto *job = KIO::filePreview(items, QSize(m_thumbPx, m_thumbPx), &plugins);
    job->setDevicePixelRatio(m_dpr);
    m_job = job;
    connect(job, &KIO::PreviewJob::gotPreview, this, [this](const KFileItem &i, const QPixmap &p) {
        const int r = rowOf(m_url.scheme() == "filenamesearch" ? i.targetUrl() : i.url());
        if (r < 0)
            return;
        m_rows[r].thumb = p;
        Q_EMIT dataChanged(index(r, 0), index(r, 0), {Qt::DecorationRole});
    });
    connect(job, &KJob::finished, this, [this, job] {
        if (m_job && m_job != job)
            return;
        m_job = nullptr;
        nextThumbs();
    });
}

/// Finds out what is in a folder, away from the window
void Model::lookInto(const QUrl &url, const QString &path)
{
    const QPointer<Model> self = this;
    QThreadPool::globalInstance()->start([self, url, path] {
        QStringList pictures;
        QString type;
        bool folders = false;
        const QMimeDatabase db;
        QDirIterator it(path, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot);
        for (int n = 0; it.hasNext() && n < 300 && pictures.size() < 2; ++n) {
            const auto f = it.nextFileInfo();
            if (f.isDir()) {
                folders = true;
                continue;
            }
            const auto m = db.mimeTypeForFile(f, QMimeDatabase::MatchExtension);
            if (m.name().startsWith("image/") || m.name().startsWith("video/") || m.name() == "application/pdf")
                pictures << f.filePath();
            else if (type.isEmpty())
                type = m.iconName();
        }
        QMetaObject::invokeMethod(qApp, [=] {
            if (self)
                self->drawFolder(url, pictures, folders, type);
        });
    });
}

void Model::drawFolder(const QUrl &url, const QStringList &pictures, bool folders, const QString &type)
{
    const auto done = [this, url, folders, type, px = m_thumbPx, dpr = m_dpr](QList<Page> pages) {
        if (pages.size() < 2 && !type.isEmpty())
            pages << Page{Page::Paper, icon(type, "text-x-generic").pixmap(QSize(px / 3, px / 3), dpr)};
        if (pages.size() < 2 && folders)
            pages << Page{Page::Folder, {}};
        const int r = rowOf(url);
        if (r < 0)
            return;
        m_rows[r].thumb = paintFolder(pages, px, dpr);
        Q_EMIT dataChanged(index(r, 0), index(r, 0), {Qt::DecorationRole});
    };
    if (pictures.isEmpty())
        return done({});
    KFileItemList l;
    for (const auto &p : pictures)
        l << KFileItem(QUrl::fromLocalFile(p));
    static const QStringList plugins = KIO::PreviewJob::availablePlugins();
    auto *job = KIO::filePreview(l, QSize(qMax(128, m_thumbPx * 2 / 3), qMax(128, m_thumbPx * 2 / 3)), &plugins);
    job->setDevicePixelRatio(m_dpr);
    auto pages = std::make_shared<QList<Page>>();
    connect(job, &KIO::PreviewJob::gotPreview, this, [pages](const KFileItem &, const QPixmap &p) { *pages << Page{Page::Picture, p}; });
    connect(job, &KJob::finished, this, [pages, done] { done(*pages); });
}

// ---------------------------------------------------------------- texts

QVariant Model::data(const QModelIndex &i, int role) const
{
    if (!i.isValid() || i.row() >= m_rows.size())
        return {};
    auto &e = const_cast<Entry &>(m_rows[i.row()]);
    const int c = i.column();
    if (role == UrlRole)
        return e.url;
    if (role == Qt::TextAlignmentRole)
        return int(Qt::AlignVCenter | (c == Size || c == Total || c == Free || c == Length || c == Track ? Qt::AlignRight : Qt::AlignLeft));
    if (role == Qt::EditRole)
        return e.isFile() ? e.item.text() : e.name;
    if (role != Qt::DisplayRole && role != SortRole)
        return {};
    const bool sort = role == SortRole;
    switch (c) {
    case Name: return e.name;
    case Type:
        if (e.type.isEmpty())
            e.type = e.item.isDir() ? QStringLiteral("File folder") : e.item.isDesktopFile() ? QStringLiteral("Shortcut") : kindText(e.item.currentMimeType(), e.name);
        return e.type;
    case Total: return e.total < 0 ? QVariant() : sort ? QVariant(e.total) : QVariant(sizeText(e.total));
    case Free: return e.free < 0 ? QVariant() : sort ? QVariant(e.free) : QVariant(sizeText(e.free));
    }
    if (!e.isFile())
        return {};
    const auto time = [&](const QDateTime &t) { return sort ? QVariant(t) : QVariant(dateText(t)); };
    switch (c) {
    case Size: return e.item.isDir() ? QVariant() : sort ? QVariant(qint64(e.item.size())) : QVariant(QLocale().toString(qint64((e.item.size() + 1023) / 1024)) + " KB");
    case Modified: return time(e.item.time(KFileItem::ModificationTime));
    case Created: return time(e.item.time(KFileItem::CreationTime));
    case Accessed: return time(e.item.time(KFileItem::AccessTime));
    case Owner: return e.item.user();
    case Permissions: return e.item.permissionsString();
    case Where: return e.url.isLocalFile() ? QFileInfo(e.url.toLocalFile()).path() : e.url.adjusted(QUrl::RemoveFilename).toDisplayString();
    case Origin: return QFileInfo(e.item.entry().stringValue(KIO::UDSEntry::UDS_EXTRA)).path();
    case Deleted: return time(QDateTime::fromString(e.item.entry().stringValue(KIO::UDSEntry::UDS_EXTRA + 1), Qt::ISODate));
    }
    const auto v = e.meta.value(c);
    if (sort || !v.isValid())
        return v;
    if (c == Length) {
        const int s = v.toInt();
        return QStringLiteral("%1:%2:%3").arg(s / 3600, 2, 10, QChar('0')).arg(s / 60 % 60, 2, 10, QChar('0')).arg(s % 60, 2, 10, QChar('0'));
    }
    if (c == Dimensions)
        return QStringLiteral("%1 x %2").arg(v.toSize().width()).arg(v.toSize().height());
    if (c == Taken)
        return dateText(v.toDateTime());
    return v;
}

QVariant Model::headerData(int s, Qt::Orientation o, int role) const
{
    if (o == Qt::Horizontal && role == Qt::DisplayRole)
        return columnTitle(s);
    if (o == Qt::Horizontal && role == Qt::TextAlignmentRole)
        return int(Qt::AlignVCenter | Qt::AlignLeft);
    return {};
}

Qt::ItemFlags Model::flags(const QModelIndex &i) const
{
    if (!i.isValid())
        return Qt::ItemIsDropEnabled;
    const auto &e = m_rows[i.row()];
    Qt::ItemFlags f = Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemNeverHasChildren;
    if (e.isFile())
        f |= Qt::ItemIsDragEnabled;
    if (i.column() == Name && ((e.isFile() && !m_fixed) || e.url.scheme() == "libraries"))
        f |= Qt::ItemIsEditable;
    if (e.isDir())
        f |= Qt::ItemIsDropEnabled;
    return f;
}

bool Model::setData(const QModelIndex &i, const QVariant &v, int role)
{
    if (role != Qt::EditRole || !i.isValid())
        return false;
    const auto item = m_rows[i.row()].item;
    QString name = v.toString();
    while (name.endsWith(' '))
        name.chop(1);
    if (const auto &url = m_rows[i.row()].url; url.scheme() == "libraries") {
        if (const auto id = url.path().mid(1); !name.isEmpty() && name != id)
            Q_EMIT libraryNamed(id, name);
        return true;
    }
    if (item.isNull() || name.isEmpty() || name == item.text() || name == "." || name == "..")
        return false;
    QUrl to = m_rows[i.row()].url.adjusted(QUrl::RemoveFilename);
    to.setPath(to.path() + KIO::encodeFileName(name));
    auto *job = KIO::rename(m_rows[i.row()].url, to, item.isLocalFile() ? KIO::HideProgressInfo : KIO::DefaultFlags);
    if (auto *d = job->uiDelegate())
        d->setAutoErrorHandlingEnabled(true);
    KIO::FileUndoManager::self()->recordJob(KIO::FileUndoManager::Rename, {m_rows[i.row()].url}, to, job);
    return true;
}

QMimeData *Model::mimeData(const QModelIndexList &l) const
{
    QList<QUrl> urls, local;
    for (const auto &i : l) {
        if (i.column() != 0 || !m_rows[i.row()].isFile())
            continue;
        const auto &e = m_rows[i.row()];
        urls << e.url;
        local << (e.item.isLocalFile() && !e.url.isLocalFile() ? QUrl::fromLocalFile(e.item.localPath()) : e.url);
    }
    auto *m = new QMimeData;
    KUrlMimeData::setUrls(urls, local, m);
    return m;
}

// ---------------------------------------------------------------- order and groups

SortModel::SortModel(QObject *parent) : QSortFilterProxyModel(parent)
{
    m_collator.setNumericMode(true);
    m_collator.setCaseSensitivity(Qt::CaseInsensitive);
    setDynamicSortFilter(true);
    setSortRole(Model::SortRole);
}

void SortModel::setGroup(int column, Qt::SortOrder order)
{
    m_group = column;
    m_groupOrder = order;
    invalidate();
}

void SortModel::setFilter(const QString &text)
{
    if (m_filter == text)
        return;
    beginFilterChange();
    m_filter = text;
    endFilterChange(Direction::Rows);
}

bool SortModel::filterAcceptsRow(int row, const QModelIndex &) const
{
    const auto &e = model()->at(row);
    return (m_filter.isEmpty() || e.name.contains(m_filter, Qt::CaseInsensitive)) && (!m_only || m_only(e));
}
void SortModel::setOnly(std::function<bool(const Entry &)> only)
{
    beginFilterChange();
    m_only = std::move(only);
    endFilterChange();
}

int SortModel::rowOf(const QUrl &url) const
{
    const int r = model()->rowOf(url);
    return r < 0 ? -1 : mapFromSource(model()->index(r, 0)).row();
}

SortModel::Group SortModel::key(int r) const
{
    const auto &e = model()->at(r);
    if (e.place)
        return {e.groupOrder, e.group};
    const auto v = model()->data(model()->index(r, m_group), Model::SortRole);
    const bool folder = e.item.isDir();
    switch (m_group) {
    case Name: {
        const QChar ch = e.name.isEmpty() ? QChar('#') : e.name.at(0).toUpper().decomposition().isEmpty() ? e.name.at(0).toUpper() : e.name.at(0).toUpper().decomposition().at(0);
        if (ch.isDigit())
            return {0, "0 - 9"};
        if (ch >= 'A' && ch <= 'H')
            return {1, "A - H"};
        if (ch >= 'I' && ch <= 'P')
            return {2, "I - P"};
        if (ch >= 'Q' && ch <= 'Z')
            return {3, "Q - Z"};
        return {4, "Other"};
    }
    case Modified:
    case Created:
    case Accessed:
    case Deleted:
    case Taken: {
        const auto d = v.toDateTime().toLocalTime().date();
        const auto now = QDate::currentDate();
        const auto week = now.addDays(1 - now.dayOfWeek());
        if (!d.isValid())
            return {99, "Unspecified"};
        if (d > now)
            return {0, "In the future"};
        if (d == now)
            return {1, "Today"};
        if (d == now.addDays(-1))
            return {2, "Yesterday"};
        if (d >= week)
            return {3, "Earlier this week"};
        if (d >= week.addDays(-7))
            return {4, "Last week"};
        if (d.year() == now.year() && d.month() == now.month())
            return {5, "Earlier this month"};
        const auto last = now.addMonths(-1);
        if (d.year() == last.year() && d.month() == last.month())
            return {6, "Last month"};
        if (d.year() == now.year())
            return {7, "Earlier this year"};
        return {8, "A long time ago"};
    }
    case Size: {
        if (folder)
            return {99, "Unspecified"};
        const qint64 k = v.toLongLong() / 1024;
        if (v.toLongLong() == 0)
            return {0, "Empty (0 KB)"};
        if (k < 10)
            return {1, "Tiny (0 - 10 KB)"};
        if (k < 100)
            return {2, "Small (10 - 100 KB)"};
        if (k < 1024)
            return {3, "Medium (100 KB - 1 MB)"};
        if (k < 16 * 1024)
            return {4, "Large (1 - 16 MB)"};
        if (k < 128 * 1024)
            return {5, "Huge (16 - 128 MB)"};
        return {6, "Gigantic (> 128 MB)"};
    }
    }
    const auto t = model()->data(model()->index(r, m_group), Qt::DisplayRole).toString();
    return t.isEmpty() ? Group{1, "Unspecified"} : Group{0, t};
}

SortModel::Group SortModel::groupOf(const QModelIndex &i) const { return key(mapToSource(i).row()); }

bool SortModel::lessThan(const QModelIndex &a, const QModelIndex &b) const
{
    const auto &x = model()->at(a.row());
    const auto &y = model()->at(b.row());
    const bool up = sortOrder() == Qt::AscendingOrder; // what is asked here gets turned round afterwards when descending
    if (m_group >= 0 || (x.place && !x.group.isEmpty())) {
        const auto g = key(a.row()), h = key(b.row());
        if (!(g == h)) {
            const bool less = g.order != h.order ? g.order < h.order : m_collator.compare(g.title, h.title) < 0;
            return (less == (m_groupOrder == Qt::AscendingOrder || x.place)) == up;
        }
    }
    if (x.place && y.place && sortColumn() <= 0)
        return a.row() < b.row();
    if (x.isDir() != y.isDir())
        return x.isDir() == up;
    if (sortColumn() > 0) {
        const auto v = model()->data(a, Model::SortRole), w = model()->data(b, Model::SortRole);
        if (v != w) {
            if (v.typeId() == QMetaType::QString && w.typeId() == QMetaType::QString) {
                const int c = m_collator.compare(v.toString(), w.toString());
                if (c)
                    return c < 0;
            } else if (!v.isValid() || !w.isValid()) {
                return w.isValid();
            } else if (v.typeId() == QMetaType::QSize) {
                return v.toSize().width() * v.toSize().height() < w.toSize().width() * w.toSize().height();
            } else {
                return QVariant::compare(v, w) == QPartialOrdering::Less;
            }
        }
        const int c = m_collator.compare(x.name, y.name);
        return c ? (c < 0) == up : a.row() < b.row();
    }
    const int c = m_collator.compare(x.name, y.name);
    return c ? c < 0 : a.row() < b.row();
}
