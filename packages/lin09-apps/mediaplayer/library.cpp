// SPDX-License-Identifier: GPL-2.0-or-later
#include "library.h"
#include "app.h"
#include <KConfig>
#include <KFileItem>
#include <KFileMetaData/EmbeddedImageData>
#include <KFileMetaData/ExtractorCollection>
#include <KFileMetaData/SimpleExtractionResult>
#include <KFileMetaData/UserMetaData>
#include <KFileMetaData/WriteData>
#include <KFileMetaData/WriterCollection>
#include <KIO/CopyJob>
#include <KIO/PreviewJob>
#include <QBuffer>
#include <QCollator>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMimeDatabase>
#include <QMutex>
#include <QPainter>
#include <QPainterPath>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QThreadPool>
#include <QTimer>

using namespace Lin09;

QString lengthText(int s)
{
    if (s <= 0)
        return {};
    return s >= 3600 ? QString("%1:%2:%3").arg(s / 3600).arg(s / 60 % 60, 2, 10, QChar('0')).arg(s % 60, 2, 10, QChar('0')) : QString("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QChar('0'));
}

static QString cacheDir()
{
    static const QString d = [] {
        const auto x = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/lin09-mediaplayer";
        QDir().mkpath(x + "/covers");
        return x;
    }();
    return d;
}

QStringList Library::folders(Track::Kind kind)
{
    // the same libraries as in the file manager
    const QString id = kind == Track::Music ? "Music" : kind == Track::Video ? "Videos" : "Pictures";
    const KConfig c("lin09-explorerrc", KConfig::SimpleConfig);
    QStringList l;
    for (const auto &f : c.group("Library " + id).readPathEntry("Folders", QStringList()))
        l << QUrl::fromUserInput(f).toLocalFile();
    l.removeAll(QString());
    if (l.isEmpty())
        l << QStandardPaths::writableLocation(kind == Track::Music ? QStandardPaths::MusicLocation : kind == Track::Video ? QStandardPaths::MoviesLocation : QStandardPaths::PicturesLocation);
    return l;
}

bool Library::plays(const QString &file, Track::Kind *kind)
{
    static const QHash<QString, Track::Kind> known = [] {
        QHash<QString, Track::Kind> h;
        for (const auto *x : {"mp3", "m4a", "m4b", "aac", "ogg", "oga", "opus", "flac", "wav", "wma", "aif", "aiff", "ape", "mpc", "wv", "mka", "mp2", "ac3", "amr", "au", "spx", "dsf", "mid"})
            h[x] = Track::Music;
        for (const auto *x : {"mp4", "m4v", "mkv", "webm", "avi", "mov", "wmv", "mpg", "mpeg", "ogv", "flv", "ts", "m2ts", "mts", "3gp", "vob", "asf", "divx"})
            h[x] = Track::Video;
        for (const auto *x : {"jpg", "jpeg", "png", "gif", "webp", "bmp", "tif", "tiff", "heic", "heif", "avif", "jxl"})
            h[x] = Track::Picture;
        return h;
    }();
    const auto i = known.constFind(QFileInfo(file).suffix().toLower());
    if (i == known.cend())
        return false;
    if (kind)
        *kind = *i;
    return true;
}

// ---------------------------------------------------------------- reading files

static Track read(const QString &file, KFileMetaData::ExtractorCollection &readers)
{
    using namespace KFileMetaData;
    Track t;
    t.file = file;
    Library::plays(file, &t.kind);
    const QFileInfo i(file);
    t.size = i.size(), t.changed = i.lastModified().toSecsSinceEpoch();
    t.added = (i.birthTime().isValid() ? i.birthTime() : i.lastModified()).toSecsSinceEpoch();
    if (t.kind != Track::Picture) {
        static const QMimeDatabase types;
        const auto mime = types.mimeTypeForFile(i).name();
        SimpleExtractionResult r(file, mime, ExtractionResult::ExtractMetaData);
        for (auto *e : readers.fetchExtractors(mime))
            e->extract(&r);
        const auto p = r.properties();
        const auto text = [&](Property::Property x) {
            QStringList l;
            for (const auto &v : p.values(x))
                l << v.toStringList();
            l.removeDuplicates();
            return l.join(", ").simplified();
        };
        t.title = text(Property::Title), t.artist = text(Property::Artist), t.albumArtist = text(Property::AlbumArtist), t.album = text(Property::Album), t.genre = text(Property::Genre);
        t.number = p.value(Property::TrackNumber).toInt(), t.disc = p.value(Property::DiscNumber).toInt(), t.year = p.value(Property::ReleaseYear).toInt();
        t.seconds = qRound(p.value(Property::Duration).toDouble());
        t.stars = (p.value(Property::Rating).toInt() + 1) / 2;
    }
    if (const int own = UserMetaData(file).rating())
        t.stars = (own + 1) / 2;
    if (t.title.isEmpty()) {
        t.title = i.completeBaseName();
        static const QRegularExpression lead("^(\\d{1,3})[ ._-]+(?=\\D)");
        if (const auto m = lead.match(t.title); t.kind == Track::Music && m.hasMatch()) {
            t.number = t.number ? t.number : m.captured(1).toInt();
            t.title = t.title.mid(m.capturedEnd());
        }
    }
    if (t.kind == Track::Music) {
        if (t.artist.isEmpty())
            t.artist = "Unknown artist";
        if (t.album.isEmpty())
            t.album = "Unknown album";
        if (t.genre.isEmpty())
            t.genre = "Unknown genre";
    } else
        t.album = i.dir().dirName();
    return t;
}

static QJsonArray pack(const Track &t) { return {t.file, t.title, t.artist, t.albumArtist, t.album, t.genre, int(t.kind), t.number, t.disc, t.year, t.stars, t.seconds, t.size, t.changed, t.added}; }
static Track unpack(const QJsonArray &a)
{
    Track t;
    t.file = a[0].toString(), t.title = a[1].toString(), t.artist = a[2].toString(), t.albumArtist = a[3].toString(), t.album = a[4].toString(), t.genre = a[5].toString(), t.kind = Track::Kind(qBound(0, a[6].toInt(), 2));
    t.number = a[7].toInt(), t.disc = a[8].toInt(), t.year = a[9].toInt(), t.stars = a[10].toInt(), t.seconds = a[11].toInt(), t.size = a[12].toInteger(), t.changed = a[13].toInteger(), t.added = a[14].toInteger();
    return t;
}

Library *Library::self()
{
    static auto *l = new Library;
    return l;
}

Library::Library() : QObject(qApp)
{
    const auto timer = [this](int ms, auto slot) {
        auto *t = new QTimer(this);
        t->setSingleShot(true);
        t->setInterval(ms);
        connect(t, &QTimer::timeout, this, slot);
        return t;
    };
    m_later = timer(1500, [this] { refresh(); });
    m_covers = timer(60, [this] { Q_EMIT coversChanged(); });
    m_keep = timer(3000, [this] { keep(); });
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this] {
        if (m_stop)
            *m_stop = true;
        if (m_keep->isActive())
            keep();
    });
    m_watcher = new QFileSystemWatcher(this);
    connect(m_watcher, &QFileSystemWatcher::directoryChanged, m_later, qOverload<>(&QTimer::start));
    QFile f(cacheDir() + "/library.json");
    if (f.open(QIODevice::ReadOnly)) {
        const auto o = QJsonDocument::fromJson(f.readAll()).object();
        QList<Track> all;
        for (const auto &x : o["tracks"].toArray())
            all << unpack(x.toArray());
        const auto s = o["played"].toObject();
        for (auto i = s.begin(); i != s.end(); ++i)
            m_stats[i.key()] = {i->toArray()[0].toInt(), i->toArray()[1].toInteger()};
        take(all, false);
    }
    refresh();
}

