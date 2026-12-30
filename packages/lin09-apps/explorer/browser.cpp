// SPDX-License-Identifier: GPL-2.0-or-later
#include "browser.h"
#include "autoplay.h"
#include "jobs.h"
#include "options.h"
#include "properties.h"
#include "rundialog.h"
#include "windowsfile.h"
#include <KAbstractFileItemActionPlugin>
#include <KApplicationTrader>
#include <KDesktopFile>
#include <KFileItemActions>
#include <KFileItemListProperties>
#include <KIO/ApplicationLauncherJob>
#include <KIO/FileUndoManager>
#include <KIO/JobUiDelegateFactory>
#include <KIO/ListJob>
#include <KIO/OpenUrlJob>
#include <KPluginFactory>
#include <KPluginMetaData>
#include <KService>
#include <KShell>
#include <QActionGroup>
#include <QBuffer>
#include <QClipboard>
#include <QDesktopServices>
#include <QFileDialog>
#include <QGuiApplication>
#include <QHostInfo>
#include <QMimeDatabase>
#include <QMouseEvent>
#include <QScrollBar>
#include <QStandardPaths>
#include <QVBoxLayout>
#include <sys/sysinfo.h>

using namespace Lin09;

static bool option(const char *key, bool usual = false) { return App::config().readEntry(key, usual); }
static QString plain(QString t) { return t.replace('&', "&&"); }

void Browser::startSearch()
{
    m_search->setFocus();
    m_search->selectAll();
}

Browser *Browser::open(const QUrl &url, const QList<QUrl> &select, const QString &library)
{
    if (App::self()->property("filewindows").toBool()) { // this process only has the windows "Open" and "Save As"
        run("lin09-explorer", select.isEmpty() ? QStringList{url.toString()} : QStringList{"--select", select[0].toString()});
        return nullptr;
    }
    auto *b = new Browser;
    b->go(url.isValid() ? url : Places::librariesUrl(), library, select);
    b->QWidget::show();
    b->activateWindow();
    return b;
}

Browser::Browser(QWidget *parent, bool choosing) : Window(parent), m_choosing(choosing)
{
    setAttribute(Qt::WA_DeleteOnClose);
    build();
    makeActions();
    m_searchLater.setSingleShot(true);
    m_searchLater.setInterval(280);
    connect(&m_searchLater, &QTimer::timeout, this, [this] { search(m_search->text()); });
    m_updateLater.setSingleShot(true);
    m_updateLater.setInterval(25);
    connect(&m_updateLater, &QTimer::timeout, this, &Browser::updateAll);
    // the green light in the address bar gets slower the longer something takes, and is not shown for quick folders
    m_progress.setInterval(40);
    connect(&m_progress, &QTimer::timeout, this, [this] {
        if (m_model->isLoading()) {
            if (++m_loadTicks > 10)
                m_address->setProgress(m_part += (.96 - m_part) * .012);
            return;
        }
        if (m_part <= 0 || m_part >= 1) {
            m_progress.stop();
            m_address->setProgress(-1);
            m_part = 0;
        } else
            m_address->setProgress(m_part = qMin(1.0, m_part + .12));
    });
    if (!m_choosing) {
        setFrame(false, false);
        setStartSize({980, 640});
    }
    m_view->setFocus();
    auto *undo = KIO::FileUndoManager::self();
    static const bool once = [undo] { return undo->setUiInterface(new UndoAsker), true; }();
    Q_UNUSED(once)
    const auto undos = [this, undo] {
        a_undo->setEnabled(undo->isUndoAvailable());
        a_redo->setEnabled(undo->isRedoAvailable());
        a_undo->setText(undo->isUndoAvailable() ? undo->undoText() : QStringLiteral("Undo"));
        a_redo->setText(undo->isRedoAvailable() ? undo->redoText() : QStringLiteral("Redo"));
    };
    connect(undo, &KIO::FileUndoManager::undoAvailable, this, undos);
    connect(undo, &KIO::FileUndoManager::redoAvailable, this, undos);
    connect(undo, &KIO::FileUndoManager::undoTextChanged, this, undos);
    connect(undo, &KIO::FileUndoManager::redoTextChanged, this, undos);
    undos();
    connect(QGuiApplication::clipboard(), &QClipboard::dataChanged, this, [this] {
        m_model->markCut(Files::cutUrls());
        m_updateLater.start();
    });
    applyOptions();
}

// ---------------------------------------------------------------- the parts of the window

void Browser::build()
{
    auto *all = new QWidget;
    auto *v = new QVBoxLayout(all);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);

    auto *glass = new GlassBar;
    auto *h = new QHBoxLayout(glass);
    h->setContentsMargins(4, 2, 6, 6);
    h->setSpacing(0);
    m_back = new OrbButton(true);
    m_forward = new OrbButton(false);
    m_back->setToolTip("Back");
    m_forward->setToolTip("Forward");
    m_pages = new QToolButton;
    m_pages->setObjectName("glass");
    m_pages->setAutoRaise(true);
    m_pages->setFocusPolicy(Qt::NoFocus);
    m_pages->setArrowType(Qt::DownArrow);
    m_pages->setFixedSize(16, 24);
    m_pages->setToolTip("Recent pages");
    m_address = new AddressBar;
    m_search = new SearchBox("Search");
    m_search->setMinimumWidth(120);
    m_search->setMaximumWidth(260);
    m_search->setFixedHeight(m_address->sizeHint().height());
    h->addWidget(m_back);
    h->addSpacing(1);
    h->addWidget(m_forward);
    h->addWidget(m_pages);
    h->addSpacing(4);
    h->addWidget(m_address, 5);
    h->addSpacing(8);
    h->addWidget(m_search, 2);
    v->addWidget(glass);

    m_menus = new QMenuBar;
    m_menus->setNativeMenuBar(false);
    v->addWidget(m_menus);
    m_commands = new CommandBar;
    v->addWidget(m_commands);

    m_split = new QSplitter;
    m_split->setHandleWidth(1);
    m_split->setChildrenCollapsible(false);
    m_nav = new NavPane;
    m_nav->setMinimumWidth(90);
    auto *middle = new QWidget;
    auto *mv = new QVBoxLayout(middle);
    mv->setContentsMargins(0, 0, 0, 0);
    mv->setSpacing(0);
    m_library = new LibraryHeader;
    m_model = new Model(this);
    m_sort = new SortModel(this);
    m_sort->setSourceModel(m_model);
    m_view = new FileView(m_sort);
    m_again = new AgainBar;
    mv->addWidget(m_library);
    mv->addWidget(m_view, 1);
    mv->addWidget(m_again);
    middle->setMinimumWidth(160);
    m_preview = new PreviewPane;
    m_preview->setMinimumWidth(140);
    m_split->addWidget(m_nav);
    m_split->addWidget(middle);
    m_split->addWidget(m_preview);
    m_split->setStretchFactor(0, 0);
    m_split->setStretchFactor(1, 1);
    m_split->setStretchFactor(2, 0);
    m_split->setSizes(App::config(m_choosing ? "File Window" : "Window").readEntry("Panes", m_choosing ? QList<int>{178, 540, 200} : QList<int>{188, 560, 250}));
    v->addWidget(m_split, 1);
    m_details = new DetailsPane;
    v->addWidget(m_details);
    setCentralWidget(all);
    setGlassBar(glass);
    m_actions = new KFileItemActions(this);
    m_actions->setParentWidget(this);

    connect(m_back, &QAbstractButton::clicked, this, [this] { step(-1); });
    connect(m_forward, &QAbstractButton::clicked, this, [this] { step(1); });
    connect(m_pages, &QAbstractButton::clicked, this, [this] { backMenu(m_pages->mapToGlobal(QPoint(-60, m_pages->height()))); });
    for (QWidget *b : {static_cast<QWidget *>(m_back), static_cast<QWidget *>(m_forward)}) {
        b->setContextMenuPolicy(Qt::CustomContextMenu);
        b->setFocusPolicy(Qt::NoFocus);
        connect(b, &QWidget::customContextMenuRequested, this, [this] { backMenu(m_back->mapToGlobal(QPoint(0, m_back->height()))); });
    }
    connect(m_address, &AddressBar::go, this, [this](const QVariant &d) {
        const QUrl u = d.toUrl();
        // from a folder below a library back to the library keeps the way
        go(u, u.isLocalFile() ? m_place.library : QString());
    });
    connect(m_address, &AddressBar::typed, this, &Browser::typed);
    connect(m_address, &AddressBar::refresh, this, &Browser::refresh);
    m_address->fillMenu = [this](const QVariant &d, QMenu *m) { fillCrumbMenu(d, m); };
    connect(m_search, &QLineEdit::textChanged, this, [this] { m_searchLater.start(); });
    connect(m_search, &QLineEdit::returnPressed, this, [this] {
        m_searchLater.stop();
        search(m_search->text());
        m_view->setFocus();
    });
    connect(Drives::self(), &Drives::changed, this, &Browser::driveGone);
    connect(m_nav, &NavPane::go, this, [this](const QUrl &u, const QString &lib, bool window) { window ? void(open(u, {}, lib)) : go(u, lib); });
    connect(m_nav, &NavPane::wantDrive, this, [this](const Drive &d, bool window) { Drives::self()->open(d, this, [this, window](const QUrl &u) { window ? void(open(u)) : go(u); }); });
    connect(m_nav, &NavPane::wantProperties, this, [this](const QUrl &u) {
        const auto d = Drives::self()->of(u);
        if (d.mounted && Places::same(d.url, u))
            driveProperties(d, this);
        else
            properties({KFileItem(u)}, this);
    });
    connect(m_nav, &NavPane::wantLibrary, this, [this](const QString &id) { editLibrary(id, this, [this] { refresh(); }); });
    connect(m_library, &LibraryHeader::locations, this, [this] { editLibrary(m_place.url.path().mid(1), this, [this] { refresh(); }); });
    m_library->fillMenu = [this](QMenu *m) { fillArrangeMenu(m); };
    connect(m_again, &AgainBar::again, this, [this](int what) {
        if (what == 2) {
            QDesktopServices::openUrl(QUrl("https://duckduckgo.com/?q=" + QString::fromUtf8(QUrl::toPercentEncoding(m_place.search))));
            return;
        }
        m_place.again = what == 0 ? (m_place.again & 1) | 4 : what == 1 ? (m_place.again & 1) | 2 : m_place.again | 1;
        const auto t = m_place.search;
        m_place.search.clear(); // so that it counts as new
        search(t);
    });

    connect(m_model, &Model::loaded, this, &Browser::loaded);
    connect(m_model, &Model::rowsInserted, this, [this] {
        if (!m_wanted.isEmpty())
            QTimer::singleShot(0, this, [this] { select(m_wanted, m_wantRename); });
        m_updateLater.start();
    });
    connect(m_model, &Model::settled, this, [this] {
        if (!m_wanted.isEmpty())
            select(m_wanted, m_wantRename);
    });
    connect(m_model, &Model::rowsRemoved, &m_updateLater, qOverload<>(&QTimer::start));
    connect(m_model, &Model::dataChanged, this, [this](const QModelIndex &a, const QModelIndex &b) {
        for (int r : m_view->selectedRows()) {
            const int s = m_sort->mapToSource(m_sort->index(r, 0)).row();
            if (s >= a.row() && s <= b.row())
                return m_updateLater.start();
        }
    });
    connect(m_model, &Model::libraryNamed, this, [this](const QString &id, const QString &name) {
        QTimer::singleShot(0, this, [=, this] { // after the field for the name has closed
            renameLibrary(id, name, this, [=, this] {
                m_nav->rebuild();
                refresh();
                select({Places::libraryUrl(name)});
            });
        });
    });
    connect(m_model, &Model::redirected, this, [this](const QUrl &u) {
        Drives::self()->found(m_place.url, u);
        m_place.url = Places::clean(u);
        if (m_at >= 0)
            m_history[m_at].url = m_place.url;
        updateHeader();
    });
    connect(m_model, &Model::failed, this, [this](const QString &text) {
        m_view->setEmptyText({});
        error(this, "Explorer", Places::name(m_place.url) + " is not available", text);
        if (m_at > 0 && m_place.search.isEmpty() && !m_sort->rowCount()) { // back to where it worked
            step(-1);
            m_history.resize(m_at + 1);
            updateHeader();
        }
        driveGone();
    });
    connect(m_view->selectionModel(), &QItemSelectionModel::selectionChanged, &m_updateLater, qOverload<>(&QTimer::start));
    connect(m_view, &FileView::open, this, [this](const QModelIndex &i, Qt::KeyboardModifiers mods, bool window) {
        if (mods & Qt::AltModifier)
            return a_properties->trigger();
        const auto rows = m_view->selectedRows();
        if (!window && rows.size() > 1 && rows.contains(i.row()))
            return openSelected();
        openRow(i.row(), window || mods & Qt::ControlModifier);
    });
    connect(m_view, &FileView::menuWanted, this, [this](const QPoint &p, bool on) { on ? itemMenu(p) : backgroundMenu(p); });
    connect(m_view, &FileView::headerMenuWanted, this, &Browser::headerMenu);
    connect(m_view, &FileView::zoomed, this, &Browser::zoom);
    connect(m_view, &FileView::sortWanted, this, &Browser::sortBy);
    connect(m_view, &FileView::urlsDropped, this, [this](const QUrl &to, QDropEvent *e) {
        const QUrl t = to.isValid() ? to : folder();
        if (t.isValid())
            Files::drop(e, t, this, [this](const QList<QUrl> &made) { select(made); });
    });
    const auto keep = [this] {
        if (!m_applying)
            saveView();
    };
    connect(m_view->header(), &QHeaderView::sectionResized, this, keep);
    connect(m_view->header(), &QHeaderView::sectionMoved, this, keep);
    m_search->installEventFilter(this);
    m_menus->installEventFilter(this);
    qApp->installEventFilter(this);
}

