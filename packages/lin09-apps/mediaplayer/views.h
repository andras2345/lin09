// SPDX-License-Identifier: GPL-2.0-or-later
// What the library shows: songs beside their covers, albums and videos as tiles, the list at the right
#pragma once
#include "player.h"
#include "widgets.h"
#include <QAbstractListModel>
#include <QAbstractScrollArea>
#include <QListView>

class QComboBox;
class QHeaderView;
class QProgressBar;
class QPushButton;

void paintStars(QPainter *p, const QRectF &r, int stars, int hover = -1);
int starsAt(const QRectF &r, qreal x);
QMimeData *dragData(const QList<Track> &l);
QList<Track> dropped(const QMimeData *m); ///< songs in what was dropped, folders included
QList<Track> tracksIn(const QString &path); ///< a file, a playlist or everything in a folder

/// Songs, either beside the covers of their albums or in columns that can be sorted
class TrackView : public QAbstractScrollArea
{
    Q_OBJECT
public:
    explicit TrackView(QWidget *parent = nullptr);
    enum Mode { Albums, Details };
    void show(const QList<Track> &l, Mode mode, const QString &empty);
    Mode mode() const { return m_mode; }
    const QList<Track> &all() const { return m_all; }
    QList<Track> selected() const;
    void selectAll();
    void reveal(const QString &file);

Q_SIGNALS:
    void play(const QList<Track> &l, int at);
    void menu(const QPoint &where);
    void selectionChanged();
    void remove();

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void contextMenuEvent(QContextMenuEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    bool viewportEvent(QEvent *e) override;

private:
    struct Group {
        int first, count, y, h;
    };
    enum Column { Number, Title, Length, Rating, Artist, Album, Genre, Year };
    void lay();
    void sortBy(int column, Qt::SortOrder order);
    QList<Column> columns() const;
    QRect columnRect(Column c) const;
    QRect rowRect(int i) const;
    int rowAt(const QPoint &p) const;
    int coverAt(const QPoint &p) const; ///< the group whose cover is there
    void pick(int i, Qt::KeyboardModifiers m);
    QString text(const Track &t, Column c) const;
    QList<Track> m_all;
    QList<Group> m_groups;
    QList<int> m_y;
    QSet<int> m_picked;
    QHeaderView *m_header;
    Mode m_mode = Albums;
    QString m_empty, m_typed;
    int m_at = -1, m_from = -1, m_hover = -1, m_star = -1, m_height = 0;
    QPoint m_press;
    bool m_drag = false, m_wait = false;
    qint64 m_typedAt = 0;
};

struct Tile {
    QString key, title, sub;
    QList<Track> covers; ///< the first ones are drawn
    Track::Kind kind = Track::Music;
    bool list = false;   ///< a playlist
};

class TileView : public QListView
{
    Q_OBJECT
public:
    explicit TileView(QWidget *parent = nullptr);
    ~TileView() override;
    void show(const QList<Tile> &l, const QString &empty);
    QList<Tile> selected() const;
    const QList<Tile> &all() const;

Q_SIGNALS:
    void open(const Tile &t);
    void menu(const QPoint &where);
    void picked();

protected:
    void paintEvent(QPaintEvent *e) override;
    void contextMenuEvent(QContextMenuEvent *e) override;
    void startDrag(Qt::DropActions) override;
    void keyPressEvent(QKeyEvent *e) override;

private:
    class Model;
    class Delegate;
    Model *m_model;
    QString m_empty;
};

/// The list that is being played, or the list for a device
class ListPane : public QWidget
{
    Q_OBJECT
public:
    explicit ListPane(QWidget *parent = nullptr);
    void setSync(bool on);
    void addSync(const QList<Track> &l);
    void saveList();
    void offerLast(bool on); ///< a link brings back the list of the last time

Q_SIGNALS:
    void menu(const QPoint &where, const QList<int> &rows);
    void resume();

protected:
    void paintEvent(QPaintEvent *) override;

private:
    class List;
    void fill();
    void devices();
    void sync();
    bool m_sync = false, m_last = false;
    QList<Track> m_syncList;
    QToolButton *m_save, *m_clear;
    QLabel *m_name, *m_title, *m_artist, *m_cover, *m_foot, *m_hint;
    QWidget *m_now, *m_device;
    QComboBox *m_drive;
    QPushButton *m_start;
    QProgressBar *m_bar;
    List *m_list;
};