void Library::refresh()
{
    if (m_stop)
        *m_stop = true;
    m_stop = std::make_shared<std::atomic_bool>(false);
    m_busy = true;
    QList<QPair<QString, Track::Kind>> where;
    for (const auto k : {Track::Music, Track::Video, Track::Picture})
        for (const auto &d : folders(k))
            where << qMakePair(d, k);
    QThreadPool::globalInstance()->start([this, stop = m_stop, where, known = m_known] {
        KFileMetaData::ExtractorCollection readers;
        QList<Track> all;
        QStringList dirs;
        QSet<QString> seen;
        QElapsedTimer t;
        t.start();
        const auto tell = [&](bool done) {
            QMetaObject::invokeMethod(this, [this, stop, all, dirs, done] {
                if (*stop)
                    return;
                if (done) {
                    if (const auto l = m_watcher->directories(); !l.isEmpty())
                        m_watcher->removePaths(l);
                    if (!dirs.isEmpty())
                        m_watcher->addPaths(dirs.mid(0, 2000));
                }
                take(all, done);
            });
        };
        for (const auto &[dir, kind] : where) {
            dirs << dir;
            QDirIterator i(dir, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable, QDirIterator::Subdirectories | QDirIterator::FollowSymlinks);
            while (i.hasNext()) {
                if (*stop)
                    return;
                const auto f = i.nextFileInfo();
                if (f.isDir()) {
                    dirs << f.filePath();
                    continue;
                }
                Track::Kind k;
                // music videos in the Music folder count as videos
                if (!plays(f.filePath(), &k) || (k == Track::Picture && kind != Track::Picture) || seen.contains(f.canonicalFilePath()))
                    continue;
                seen << f.canonicalFilePath();
                const auto old = known.constFind(f.filePath());
                if (old != known.cend() && old->size == f.size() && old->changed == f.lastModified().toSecsSinceEpoch())
                    all << *old;
                else
                    all << read(f.filePath(), readers);
                if (t.elapsed() > 1200)
                    tell(false), t.restart();
            }
        }
        tell(true);
    });
}