void Browser::makeActions()
{
    const auto add = [this](const QString &text, const QList<QKeySequence> &keys, auto f, const QString &ic = {}) {
        auto *a = new QAction(text, this);
        a->setShortcuts(keys);
        a->setShortcutContext(Qt::WindowShortcut);
        a->setShortcutVisibleInContextMenu(false);
        a->setIconVisibleInMenu(false);
        if (!ic.isEmpty())
            a->setIcon(icon(ic));
        connect(a, &QAction::triggered, this, f);
        addAction(a);
        return a;
    };
    using K = QKeySequence;
    a_open = add("Open", {}, [this] { openSelected(); });
    a_newWindow = add("Open new window", {K("Ctrl+N")}, [this] { open(m_place.url, {}, m_place.library); });
    a_cut = add("Cut", {K::Cut}, [this] { Files::toClipboard(urls(), true); }, "edit-cut");
    a_copy = add("Copy", {K::Copy}, [this] { Files::toClipboard(urls(), false); }, "edit-copy");
    a_paste = add("Paste", {K::Paste}, [this] {
        const auto e = selection();
        const QUrl to = e.size() == 1 && e[0]->isFile() && e[0]->item.isDir() && sender() == nullptr ? e[0]->url : folder();
        Files::paste(to, this, false, [this](const QList<QUrl> &l) { select(l); });
    }, "edit-paste");
    a_pasteLink = add("Paste shortcut", {}, [this] { Files::paste(folder(), this, true, [this](const QList<QUrl> &l) { select(l); }); });
    a_undo = add("Undo", {K("Ctrl+Z")}, [this] {
        KIO::FileUndoManager::self()->uiInterface()->setParentWidget(this);
        KIO::FileUndoManager::self()->undo();
    }, "edit-undo");
    a_redo = add("Redo", {K("Ctrl+Y"), K("Ctrl+Shift+Z")}, [this] {
        KIO::FileUndoManager::self()->uiInterface()->setParentWidget(this);
        KIO::FileUndoManager::self()->redo();
    }, "edit-redo");
    a_all = add("Select all", {K::SelectAll}, [this] { m_view->selectAll(); });
    a_invert = add("Invert selection", {}, [this] { m_view->selectionModel()->select(QItemSelection(m_sort->index(0, 0), m_sort->index(m_sort->rowCount() - 1, Columns - 1)), QItemSelectionModel::Toggle); });
    a_delete = add("Delete", {K(Qt::Key_Delete), K("Ctrl+D")}, [this] {
        if (kind() != Libraries)
            return Files::remove(urls(), kind() == Trash, this);
        if (const auto s = selection(); !s.isEmpty())
            deleteLibrary(s[0]->url.path().mid(1), this, [this] {
                m_nav->rebuild();
                refresh();
            });
    }, "edit-delete");
    a_forever = add("Delete permanently", {K("Shift+Del")}, [this] { Files::remove(urls(), true, this); });
    a_rename = add("Rename", {K(Qt::Key_F2)}, [this] {
        const auto rows = m_view->selectedRows();
        if (!rows.isEmpty() && (kind() == Libraries || m_sort->at(rows[0]).isFile()))
            m_view->rename(rows[0]);
    });
    a_properties = add("Properties", {K("Alt+Return"), K("Alt+Enter")}, [this] {
        const auto e = selection();
        if (e.isEmpty())
            return a_folderProperties->trigger();
        if (e[0]->place) {
            if (kind() == Libraries)
                editLibrary(e[0]->url.path().mid(1), this, [this] { refresh(); });
            else if (e[0]->drive.mounted)
                e[0]->drive.kind == Drive::Network ? properties({KFileItem(e[0]->drive.url)}, this) : driveProperties(e[0]->drive, this);
            return;
        }
        properties(items(), this);
    }, "document-properties");
    a_folderProperties = add("Properties", {}, [this] {
        const auto k = kind();
        if (k == Computer)
            run("lin09-controlpanel", {"system"});
        else if (k == Library)
            editLibrary(m_place.url.path().mid(1), this, [this] { refresh(); });
        else if (k == Trash)
            run("lin09-controlpanel", {"recyclebin"});
        else if (const auto d = Drives::self()->of(m_place.url); Places::same(d.url, m_place.url))
            driveProperties(d, this);
        else if (folder().isValid())
            properties({KFileItem(folder())}, this);
    });
    a_close = add("Close", {K("Ctrl+W"), K("Alt+F4")}, [this] { close(); });
    a_newFolder = add("New folder", {K("Ctrl+Shift+N")}, [this] { newItem([this](const QUrl &in, auto then) { Files::newFolder(in, this, then); }); });
    a_refresh = add("Refresh", {K(Qt::Key_F5), K("Ctrl+R")}, [this] { refresh(); });
    a_up = add("Up one level", {K("Alt+Up")}, [this] { up(); });
    a_link = add("Create shortcut", {}, [this] { Files::transfer(Files::What::Link, urls(), folder(), this, [this](const QList<QUrl> &l) { select(l); }); });
    a_copyTo = add("Copy to folder...", {}, [this] { copyTo(false); });
    a_moveTo = add("Move to folder...", {}, [this] { copyTo(true); });
    a_options = add("Folder and search options", {}, [this] {
        folderOptions(this, [this](bool reset, bool here) {
            auto config = App::config().config();
            if (reset) {
                for (const auto &g : config->groupList())
                    if (g.startsWith("View "))
                        config->deleteGroup(g);
                auto a = App::config("All Folders");
                a.deleteGroup();
                if (here) {
                    a.writeEntry("Mode", int(m_look.mode));
                    a.writeEntry("Size", m_look.px);
                }
                config->syncNow();
            }
            for (auto *w : QApplication::topLevelWidgets())
                if (auto *b = qobject_cast<Browser *>(w))
                    b->applyOptions(true);
        });
    });
    const auto pane = [&](const QString &text, const char *key, bool usual, const QList<QKeySequence> &keys = {}) {
        auto *a = new QAction(text, this);
        a->setCheckable(true);
        const auto group = m_choosing ? "File Window" : "General";
        a->setChecked(App::config(group).readEntry(key, usual));
        a->setShortcuts(keys);
        addAction(a);
        connect(a, &QAction::toggled, this, [this, key, group](bool on) {
            auto g = App::config(group);
            g.writeEntry(key, on);
            g.config()->syncNow();
            updateHeader();
            m_updateLater.start();
            if (key == QLatin1String("MenuBar"))
                m_menus->setVisible(on);
        });
        return a;
    };
    a_menuBar = pane("Menu bar", "MenuBar", false);
    a_detailsPane = pane("Details pane", "DetailsPane", !m_choosing);
    a_previewPane = pane("Preview pane", "PreviewPane", false, {K("Alt+P")});
    a_navPane = pane("Navigation pane", "NavigationPane", true);
    a_libraryPane = pane("Library pane", "LibraryPane", true);

    const auto key = [this](const QList<QKeySequence> &k, auto f) {
        auto *a = new QAction(this);
        a->setShortcuts(k);
        connect(a, &QAction::triggered, this, f);
        addAction(a);
    };
    key({K("Alt+Left"), K(Qt::Key_Back)}, [this] { step(-1); });
    key({K("Alt+Right"), K(Qt::Key_Forward)}, [this] { step(1); });
    key({K("Alt+Home"), K(Qt::Key_HomePage)}, [this] { go(Places::librariesUrl()); });
    key({K(Qt::Key_F3), K("Ctrl+F"), K("Ctrl+E")}, [this] { startSearch(); });
    key({K(Qt::Key_F4), K("Alt+D"), K("Ctrl+L")}, [this] { m_address->edit(); });
    key({K(Qt::Key_F6)}, [this] { m_nav->isVisible() && !m_nav->hasFocus() ? m_nav->setFocus() : m_view->setFocus(); });
    key({K(Qt::Key_F10)}, [this] {
        m_menus->show();
        m_menus->setFocus();
        m_menus->setActiveAction(m_menus->actions().value(0));
    });
    key({K(Qt::Key_F11)}, [this] { toggleFullScreen(); });
    static const QPair<FileView::Mode, int> modes[] = {{FileView::Icons, 256}, {FileView::Icons, 96}, {FileView::Icons, 48}, {FileView::Small, 0}, {FileView::List, 0}, {FileView::Details, 0}, {FileView::Tiles, 0}, {FileView::Content, 0}};
    for (int n = 0; n < 8; ++n)
        key({K(QStringLiteral("Ctrl+Shift+%1").arg(n + 1))}, [this, n] { setMode(modes[n].first, modes[n].second); });

    // the menus that Alt brings
    const auto menu = [this](const QString &t, auto fill) {
        auto *m = m_menus->addMenu(t);
        connect(m, &QMenu::aboutToShow, this, [m, fill] {
            m->clear();
            fill(m);
        });
        return m;
    };
    menu("&File", [this](QMenu *m) {
        const bool any = !selection().isEmpty();
        a_open->setEnabled(any);
        m->addAction(a_open);
        m->addAction(a_newWindow);
        m->addSeparator();
        auto *n = m->addMenu("New");
        fillNewMenu(n);
        n->setEnabled(canWrite());
        m->addSeparator();
        m->addAction(a_link);
        m->addAction(a_delete);
        m->addAction(a_rename);
        m->addAction(a_properties);
        m->addSeparator();
        m->addAction(a_close);
    });
    menu("&Edit", [this](QMenu *m) {
        for (auto *a : {a_undo, a_redo})
            m->addAction(a);
        m->addSeparator();
        for (auto *a : {a_cut, a_copy, a_paste, a_pasteLink})
            m->addAction(a);
        m->addSeparator();
        for (auto *a : {a_copyTo, a_moveTo})
            m->addAction(a);
        m->addSeparator();
        for (auto *a : {a_all, a_invert})
            m->addAction(a);
    });
    menu("&View", [this](QMenu *m) {
        fillViewMenu(m);
        m->addSeparator();
        fillSortMenu(m->addMenu("Sort by"));
        fillGroupMenu(m->addMenu("Group by"));
        m->addAction("Choose details...", this, [this] {
            if (chooseColumns(m_look.columns, this)) {
                m_look.widths.clear();
                applyView();
                saveView();
            }
        });
        auto *g = m->addMenu("Go to");
        g->addAction("Back", this, [this] { step(-1); })->setEnabled(m_at > 0);
        g->addAction("Forward", this, [this] { step(1); })->setEnabled(m_at < m_history.size() - 1);
        g->addAction(a_up);
        g->addAction("Home", this, [this] { go(Places::librariesUrl()); });
        m->addAction(a_refresh);
    });
    menu("&Tools", [this](QMenu *m) {
        m->addAction("Map network drive...", this, [this] { Files::mapDrive(this); });
        m->addAction("Open Command Prompt here", this, [this] { run("lin09-commandprompt", {"--workdir", folder().isLocalFile() ? folder().toLocalFile() : QDir::homePath()}); });
        m->addSeparator();
        m->addAction("Folder options...", a_options, &QAction::trigger);
    });
    menu("&Help", [this](QMenu *m) {
        m->addAction("View Help", this, [] { help("files"); });
        m->addSeparator();
        m->addAction("About Explorer", this, [this] { about(this); });
    });
}

