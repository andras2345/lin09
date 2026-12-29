// SPDX-License-Identifier: GPL-2.0-or-later
// The tree at the left: favorites, libraries, drives and the network
#pragma once
#include "places.h"
#include <KCoreDirLister>
#include <QBasicTimer>
#include <QTimer>
#include <QTreeWidget>

class NavPane : public QTreeWidget
{
    Q_OBJECT
public:
    enum Kind { Gap, Favorites, Favorite, Libraries, LibraryItem, Computer, DriveItem, Network, Folder, Other };
    explicit NavPane(QWidget *parent = nullptr);
    void setPlace(const QUrl &url, const QString &library); ///< where the window is now
    void rebuild();
    void applyOptions();
    static void addFavorite(const QUrl &url, const QString &name = {});
    static QList<QPair<QUrl, QString>> favorites();

Q_SIGNALS:
    void go(const QUrl &url, const QString &library, bool newWindow);
    void wantDrive(const Drive &d, bool newWindow);
    void wantProperties(const QUrl &url);
    void wantLibrary(const QString &id); ///< the window with its folders

protected:
    void drawRow(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i) const override;
    void drawBranches(QPainter *, const QRect &, const QModelIndex &) const override {}
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void contextMenuEvent(QContextMenuEvent *e) override;
    bool viewportEvent(QEvent *e) override;
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dragMoveEvent(QDragMoveEvent *e) override;
    void dragLeaveEvent(QDragLeaveEvent *e) override;
    void dropEvent(QDropEvent *e) override;
    void timerEvent(QTimerEvent *e) override;

private:
    QTreeWidgetItem *make(QTreeWidgetItem *parent, Kind k, const QString &text, const QString &icon, const QUrl &url);
    static Kind kind(const QTreeWidgetItem *i) { return i ? Kind(i->data(0, Qt::UserRole).toInt()) : Gap; }
    static QUrl urlOf(const QTreeWidgetItem *i) { return i ? i->data(0, Qt::UserRole + 1).toUrl() : QUrl(); }
    QString libraryAbove(const QTreeWidgetItem *i) const;
    void fillFavorites();
    void fillLibraries();
    void fillDrives();
    void fill(QTreeWidgetItem *i);
    void addFolders(QTreeWidgetItem *parent, const KFileItemList &l);
    void activate(QTreeWidgetItem *i, bool newWindow);
    void find();
    void rename(QTreeWidgetItem *i, const QString &name);
    QRect arrowRect(const QTreeWidgetItem *i) const;
    QTreeWidgetItem *root(Kind k) const;
    template<typename F>
    void each(F f) const;
    friend class NavEditor;

    KCoreDirLister *m_dirs;
    QTreeWidgetItem *m_here = nullptr, *m_hover = nullptr, *m_drop = nullptr, *m_pressed = nullptr;
    QUrl m_url;
    QString m_library;
    QVariantAnimation m_arrows;
    QPoint m_press;
    QBasicTimer m_open;
    QTimer m_keys;
};