void Library::take(const QList<Track> &all, bool done)
{
    if (!done && all.size() < m_known.size()) // a part of what is known already: wait for the rest
        return;
    static const QCollator order = [] {
        QCollator c;
        c.setNumericMode(true);
        c.setCaseSensitivity(Qt::CaseInsensitive);
        c.setIgnorePunctuation(true);
        return c;
    }();
    m_known.clear();
    for (auto &l : m_tracks)
        l.clear();
    for (const auto &t : all) {
        m_known[t.file] = t;
        m_tracks[t.kind] << t;
    }
    std::sort(m_tracks[0].begin(), m_tracks[0].end(), [](const Track &a, const Track &b) {
        if (const int c = order.compare(a.album, b.album))
            return c < 0;
        if (const int c = order.compare(a.by(), b.by()))
            return c < 0;
        if (a.disc != b.disc)
            return a.disc < b.disc;
        if (a.number != b.number)
            return a.number < b.number;
        return order.compare(a.title, b.title) < 0;
    });
    for (int k : {1, 2})
        std::sort(m_tracks[k].begin(), m_tracks[k].end(), [](const Track &a, const Track &b) { return order.compare(a.title, b.title) < 0; });
    m_busy = !done;
    if (done)
        m_keep->start();
    Q_EMIT changed();
}

void Library::keep()
{
    QJsonArray l;
    for (const auto &t : std::as_const(m_known))
        l << pack(t);
    QJsonObject s;
    for (auto i = m_stats.cbegin(); i != m_stats.cend(); ++i)
        s[i.key()] = QJsonArray{i->count, i->last};
    QSaveFile f(cacheDir() + "/library.json");
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(QJsonObject{{"tracks", l}, {"played", s}}).toJson(QJsonDocument::Compact));
        f.commit();
    }
}

Track Library::track(const QString &file)
{
    if (const auto i = m_known.constFind(file); i != m_known.cend())
        return *i;
    if (!file.startsWith('/')) {
        Track t;
        t.file = file;
        const QUrl u(file);
        t.title = u.fileName().isEmpty() ? u.host() : u.fileName();
        t.artist = u.host();
        return t;
    }
    static KFileMetaData::ExtractorCollection readers;
    return read(file, readers);
}

void Library::setStars(const QString &file, int stars)
{
    if (!file.startsWith('/'))
        return;
    KFileMetaData::UserMetaData(file).setRating(stars * 2);
    if (const auto i = m_known.find(file); i != m_known.end())
        i->stars = stars;
    for (auto &l : m_tracks)
        for (auto &t : l)
            if (t.file == file)
                t.stars = stars;
    m_keep->start();
    Q_EMIT coversChanged(); // the views only have to be drawn again
}

void Library::countPlay(const QString &file)
{
    if (!App::config("Player").readEntry("Count", true))
        return;
    auto &s = m_stats[file];
    ++s.count, s.last = QDateTime::currentSecsSinceEpoch();
    m_keep->start();
}

void Library::clearHistory()
{
    m_stats.clear();
    keep();
}

