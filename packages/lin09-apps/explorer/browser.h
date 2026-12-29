// SPDX-License-Identifier: GPL-2.0-or-later
// An Explorer window
#pragma once
#include "model.h"
#include "nav.h"
#include "panes.h"
#include "window.h"
#include <QMenuBar>
#include <QSplitter>

class KFileItemActions;

class KAbstractFileItemActionPlugin;

class Browser : public Lin09::Window
{
    Q_OBJECT
public:
    static Browser *open(const QUrl &url, const QList<QUrl> &select = {}, const QString &library = {});
    static QStringList printer(const KFileItem &i); ///< the command that prints a file
    static void properties(const KFileItemList &items, QWidget *window, const QString &page = {});
    void options() { a_options->trigger(); } ///< the window with the folder options
    void startSearch(); ///< the pointer goes into the search box
    static QUrl inside(const KFileItem &item); ///< the address for an archive or a link to a folder
    QUrl url() const { return m_place.url; }

protected:
    /// @p choosing: the window is "Open" or "Save As", so files are chosen instead of opened
    explicit Browser(QWidget *parent = nullptr, bool choosing = false);
    virtual void openRow(int row, bool newWindow = false);
    virtual void openSelected();
    virtual void placeChanged() {} ///< the window shows another folder
    virtual void selectionChanged() {}

    void keyPressEvent(QKeyEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void closeEvent(QCloseEvent *e) override;

    struct Place {
        QUrl url;
        QString library; ///< came here through this library
        QString search;
        int again = 0; ///< bits: 1 file contents, 2 the whole computer, 4 libraries
        int scroll = 0;
        QUrl current;
    };
    struct View {
        FileView::Mode mode = FileView::Details;
        int px = 0, sort = Name, group = -1;
        Qt::SortOrder order = Qt::AscendingOrder, groupOrder = Qt::AscendingOrder;
        QList<int> columns, widths;
    };
    enum Kind { Folder, Computer, Libraries, Library, Search, Trash, Network, Games, Archive, Recent, Pictures, Music, Videos };

    void build();
    void makeActions();
    void go(const QUrl &url, const QString &library = {}, const QList<QUrl> &select = {});
    void go(const Place &p, bool remember = true);
    void show(const Place &p);
    void remember();
    void step(int by);
    void up();
    void refresh();
    void search(const QString &text);
    void loaded();
    void typed(const QString &text);
    Kind kind() const;
    QList<QUrl> roots(const Place &p) const;
    QUrl folder() const; ///< where new files go
    bool canWrite() const; ///< not on a CD, for example

    QList<const Entry *> selection() const;
    KFileItemList items() const;
    QList<QUrl> urls() const;
    void select(const QList<QUrl> &urls, bool rename = false);

    View usual() const;
    QString viewKey() const;
    void readView();
    void saveView();
    void applyView();
    void setMode(FileView::Mode m, int px);
    void zoom(int steps);
    void sortBy(int column);
    void groupBy(int column);
    void fillViewMenu(QMenu *m);
    void fillSortMenu(QMenu *m);
    void fillGroupMenu(QMenu *m);
    void fillNewMenu(QMenu *m);
    void fillSendMenu(QMenu *m);
    void programMenu(QMenu *m); ///< the programs that open the selected files
    void fillShareMenu(QMenu *m);
    void fillLibraryMenu(QMenu *m);
    void fillArrangeMenu(QMenu *m);
    void fillCrumbMenu(const QVariant &data, QMenu *m);
    void headerMenu(const QPoint &p);
    void itemMenu(const QPoint &p);
    void backgroundMenu(const QPoint &p);
    void newLibrary();
    void print();
    void backMenu(const QPoint &p);
    void newItem(const std::function<void(const QUrl &, std::function<void(const QUrl &)>)> &make);

    void updateAll();     ///< after the selection or the folder changed
    void updateCommands();
    void updateDetails();
    void updateHeader();
    void updateTitle();
    void applyOptions(bool everything = false);
    void copyTo(bool move);

    const bool m_choosing;
    Lin09::OrbButton *m_back, *m_forward;
    QToolButton *m_pages;
    Lin09::AddressBar *m_address;
    Lin09::SearchBox *m_search;
    QMenuBar *m_menus;
    Lin09::CommandBar *m_commands;
    QSplitter *m_split;
    NavPane *m_nav;
    LibraryHeader *m_library;
    AgainBar *m_again;
    PreviewPane *m_preview;
    Lin09::DetailsPane *m_details;
    Model *m_model;
    SortModel *m_sort;
    FileView *m_view;
    KFileItemActions *m_actions;

    QList<Place> m_history;
    int m_at = -1;
    Place m_place;
    View m_look;
    QList<QUrl> m_wanted; ///< to be selected when they appear
    bool m_wantRename = false, m_altAlone = false, m_applying = false;
    QString m_commandKey;
    QTimer m_searchLater, m_updateLater, m_progress;
    qreal m_part = 0;
    int m_loadTicks = 0;
    QString m_drive; ///< the drive or phone that this window shows, if it can be pulled out
    void driveGone();
    QAction *a_open, *a_newWindow, *a_cut, *a_copy, *a_paste, *a_pasteLink, *a_undo, *a_redo, *a_all, *a_invert, *a_delete, *a_forever, *a_rename, *a_properties, *a_close, *a_newFolder, *a_refresh, *a_up, *a_link, *a_menuBar, *a_detailsPane, *a_previewPane, *a_navPane, *a_libraryPane, *a_options, *a_copyTo, *a_moveTo, *a_folderProperties;
    KAbstractFileItemActionPlugin *m_share = nullptr;
};