// ---------------------------------------------------------------- places

Browser::Kind Browser::kind() const
{
    if (!m_place.search.isEmpty() || m_place.url.scheme() == "filenamesearch")
        return Search;
    const auto s = m_place.url.scheme();
    if (s == "computer")
        return Computer;
    if (s == "libraries")
        return m_place.url.path().size() > 1 ? Library : Libraries;
    if (s == "trash")
        return Trash;
    if (s == "games")
        return Games;
    if (s == "recentlyused")
        return Recent;
    if (s == "remote" || (s == "smb" && m_place.url.path().size() <= 1))
        return Network;
    if (!Places::archiveFile(m_place.url).isEmpty())
        return Archive;
    return Folder;
}

QUrl Browser::folder() const
{
    const auto k = kind();
    if (k == Library)
        return Places::library(m_place.url.path().mid(1)).folders.value(0);
    if (k == Folder || k == Trash)
        return m_place.url;
    return {};
}

bool Browser::canWrite() const { return folder().isValid() && kind() != Trash && Places::writable(folder()); }

QList<QUrl> Browser::roots(const Place &p) const
{
    const auto s = p.url.scheme();
    if (p.again & 2 || s == "computer") {
        QList<QUrl> l;
        for (const auto &d : Drives::self()->list())
            if (d.mounted && d.url.isLocalFile())
                l << d.url;
        return l;
    }
    if (p.again & 4 || (s == "libraries" && p.url.path().size() <= 1)) {
        QList<QUrl> l;
        for (const auto &lib : Places::libraries())
            for (const auto &f : lib.folders)
                if (!l.contains(f))
                    l << f;
        return l;
    }
    if (s == "libraries")
        return Places::library(p.url.path().mid(1)).folders;
    return {p.url};
}

void Browser::go(const QUrl &raw, const QString &library, const QList<QUrl> &selected)
{
    QUrl u = Places::clean(raw);
    if (!u.isValid())
        return;
    if (u.scheme() == "programs") {
        run("lin09-controlpanel");
        return;
    }
    Place p;
    p.url = u;
    p.library = u.scheme() == "libraries" ? QString() : library;
    m_wanted = selected;
    m_wantRename = false;
    if (m_at >= 0 && !m_choosing && option("OwnWindow") && !Places::same(u, m_place.url) && !raw.isEmpty() && isVisible()) {
        open(u, selected, library);
        m_wanted.clear();
        return;
    }
    if (m_at >= 0 && Places::same(u, m_place.url) && m_place.search.isEmpty()) {
        m_place.library = p.library;
        select(selected);
        refresh();
        return;
    }
    go(p);
}

void Browser::remember()
{
    if (m_at < 0)
        return;
    m_place.scroll = m_view->verticalScrollBar()->value();
    const auto rows = m_view->selectedRows();
    m_place.current = rows.isEmpty() ? QUrl() : m_sort->at(rows[0]).url;
    m_history[m_at] = m_place;
}

void Browser::go(const Place &p, bool newOne)
{
    remember();
    if (m_at >= 0)
        playSound("navigation-start");
    if (newOne) {
        m_history.resize(m_at + 1);
        m_history << p;
        while (m_history.size() > 60)
            m_history.removeFirst();
        m_at = m_history.size() - 1;
    }
    show(p);
}

void Browser::step(int by)
{
    if (m_at + by < 0 || m_at + by >= m_history.size())
        return;
    remember();
    playSound("navigation-start");
    m_at += by;
    const QUrl from = m_place.url;
    auto p = m_history[m_at];
    if (!p.current.isValid() && by < 0)
        p.current = from;
    show(p);
}

void Browser::up()
{
    const auto c = Places::crumbs(m_place.url, m_place.library);
    if (!m_place.search.isEmpty())
        return go(m_place.url, m_place.library);
    const QUrl from = m_place.url;
    if (c.size() > 1) {
        const QUrl to = c[c.size() - 2].data.toUrl();
        go(to, to.isLocalFile() ? m_place.library : QString(), {from});
    } else if (from.scheme() != "computer" && from.scheme() != "libraries")
        go(Places::computer());
}

/// Shows a place without touching the history
/// The drive of a place, if it is one that can be pulled out
static QString looseDrive(const QUrl &u)
{
    const auto file = u.isLocalFile() ? u.toLocalFile() : Places::archiveFile(u);
    if (!file.isEmpty()) {
        const auto d = Drives::self()->forPath(file);
        return d.kind == Drive::Removable || d.kind == Drive::Optical ? d.id : QString();
    }
    for (const auto &d : Drives::self()->list())
        if (d.kind == Drive::Device && (Places::same(d.url, u) || d.url.isParentOf(u)))
            return d.id;
    return {};
}

void Browser::show(const Place &p)
{
    m_place = p;
    m_drive = looseDrive(p.url);
    m_searchLater.stop();
    m_search->blockSignals(true);
    m_search->setText(p.search);
    m_search->blockSignals(false);
    m_preview->show(nullptr, 0);
    m_view->clearSelection();
    if (p.current.isValid() && m_wanted.isEmpty())
        m_wanted = {p.current};
    m_sort->setFilter({});
    m_model->setHidden(option("ShowHidden"));
    m_view->setMarked(p.search);
    readView();
    applyView();
    m_view->setEmptyText({});
    m_part = 0;
    m_loadTicks = 0;
    m_address->setProgress(-1);
    const auto k = kind();
    static const QStringList filtered{"trash", "remote", "games", "recentlyused", "smb", "ftp", "sftp"};
    if (k == Search && !filtered.contains(p.url.scheme())) {
        QList<QUrl> l;
        for (const auto &r : roots(p))
            l << Places::search(r, p.search, p.again & 1 || option("SearchContents"));
        m_model->openFolders(l);
        m_progress.start();
    } else {
        const auto s = p.url.scheme();
        if (s == "computer")
            m_model->openComputer();
        else if (s == "libraries" && p.url.path().size() <= 1)
            m_model->openLibraries();
        else if (s == "games")
            m_model->openGames();
        else {
            m_model->openFolders(roots(p));
            m_progress.start();
        }
        m_sort->setFilter(p.search);
    }
    m_model->markCut(Files::cutUrls());
    updateHeader();
    updateAll();
    placeChanged();
    m_nav->setPlace(p.url, p.library.isEmpty() && p.url.scheme() == "libraries" ? p.url.path().mid(1) : p.library);
    m_address->addHistory(Places::toText(p.url));
}

/// A window closes together with the drive that it shows
void Browser::driveGone()
{
    if (m_drive.isEmpty())
        return;
    for (const auto &d : Drives::self()->list())
        if (d.id == m_drive && (d.mounted || d.kind == Drive::Device))
            return;
    for (const auto *w : QApplication::topLevelWidgets())
        if (w->isVisible() && w->isModal() && w->parentWidget() && w->parentWidget()->window() == this)
            return; // it is asking something
    close();
}

void Browser::refresh()
{
    remember();
    m_wanted = urls();
    const auto s = m_place.url.scheme();
    if (kind() == Search || s == "computer" || s == "games" || (s == "libraries" && m_place.url.path().size() <= 1)) {
        show(m_place);
        return;
    }
    m_loadTicks = 0;
    m_part = 0;
    m_model->openFolders(roots(m_place), true);
    m_progress.start();
    updateHeader();
}

void Browser::loaded()
{
    const auto k = kind();
    m_view->setEmptyText(k == Search ? "No items match your search." : k == Computer ? "" : k == Library && !Places::library(m_place.url.path().mid(1)).folders.size() ? "This library is empty. Click \"Include a folder\" to begin." : "This folder is empty.");
    if (!m_wanted.isEmpty())
        select(m_wanted, m_wantRename);
    if (m_place.scroll > 0)
        QTimer::singleShot(0, this, [this, y = m_place.scroll] { m_view->verticalScrollBar()->setValue(y); });
    m_place.scroll = 0;
    m_wanted.clear();
    m_wantRename = false;
    m_updateLater.start();
}

void Browser::search(const QString &raw)
{
    const auto text = raw.trimmed();
    if (text == m_place.search)
        return;
    if (text.isEmpty()) {
        auto p = m_place;
        p.search.clear();
        p.again = 0;
        // the page before the search is the one before in the history
        if (m_at > 0 && Places::same(m_history[m_at - 1].url, p.url) && m_history[m_at - 1].search.isEmpty()) {
            m_history.resize(m_at--);
            show(m_history[m_at]);
        } else {
            m_history[m_at] = p;
            show(p);
        }
        m_search->setFocus();
        return;
    }
    auto p = m_place;
    p.search = text;
    p.scroll = 0;
    p.current = QUrl();
    const bool more = !m_place.search.isEmpty(); // another letter changes the page instead of making a new one
    const bool focus = m_search->hasFocus();
    const int at = m_search->cursorPosition();
    if (more || m_history[m_at].search.size()) {
        m_history[m_at] = p;
        show(p);
    } else
        go(p);
    if (focus) {
        m_search->blockSignals(true);
        m_search->setText(raw);
        m_search->setCursorPosition(at);
        m_search->blockSignals(false);
        m_search->setFocus();
    }
}

/// Opens it with its program, or starts it when it is a program itself
static void openFile(const QUrl &file, const QString &type, QWidget *window)
{
    const bool forWindows = WindowsFile::fits(type); // KIO takes them for programs, but they have one that opens them
    if (const auto s = KApplicationTrader::preferredService(type); s && forWindows)
        return Files::open({file}, s, window);
    else if (!s && !KIO::OpenUrlJob::isExecutableFile(file, type) && !QMimeDatabase().mimeTypeForName(type).inherits("application/x-executable"))
        return Files::openWith({file}, window);
    auto *job = new KIO::OpenUrlJob(file, type);
    job->setUiDelegate(KIO::createDefaultJobUiDelegate(KJobUiDelegate::AutoHandlingEnabled, window));
    job->setRunExecutables(true);
    job->start();
}

void Browser::typed(const QString &text)
{
    m_view->setFocus();
    const auto u = Places::fromText(text, folder());
    if (u.isValid()) {
        if (u.isLocalFile()) {
            const QFileInfo f(u.toLocalFile());
            if (!f.exists())
                return error(this, "Explorer", "Lin09 can't find '" + text + "'", "Check the spelling and try again.");
            if (!f.isDir())
                return openFile(u, QMimeDatabase().mimeTypeForFile(f).name(), this);
        }
        if (u.scheme().startsWith("http") || u.scheme() == "mailto") {
            QDesktopServices::openUrl(u);
            return;
        }
        return go(u);
    }
    if (const auto why = openTyped(text, folder().toLocalFile()); !why.isEmpty())
        error(this, "Explorer", why);
}

// ---------------------------------------------------------------- opening