bool Library::write(const Track &t, const QImage &cover)
{
    using namespace KFileMetaData;
    const auto mime = QMimeDatabase().mimeTypeForFile(t.file).name();
    WriteData d(t.file, mime);
    d.add(Property::Title, t.title), d.add(Property::Artist, t.artist), d.add(Property::Album, t.album), d.add(Property::AlbumArtist, t.albumArtist), d.add(Property::Genre, t.genre);
    d.add(Property::TrackNumber, t.number), d.add(Property::ReleaseYear, t.year);
    if (!cover.isNull()) {
        QByteArray b;
        QBuffer o(&b);
        cover.scaled(1000, 1000, Qt::KeepAspectRatio, Qt::SmoothTransformation).save(&o, "JPG", 90);
        d.addImageData({{EmbeddedImageData::FrontCover, b}});
    }
    static WriterCollection writers;
    const auto l = writers.fetchWriters(mime);
    if (l.isEmpty() || !QFileInfo(t.file).isWritable())
        return false;
    for (auto *w : l)
        w->write(d);
    const auto id = imageId(t);
    m_images.remove(id), m_asked.remove(id);
    QFile::remove(cacheDir() + "/covers/" + id + ".jpg");
    m_pixmaps.clear();
    m_known.remove(t.file);
    refresh();
    return true;
}

// ---------------------------------------------------------------- pictures

QString Library::imageId(const Track &t) { return QCryptographicHash::hash((t.kind == Track::Music ? t.albumKey() : t.file + QString::number(t.changed)).toUtf8(), QCryptographicHash::Sha1).toHex(); }

QString Library::coverFile(const Track &t) const
{
    const auto f = cacheDir() + "/covers/" + imageId(t) + ".jpg";
    return QFileInfo(f).size() > 0 ? f : QString();
}

void Library::setImage(const QString &id, const QImage &image)
{
    m_images[id] = image;
    if (!image.isNull())
        m_covers->start();
}

static QImage albumImage(const QString &file)
{
    // first what is inside of the file, then a picture beside it
    using namespace KFileMetaData;
    static QMutex one;
    static ExtractorCollection readers;
    const auto mime = QMimeDatabase().mimeTypeForFile(file).name();
    SimpleExtractionResult r(file, mime, ExtractionResult::ExtractImageData);
    {
        const QMutexLocker lock(&one);
        for (auto *x : readers.fetchExtractors(mime))
            x->extract(&r);
    }
    const auto inside = r.imageData();
    if (!inside.isEmpty())
        if (const auto i = QImage::fromData(inside.value(EmbeddedImageData::FrontCover, inside.first())); !i.isNull())
            return i;
    const QDir d = QFileInfo(file).dir();
    for (const auto *n : {"cover", "folder", "front", "album", "albumart*", "*front*", "*cover*"})
        for (const auto &f : d.entryInfoList({QString(n) + ".jpg", QString(n) + ".jpeg", QString(n) + ".png"}, QDir::Files, QDir::Size))
            if (const QImage i(f.filePath()); !i.isNull())
                return i;
    return {};
}

QPixmap Library::cover(const Track &t, int px, qreal dpr)
{
    const auto id = imageId(t);
    const auto key = id + QString::number(qRound(px * dpr));
    if (const auto i = m_pixmaps.constFind(key); i != m_pixmaps.cend())
        return *i;
    if (const auto i = m_images.constFind(id); i != m_images.cend()) {
        if (i->isNull())
            return general(t.kind, px, dpr);
        // videos keep their shape, covers become square
        QImage s = i->scaled(QSize(px, px) * dpr, t.kind == Track::Music ? Qt::KeepAspectRatioByExpanding : Qt::KeepAspectRatio, Qt::SmoothTransformation);
        if (t.kind == Track::Music)
            s = s.copy((s.width() - qRound(px * dpr)) / 2, (s.height() - qRound(px * dpr)) / 2, qRound(px * dpr), qRound(px * dpr));
        auto p = QPixmap::fromImage(s);
        p.setDevicePixelRatio(dpr);
        if (m_pixmaps.size() > 1500)
            m_pixmaps.clear();
        return m_pixmaps[key] = p;
    }
    if (!m_asked.contains(id) && t.local()) {
        m_asked << id;
        const auto at = cacheDir() + "/covers/" + id + ".jpg";
        if (t.kind == Track::Music)
            QThreadPool::globalInstance()->start([this, id, at, file = t.file] {
                QImage i(at);
                if (i.isNull() && !QFile::exists(at)) {
                    i = albumImage(file);
                    if (!i.isNull()) {
                        i = i.scaled(600, 600, Qt::KeepAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB32);
                        i.save(at, "JPG", 90);
                    }
                }
                QMetaObject::invokeMethod(this, [this, id, i] { setImage(id, i); });
            });
        else {
            static const auto makers = KIO::PreviewJob::availablePlugins();
            auto *j = KIO::filePreview(KFileItemList{KFileItem(t.url())}, QSize(256, 256), &makers);
            connect(j, &KIO::PreviewJob::gotPreview, this, [this, id](const KFileItem &, const QPixmap &p) { setImage(id, p.toImage()); });
            connect(j, &KIO::PreviewJob::failed, this, [this, id] { setImage(id, {}); });
        }
    }
    return general(t.kind, px, dpr);
}

