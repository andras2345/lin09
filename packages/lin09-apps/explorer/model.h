// SPDX-License-Identifier: GPL-2.0-or-later
// What a window shows: files of one or several folders, drives, libraries or games
#pragma once
#include "places.h"
#include <KCoreDirLister>
#include <KFileItem>
#include <QAbstractTableModel>
#include <QCollator>
#include <QMimeData>
#include <QMimeType>
#include <QPixmap>
#include <QPointer>
#include <QSortFilterProxyModel>
#include <QThread>
#include <QTimer>

namespace KIO
{
class PreviewJob;
}

enum Column { Name, Modified, Type, Size, Created, Accessed, Owner, Permissions, Where, Origin, Deleted, Title, Artist, Album, Track, Genre, Year, Length, Dimensions, Taken, Total, Free, Columns };
QString columnTitle(int c);
bool columnIsMeta(int c);

/// What a file is, in words: "PNG image", or "XYZ File" when nobody knows such files
QString kindText(const QMimeType &type, const QString &name);

struct Entry {
    KFileItem item;
    QUrl url;
    QString name, type;
    QIcon icon;
    QPixmap thumb;
    int thumbAsked = 0; ///< in this size
    QHash<int, QVariant> meta;
    bool metaAsked = false, cut = false, place = false, prepared = false;
    // places
    QString group, line2, line3;
    int groupOrder = 0;
    double used = -1;
    qint64 total = -1, free = -1;
    Drive drive;
    bool isFile() const { return !item.isNull(); }
    bool isDir() const { return place || item.isDir(); }
};

/// Reads titles, lengths and sizes of pictures in the background
class MetaLoader : public QObject
{
    Q_OBJECT
public Q_SLOTS:
    void read(const QUrl &url, const QString &path, const QString &mime);
Q_SIGNALS:
    void done(const QUrl &url, const QHash<int, QVariant> &values);
};

class Model : public QAbstractTableModel
{
    Q_OBJECT
public:
    enum Role { UrlRole = Qt::UserRole + 1, EntryRole, SortRole };
    explicit Model(QObject *parent = nullptr);
    ~Model() override;
    void openFolders(const QList<QUrl> &urls, bool reload = false);
    void openComputer();
    void openLibraries();
    void openGames();
    void stop();
    void setHidden(bool on);
    void setHideExtensions(bool on) { m_noEndings = on; }
    QUrl url() const { return m_url; }
    bool isLoading() const { return m_loading; }

    const Entry &at(int row) const { return m_rows[row]; }
    int rowOf(const QUrl &url) const;
    KFileItem rootItem() const { return m_lister->rootItem(); }
    void wantThumbs(const QList<int> &rows, int px, qreal dpr);
    void stopThumbs();
    void wantMeta(int row);
    void prepare(const QList<int> &rows); ///< finds out the real type of the visible files
    void markCut(const QList<QUrl> &urls);
    QIcon iconOf(int row) const;

    int rowCount(const QModelIndex &p = {}) const override { return p.isValid() ? 0 : m_rows.size(); }
    int columnCount(const QModelIndex &p = {}) const override { return p.isValid() ? 0 : Columns; }
    QVariant data(const QModelIndex &i, int role) const override;
    QVariant headerData(int s, Qt::Orientation o, int role) const override;
    Qt::ItemFlags flags(const QModelIndex &i) const override;
    bool setData(const QModelIndex &i, const QVariant &v, int role) override;
    QMimeData *mimeData(const QModelIndexList &l) const override;
    QStringList mimeTypes() const override { return {"text/uri-list"}; }
    Qt::DropActions supportedDragActions() const override { return Qt::CopyAction | Qt::MoveAction | Qt::LinkAction; }

Q_SIGNALS:
    void loading(int percent);
    void loaded();
    void failed(const QString &text);
    void redirected(const QUrl &to);
    void settled(); ///< files have new names or contents, and it is time for new small pictures of them
    void renamed(const QUrl &from, const QUrl &to);
    void libraryNamed(const QString &id, const QString &name);
    void readMeta(const QUrl &url, const QString &path, const QString &mime);

private:
    void clear();
    QString shown(const KFileItem &i) const; ///< the name in the list
    void add(const KFileItemList &items);
    void setPlaces(QList<Entry> rows);
    void nextThumbs();
    void lookInto(const QUrl &url, const QString &path);
    void drawFolder(const QUrl &url, const QStringList &pictures, bool folders, const QString &type);
    KCoreDirLister *m_lister;
    QList<Entry> m_rows;
    mutable QHash<QUrl, int> m_index;
    mutable bool m_indexed = false;
    QUrl m_url;
    bool m_loading = false, m_noEndings = false;
    bool m_fixed = false; ///< nothing can be renamed here, as on a CD
    int m_waiting = 0;
    QPointer<KIO::PreviewJob> m_job;
    QList<QUrl> m_thumbQueue;
    int m_thumbPx = 0;
    qreal m_dpr = 1;
    QThread m_thread;
    QTimer m_settle; ///< until settled()
};

/// Order, groups and the filter
class SortModel : public QSortFilterProxyModel
{
    Q_OBJECT
public:
    explicit SortModel(QObject *parent = nullptr);
    struct Group {
        int order = 0;
        QString title;
        bool operator==(const Group &o) const = default;
    };
    Group groupOf(const QModelIndex &proxy) const;
    void setGroup(int column, Qt::SortOrder order = Qt::AscendingOrder); ///< -1 for none
    int group() const { return m_group; }
    Qt::SortOrder groupOrder() const { return m_groupOrder; }
    void setFilter(const QString &text);
    void setOnly(std::function<bool(const Entry &)> only); ///< the kinds of files that a window "Open" shows
    Model *model() const { return static_cast<Model *>(sourceModel()); }
    const Entry &at(const QModelIndex &proxy) const { return model()->at(mapToSource(proxy).row()); }
    const Entry &at(int row) const { return at(index(row, 0)); }
    bool grouped() const { return m_group >= 0 || (model()->rowCount() && model()->at(0).place && !model()->at(0).group.isEmpty()); }
    int rowOf(const QUrl &url) const;

protected:
    bool lessThan(const QModelIndex &a, const QModelIndex &b) const override;
    bool filterAcceptsRow(int row, const QModelIndex &p) const override;

private:
    Group key(int sourceRow) const;
    int m_group = -1;
    Qt::SortOrder m_groupOrder = Qt::AscendingOrder;
    QString m_filter;
    std::function<bool(const Entry &)> m_only;
    QCollator m_collator;
};