QUrl Browser::inside(const KFileItem &item)
{
    static const QHash<QString, QString> schemes{{"application/zip", "zip"}, {"application/x-tar", "tar"}, {"application/x-compressed-tar", "tar"}, {"application/x-bzip-compressed-tar", "tar"}, {"application/x-bzip2-compressed-tar", "tar"}, {"application/x-lzma-compressed-tar", "tar"}, {"application/x-xz-compressed-tar", "tar"}, {"application/x-zstd-compressed-tar", "tar"}, {"application/x-7z-compressed", "sevenz"}, {"application/x-archive", "ar"}, {"application/vnd.debian.binary-package", "ar"}};
    if (!item.isLocalFile())
        return {};
    const auto s = schemes.value(item.determineMimeType().name());
    if (s.isEmpty())
        return {};
    QUrl u;
    u.setScheme(s);
    u.setPath(item.localPath());
    return u;
}

void Browser::openRow(int row, bool window)
{
    const Entry e = m_sort->at(row);
    const auto to = [this, window](const QUrl &u, const QString &lib = {}) { window ? void(open(u, {}, lib)) : go(u, lib); };
    if (e.place) {
        if (kind() == Games) {
            auto *job = new KIO::ApplicationLauncherJob(KService::serviceByDesktopPath(e.url.toLocalFile()));
            job->start();
        } else if (m_place.url.scheme() == "computer")
            Drives::self()->open(e.drive, this, [to](const QUrl &u) { to(u); });
        else
            to(e.url);
        return;
    }
    if (m_place.url.scheme() == "trash" && !e.item.isDir()) {
        properties({e.item}, this);
        return;
    }
    if (e.item.isDir()) {
        QUrl u = e.item.targetUrl();
        if (u.scheme() == "file" && e.url.scheme() == "trash")
            u = e.url;
        to(u, kind() == Search ? QString() : kind() == Library ? m_place.url.path().mid(1) : m_place.library);
        return;
    }
    if (e.item.isDesktopFile() && e.item.isLocalFile()) {
        const KDesktopFile f(e.item.localPath());
        const QUrl u(f.readUrl());
        if (f.hasLinkType() && u.isValid() && (u.isLocalFile() ? QFileInfo(u.toLocalFile()).isDir() : KFileItem(u).isDir()))
            return to(u);
    }
    const QUrl archive = inside(e.item);
    if (!archive.isEmpty())
        return to(archive);
    if (const auto u = e.item.targetUrl(); !u.isLocalFile())
        if (const auto s = KApplicationTrader::preferredService(e.item.determineMimeType().name()))
            return Files::open({u}, s, this);
    openFile(e.item.targetUrl(), e.item.determineMimeType().name(), this);
}

void Browser::openSelected()
{
    const auto rows = m_view->selectedRows();
    if (rows.isEmpty())
        return;
    if (rows.size() == 1)
        return openRow(rows[0]);
    if (rows.size() > 15 && ask(this, "Explorer", QStringLiteral("Do you want to open %1 items at once?").arg(rows.size()), {}, {"Open", "Cancel"}, 1) != 0)
        return;
    QHash<QString, QList<QUrl>> files; // files of one kind go to one program together
    for (int r : rows) {
        const auto &e = m_sort->at(r);
        if (e.isFile() && !e.item.isDir())
            files[e.item.determineMimeType().name()] << e.item.targetUrl();
        else
            openRow(r, true);
    }
    for (auto i = files.cbegin(); i != files.cend(); ++i) {
        const auto s = KApplicationTrader::preferredService(i.key());
        if (!s) {
            openRow(m_sort->rowOf(i->value(0)));
            continue;
        }
        Files::open(*i, s, this);
    }
}

void Browser::programMenu(QMenu *m)
{
    m->clear();
    const auto l = items();
    if (l.isEmpty())
        return;
    for (const auto &s : KFileItemActions::associatedApplications({l[0].mimetype()}))
        m->addAction(icon(s->icon()), plain(s->name()), this, [this, s] { Files::open(urls(), s, this); });
    m->addSeparator();
    m->addAction("Choose default program...", this, [this] { Files::openWith(urls(), this); });
}

void Browser::properties(const KFileItemList &l, QWidget *window, const QString &page) { fileProperties(l, window, page); }

QList<const Entry *> Browser::selection() const
{
    QList<const Entry *> l;
    for (int r : m_view->selectedRows())
        l << &m_sort->at(r);
    return l;
}
KFileItemList Browser::items() const
{
    KFileItemList l;
    for (const auto *e : selection())
        if (e->isFile())
            l << (e->item.url() == e->url ? e->item : KFileItem(e->url, e->item.mimetype(), e->item.mode()));
    return l;
}
QList<QUrl> Browser::urls() const
{
    QList<QUrl> l;
    for (const auto *e : selection())
        l << e->url;
    return l;
}

void Browser::select(const QList<QUrl> &list, bool rename)
{
    if (list.isEmpty())
        return;
    QItemSelection s;
    int first = -1;
    for (const auto &u : list) {
        const int r = m_sort->rowOf(Places::clean(u));
        if (r < 0)
            continue;
        s.select(m_sort->index(r, 0), m_sort->index(r, Columns - 1));
        first = first < 0 ? r : first;
    }
    if (first < 0) { // not here yet
        m_wanted = list;
        m_wantRename = rename;
        return;
    }
    m_wanted.clear();
    if (s.size() < list.size() && !rename) { // files that were just copied get their real names one after the other
        m_wanted = list;
        QTimer::singleShot(3000, this, [this, list] {
            if (m_wanted == list)
                m_wanted.clear();
        });
    }
    m_view->selectionModel()->setCurrentIndex(m_sort->index(first, 0), QItemSelectionModel::NoUpdate);
    m_view->selectionModel()->select(s, QItemSelectionModel::ClearAndSelect);
    m_view->scrollTo(m_sort->index(first, 0));
    if (rename) {
        m_wantRename = false;
        activateWindow();
        m_view->setFocus();
        m_view->rename(first);
    }
}

void Browser::newItem(const std::function<void(const QUrl &, std::function<void(const QUrl &)>)> &make)
{
    const QUrl in = folder();
    if (in.isValid())
        make(in, [self = QPointer<Browser>(this)](const QUrl &u) {
            if (self)
                self->select({u}, true);
        });
}

void Browser::copyTo(bool move)
{
    const auto what = urls();
    const auto to = QFileDialog::getExistingDirectoryUrl(this, move ? "Move Items" : "Copy Items", folder());
    if (to.isValid())
        Files::transfer(move ? Files::What::Move : Files::What::Copy, what, to, this);
}

// ---------------------------------------------------------------- views

QString Browser::viewKey() const
{
    const auto name = QStringLiteral("View ") + (m_choosing ? "in File Window " : "");
    return name + (kind() == Search ? QStringLiteral("Search") : Places::toText(m_place.url));
}

Browser::View Browser::usual() const
{
    View v;
    v.columns = {Name, Modified, Type, Size};
    const auto all = App::config("All Folders");
    const auto k = kind();
    switch (k) {
    case Computer:
    case Libraries:
    case Network: v.mode = FileView::Tiles; return v;
    case Search: v.mode = FileView::Content; v.columns = {Name, Where, Modified, Type, Size}; return v;
    case Trash: v.columns = {Name, Origin, Deleted, Size, Type, Modified}; return v;
    case Games: v.mode = FileView::Icons, v.px = 96; return v;
    case Archive: v.columns = {Name, Type, Size, Modified}; return v;
    default: break;
    }
    // what the folder is for decides its look
    QString what;
    const auto lib = k == Library ? m_place.url.path().mid(1) : m_place.url.isLocalFile() ? Places::libraryOf(m_place.url) : QString();
    if (!lib.isEmpty())
        what = Places::library(lib).kind;
    if (const auto own = m_place.url.isLocalFile() ? Places::folderKind(m_place.url) : QString(); !own.isEmpty())
        what = own;
    if (all.hasKey("Mode")) {
        v.mode = FileView::Mode(all.readEntry("Mode", int(v.mode)));
        v.px = all.readEntry("Size", 0);
    } else if (what == "pictures" || what == "videos") {
        v.mode = FileView::Icons;
        v.px = 96;
    }
    if (what == "music")
        v.columns = {Name, Track, Title, Artist, Album};
    else if (what == "pictures")
        v.columns = {Name, Taken, Type, Size, Dimensions};
    else if (what == "videos")
        v.columns = {Name, Modified, Type, Size, Length};
    return v;
}

void Browser::readView()
{
    m_look = usual();
    const auto g = App::config(viewKey());
    if (!g.exists())
        return;
    m_look.mode = FileView::Mode(qBound(0, g.readEntry("Mode", int(m_look.mode)), 5));
    m_look.px = g.readEntry("Size", m_look.px);
    m_look.sort = qBound(0, g.readEntry("Sort", m_look.sort), Columns - 1);
    m_look.order = Qt::SortOrder(g.readEntry("Order", int(m_look.order)));
    m_look.group = g.readEntry("Group", m_look.group);
    m_look.groupOrder = Qt::SortOrder(g.readEntry("GroupOrder", int(m_look.groupOrder)));
    const auto c = g.readEntry("Columns", QList<int>());
    if (c.contains(Name)) {
        m_look.columns = c;
        m_look.widths = g.readEntry("Widths", QList<int>());
    }
}

void Browser::saveView()
{
    auto *h = m_view->header();
    m_look.columns.clear();
    m_look.widths.clear();
    for (int v = 0; v < h->count(); ++v)
        if (!h->isSectionHidden(h->logicalIndex(v))) {
            m_look.columns << h->logicalIndex(v);
            m_look.widths << h->sectionSize(h->logicalIndex(v));
        }
    auto g = App::config(viewKey());
    g.writeEntry("Mode", int(m_look.mode));
    g.writeEntry("Size", m_look.px);
    g.writeEntry("Sort", m_look.sort);
    g.writeEntry("Order", int(m_look.order));
    g.writeEntry("Group", m_look.group);
    g.writeEntry("GroupOrder", int(m_look.groupOrder));
    g.writeEntry("Columns", m_look.columns);
    g.writeEntry("Widths", m_look.widths);
}

static int usualWidth(int c)
{
    switch (c) {
    case Name: return 280;
    case Size: case Year: case Total: case Free: return 90;
    case Track: return 44;
    case Length: return 80;
    case Where: case Origin: return 220;
    case Title: case Artist: case Album: return 170;
    case Modified: case Created: case Accessed: case Deleted: case Taken: return 150;
    default: return 130;
    }
}

void Browser::applyView()
{
    m_applying = true;
    auto *h = m_view->header();
    for (int c = 0; c < Columns; ++c)
        h->setSectionHidden(c, !m_look.columns.contains(c));
    for (int n = 0; n < m_look.columns.size(); ++n) {
        const int c = m_look.columns[n];
        h->moveSection(h->visualIndex(c), n);
        h->resizeSection(c, m_look.widths.value(n) > 20 ? m_look.widths[n] : m_choosing && c == Name ? 220 : m_choosing && c == Size ? 70 : usualWidth(c));
    }
    h->setSortIndicator(m_look.sort, m_look.order);
    m_sort->setGroup(m_look.group, m_look.groupOrder);
    m_sort->sort(m_look.sort, m_look.order);
    m_view->setMode(m_look.mode, m_look.px);
    m_applying = false;
}

void Browser::setMode(FileView::Mode m, int px)
{
    m_look.mode = m;
    m_look.px = m == FileView::Icons ? px : 0;
    m_view->setMode(m, px);
    saveView();
    m_commandKey.clear();
    m_updateLater.start();
}

void Browser::zoom(int steps)
{
    // the same way as the slider: extra large down to content
    static const int sizes[] = {256, 192, 128, 96, 72, 48, 32};
    int at = 6;
    if (m_look.mode == FileView::Icons) {
        at = 0;
        while (at < 6 && sizes[at] > m_view->iconPx())
            ++at;
    } else
        at = m_look.mode == FileView::Small ? 7 : m_look.mode == FileView::List ? 8 : m_look.mode == FileView::Details ? 9 : m_look.mode == FileView::Tiles ? 10 : 11;
    at = qBound(0, at - (steps > 0 ? 1 : -1), 11);
    if (at < 7)
        setMode(FileView::Icons, sizes[at]);
    else
        setMode(FileView::Mode(at - 6), 0);
}