QPixmap Library::general(Track::Kind kind, int px, qreal dpr)
{
    static QHash<QString, QPixmap> made;
    auto &m = made[QString("%1 %2 %3").arg(kind).arg(px).arg(dpr)];
    if (!m.isNull())
        return m;
    m = QPixmap(QSize(px, px) * dpr);
    m.setDevicePixelRatio(dpr);
    m.fill(Qt::transparent);
    QPainter p(&m);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(px / 100.0, px / 100.0);
    if (kind != Track::Music) {
        QLinearGradient g(0, 14, 0, 86);
        g.setColorAt(0, QColor(0x5b6b7e)), g.setColorAt(.5, QColor(0x2c3846)), g.setColorAt(1, QColor(0x151c25));
        p.setPen(QPen(QColor(0x0b1118), 1.2)), p.setBrush(g);
        p.drawRoundedRect(QRectF(2, 14, 96, 72), 3, 3);
        p.setPen(Qt::NoPen);
        if (kind == Track::Video) {
            p.setBrush(QColor(235, 240, 246, 210));
            for (int y = 19; y < 82; y += 11)
                for (const int x : {5, 88})
                    p.drawRoundedRect(QRectF(x, y, 7, 6), 1.4, 1.4);
            QPainterPath s;
            s.moveTo(42, 37), s.lineTo(64, 50), s.lineTo(42, 63), s.closeSubpath();
            p.drawPath(s);
        } else {
            QLinearGradient sky(0, 20, 0, 80);
            sky.setColorAt(0, QColor(0x3f8fdc)), sky.setColorAt(.6, QColor(0xcfe8fb)), sky.setColorAt(.61, QColor(0x74b04a)), sky.setColorAt(1, QColor(0x38761f));
            p.setBrush(sky);
            p.drawRect(QRectF(7, 19, 86, 62));
        }
        return m;
    }
    // a glass note on deep blue
    QRadialGradient g(50, 62, 74);
    g.setColorAt(0, QColor(0x3f9be8)), g.setColorAt(.55, QColor(0x155aa8)), g.setColorAt(1, QColor(0x072a5c));
    p.setPen(QPen(QColor(0x05204a), 1)), p.setBrush(g);
    p.drawRect(QRectF(.5, .5, 99, 99));
    p.setPen(Qt::NoPen);
    QPainterPath light;
    light.moveTo(1, 1), light.lineTo(99, 1), light.lineTo(99, 30), light.cubicTo(66, 44, 30, 40, 1, 62), light.closeSubpath();
    QLinearGradient l(0, 0, 0, 62);
    l.setColorAt(0, QColor(255, 255, 255, 110)), l.setColorAt(1, QColor(255, 255, 255, 12));
    p.fillPath(light, l);
    QPainterPath note;
    note.setFillRule(Qt::WindingFill);
    note.addRoundedRect(QRectF(53.5, 17, 6, 55), 2, 2);
    QTransform turn;
    turn.translate(44, 72), turn.rotate(-22);
    QPainterPath head;
    head.addEllipse(QPointF(0, 0), 16.5, 11.5);
    note.addPath(turn.map(head));
    QPainterPath flag;
    flag.moveTo(57, 17), flag.cubicTo(60, 32, 82, 34, 74, 60), flag.cubicTo(75, 44, 64, 41, 57, 38), flag.closeSubpath();
    note.addPath(flag);
    note = note.simplified();
    p.fillPath(note.translated(1.6, 2.6), QColor(0, 15, 45, 110));
    QLinearGradient n(0, 16, 0, 84);
    n.setColorAt(0, QColor(0xffffff)), n.setColorAt(.5, QColor(0xcfe6fb)), n.setColorAt(1, QColor(0x86b9e8));
    p.setPen(QPen(QColor(255, 255, 255, 210), .8));
    p.setBrush(n);
    p.drawPath(note);
    return m;
}

// ---------------------------------------------------------------- playlists

