// SPDX-License-Identifier: GPL-2.0-or-later
// The window of the player: the library, and the dark view of what is playing
#pragma once
#include "views.h"
#include "window.h"
#include <QTimer>

class NowPlaying;
class QActionGroup;
class QMenuBar;
class QStackedWidget;
class QTreeWidget;
class QTreeWidgetItem;

/// "Library > Music > Artist", every word can be clicked and every arrow has a menu
class Crumbs : public QWidget
{
    Q_OBJECT
public:
    explicit Crumbs(QWidget *parent = nullptr);
    void set(const QList<Lin09::Crumb> &l);
    std::function<void(const QVariant &data, QMenu *menu)> fillMenu; ///< what the arrow after a word shows

Q_SIGNALS:
    void go(const QVariant &data);

protected:
    void paintEvent(QPaintEvent *) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *) override;

private:
    struct Part {
        QRect r;
        int crumb;
        bool arrow;
    };
    int partAt(const QPoint &p) const;
    QList<Lin09::Crumb> m_crumbs;
    QList<Part> m_parts;
    int m_hover = -1, m_open = -1;
};

/// The tabs "Play" and "Sync" above the list
class Tabs : public QWidget
{
    Q_OBJECT
public:
    explicit Tabs(const QStringList &names, QWidget *parent = nullptr);
    int current() const { return m_current; }
    void setCurrent(int i);

Q_SIGNALS:
    void changed(int i);

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *) override;

private:
    QRect rect(int i) const;
    QStringList m_names;
    int m_current = 0, m_hover = -1;
};

struct Spot {
    QString kind = "music"; ///< music, artists, artist, albums, album, genres, genre, playlists, playlist, videos, pictures
    QString key;
    bool operator==(const Spot &o) const = default;
};

class MainWindow : public Lin09::Window
{
    Q_OBJECT
public:
    MainWindow();
    void start(const QStringList &args, const QString &dir); ///< what the command line asks for
    void showLibrary();
    void showNow();

protected:
    void closeEvent(QCloseEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dropEvent(QDropEvent *e) override;
    void changeEvent(QEvent *e) override;

private:
    void build();
    void turn(int page);
    void makeActions();
    void go(const Spot &s, bool remember = true);
    void step(int by);
    void fill();
    void fillNav();
    void updateActions();
    void updateBar();
    void keepAwake();
    void keepList();
    void resume(const QString &file = {}); ///< the list of last time, at its place or from this file on
    void explain();
    void offerCodecs(const Track &t, const QString &codecs);
    QList<Track> songs(const Spot &s) const;   ///< the songs of an album, artist, genre or playlist
    QList<Track> chosen() const;               ///< the selected ones
    Library::Playlist playlist(const QString &file) const;
    void playNow(const QList<Track> &l, int at, const QString &name = {});
    void open(const Track &t);
    void openFiles();
    void openAddress();
    void newPlaylist();
    void rename(const Library::Playlist &p);
    void remove(const Library::Playlist &p);
    void deleteFiles(const QList<Track> &l);
    void editInfo(const QList<Track> &l);
    void properties(const Track &t);
    void showInFolder(const Track &t);
    void manage(const QString &library);
    void addTo(QMenu *m, const QList<Track> &l);
    void rate(QMenu *m, const QList<Track> &l);
    void tracksMenu(const QPoint &where, const QList<Track> &l);
    void tilesMenu(const QPoint &where);
    void listMenu(const QPoint &where, const QList<int> &rows);
    void navMenu(const QPoint &where);
    void nowMenu(const QPoint &where);
    void fillVideoMenu(QMenu *m);
    void fillTrackMenu(QMenu *m, bool subtitles);
    void screen(bool full);

    QStackedWidget *m_stack, *m_pages;
    NowPlaying *m_now;
    QMenuBar *m_menus;
    Lin09::OrbButton *m_back, *m_forward;
    Crumbs *m_crumbs;
    Lin09::CommandBar *m_bar;
    Lin09::SearchBox *m_search;
    Tabs *m_tabs;
    QTreeWidget *m_nav;
    TrackView *m_tracks;
    TileView *m_tiles;
    ListPane *m_list;
    Lin09::SeekBar *m_seek;
    QLabel *m_cover, *m_title, *m_time;
    QToolButton *m_viewButton;
    QTimer m_searchLater, m_fillLater;
    QList<Spot> m_past, m_future;
    Spot m_spot;
    uint m_cookie = 0;
    QSize m_librarySize;
    bool m_altAlone = false;
    struct Failure {
        Track track;
        QString why;
        bool format, skipped;
    };
    QList<Failure> m_failures; ///< files that can't be played, until they are explained
    bool m_offered = false, m_downloads = false; ///< the codecs, since the start

    QAction *a_open, *a_address, *a_save, *a_new, *a_auto, *a_close, *a_library, *a_nowPlaying, *a_menuBar, *a_navPane, *a_listPane, *a_full, *a_refresh, *a_play, *a_stop, *a_previous, *a_next, *a_rewind, *a_forward, *a_shuffle, *a_repeat, *a_slow, *a_normal, *a_fast, *a_up, *a_down, *a_mute, *a_options, *a_info, *a_properties, *a_delete, *a_albums, *a_details, *a_fill;
    QActionGroup *m_visuals;
};