void Browser::sortBy(int c)
{
    m_look.order = m_look.sort == c && m_look.order == Qt::AscendingOrder ? Qt::DescendingOrder : Qt::AscendingOrder;
    if (m_look.sort != c && (c == Modified || c == Size || c == Created || c == Deleted || c == Taken))
        m_look.order = Qt::DescendingOrder;
    m_look.sort = c;
    m_view->header()->setSortIndicator(c, m_look.order);
    m_sort->sort(c, m_look.order);
    saveView();
}

void Browser::groupBy(int c)
{
    m_look.group = c;
    m_look.groupOrder = c == Modified || c == Created || c == Deleted || c == Taken || c == Accessed ? Qt::AscendingOrder : Qt::AscendingOrder;
    m_sort->setGroup(c, m_look.groupOrder);
    m_view->doItemsLayout();
    saveView();
    updateHeader();
}

void Browser::fillViewMenu(QMenu *m)
{
    static const struct {
        const char *name;
        FileView::Mode mode;
        int px;
    } all[] = {{"Extra large icons", FileView::Icons, 256}, {"Large icons", FileView::Icons, 96}, {"Medium icons", FileView::Icons, 48}, {"Small icons", FileView::Small, 0}, {"List", FileView::List, 0}, {"Details", FileView::Details, 0}, {"Tiles", FileView::Tiles, 0}, {"Content", FileView::Content, 0}};
    auto *g = new QActionGroup(m);
    for (const auto &v : all) {
        auto *a = m->addAction(v.name, this, [this, v] { setMode(v.mode, v.px); });
        a->setCheckable(true);
        const int now = m_view->iconPx();
        a->setChecked(m_look.mode == v.mode && (v.mode != FileView::Icons || (v.px == 256 ? now > 150 : v.px == 96 ? now <= 150 && now > 64 : now <= 64)));
        g->addAction(a);
    }
}

void Browser::fillSortMenu(QMenu *m)
{
    auto *g = new QActionGroup(m);
    for (int c : std::as_const(m_look.columns)) {
        auto *a = m->addAction(columnTitle(c), this, [this, c] {
            if (m_look.sort != c)
                sortBy(c);
        });
        a->setCheckable(true);
        a->setChecked(m_look.sort == c);
        g->addAction(a);
    }
    m->addSeparator();
    auto *g2 = new QActionGroup(m);
    for (auto o : {Qt::AscendingOrder, Qt::DescendingOrder}) {
        auto *a = m->addAction(o == Qt::AscendingOrder ? "Ascending" : "Descending", this, [this, o] {
            if (m_look.order != o)
                sortBy(m_look.sort);
        });
        a->setCheckable(true);
        a->setChecked(m_look.order == o);
        g2->addAction(a);
    }
    m->addSeparator();
    m->addAction("More...", this, [this] {
        if (chooseColumns(m_look.columns, this)) {
            m_look.widths.clear();
            applyView();
            saveView();
        }
    });
}

void Browser::fillGroupMenu(QMenu *m)
{
    auto *g = new QActionGroup(m);
    const auto add = [&](const QString &t, int c) {
        auto *a = m->addAction(t, this, [this, c] { groupBy(c); });
        a->setCheckable(true);
        a->setChecked(m_look.group == c);
        g->addAction(a);
    };
    for (int c : std::as_const(m_look.columns))
        add(columnTitle(c), c);
    add("(None)", -1);
    if (m_look.group < 0)
        return;
    m->addSeparator();
    auto *g2 = new QActionGroup(m);
    for (auto o : {Qt::AscendingOrder, Qt::DescendingOrder}) {
        auto *a = m->addAction(o == Qt::AscendingOrder ? "Ascending" : "Descending", this, [this, o] {
            m_look.groupOrder = o;
            m_sort->setGroup(m_look.group, o);
            saveView();
        });
        a->setCheckable(true);
        a->setChecked(m_look.groupOrder == o);
        g2->addAction(a);
    }
    m->addSeparator();
    m->addAction("Expand all groups", this, [this] { m_view->collapseAll(false); });
    m->addAction("Collapse all groups", this, [this] { m_view->collapseAll(true); });
}

void Browser::fillArrangeMenu(QMenu *m)
{
    const auto kindOf = Places::library(m_place.url.path().mid(1)).kind;
    QList<QPair<QString, int>> l{{"Folder", -1}};
    if (kindOf == "music")
        l << qMakePair("Album", int(Album)) << qMakePair("Artist", int(Artist)) << qMakePair("Genre", int(Genre));
    else if (kindOf == "pictures")
        l << qMakePair("Month", int(Modified)) << qMakePair("Date taken", int(Taken));
    else
        l << qMakePair("Date modified", int(Modified));
    l << qMakePair("Type", int(Type)) << qMakePair("Name", int(Name));
    auto *g = new QActionGroup(m);
    for (const auto &[t, c] : l) {
        auto *a = m->addAction(t, this, [this, c] { groupBy(c); });
        a->setCheckable(true);
        a->setChecked(m_look.group == c);
        g->addAction(a);
    }
    m->addSeparator();
    m->addAction("Clear changes", this, [this] {
        App::config(viewKey()).deleteGroup();
        readView();
        applyView();
        updateHeader();
    });
}

// ---------------------------------------------------------------- menus

void Browser::fillNewMenu(QMenu *m)
{
    m->addAction(icon("folder"), "Folder", a_newFolder, &QAction::trigger);
    m->addAction(icon("emblem-symbolic-link", "insert-link"), "Shortcut", this, [this] {
        const auto f = QFileDialog::getOpenFileUrl(this, "Create Shortcut: select the item", Places::home());
        if (f.isValid())
            Files::transfer(Files::What::Link, {f}, folder(), this, [this](const QList<QUrl> &l) { select(l); });
    });
    m->addSeparator();
    const auto file = [&](const QString &text, const QString &ic, const QString &name, const QByteArray &data) {
        m->addAction(icon(ic), text, this, [this, name, data] { newItem([this, name, data](const QUrl &in, auto then) { Files::newFile(in, name, data, this, then); }); });
    };
    file("Text Document", "text-plain", "New Text Document.txt", {});
    file("Rich Text Document", "application-rtf", "New Rich Text Document.rtf", "{\\rtf1}");
    m->addAction(icon("image-bmp"), "Bitmap Image", this, [this] {
        QImage i(640, 480, QImage::Format_RGB32);
        i.fill(Qt::white);
        QByteArray d;
        QBuffer b(&d);
        b.open(QIODevice::WriteOnly);
        i.save(&b, "PNG");
        newItem([this, d](const QUrl &in, auto then) { Files::newFile(in, "New Bitmap Image.png", d, this, then); });
    });
    // an archive with nothing in it: just the closing record
    file("Compressed (zipped) Folder", "application-zip", "New Compressed (zipped) Folder.zip", QByteArray("PK\x05\x06", 4) + QByteArray(18, '\0'));
    // files from the folder "Templates"
    const QDir t(QStandardPaths::writableLocation(QStandardPaths::TemplatesLocation));
    if (t.path() != QDir::homePath()) {
        const auto l = t.entryInfoList(QDir::Files, QDir::Name);
        if (!l.isEmpty())
            m->addSeparator();
        for (const auto &f : l)
            m->addAction(icon(QMimeDatabase().mimeTypeForFile(f).iconName(), "text-x-generic"), plain(f.completeBaseName()), this, [this, f] {
                QFile x(f.filePath());
                if (x.open(QIODevice::ReadOnly))
                    newItem([this, f, d = x.readAll()](const QUrl &in, auto then) { Files::newFile(in, f.fileName(), d, this, then); });
            });
    }
}

static void mail(QWidget *w, const QList<QUrl> &l)
{
    Files::withPaths(l, w, [w = QPointer(w)](const QStringList &files) {
        if (w)
            sendMail(w, files);
    });
}

void Browser::fillSendMenu(QMenu *m)
{
    const auto what = urls();
    m->addAction(icon("application-zip"), "Compressed (zipped) folder", this, [this, what] {
        Files::compress(what, this, [self = QPointer<Browser>(this)](const QUrl &u) {
            if (self && Places::same(self->folder(), u.adjusted(QUrl::RemoveFilename)))
                self->select({u}, true);
        });
    });
    m->addAction(icon("user-desktop"), "Desktop (create shortcut)", this, [this, what] { Files::transfer(Files::What::Link, what, Places::desktop(), this); });
    const auto docs = Places::library("Documents").folders.value(0);
    if (docs.isValid())
        m->addAction(icon("folder-documents"), "Documents", this, [this, what, docs] { Files::transfer(Files::What::Copy, what, docs, this); });
    m->addAction(icon("internet-mail"), "Mail recipient", this, [this, what] { mail(this, what); });
    bool line = false;
    for (const auto &d : Drives::self()->list()) {
        if (d.kind == Drive::Disk || d.kind == Drive::Optical || !d.mounted)
            continue;
        if (!line)
            m->addSeparator();
        line = true;
        m->addAction(icon(d.icon), plain(d.name), this, [this, what, u = d.url] { Files::transfer(Files::What::Copy, what, u, this); });
    }
}

void Browser::fillShareMenu(QMenu *m)
{
    const auto sel = items();
    const auto here = sel.isEmpty() && folder().isValid() ? KFileItemList{KFileItem(folder())} : sel;
    const bool dir = here.size() == 1 && here[0].isDir() && here[0].isLocalFile();
    m->addAction(icon("system-users"), "People on this network...", this, [this, here] { properties(here, this, "share"); })->setEnabled(dir);
    if (sel.isEmpty())
        return;
    // Bluetooth, KDE Connect, e-mail and so on
    // Its menu dies with the action or the widget that it gets, so each window has its own and keeps it.
    if (!m_share)
        m_share = KPluginFactory::instantiatePlugin<KAbstractFileItemActionPlugin>(KPluginMetaData("kf6/kfileitemaction/sharefileitemaction"), this).plugin;
    if (!m_share)
        return;
    m->addSeparator();
    const auto add = [&](QAction *a) {
        if (a->property("pluginId").toString() != "emailplugin")
            return m->addAction(a);
        m->addAction(a->icon(), a->text(), this, [this, sel] { mail(this, sel.urlList()); }); // KDE's own ends in an error without an e-mail program
    };
    for (auto *a : m_share->actions(KFileItemListProperties(sel), this))
        if (a->menu()) {
            Q_EMIT a->menu()->aboutToShow();
            for (auto *x : a->menu()->actions())
                add(x);
        } else
            add(a);
}

void Browser::fillLibraryMenu(QMenu *m)
{
    const auto sel = items();
    QList<QUrl> dirs;
    for (const auto &i : sel)
        if (i.isDir())
            dirs << i.url();
    if (sel.isEmpty() && folder().isValid())
        dirs = {folder()};
    const auto include = [this, dirs](const QString &id) {
        auto l = Places::library(id);
        for (const auto &d : dirs)
            if (!l.folders.contains(d))
                l.folders << d;
        Places::save(l);
    };
    for (const auto &l : Places::libraries())
        m->addAction(icon(l.icon), plain(l.name), this, [include, id = l.id] { include(id); })->setEnabled(!dirs.isEmpty());
    m->addSeparator();
    m->addAction("Create new library", this, [this, dirs, include] {
        const auto n = Places::name(dirs.value(0));
        Places::addLibrary(n);
        include(n);
        for (auto *w : QApplication::topLevelWidgets())
            if (auto *b = qobject_cast<Browser *>(w))
                b->m_nav->rebuild();
    })->setEnabled(!dirs.isEmpty());
}