static QString listDir() { return QStandardPaths::writableLocation(QStandardPaths::MusicLocation) + "/Playlists"; }
static QString rulesDir() { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/lin09-mediaplayer/playlists"; }
static QString fileName(QString name) { return name.replace('/', '-').simplified(); }

QList<Library::Playlist> Library::playlists() const
{
    QList<Playlist> l;
    for (const auto &f : QDir(listDir()).entryInfoList({"*.m3u8", "*.m3u"}, QDir::Files))
        l << Playlist{f.completeBaseName(), f.filePath()};
    for (const auto &f : QDir(rulesDir()).entryInfoList({"*.json"}, QDir::Files))
        l << Playlist{f.completeBaseName(), f.filePath()};
    std::sort(l.begin(), l.end(), [](const Playlist &a, const Playlist &b) { return a.name.localeAwareCompare(b.name) < 0; });
    return l;
}

QList<Track> Library::load(const Playlist &p)
{
    QList<Track> l;
    if (p.automatic()) {
        const auto o = rules(p);
        const auto has = [](const QString &where, const QString &what) { return what.isEmpty() || where.contains(what, Qt::CaseInsensitive); };
        const qint64 since = o["days"].toInt() ? QDateTime::currentDateTime().addDays(-o["days"].toInt()).toSecsSinceEpoch() : 0;
        for (const auto &t : tracks(Track::Music))
            if (has(t.genre, o["genre"].toString()) && has(t.artist + '\n' + t.albumArtist, o["artist"].toString()) && has(t.album, o["album"].toString()) && t.stars >= o["stars"].toInt() && t.added >= since)
                l << t;
        const auto order = o["order"].toString();
        if (order == "most")
            std::stable_sort(l.begin(), l.end(), [this](const Track &a, const Track &b) { return playCount(a.file) > playCount(b.file); });
        else if (order == "new")
            std::stable_sort(l.begin(), l.end(), [](const Track &a, const Track &b) { return a.added > b.added; });
        else if (order == "random")
            std::shuffle(l.begin(), l.end(), *QRandomGenerator::global());
        if (o["limit"].toInt())
            l = l.mid(0, o["limit"].toInt());
        return l;
    }
    QFile f(p.file);
    if (!f.open(QIODevice::ReadOnly))
        return l;
    const QDir here = QFileInfo(p.file).dir();
    for (const auto &line : QString::fromUtf8(f.readAll()).split('\n')) {
        const auto s = line.trimmed();
        if (s.isEmpty() || s.startsWith('#'))
            continue;
        if (s.contains("://"))
            l << track(s.startsWith("file:") ? QUrl(s).toLocalFile() : s);
        else if (const auto path = QDir::cleanPath(here.absoluteFilePath(QString(s).replace('\\', '/'))); QFile::exists(path))
            l << track(path);
    }
    return l;
}

Library::Playlist Library::save(const QString &name, const QList<Track> &list)
{
    QDir().mkpath(listDir());
    const Playlist p{fileName(name), listDir() + "/" + fileName(name) + ".m3u8"};
    QSaveFile f(p.file);
    if (!f.open(QIODevice::WriteOnly))
        return {};
    f.write("#EXTM3U\n");
    const QDir here(listDir());
    for (const auto &t : list) {
        f.write(QString("#EXTINF:%1,%2 - %3\n").arg(t.seconds).arg(t.artist, t.title).toUtf8());
        const auto near = t.local() ? here.relativeFilePath(t.file) : t.file;
        f.write((near.startsWith("../../") ? t.file : near).toUtf8() + "\n");
    }
    f.commit();
    Q_EMIT playlistsChanged();
    return p;
}

void Library::saveRules(const QString &name, const QJsonObject &rules)
{
    QDir().mkpath(rulesDir());
    QSaveFile f(rulesDir() + "/" + fileName(name) + ".json");
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(rules).toJson());
        f.commit();
    }
    Q_EMIT playlistsChanged();
}

QJsonObject Library::rules(const Playlist &p) const
{
    QFile f(p.file);
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}

void Library::rename(const Playlist &p, const QString &name)
{
    const QFileInfo i(p.file);
    QFile::rename(p.file, i.path() + "/" + fileName(name) + "." + i.suffix());
    Q_EMIT playlistsChanged();
}

void Library::remove(const Playlist &p)
{
    auto *j = KIO::trash(QUrl::fromLocalFile(p.file));
    connect(j, &KJob::result, this, &Library::playlistsChanged);
}
