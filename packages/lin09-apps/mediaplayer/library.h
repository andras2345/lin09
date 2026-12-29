// SPDX-License-Identifier: GPL-2.0-or-later
// The songs, videos and pictures in the user's libraries
#pragma once
#include <QDateTime>
#include <QHash>
#include <QImage>
#include <QObject>
#include <QPixmap>
#include <QSet>
#include <QUrl>
#include <atomic>
#include <memory>

class QFileSystemWatcher;
class QJsonObject;
class QTimer;

struct Track {
    enum Kind { Music, Video, Picture };
    QString file; ///< a path, or an address on the Internet
    QString title, artist, albumArtist, album, genre;
    Kind kind = Music;
    int number = 0, disc = 0, year = 0, stars = 0, seconds = 0;
    qint64 size = 0, changed = 0, added = 0;
    bool local() const { return file.startsWith('/'); }
    bool exists() const { return !file.isEmpty(); }
    QUrl url() const { return local() ? QUrl::fromLocalFile(file) : QUrl(file); }
    QString by() const { return albumArtist.isEmpty() ? artist : albumArtist; }
    QString albumKey() const { return by() + '\n' + album; }
};
QString lengthText(int seconds); ///< "3:42"

class Library : public QObject
{
    Q_OBJECT
public:
    static Library *self();
    static QStringList folders(Track::Kind kind);
    static bool plays(const QString &file, Track::Kind *kind = nullptr); ///< the player can open it
    const QList<Track> &tracks(Track::Kind kind) const { return m_tracks[kind]; }
    bool busy() const { return m_busy; }
    void refresh();
    Track track(const QString &file); ///< from the library, or read now
    void setStars(const QString &file, int stars);
    void countPlay(const QString &file);
    int playCount(const QString &file) const { return m_stats.value(file).count; }
    QDateTime lastPlay(const QString &file) const { return QDateTime::fromSecsSinceEpoch(m_stats.value(file).last); }
    void clearHistory();
    bool write(const Track &t, const QImage &cover); ///< puts names and cover into the file

    /// The cover of an album, or the small picture of a video. A general picture until it has been read.
    QPixmap cover(const Track &t, int px, qreal dpr);
    QString coverFile(const Track &t) const; ///< where the cover is kept; empty when there is none
    static QPixmap general(Track::Kind kind, int px, qreal dpr);

    struct Playlist {
        QString name, file;
        bool automatic() const { return file.endsWith(".json"); }
    };
    QList<Playlist> playlists() const;
    QList<Track> load(const Playlist &p);
    Playlist save(const QString &name, const QList<Track> &list);
    void saveRules(const QString &name, const QJsonObject &rules);
    QJsonObject rules(const Playlist &p) const;
    void rename(const Playlist &p, const QString &name);
    void remove(const Playlist &p);

Q_SIGNALS:
    void changed();
    void coversChanged();
    void playlistsChanged();

private:
    Library();
    struct Stat {
        int count = 0;
        qint64 last = 0;
    };
    void take(const QList<Track> &all, bool done);
    void keep();
    void setImage(const QString &id, const QImage &image);
    static QString imageId(const Track &t);
    QList<Track> m_tracks[3];
    QHash<QString, Track> m_known;
    QHash<QString, Stat> m_stats;
    QHash<QString, QImage> m_images; ///< empty: there is none
    QHash<QString, QPixmap> m_pixmaps;
    QSet<QString> m_asked;
    std::shared_ptr<std::atomic_bool> m_stop;
    QFileSystemWatcher *m_watcher;
    QTimer *m_later, *m_covers, *m_keep;
    bool m_busy = false;
};