void Browser::fillCrumbMenu(const QVariant &data, QMenu *m)
{
    const auto add = [&](const QUrl &u, const QString &name, const QString &ic, const QString &lib = {}, bool here = false) {
        auto *a = m->addAction(icon(ic, "folder"), plain(name), this, [this, u, lib] { go(u, lib); });
        if (here) {
            QFont f = m->font();
            f.setBold(true);
            a->setFont(f);
        }
    };
    if (!data.isValid()) {
        for (const auto &u : {Places::desktop(), Places::librariesUrl(), Places::home(), Places::computer(), Places::network()})
            add(u, Places::name(u), Places::iconName(u));
        m->addAction(icon("preferences-system"), "Control Panel", this, [] { run("lin09-controlpanel"); });
        add(Places::trash(), "Recycle Bin", "user-trash");
        return;
    }
    const QUrl u = data.toUrl();
    const auto on = [this](const QUrl &x) { return Places::same(x, m_place.url) || x.isParentOf(m_place.url); };
    if (u.scheme() == "computer") {
        for (const auto &d : Drives::self()->list())
            m->addAction(icon(d.icon), plain(d.name), this, [this, d] { Drives::self()->open(d, this, [this](const QUrl &x) { go(x); }); });
        return;
    }
    if (u.scheme() == "libraries" && u.path().size() <= 1) {
        for (const auto &l : Places::libraries())
            add(Places::libraryUrl(l.id), l.name, l.icon, {}, l.id == m_place.library);
        return;
    }
    const QString lib = u.scheme() == "libraries" ? u.path().mid(1) : m_place.library;
    QList<QPair<QString, QUrl>> found;
    const bool hidden = option("ShowHidden");
    for (const auto &dir : u.scheme() == "libraries" ? Places::library(lib).folders : QList<QUrl>{u}) {
        if (dir.isLocalFile()) {
            for (const auto &f : QDir(dir.toLocalFile()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | (hidden ? QDir::Hidden : QDir::Filter(0))))
                found << qMakePair(f.fileName(), QUrl::fromLocalFile(f.filePath()));
            continue;
        }
        auto *job = KIO::listDir(dir, KIO::HideProgressInfo);
        connect(job, &KIO::ListJob::entries, this, [&](KIO::Job *, const KIO::UDSEntryList &l) {
            for (const auto &e : l) {
                const auto n = e.stringValue(KIO::UDSEntry::UDS_NAME);
                if (!e.isDir() || n.startsWith('.'))
                    continue;
                const KFileItem i(e, dir, true, true);
                found << qMakePair(i.text(), i.targetUrl());
            }
        });
        job->exec();
    }
    QCollator order;
    order.setNumericMode(true);
    order.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(found.begin(), found.end(), [&](const auto &a, const auto &b) { return order.compare(a.first, b.first) < 0; });
    for (const auto &[n, x] : std::as_const(found))
        add(x, n, x.isLocalFile() ? Places::iconName(x) : QStringLiteral("folder"), lib, on(x));
}

void Browser::backMenu(const QPoint &p)
{
    QMenu m(this);
    for (int n = m_history.size() - 1; n >= 0; --n) {
        const auto &h = m_history[n];
        auto *a = m.addAction(plain(h.search.isEmpty() ? Places::name(h.url) : "\"" + h.search + "\" in " + Places::name(h.url)), this, [this, by = n - m_at] { step(by); });
        a->setCheckable(true);
        a->setChecked(n == m_at);
    }
    m.exec(p);
}

void Browser::headerMenu(const QPoint &p)
{
    QMenu m(this);
    auto *h = m_view->header();
    m.addAction("Size all columns to fit", this, [this, h] {
        for (int c = 0; c < Columns; ++c)
            if (!h->isSectionHidden(c))
                Q_EMIT h->sectionHandleDoubleClicked(c);
    });
    m.addSeparator();
    QList<int> common = usual().columns;
    for (int c : std::as_const(m_look.columns))
        if (!common.contains(c))
            common << c;
    for (int c : {int(Created), int(Title), int(Artist), int(Dimensions)})
        if (!common.contains(c))
            common << c;
    for (int c : std::as_const(common)) {
        auto *a = m.addAction(columnTitle(c), this, [this, c](bool on) {
            on ? m_look.columns << c : (m_look.columns.removeAll(c), m_look.columns);
            m_look.widths.clear();
            applyView();
            saveView();
        });
        a->setCheckable(true);
        a->setChecked(m_look.columns.contains(c));
        a->setEnabled(c != Name);
    }
    m.addSeparator();
    m.addAction("More...", this, [this] {
        if (chooseColumns(m_look.columns, this)) {
            m_look.widths.clear();
            applyView();
            saveView();
        }
    });
    m.exec(p);
}

void Browser::backgroundMenu(const QPoint &p)
{
    QMenu m(this);
    const auto k = kind();
    fillViewMenu(m.addMenu("View"));
    if (k != Computer && k != Libraries && k != Games) {
        fillSortMenu(m.addMenu("Sort by"));
        fillGroupMenu(m.addMenu("Group by"));
    }
    m.addAction(a_refresh);
    m.addSeparator();
    if (k == Trash) {
        auto *a = m.addAction(icon("trash-empty", "user-trash"), "Empty Recycle Bin", this, [this] { Files::emptyTrash(this); });
        a->setEnabled(m_sort->rowCount());
        m.addSeparator();
    } else if (k == Libraries) {
        m.addAction("New library", this, [this] { newLibrary(); });
        m.addAction("Restore default libraries", this, [this] {
            Places::restoreLibraries();
            m_nav->rebuild();
            refresh();
        });
        m.addSeparator();
    } else if (k == Computer) {
        m.addAction("Map network drive...", this, [this] { Files::mapDrive(this); });
        m.addAction("Manage disks", this, [] { run("lin09-disks"); });
        m.addSeparator();
    } else if (canWrite()) {
        a_paste->setEnabled(Files::canPaste());
        a_pasteLink->setEnabled(Files::canPaste() && QGuiApplication::clipboard()->mimeData()->hasUrls());
        m.addAction(a_paste);
        m.addAction(a_pasteLink);
        if (a_undo->isEnabled())
            m.addAction(a_undo);
        if (a_redo->isEnabled())
            m.addAction(a_redo);
        m.addSeparator();
        if (QGuiApplication::keyboardModifiers() & Qt::ShiftModifier && folder().isLocalFile()) {
            m.addAction("Open command window here", this, [this] { run("lin09-commandprompt", {"--workdir", folder().toLocalFile()}); });
            m.addSeparator();
        }
        if (folder().isLocalFile())
            fillShareMenu(m.addMenu("Share with"));
        m.addSeparator();
        fillNewMenu(m.addMenu("New"));
        m.addSeparator();
    }
    if (k != Search && k != Games && k != Recent && k != Libraries && k != Network && k != Archive)
        m.addAction(a_folderProperties);
    m.exec(p);
}

void Browser::newLibrary()
{
    QString n = "New Library";
    for (int c = 2; !Places::library(n).id.isEmpty(); ++c)
        n = QStringLiteral("New Library (%1)").arg(c);
    Places::addLibrary(n);
    m_nav->rebuild();
    refresh();
    select({Places::libraryUrl(n)}, true);
}

static bool isArchive(const KFileItem &i)
{
    static const QStringList more{"application/vnd.rar", "application/x-rar", "application/x-cd-image", "application/gzip", "application/x-bzip2", "application/x-xz"};
    const auto n = i.determineMimeType().name();
    return n == "application/zip" || n.endsWith("-compressed-tar") || n == "application/x-tar" || n == "application/x-7z-compressed" || more.contains(n);
}

void Browser::itemMenu(const QPoint &p)
{
    const auto sel = selection();
    if (sel.isEmpty())
        return backgroundMenu(p);
    const auto k = kind();
    const auto &one = *sel[0];
    const bool single = sel.size() == 1;
    QMenu m(this);
    auto *openIt = m.addAction(m_choosing && !one.isDir() ? "Select" : "Open", this, [this] { openSelected(); });
    m.setDefaultAction(openIt);

    if (one.place) {
        if (k != Games)
            m.addAction("Open in new window", this, [this] {
                for (int r : m_view->selectedRows())
                    openRow(r, true);
            });
        if (single && AutoPlayWindow::fits(one.drive))
            m.addAction("Open AutoPlay...", this, [d = one.drive] { new AutoPlayWindow(d, true); });
        if (one.drive.ejectable) {
            m.addSeparator();
            m.addAction(icon("media-eject"), "Eject", this, [this, d = one.drive] { Drives::self()->eject(d, this); });
        } else if (k == Computer && one.drive.type == "Network Location") {
            m.addSeparator();
            m.addAction("Disconnect", this, [d = one.drive] { Drives::self()->remove(d); });
        }
        if (k == Libraries && single) {
            m.addSeparator();
            m.addAction(a_delete);
            m.addAction(a_rename);
        }
        if (k == Computer && one.drive.mounted) {
            m.addSeparator();
            m.addAction("Add to Favorites", this, [u = one.url] { NavPane::addFavorite(u); });
            if (one.url.isLocalFile())
                m.addAction("Open in Command Prompt", this, [u = one.url] { run("lin09-commandprompt", {"--workdir", u.toLocalFile()}); });
        }
        if (k != Games && (k == Libraries || one.drive.mounted)) {
            m.addSeparator();
            m.addAction(a_properties);
        }
        m.exec(p);
        return;
    }

    const auto list = items();
    if (k == Trash) {
        m.clear();
        m.setDefaultAction(m.addAction("Restore", this, [this, l = urls()] { Files::restore(l, this); }));
        m.addSeparator();
        m.addAction(a_cut);
        m.addSeparator();
        m.addAction(a_delete);
        m.addSeparator();
        m.addAction(a_properties);
        m.exec(p);
        return;
    }

    const KFileItemListProperties props(list);
    const bool dirs = props.isDirectory();
    const auto mime = one.item.determineMimeType();
    if (dirs) {
        m.addAction("Open in new window", this, [this] {
            for (int r : m_view->selectedRows())
                openRow(r, true);
        });
        if (single && one.item.isLocalFile())
            m.addAction("Open in Command Prompt", this, [d = one.item.localPath()] { run("lin09-commandprompt", {"--workdir", d}); });
    } else if (single && one.item.isLocalFile()) {
        const auto path = one.item.localPath();
        if (mime.name().startsWith("image/") && mime.name() != "image/svg+xml" && hasProgram("lin09-paint"))
            m.addAction("Edit", this, [path] { run("lin09-paint", {path}); });
        else if (mime.inherits("text/plain"))
            m.addAction("Edit", this, [path] { run("lin09-notepad", {path}); });
        if (printer(one.item).size())
            m.addAction("Print", this, [this] { print(); });
        if (mime.name().startsWith("image/"))
            m.addAction("Set as desktop background", this, [path] { run("plasma-apply-wallpaperimage", {path}); });
        if (one.item.isMimeTypeKnown() && (mime.inherits("application/x-executable") || mime.inherits("application/x-shellscript") || mime.name() == "application/vnd.appimage") && !QFileInfo(path).isExecutable())
            m.addAction("Allow running as a program", this, [path] { QFile::setPermissions(path, QFile::permissions(path) | QFile::ExeOwner | QFile::ExeUser | QFile::ExeGroup | QFile::ExeOther); });
        if (isArchive(one.item))
            m.addAction("Extract All...", this, [this, u = one.url] { Files::extract(u, this); });
    }
    auto *before = m.addSeparator();
    m_actions->setItemListProperties(props);
    if (!dirs && !props.isLocal()) {
        auto *w = new QMenu("Open with", &m);
        programMenu(w);
        m.insertMenu(before, w);
    } else if (!dirs) {
        m_actions->insertOpenWithActionsTo(before, &m, {});
        for (auto *a : m.actions()) // in the words of the other menus
            if (a->text().remove('&') == "Open With..." || a->text().remove('&') == "Open With")
                a->setText(a->menu() ? "Open with" : "Open with...");
    }
    if (single && (k == Search || k == Recent || one.item.isLink()))
        m.addAction("Open file location", this, [this, e = one] {
            const QUrl t = e.item.isLink() && e.item.isLocalFile() && kind() != Search ? QUrl::fromLocalFile(QFileInfo(e.item.localPath()).canonicalFilePath()) : e.url;
            go(t.adjusted(QUrl::RemoveFilename), {}, {t});
        });
    if (dirs) {
        if (!Places::ofDevice(one.url))
            fillLibraryMenu(m.addMenu("Include in library"));
        if (single)
            m.addAction("Add to Favorites", this, [u = one.url] { NavPane::addFavorite(u); });
    }
    fillShareMenu(m.addMenu("Share with"));
    // what other programs offer
    auto *more = m.addMenu("More");
    m_actions->addActionsTo(more, KFileItemActions::MenuActionSource::All, {}, {"compressfileitemaction", "extractfileitemaction", "wallpaperfileitemaction", "slideshowfileitemaction", "sharefileitemaction", "kactivitymanagerd_fileitem_linking_plugin", "gdrivecontextmenuaction", "konsolerun"});
    if (more->isEmpty())
        more->menuAction()->setVisible(false);
    m.addSeparator();
    fillSendMenu(m.addMenu("Send to"));
    m.addSeparator();
    const bool loose = Places::removable(one.url); // nothing of this on a CD
    if (loose)
        m.addAction(a_cut);
    m.addAction(a_copy);
    if (dirs && single && Files::canPaste() && Places::writable(one.url))
        m.addAction("Paste", this, [this, u = one.url] { Files::paste(u, this); });
    m.addSeparator();
    if (canWrite())
        m.addAction(a_link);
    if (loose) {
        m.addAction(a_delete);
        m.addAction(a_rename);
    }
    m.addSeparator();
    m.addAction(a_properties);
    m.exec(p);
}

// ---------------------------------------------------------------- the bar with "Organize"

QStringList Browser::printer(const KFileItem &i)
{
    const auto n = i.determineMimeType();
    if (!i.isLocalFile())
        return {};
    QString program;
    if (n.inherits("application/rtf") || n.name().endsWith("wordprocessingml.document") || n.name() == "application/vnd.oasis.opendocument.text") // "rtf" counts as plain text too
        program = "lin09-wordpad";
    else if (n.inherits("text/plain"))
        program = "lin09-notepad";
    else if (n.name().startsWith("image/"))
        program = "lin09-photoviewer";
    else if (n.name() == "application/pdf")
        return {"lp", i.localPath()};
    return hasProgram(program) ? QStringList{program, "--print", i.localPath()} : QStringList();
}

void Browser::print()
{
    for (const auto &i : items()) {
        const auto c = printer(i);
        if (!c.isEmpty())
            run(c[0], c.mid(1));
    }
}

void Browser::updateCommands()
{
    const auto sel = selection();
    const auto k = kind();
    const auto *one = sel.size() == 1 ? sel[0] : nullptr;
    const auto lib = k == Library ? Places::library(m_place.url.path().mid(1)).kind : m_place.url.isLocalFile() ? Places::library(Places::libraryOf(m_place.url)).kind : QString();
    int files = 0, dirs = 0, pictures = 0, sounds = 0, films = 0;
    for (const auto *e : sel) {
        if (!e->isFile())
            continue;
        const auto n = e->item.currentMimeType().name();
        e->item.isDir() ? ++dirs : ++files;
        pictures += n.startsWith("image/");
        sounds += n.startsWith("audio/");
        films += n.startsWith("video/");
    }
    const bool archive = one && one->isFile() && !one->item.isDir() && isArchive(one->item);
    const bool printable = files && !dirs && std::all_of(sel.begin(), sel.end(), [](const Entry *e) { return !printer(e->item).isEmpty(); });
    const QString key = QStringLiteral("%1|%2|%3|%4%5%6%7%8%9").arg(k).arg(sel.size() > 1 ? 2 : sel.size()).arg(lib).arg(files > 0).arg(dirs > 0).arg(pictures && pictures == files).arg(sounds && sounds == files).arg(films && films == files).arg(archive ? 1 : 0)
        + (printable ? "p" : "") + (one && one->place ? one->name + (one->drive.ejectable ? "e" : "") + (one->drive.mounted ? "m" : "") : QString()) + (canWrite() ? "w" : "") + (k == Trash ? m_sort->rowCount() ? "t" : "f" : "") + QString::number(m_look.mode) + (m_view->iconPx() > 150 ? "x" : m_view->iconPx() > 64 ? "l" : "s") + (a_previewPane->isChecked() ? "v" : "")
        + (one && one->isFile() && !one->item.isDir() ? one->item.currentMimeType().name() : QString());
    if (key == m_commandKey)
        return;
    m_commandKey = key;
    m_commands->clear();

    auto *organize = new QMenu(m_commands);
    connect(organize, &QMenu::aboutToShow, this, [this, organize] {
        organize->clear();
        for (auto *a : {a_cut, a_copy, a_paste, a_undo, a_redo})
            organize->addAction(a);
        organize->addSeparator();
        organize->addAction(a_all);
        organize->addSeparator();
        auto *layout = organize->addMenu("Layout");
        for (auto *a : {a_menuBar, a_detailsPane, a_previewPane, a_navPane})
            layout->addAction(a);
        if (kind() == Library)
            layout->addAction(a_libraryPane);
        organize->addAction(a_options);
        organize->addSeparator();
        for (auto *a : {a_delete, a_rename, a_properties})
            organize->addAction(a);
        organize->addSeparator();
        organize->addAction(a_close);
    });
    if (m_choosing) // the folder options belong to the Explorer
        connect(organize, &QMenu::aboutToShow, this, [this, organize] { organize->removeAction(a_options); });
    m_commands->addMenu("Organize", organize);
    const auto button = [this](const QString &t, auto f, const QString &ic = {}) {
        auto *a = new QAction(ic.isEmpty() ? QIcon() : icon(ic), t, m_commands);
        connect(a, &QAction::triggered, this, f);
        return m_commands->add(a);
    };
    const auto lazy = [this](const QString &t, void (Browser::*fill)(QMenu *)) {
        auto *m = new QMenu(m_commands);
        connect(m, &QMenu::aboutToShow, this, [this, m, fill] {
            m->clear();
            (this->*fill)(m);
        });
        m_commands->addMenu(t, m);
    };
    // "Open" shows the picture of the program that will open the file
    const auto openButton = [&](const QString &text, const QString &ic) {
        auto *b = button(text, [this] { openSelected(); }, ic);
        if (!files || dirs || !one)
            return;
        auto *m = new QMenu(b);
        connect(m, &QMenu::aboutToShow, this, [this, m] { programMenu(m); });
        b->setMenu(m);
        b->setPopupMode(QToolButton::MenuButtonPopup);
    };

    if (m_choosing) {
        if (canWrite())
            button("New folder", [this] { a_newFolder->trigger(); });
    } else switch (k) {
    case Computer:
        if (one && one->drive.mounted)
            button("Properties", [this] { a_properties->trigger(); });
        if (one && one->drive.ejectable)
            button("Eject", [this] {
                const auto s = selection();
                if (!s.isEmpty())
                    Drives::self()->eject(s[0]->drive, this);
            });
        button("System properties", [] { run("lin09-controlpanel", {"system"}); });
        button("Uninstall or change a program", [] { run("lin09-controlpanel", {"programs"}); });
        button("Map network drive", [this] { Files::mapDrive(this); });
        button("Open Control Panel", [] { run("lin09-controlpanel"); });
        break;
    case Libraries:
        if (one)
            openButton("Open", "folder-open");
        button("New library", [this] { newLibrary(); });
        break;
    case Network:
        button("Network and Sharing Center", [] { run("lin09-controlpanel", {"network"}); });
        button("Add a printer", [] { run("lin09-controlpanel", {"printers"}); });
        button("Map network drive", [this] { Files::mapDrive(this); });
        break;
    case Games:
        if (one)
            button("Play", [this] { openSelected(); }, "applications-games");
        button("Get more games", [] { run("lin09-getprograms", {"--category", "Games"}); });
        break;
    case Trash:
        button("Empty the Recycle Bin", [this] { Files::emptyTrash(this); }, "user-trash-full")->setEnabled(m_sort->rowCount());
        button(sel.isEmpty() ? "Restore all items" : one ? "Restore this item" : "Restore the selected items", [this] {
            auto l = urls();
            if (l.isEmpty())
                for (int r = 0; r < m_sort->rowCount(); ++r)
                    l << m_sort->at(r).url;
            Files::restore(l, this);
        })->setEnabled(m_sort->rowCount());
        break;
    case Archive:
        if (one)
            openButton("Open", dirs ? "folder-open" : "document-open");
        button("Extract all files", [this] { Files::extract(QUrl::fromLocalFile(Places::archiveFile(m_place.url)), this); });
        break;
    default: {
        if (dirs && !files)
            openButton("Open", "folder-open");
        else if (files && !dirs) {
            const auto s = one ? KApplicationTrader::preferredService(one->item.currentMimeType().name()) : KService::Ptr();
            openButton(archive || pictures < files ? sounds == files || films == files ? "Play" : "Open" : "Preview", s ? s->icon() : QStringLiteral("document-open"));
        }
        if (archive)
            button("Extract all files", [this] {
                const auto l = urls();
                if (!l.isEmpty())
                    Files::extract(l[0], this);
            });
        const bool device = Places::ofDevice(m_place.url); // it is not always there
        if (!files && k != Search && k != Recent && !device)
            lazy("Include in library", &Browser::fillLibraryMenu);
        if (k == Search)
            button("Save search", [this] {
                const auto l = roots(m_place);
                NavPane::addFavorite(Places::search(l.value(0), m_place.search, m_place.again & 1), "\"" + m_place.search + "\" in " + Places::name(m_place.url));
            });
        if (folder().isLocalFile() || !sel.isEmpty())
            lazy("Share with", &Browser::fillShareMenu);
        if (((lib == "pictures" && !dirs) || (pictures && pictures == files)) && hasProgram("lin09-photoviewer"))
            button("Slide show", [this] { Files::withPaths(items().isEmpty() ? QList<QUrl>{folder()} : QList<QUrl>(items().urlList()), this, [](const QStringList &p) { run("lin09-photoviewer", {"--slideshow", p[0]}); }); });
        if ((lib == "music" || lib == "videos" || (sounds && sounds == files)) && hasProgram("lin09-mediaplayer"))
            button(sel.isEmpty() || dirs ? "Play all" : "Play selection", [this] { Files::withPaths(items().isEmpty() ? roots(m_place) : QList<QUrl>(items().urlList()), this, [](const QStringList &p) { run("lin09-mediaplayer", p); }); });
        if (printable)
            button("Print", [this] { print(); });
        if (files && !dirs)
            button("E-mail", [this] { mail(this, items().urlList()); });
        if (canWrite())
            button("New folder", [this] { a_newFolder->trigger(); });
    }
    }

    m_commands->addStretch();
    auto *view = new QToolButton;
    const int at = m_look.mode == FileView::Icons ? m_view->iconPx() > 150 ? 0 : m_view->iconPx() > 64 ? 1 : 2 : m_look.mode == FileView::Small ? 3 : m_look.mode == FileView::List ? 4 : m_look.mode == FileView::Details ? 5 : m_look.mode == FileView::Tiles ? 6 : 7;
    view->setIcon(viewSign(at, devicePixelRatio()));
    view->setAutoRaise(true);
    view->setFocusPolicy(Qt::NoFocus);
    view->setIconSize({16, 16});
    view->setToolTip("Change your view");
    view->setPopupMode(QToolButton::MenuButtonPopup);
    auto *dummy = new QMenu(view); // gives the arrow; the slider comes instead of it
    view->setMenu(dummy);
    connect(view, &QToolButton::clicked, this, [this] {
        // round through the usual ones
        const auto m = m_look.mode;
        const bool large = m_view->iconPx() > 64;
        m == FileView::Icons && large ? setMode(FileView::Small, 0) : m == FileView::Small ? setMode(FileView::List, 0) : m == FileView::List ? setMode(FileView::Details, 0) : m == FileView::Details ? setMode(FileView::Tiles, 0) : m == FileView::Tiles ? setMode(FileView::Content, 0) : setMode(FileView::Icons, 96);
    });
    connect(dummy, &QMenu::aboutToShow, this, [this, view, dummy] {
        QTimer::singleShot(0, this, [this, view, dummy] {
            dummy->close();
            auto *pop = new ViewPopup(m_look.mode, m_view->iconPx(), this);
            connect(pop, &ViewPopup::picked, this, &Browser::setMode);
            pop->showAt(view->mapToGlobal(QPoint(view->width(), view->height())));
        });
    });
    m_commands->addWidget(view);
    m_commands->addSpace(6);
    auto *pane = new QToolButton;
    pane->setIcon(viewSign(8, devicePixelRatio()));
    pane->setAutoRaise(true);
    pane->setFocusPolicy(Qt::NoFocus);
    pane->setIconSize({16, 16});
    pane->setCheckable(true);
    pane->setChecked(a_previewPane->isChecked());
    pane->setToolTip(a_previewPane->isChecked() ? "Hide the preview pane" : "Show the preview pane");
    connect(pane, &QToolButton::clicked, a_previewPane, &QAction::toggle);
    m_commands->addWidget(pane);
    m_commands->addHelp("files");
}

// ---------------------------------------------------------------- everything around the list

void Browser::updateTitle()
{
    if (m_choosing)
        return;
    const auto name = Places::name(m_place.url);
    setWindowTitle(!m_place.search.isEmpty() ? "\"" + m_place.search + "\" - Search Results in " + name : option("FullPath") ? Places::toText(m_place.url) : name);
    setWindowIcon(icon(kind() == Search ? QStringLiteral("folder-saved-search") : Places::iconName(m_place.url), "folder"));
}

void Browser::updateHeader()
{
    const auto k = kind();
    updateTitle();
    m_search->setPlaceholderText("Search " + Places::name(m_place.url));
    auto crumbs = Places::crumbs(m_place.url, m_place.library);
    if (!m_place.search.isEmpty())
        crumbs = {Crumb{"Search Results in " + (m_place.again & 2 ? QStringLiteral("Computer") : m_place.again & 4 ? QStringLiteral("Libraries") : Places::name(m_place.url)), m_place.url}};
    m_address->setCrumbs(m_choosing ? icon(k == Search ? QStringLiteral("folder-saved-search") : Places::iconName(m_place.url), "folder") : windowIcon(), crumbs, Places::toText(m_place.url));
    m_back->setEnabled(m_at > 0);
    m_forward->setEnabled(m_at < m_history.size() - 1);
    m_pages->setEnabled(m_history.size() > 1);
    a_up->setEnabled(k != Computer || crumbs.size() > 1);
    const bool lib = k == Library && a_libraryPane->isChecked();
    m_library->setVisible(lib);
    if (lib) {
        const auto l = Places::library(m_place.url.path().mid(1));
        m_library->show(l.name + " library", l.folders.size(), m_look.group < 0 ? QStringLiteral("Folder") : columnTitle(m_look.group));
    }
    m_again->setVisible(!m_place.search.isEmpty() && k == Search);
    m_nav->setVisible(a_navPane->isChecked());
    m_preview->setVisible(a_previewPane->isChecked());
    m_details->setVisible(a_detailsPane->isChecked());
    m_menus->setVisible(a_menuBar->isChecked());
}

void Browser::updateAll()
{
    const auto sel = selection();
    const auto k = kind();
    const bool files = !sel.isEmpty() && sel[0]->isFile();
    const bool writable = canWrite(), loose = files && k != Archive && Places::removable(sel[0]->url);
    a_open->setEnabled(!sel.isEmpty());
    a_cut->setEnabled(loose);
    a_copy->setEnabled(files);
    a_paste->setEnabled(writable && Files::canPaste());
    a_pasteLink->setEnabled(writable && Files::canPaste());
    const bool library = k == Libraries && sel.size() == 1;
    a_delete->setEnabled(library || (loose && k != Recent && k != Network));
    a_forever->setEnabled(files && a_delete->isEnabled());
    a_rename->setEnabled(library || (loose && k != Recent && k != Network && k != Trash));
    a_newFolder->setEnabled(writable);
    a_link->setEnabled(files && writable);
    a_copyTo->setEnabled(files);
    a_moveTo->setEnabled(loose);
    updateCommands();
    selectionChanged();
    if (m_details->isVisibleTo(this))
        updateDetails();
    if (m_preview->isVisibleTo(this))
        m_preview->show(sel.size() == 1 ? sel[0] : nullptr, sel.size());
}

void Browser::updateDetails()
{
    const auto sel = selection();
    const auto k = kind();
    const qreal dpr = devicePixelRatio();
    const auto big = [&](const QString &n) { return icon(n, "folder").pixmap(QSize(48, 48), dpr); };
    using Fields = QList<QPair<QString, QString>>;
    if (sel.isEmpty()) {
        const int n = m_sort->rowCount();
        if (k == Computer) {
            struct sysinfo s;
            sysinfo(&s);
            static const QString cpu = [] {
                QFile f("/proc/cpuinfo");
                if (f.open(QIODevice::ReadOnly))
                    for (const auto &l : f.readAll().split('\n'))
                        if (l.startsWith("model name"))
                            return QString::fromUtf8(l.mid(l.indexOf(':') + 2));
                return QString();
            }();
            static const QString os = QSysInfo::prettyProductName();
            m_details->show(big("computer"), QHostInfo::localHostName(), os, {{"Processor", cpu}, {"Memory", sizeText(qint64(s.totalram) * s.mem_unit)}});
            return;
        }
        m_details->show(big(k == Search ? QStringLiteral("folder-saved-search") : Places::iconName(m_place.url)), n == 1 ? "1 item" : QLocale().toString(n) + " items", m_model->isLoading() && k == Search ? "Searching..." : QString(), {});
        return;
    }
    if (sel.size() > 1) {
        qint64 size = 0;
        QDateTime from, to;
        int dirs = 0;
        for (const auto *e : sel) {
            if (!e->isFile())
                continue;
            e->item.isDir() ? ++dirs : size += e->item.size();
            const auto t = e->item.time(KFileItem::ModificationTime);
            from = !from.isValid() || t < from ? t : from;
            to = !to.isValid() || t > to ? t : to;
        }
        Fields f;
        if (from.isValid())
            f << qMakePair("Date modified", from.date() == to.date() ? dateText(from.date()) : dateText(from.date()) + " - " + dateText(to.date()));
        if (dirs < sel.size())
            f << qMakePair("Size", sizeText(size));
        const auto &e = *sel[0];
        m_details->show(!e.thumb.isNull() ? e.thumb : m_model->iconOf(m_model->rowOf(e.url)).pixmap(QSize(48, 48), dpr), QStringLiteral("%1 items selected").arg(sel.size()), {}, f);
        return;
    }
    const auto &e = *sel[0];
    const int row = m_model->rowOf(e.url);
    if (row < 0)
        return;
    const auto cell = [&](int c) { return m_model->data(m_model->index(row, c), Qt::DisplayRole).toString(); };
    Fields f;
    if (e.place) {
        if (e.used >= 0)
            f << qMakePair("Space free", sizeText(e.free)) << qMakePair("Total size", sizeText(e.total));
        if (k == Computer && !e.drive.space.fileSystem.isEmpty())
            f << qMakePair("File system", e.drive.space.fileSystem);
        if (k == Libraries) {
            const auto l = Places::library(e.url.path().mid(1));
            f << qMakePair("Includes", l.folders.size() == 1 ? Places::toText(l.folders[0]) : QStringLiteral("%1 locations").arg(l.folders.size()));
        }
        m_details->show(e.icon.pixmap(QSize(48, 48), dpr), e.name, e.type, f);
        return;
    }
    m_model->wantMeta(row);
    f << qMakePair("Date modified", cell(Modified));
    if (!e.item.isDir())
        f << qMakePair("Size", sizeText(e.item.size()));
    for (int c : {int(Title), int(Artist), int(Album), int(Genre), int(Length), int(Dimensions), int(Taken)})
        if (!cell(c).isEmpty())
            f << qMakePair(columnTitle(c), cell(c));
    if (k == Trash)
        f << qMakePair("Original location", cell(Origin)) << qMakePair("Date deleted", cell(Deleted));
    else if (e.item.isLink())
        f << qMakePair("Link to", e.item.linkDest());
    else if (!cell(Created).isEmpty())
        f << qMakePair("Date created", cell(Created));
    m_details->show(!e.thumb.isNull() ? e.thumb : m_model->iconOf(row).pixmap(QSize(48, 48), dpr), e.name, cell(Type), f);
}

void Browser::applyOptions(bool everything)
{
    m_view->setChecks(option("CheckBoxes"));
    m_view->setSingleClick(singleClick());
    m_view->setThumbs(!option("NoThumbs"));
    m_model->setHideExtensions(option("HideExtensions"));
    m_model->setHidden(option("ShowHidden"));
    if (!m_choosing) {
        const QSignalBlocker b(a_menuBar);
        a_menuBar->setChecked(option("MenuBar"));
    }
    if (!everything)
        return;
    m_nav->applyOptions();
    readView();
    applyView();
    refresh();
    m_commandKey.clear();
    updateHeader();
    updateAll();
}

// ---------------------------------------------------------------- keys and the window

void Browser::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Backspace && !m_search->hasFocus()) {
        m_at > 0 ? step(-1) : up();
        return;
    }
    Window::keyPressEvent(e);
}

void Browser::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::BackButton)
        step(-1);
    else if (e->button() == Qt::ForwardButton)
        step(1);
    else
        Window::mousePressEvent(e);
}

bool Browser::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_search && e->type() == QEvent::KeyPress) {
        const int k = static_cast<QKeyEvent *>(e)->key();
        if (k == Qt::Key_Down && m_sort->rowCount()) {
            m_view->setFocus();
            if (m_view->selectedRows().isEmpty())
                m_view->selectRow(0);
            return true;
        }
    }
    if ((o == m_view->viewport() && e->type() == QEvent::MouseButtonPress) || (o == m_view && e->type() == QEvent::KeyPress))
        m_wanted.clear(); // the user selects something else
    auto *w = qobject_cast<QWidget *>(o);
    if (w && w->window() == this) {
        if (e->type() == QEvent::MouseButtonPress) {
            const auto b = static_cast<QMouseEvent *>(e)->button();
            if (b == Qt::BackButton || b == Qt::ForwardButton) {
                step(b == Qt::BackButton ? -1 : 1);
                return true;
            }
            m_altAlone = false;
        }
        // Alt alone shows the menus
        if (e->type() == QEvent::ShortcutOverride || e->type() == QEvent::KeyPress)
            m_altAlone = static_cast<QKeyEvent *>(e)->key() == Qt::Key_Alt;
        else if (e->type() == QEvent::KeyRelease && static_cast<QKeyEvent *>(e)->key() == Qt::Key_Alt && m_altAlone && !static_cast<QKeyEvent *>(e)->isAutoRepeat()) {
            m_altAlone = false;
            if (!a_menuBar->isChecked())
                m_menus->setVisible(!m_menus->isVisible());
            if (m_menus->isVisible()) {
                m_menus->setFocus();
                m_menus->setActiveAction(m_menus->actions().value(0));
            } else
                m_view->setFocus();
            return true;
        }
    }
    if (o == m_menus && e->type() == QEvent::FocusOut && !a_menuBar->isChecked())
        QTimer::singleShot(150, this, [this] {
            if (!m_menus->hasFocus() && !QApplication::activePopupWidget() && !a_menuBar->isChecked())
                m_menus->hide();
        });
    return Window::eventFilter(o, e);
}

void Browser::closeEvent(QCloseEvent *e)
{
    if (!isMaximized() && !isFullScreen()) {
        auto s = m_split->sizes();
        auto g = App::config(m_choosing ? "File Window" : "Window");
        const auto old = g.readEntry("Panes", QList<int>{188, 560, 250});
        for (int n = 0; n < 3; ++n)
            if (s.value(n) <= 0)
                s[n] = old.value(n);
        g.writeEntry("Panes", s);
    }
    App::config().config()->syncNow();
    m_preview->stop();
    Window::closeEvent(e);
}
