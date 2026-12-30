// SPDX-License-Identifier: GPL-2.0-or-later
#include "mainwindow.h"
#include "again.h"
#include "codecs.h"
#include "dialogs.h"
#include "edit.h"
#include "look.h"
#include "now.h"
#include "system.h"
#include <KIO/CopyJob>
#include <KIO/OpenFileManagerWindowJob>
#include <QActionGroup>
#include <QCloseEvent>
#include <QDBusReply>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QHeaderView>
#include <QMediaMetaData>
#include <QMenuBar>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollBar>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStyledItemDelegate>
#include <QTreeWidget>
#include <QVBoxLayout>

using namespace Lin09;
using Look::c;

// ---------------------------------------------------------------- the path at the top

Crumbs::Crumbs(QWidget *parent) : QWidget(parent)
{
    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setFixedHeight(28);
}

void Crumbs::set(const QList<Crumb> &l)
{
    m_crumbs = l;
    m_parts.clear();
    m_hover = m_open = -1;
    const QFontMetrics fm(font());
    int x = 0;
    for (int i = -1; i < l.size(); ++i) {
        if (i >= 0) {
            const int w = fm.horizontalAdvance(l[i].text) + 10;
            m_parts << Part{{x, 3, w, height() - 6}, i, false};
            x += w;
        }
        if (i < l.size() - 1) {
            m_parts << Part{{x, 3, 15, height() - 6}, i, true};
            x += 15;
        }
    }
    update();
}

int Crumbs::partAt(const QPoint &p) const
{
    for (int i = 0; i < m_parts.size(); ++i)
        if (m_parts[i].r.contains(p))
            return i;
    return -1;
}

void Crumbs::paintEvent(QPaintEvent *)
{
    Look::dark = isDark(this);
    QPainter p(this);
    for (int i = 0; i < m_parts.size(); ++i) {
        const auto &a = m_parts[i];
        if (i == m_hover || i == m_open)
            Look::paint(&p, QRectF(a.r).adjusted(.5, .5, -.5, -.5), i == m_open ? Look::down() : Look::hot(), Look::Corners{2}, i == m_open);
        if (a.arrow)
            Look::arrow(&p, a.r, i == m_open ? Qt::DownArrow : Qt::RightArrow, c(0x3a5a80), 6);
        else {
            p.setPen(c(0x1b3f6b));
            p.drawText(a.r, Qt::AlignCenter, m_crumbs[a.crumb].text);
        }
    }
}
void Crumbs::mouseMoveEvent(QMouseEvent *e)
{
    if (const int i = partAt(e->position().toPoint()); i != m_hover)
        m_hover = i, update();
}
void Crumbs::leaveEvent(QEvent *) { m_hover = -1, update(); }
void Crumbs::mousePressEvent(QMouseEvent *e)
{
    const int i = partAt(e->position().toPoint());
    if (i < 0 || e->button() != Qt::LeftButton)
        return e->ignore();
    const auto a = m_parts[i];
    if (!a.arrow)
        return Q_EMIT go(m_crumbs[a.crumb].data);
    QMenu m;
    fillMenu(a.crumb < 0 ? QVariant() : m_crumbs[a.crumb].data, &m);
    if (m.isEmpty())
        return;
    m_open = i, update();
    m.exec(mapToGlobal(a.r.bottomLeft() + QPoint(-6, 2)));
    m_open = m_hover = -1, update();
}

Tabs::Tabs(const QStringList &names, QWidget *parent) : QWidget(parent), m_names(names)
{
    setMouseTracking(true);
    setFixedSize(names.size() * 74 + 8, 30);
}
QRect Tabs::rect(int i) const { return {i * 74, i == m_current ? 3 : 5, 72, height() - (i == m_current ? 2 : 6)}; }
void Tabs::setCurrent(int i)
{
    if (i == m_current)
        return;
    m_current = i;
    update();
    Q_EMIT changed(i);
}
void Tabs::paintEvent(QPaintEvent *)
{
    Look::dark = isDark(this);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    for (int i = 0; i < m_names.size(); ++i) {
        const QRectF r = QRectF(rect(i)).adjusted(.5, .5, -.5, 4);
        QPainterPath a;
        a.addRoundedRect(r, 4, 4);
        QLinearGradient g(r.topLeft(), r.bottomLeft());
        const bool on = i == m_current, hot = i == m_hover && !on;
        g.setColorAt(0, on ? c(0xffffff) : hot ? c(0xe9f6ff) : c(0xe3edf8)), g.setColorAt(1, on ? c(0xfafdff) : hot ? c(0xc2e2f8) : c(0xc6d7ea));
        p.setPen(QPen(on ? c(0x8ba6c6) : c(0x9db5d1), 1));
        p.setBrush(g);
        p.drawPath(a);
        p.setPen(c(0x1b3f6b));
        p.drawText(rect(i), Qt::AlignCenter, m_names[i]);
    }
}
void Tabs::mousePressEvent(QMouseEvent *e)
{
    for (int i = 0; i < m_names.size(); ++i)
        if (rect(i).contains(e->position().toPoint()))
            return setCurrent(i);
}
void Tabs::mouseMoveEvent(QMouseEvent *e)
{
    int h = -1;
    for (int i = 0; i < m_names.size(); ++i)
        if (rect(i).contains(e->position().toPoint()))
            h = i;
    if (h != m_hover)
        m_hover = h, update();
}
void Tabs::leaveEvent(QEvent *) { m_hover = -1, update(); }

// ---------------------------------------------------------------- the parts of the window

namespace
{
/// The light blue strips above and below the library
class Strip : public QWidget
{
public:
    Strip(bool top) : m_top(top) {}

protected:
    void paintEvent(QPaintEvent *) override
    {
        Look::dark = isDark(this);
        QPainter p(this);
        QLinearGradient g(0, 0, 0, height());
        if (m_top)
            g.setColorAt(0, c(0xf4f9fe)), g.setColorAt(1, c(0xdfeaf6));
        else
            g.setColorAt(0, c(0xf7fbff)), g.setColorAt(.45, c(0xe2ecf7)), g.setColorAt(.46, c(0xd3e1f1)), g.setColorAt(1, c(0xe4eef9));
        p.fillRect(rect(), g);
        if (!m_top)
            p.fillRect(0, 0, width(), 1, c(0xa9bfd8));
    }

private:
    bool m_top;
};

class NavDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &o, const QModelIndex &) const override { return {100, qMax(23, o.fontMetrics.height() + 7)}; }
};
}

static QString spotData(const Spot &s) { return s.kind + '\n' + s.key; }
static Spot spotOf(const QVariant &v)
{
    const auto t = v.toString();
    const int i = t.indexOf('\n');
    return {t.left(i), t.mid(i + 1)};
}

MainWindow::MainWindow()
{
    setAttribute(Qt::WA_DeleteOnClose);
    setAcceptDrops(true);
    setWindowTitle(App::self()->info().name);
    build();
    makeActions();
    m_searchLater.setSingleShot(true), m_searchLater.setInterval(250);
    connect(&m_searchLater, &QTimer::timeout, this, &MainWindow::fill);
    m_fillLater.setSingleShot(true), m_fillLater.setInterval(30);
    connect(&m_fillLater, &QTimer::timeout, this, &MainWindow::fill);
    auto *lib = Library::self();
    connect(lib, &Library::changed, &m_fillLater, qOverload<>(&QTimer::start));
    connect(lib, &Library::playlistsChanged, this, &MainWindow::fillNav);
    connect(lib, &Library::playlistsChanged, &m_fillLater, qOverload<>(&QTimer::start));
    connect(lib, &Library::coversChanged, this, &MainWindow::updateBar);
    auto *k = Player::self();
    for (auto s : {&Player::currentChanged, &Player::stateChanged, &Player::listChanged, &Player::modeChanged, &Player::volumeChanged})
        connect(k, s, this, &MainWindow::updateActions);
    connect(k, &Player::currentChanged, this, &MainWindow::updateBar);
    connect(k, &Player::listChanged, this, &MainWindow::updateBar);
    connect(k, &Player::stateChanged, this, &MainWindow::updateBar);
    connect(k, &Player::stateChanged, this, &MainWindow::keepAwake);
    connect(k, &Player::currentChanged, this, &MainWindow::keepAwake);
    connect(k, &Player::positionChanged, this, [this, k](qint64 ms) {
        m_seek->setRange(k->duration());
        m_seek->setValue(ms);
        m_time->setText(k->stopped() ? lengthText(int(k->duration() / 1000)) : lengthText(int(ms / 1000)));
    });
    connect(m_seek, &SeekBar::moved, k, &Player::seek);
    connect(k, &Player::failed, this, [this](const Track &t, const QString &why, bool format, bool skipped) {
        m_failures.push_back({t, why, format, skipped});
        if (m_failures.size() == 1)
            explain();
    }, Qt::QueuedConnection);
    startRemote(this);
    setFrame(true, true);
    setStartSize({980, 660});
    lib->refresh();
    fillNav();
    go({}, false);
    updateBar();
    updateActions();
    qApp->installEventFilter(this);
}

void MainWindow::build()
{
    m_stack = new QStackedWidget;
    setCentralWidget(m_stack);
    auto *library = new QWidget;
    auto *all = new QVBoxLayout(library);
    all->setContentsMargins(0, 0, 0, 0);
    all->setSpacing(0);
    m_menus = new QMenuBar;
    m_menus->setNativeMenuBar(false);
    all->addWidget(m_menus);
    // the path and the tabs
    auto *top = new Strip(true);
    auto *t = new QHBoxLayout(top);
    t->setContentsMargins(8, 5, 0, 0);
    t->setSpacing(4);
    m_back = new OrbButton(true, 26), m_forward = new OrbButton(false, 26);
    m_back->setToolTip("Back"), m_forward->setToolTip("Forward");
    connect(m_back, &QAbstractButton::clicked, this, [this] { step(-1); });
    connect(m_forward, &QAbstractButton::clicked, this, [this] { step(1); });
    m_crumbs = new Crumbs;
    connect(m_crumbs, &Crumbs::go, this, [this](const QVariant &v) { go(spotOf(v)); });
    m_tabs = new Tabs({"Play", "Sync"});
    t->addWidget(m_back);
    t->addWidget(m_forward);
    t->addSpacing(6);
    t->addWidget(m_crumbs, 1);
    t->addWidget(m_tabs, 0, Qt::AlignBottom);
    all->addWidget(top);
    // the library and the list
    auto *middle = new QHBoxLayout;
    middle->setSpacing(0);
    auto *left = new QVBoxLayout;
    left->setSpacing(0);
    m_bar = new CommandBar;
    left->addWidget(m_bar);
    auto *split = new QHBoxLayout;
    split->setSpacing(0);
    m_nav = new QTreeWidget;
    m_nav->setHeaderHidden(true);
    m_nav->setFrameShape(QFrame::NoFrame);
    m_nav->setFixedWidth(176);
    m_nav->setIndentation(14);
    m_nav->setItemDelegate(new NavDelegate(m_nav));
    m_nav->setMouseTracking(true);
    m_nav->setAnimated(true);
    m_nav->setExpandsOnDoubleClick(false);
    m_nav->setContextMenuPolicy(Qt::CustomContextMenu);
    m_nav->setAcceptDrops(true);
    m_nav->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    connect(m_nav, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *i) { go(spotOf(i->data(0, Qt::UserRole))); });
    connect(m_nav, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *i) {
        const auto s = spotOf(i->data(0, Qt::UserRole));
        if (s.kind == "playlist")
            playNow(songs(s), -1, playlist(s.key).name);
        else
            go(s);
    });
    connect(m_nav, &QWidget::customContextMenuRequested, this, [this](const QPoint &p) { navMenu(p); });
    split->addWidget(m_nav);
    auto *line = new QFrame;
    line->setFrameShape(QFrame::VLine);
    line->setFixedWidth(1);
    line->setStyleSheet("background: palette(midlight); border: none");
    split->addWidget(line);
    m_pages = new QStackedWidget;
    m_tracks = new TrackView, m_tiles = new TileView;
    m_pages->addWidget(m_tracks);
    m_pages->addWidget(m_tiles);
    split->addWidget(m_pages, 1);
    left->addLayout(split, 1);
    middle->addLayout(left, 1);
    m_list = new ListPane;
    middle->addWidget(m_list);
    all->addLayout(middle, 1);
    connect(m_tabs, &Tabs::changed, this, [this](int i) { m_list->setSync(i == 1); });
    connect(m_tracks, &TrackView::play, this, [this](const QList<Track> &l, int at) {
        const auto s = m_search->text().isEmpty() ? m_spot : Spot();
        playNow(l, at, s.kind == "playlist" && l.size() == m_tracks->all().size() ? playlist(s.key).name : QString());
    });
    connect(m_tracks, &TrackView::menu, this, [this](const QPoint &p) { tracksMenu(p, m_tracks->selected()); });
    connect(m_tracks, &TrackView::remove, this, [this] { a_delete->trigger(); });
    connect(m_tracks, &TrackView::selectionChanged, this, &MainWindow::updateActions, Qt::QueuedConnection);
    connect(m_tiles, &TileView::picked, this, &MainWindow::updateActions, Qt::QueuedConnection);
    connect(m_tiles, &TileView::menu, this, &MainWindow::tilesMenu);
    connect(m_tiles, &TileView::open, this, [this](const Tile &t) {
        if (t.kind != Track::Music)
            return open(t.covers.value(0));
        go(spotOf(t.key));
    });
    connect(m_list, &ListPane::menu, this, &MainWindow::listMenu);
    connect(m_list, &ListPane::resume, this, [this] { resume(); });
    m_list->offerLast(!App::config("LastList").readEntry("Files", QStringList()).isEmpty());
    // the buttons
    auto *bottom = new Strip(false);
    auto *b = new QVBoxLayout(bottom);
    b->setContentsMargins(0, 0, 0, 5);
    b->setSpacing(0);
    m_seek = new SeekBar;
    b->addWidget(m_seek);
    auto *row = new QHBoxLayout;
    row->setContentsMargins(12, 0, 10, 0);
    auto *now = new QWidget;
    auto *n = new QHBoxLayout(now);
    n->setContentsMargins(0, 0, 0, 0);
    n->setSpacing(9);
    m_cover = new QLabel;
    m_cover->setFixedSize(44, 44);
    auto *words = new QVBoxLayout;
    words->setSpacing(0);
    m_title = label({}, 1, QColor(0, 0, 0), false), m_time = label({}, 1, QColor(0x52647c), false);
    m_title->setTextFormat(Qt::PlainText);
    m_title->setMaximumWidth(210);
    words->addStretch(1), words->addWidget(m_title), words->addWidget(m_time), words->addStretch(1);
    n->addWidget(m_cover);
    n->addLayout(words, 1);
    now->setFixedWidth(280);
    row->addWidget(now);
    row->addStretch(1);
    row->addWidget(new Transport(false));
    row->addStretch(1);
    auto *end = new QWidget;
    end->setFixedWidth(280);
    auto *x = new QHBoxLayout(end);
    x->setContentsMargins(0, 0, 0, 0);
    x->addStretch(1);
    auto *change = new SignButton(Sign::NowPlaying, "Switch to Now Playing (Ctrl+3)", false, end, 32);
    connect(change, &SignButton::tapped, this, &MainWindow::showNow);
    x->addWidget(change);
    row->addWidget(end);
    b->addLayout(row);
    all->addWidget(bottom);
    m_stack->addWidget(library);
    m_now = new NowPlaying;
    m_stack->addWidget(m_now);
    m_now->setMinimumSize(300, 200);
    turn(0);
    connect(m_now, &NowPlaying::library, this, &MainWindow::showLibrary);
    connect(m_now, &NowPlaying::fullScreen, this, [this] { screen(!isFullScreen()); });
    connect(m_now, &NowPlaying::menu, this, &MainWindow::nowMenu);
}

void MainWindow::makeActions()
{
    auto *k = Player::self();
    const auto make = [this](const QString &text, const QList<QKeySequence> &keys, const std::function<void()> &f, const QString &pic = {}) {
        auto *a = new QAction(text, this);
        a->setShortcuts(keys);
        a->setShortcutContext(Qt::WindowShortcut);
        if (!pic.isEmpty())
            a->setIcon(icon(pic));
        connect(a, &QAction::triggered, this, f);
        addAction(a);
        return a;
    };
    a_open = make("Open...", {QKeySequence("Ctrl+O")}, [this] { openFiles(); }, "document-open");
    a_address = make("Open URL...", {QKeySequence("Ctrl+U")}, [this] { openAddress(); });
    a_save = make("Save Now Playing List", {QKeySequence("Ctrl+Shift+L")}, [this] { m_list->saveList(); }, "document-save");
    a_new = make("Create Playlist", {QKeySequence("Ctrl+N")}, [this] { newPlaylist(); });
    a_auto = make("Create Auto Playlist", {}, [this] {
        QString name;
        QJsonObject o;
        if (editRules(this, &name, &o))
            Library::self()->saveRules(name, o);
    });
    a_close = make("Exit", {QKeySequence("Ctrl+W"), QKeySequence("Ctrl+Q")}, [this] { close(); });
    a_library = make("Library", {QKeySequence("Ctrl+1")}, [this] { showLibrary(); });
    a_nowPlaying = make("Now Playing", {QKeySequence("Ctrl+3"), QKeySequence("Ctrl+2")}, [this] { showNow(); });
    const auto pane = [&](const QString &text, const QString &key, bool on, const QList<QKeySequence> &keys, const std::function<void(bool)> &show) {
        auto *a = make(text, keys, {});
        a->disconnect(this);
        a->setCheckable(true);
        a->setChecked(App::config("Layout").readEntry(key, on));
        connect(a, &QAction::toggled, this, [key, show](bool on) {
            App::config("Layout").writeEntry(key, on);
            show(on);
        });
        show(a->isChecked());
        return a;
    };
    a_menuBar = pane("Show menu bar", "MenuBar", false, {QKeySequence("Ctrl+M")}, [this](bool on) { m_menus->setVisible(on); });
    a_navPane = pane("Show navigation pane", "NavigationPane", true, {}, [this](bool on) { m_nav->setVisible(on); });
    a_listPane = pane("Show list", "List", true, {}, [this](bool on) { m_list->setVisible(on), m_tabs->setVisible(on); });
    a_full = make("Full screen", {QKeySequence("Alt+Return"), QKeySequence("Alt+Enter"), QKeySequence("F11")}, [this] { screen(!isFullScreen()); });
    a_refresh = make("Refresh", {QKeySequence("F5")}, [] { Library::self()->refresh(); });
    a_play = make("Play", {QKeySequence("Ctrl+P")}, [this, k] {
        if (k->list().isEmpty() && !chosen().isEmpty())
            playNow(chosen(), 0);
        else
            k->toggle();
    });
    a_stop = make("Stop", {QKeySequence("Ctrl+S")}, [k] { k->stop(); });
    a_previous = make("Previous", {QKeySequence("Ctrl+B")}, [k] { k->previous(); });
    a_next = make("Next", {QKeySequence("Ctrl+F")}, [k] { k->next(); });
    a_rewind = make("Rewind", {QKeySequence("Ctrl+Shift+B")}, [k] { k->seek(k->position() - 10000); });
    a_forward = make("Fast Forward", {QKeySequence("Ctrl+Shift+F")}, [k] { k->seek(k->position() + 10000); });
    a_shuffle = make("Shuffle", {QKeySequence("Ctrl+H")}, [k] { k->setShuffle(!k->shuffle()); });
    a_repeat = make("Repeat", {QKeySequence("Ctrl+T")}, [k] { k->setRepeat(!k->repeat()); });
    auto *speeds = new QActionGroup(this);
    a_slow = make("Slow", {QKeySequence("Ctrl+Shift+S")}, [k] { k->setRate(.5); });
    a_normal = make("Normal", {QKeySequence("Ctrl+Shift+N")}, [k] { k->setRate(1); });
    a_fast = make("Fast", {QKeySequence("Ctrl+Shift+G")}, [k] { k->setRate(1.4); });
    for (auto *a : {a_shuffle, a_repeat, a_slow, a_normal, a_fast})
        a->setCheckable(true);
    for (auto *a : {a_slow, a_normal, a_fast})
        speeds->addAction(a);
    a_up = make("Up", {QKeySequence("F9"), QKeySequence("Ctrl+Up")}, [k] { k->setVolume(k->volume() + 5); });
    a_down = make("Down", {QKeySequence("F8"), QKeySequence("Ctrl+Down")}, [k] { k->setVolume(k->volume() - 5); });
    a_mute = make("Mute", {QKeySequence("F7")}, [k] { k->setMuted(!k->muted()); });
    a_mute->setCheckable(true);
    a_options = make("Options...", {}, [this] {
        showOptions(this, [this](const QString &name) { manage(name); });
    });
    a_info = make("Edit info...", {QKeySequence("F2")}, [this] {
        if (m_spot.kind == "playlist" && chosen().isEmpty())
            return rename(playlist(m_spot.key));
        editInfo(chosen());
    });
    a_properties = make("Properties", {QKeySequence("Alt+P")}, [this] {
        if (const auto l = chosen(); !l.isEmpty())
            properties(l.first());
    });
    a_delete = make("Delete", {}, [this] {
        const auto l = chosen();
        if (m_spot.kind == "playlist" && m_search->text().isEmpty()) {
            const auto p = playlist(m_spot.key);
            if (p.automatic())
                return;
            auto all = m_tracks->all();
            for (const auto &t : l)
                all.removeAt(int(std::find_if(all.begin(), all.end(), [&](const Track &x) { return x.file == t.file; }) - all.begin()));
            Library::self()->save(p.name, all);
        } else if (m_tiles->isVisible() && m_spot.kind == "playlists") {
            for (const auto &t : m_tiles->selected())
                remove(playlist(spotOf(t.key).key));
        } else
            deleteFiles(l);
    });
    auto *modes = new QActionGroup(this);
    a_albums = make("Albums with covers", {}, [this] { App::config("Layout").writeEntry("Details", false), fill(); });
    a_details = make("Details", {}, [this] { App::config("Layout").writeEntry("Details", true), fill(); });
    for (auto *a : {a_albums, a_details})
        a->setCheckable(true), modes->addAction(a);
    (App::config("Layout").readEntry("Details", false) ? a_details : a_albums)->setChecked(true);
    a_fill = make("Fill the window", {}, [] {});
    a_fill->setCheckable(true);
    connect(a_fill, &QAction::toggled, m_now, &NowPlaying::setFill);
    m_visuals = new QActionGroup(this);
    for (const auto &[id, name] : Visual::kinds()) {
        auto *a = m_visuals->addAction(name);
        a->setCheckable(true);
        a->setChecked(m_now->visual()->kind() == id);
        connect(a, &QAction::triggered, this, [this, id = id] { m_now->visual()->setKind(id); });
    }

    // the menus
    auto *file = m_menus->addMenu("&File");
    file->addActions({a_open, a_address});
    file->addSeparator();
    file->addActions({a_new, a_auto, a_save});
    file->addSeparator();
    file->addActions({a_info, a_properties, a_delete});
    file->addSeparator();
    file->addAction(a_close);
    auto *view = m_menus->addMenu("&View");
    view->addActions({a_library, a_nowPlaying});
    view->addSeparator();
    view->addActions({a_menuBar, a_navPane, a_listPane});
    view->addSeparator();
    view->addActions({a_albums, a_details});
    view->addSeparator();
    view->addMenu("Visualizations")->addActions(m_visuals->actions());
    fillVideoMenu(view->addMenu("Video size"));
    view->addActions({a_full, a_refresh});
    auto *play = m_menus->addMenu("&Play");
    play->addActions({a_play, a_stop});
    play->addSeparator();
    play->addActions({a_previous, a_next, a_rewind, a_forward});
    play->addSeparator();
    play->addMenu("Play speed")->addActions({a_slow, a_normal, a_fast});
    play->addActions({a_shuffle, a_repeat});
    play->addSeparator();
    auto *sound = play->addMenu("Audio track"), *words = play->addMenu("Subtitles");
    connect(sound, &QMenu::aboutToShow, this, [this, sound] { fillTrackMenu(sound, false); });
    connect(words, &QMenu::aboutToShow, this, [this, words] { fillTrackMenu(words, true); });
    play->addMenu("Volume")->addActions({a_up, a_down, a_mute});
    auto *tools = m_menus->addMenu("&Tools");
    auto *libraries = new QMenu("Manage libraries", this);
    for (const QString name : {"Music", "Videos", "Pictures"})
        libraries->addAction(icon("folder-" + name.toLower()), name, this, [this, name] { manage(name); });
    tools->addMenu(libraries);
    tools->addSeparator();
    tools->addAction(a_options);
    auto *help = m_menus->addMenu("&Help");
    help->addAction("Media Player Help", QKeySequence("F1"), this, [] { Lin09::help("mediaplayer"); });
    help->addSeparator();
    help->addAction("About Media Player", this, [this] { about(this); });

    // the bar
    auto *organize = new QMenu(this);
    organize->addMenu(libraries);
    auto *layout = organize->addMenu("Layout");
    layout->addActions({a_navPane, a_listPane, a_menuBar});
    organize->addSeparator();
    organize->addActions({a_info, a_properties, a_delete});
    organize->addSeparator();
    organize->addActions({a_open, a_address});
    organize->addSeparator();
    organize->addActions({a_options, a_close});
    m_bar->addMenu("Organize", organize);
    auto *create = new QMenu(this);
    create->addActions({a_new, a_auto});
    m_bar->addMenu("Create playlist", create);
    m_bar->addStretch();
    auto *modesMenu = new QMenu(this);
    modesMenu->addActions({a_albums, a_details});
    m_viewButton = m_bar->addMenu({}, modesMenu, icon("view-list-icons"));
    m_viewButton->setToolTip("View options");
    m_search = new SearchBox("Search");
    m_search->setFixedWidth(200);
    m_bar->addWidget(m_search);
    m_bar->addHelp("mediaplayer");
    connect(m_search, &QLineEdit::textChanged, this, [this] { m_searchLater.start(); });
    auto *find = make("Search", {QKeySequence("Ctrl+E")}, [this] {
        showLibrary();
        m_search->setFocus();
        m_search->selectAll();
    });
    Q_UNUSED(find)
    m_crumbs->fillMenu = [this](const QVariant &v, QMenu *m) {
        const auto s = v.isValid() ? spotOf(v) : Spot{"", ""};
        const auto put = [&](const QString &text, const Spot &to) {
            auto *a = m->addAction(text, this, [this, to] { go(to); });
            a->setCheckable(true);
            a->setChecked(to == m_spot);
        };
        if (s.kind == "")
            put("Music", {"music", ""}), put("Videos", {"videos", ""}), put("Pictures", {"pictures", ""}), put("Playlists", {"playlists", ""});
        else if (s.kind == "music")
            put("All music", {"music", ""}), put("Artist", {"artists", ""}), put("Album", {"albums", ""}), put("Genre", {"genres", ""});
        else if (s.kind == "playlists")
            for (const auto &p : Library::self()->playlists())
                put(p.name, {"playlist", p.file});
        else {
            QStringList l;
            for (const auto &t : Library::self()->tracks(Track::Music))
                l << (s.kind == "artists" ? t.by() : s.kind == "genres" ? t.genre : t.albumKey());
            l.removeDuplicates();
            l.sort(Qt::CaseInsensitive);
            for (const auto &x : l.mid(0, 60))
                put(x.section('\n', -1), {s.kind.chopped(1), x});
        }
    };
}

void MainWindow::fillVideoMenu(QMenu *m)
{
    m->clear();
    const auto size = [this](qreal f) {
        const auto s = m_now->videoSize();
        if (!s.isValid() || s.isEmpty())
            return;
        showNow();
        if (isFullScreen())
            screen(false);
        const auto extra = QMainWindow::size() - m_now->size();
        resize((QSizeF(s) * f / devicePixelRatio()).toSize() + extra);
    };
    for (const auto &[text, f] : {std::pair("50%", .5), {"100%", 1.0}, {"200%", 2.0}})
        m->addAction(text, this, [size, f] { size(f); });
    m->addSeparator();
    m->addAction(a_fill);
}

void MainWindow::fillTrackMenu(QMenu *m, bool subtitles)
{
    m->clear();
    auto *media = Player::self()->media();
    const auto l = subtitles ? media->subtitleTracks() : media->audioTracks();
    const int now = subtitles ? media->activeSubtitleTrack() : media->activeAudioTrack();
    auto *g = new QActionGroup(m);
    const auto put = [&](const QString &text, int i) {
        auto *a = m->addAction(text, m, [media, subtitles, i] { subtitles ? media->setActiveSubtitleTrack(i) : media->setActiveAudioTrack(i); });
        a->setCheckable(true);
        a->setChecked(i == now);
        g->addAction(a);
    };
    if (subtitles && !l.isEmpty())
        put("Off", -1);
    for (int i = 0; i < l.size(); ++i) {
        const auto language = l[i].stringValue(QMediaMetaData::Language), title = l[i].stringValue(QMediaMetaData::Title);
        put(!title.isEmpty() ? title : !language.isEmpty() ? language : QString("Track %1").arg(i + 1), i);
    }
    if (l.isEmpty())
        m->addAction("None available")->setEnabled(false);
}

// ---------------------------------------------------------------- the library

QList<Track> MainWindow::songs(const Spot &s) const
{
    auto *lib = Library::self();
    if (s.kind == "playlist")
        return lib->load(playlist(s.key));
    const auto &all = lib->tracks(s.kind == "videos" ? Track::Video : s.kind == "pictures" ? Track::Picture : Track::Music);
    QList<Track> l;
    for (const auto &t : all)
        if ((s.kind != "artist" || t.by() == s.key || t.artist == s.key) && (s.kind != "album" || t.albumKey() == s.key) && (s.kind != "genre" || t.genre == s.key))
            l << t;
    return l;
}

Library::Playlist MainWindow::playlist(const QString &file) const
{
    for (const auto &p : Library::self()->playlists())
        if (p.file == file)
            return p;
    return {QFileInfo(file).completeBaseName(), file};
}

QList<Track> MainWindow::chosen() const
{
    if (m_stack->currentIndex() == 1)
        return Player::self()->current().exists() ? QList<Track>{Player::self()->current()} : QList<Track>();
    if (m_pages->currentWidget() == m_tracks)
        return m_tracks->selected();
    QList<Track> l;
    for (const auto &t : m_tiles->selected())
        l << (t.kind == Track::Music ? songs(spotOf(t.key)) : t.covers);
    return l;
}

void MainWindow::go(const Spot &s, bool remember)
{
    if (remember && s == m_spot && m_search->text().isEmpty())
        return;
    if (remember && !(s == m_spot))
        m_past << m_spot, m_future.clear();
    m_spot = s;
    m_searchLater.stop();
    {
        const QSignalBlocker b(m_search);
        m_search->clear();
    }
    fill();
    for (QTreeWidgetItemIterator i(m_nav); *i; ++i)
        if (const auto x = spotOf((*i)->data(0, Qt::UserRole)); x == s || (s.kind == "artist" && x.kind == "artists") || (s.kind == "album" && x.kind == "albums") || (s.kind == "genre" && x.kind == "genres"))
            m_nav->setCurrentItem(*i);
    if (s.kind == "playlists")
        m_nav->currentItem()->setExpanded(true);
}

void MainWindow::step(int by)
{
    auto &from = by < 0 ? m_past : m_future, &to = by < 0 ? m_future : m_past;
    if (from.isEmpty())
        return;
    to << m_spot;
    go(from.takeLast(), false);
}

void MainWindow::fillNav()
{
    const QSignalBlocker b(m_nav);
    const bool first = !m_nav->topLevelItemCount();
    const bool open = !first && m_nav->topLevelItem(0)->isExpanded();
    m_nav->setAnimated(false);
    m_nav->clear();
    const auto put = [&](QTreeWidgetItem *in, const QString &text, const QString &pic, const Spot &s) {
        auto *i = in ? new QTreeWidgetItem(in) : new QTreeWidgetItem(m_nav);
        i->setText(0, text);
        i->setIcon(0, icon(pic));
        i->setData(0, Qt::UserRole, spotData(s));
        if (s == m_spot)
            m_nav->setCurrentItem(i);
        return i;
    };
    auto *lists = put(nullptr, "Playlists", "view-media-playlist", {"playlists", ""});
    for (const auto &p : Library::self()->playlists())
        put(lists, p.name, p.automatic() ? "media-playlist-automatic" : "view-media-playlist", {"playlist", p.file});
    lists->setExpanded(first || open);
    auto *music = put(nullptr, "Music", "folder-music", {"music", ""});
    put(music, "Artist", "view-media-artist", {"artists", ""});
    put(music, "Album", "view-media-album", {"albums", ""});
    put(music, "Genre", "view-media-genre", {"genres", ""});
    music->setExpanded(true);
    put(nullptr, "Videos", "folder-videos", {"videos", ""});
    put(nullptr, "Pictures", "folder-pictures", {"pictures", ""});
    if (!m_nav->currentItem())
        for (QTreeWidgetItemIterator i(m_nav); *i; ++i)
            if (spotOf((*i)->data(0, Qt::UserRole)).kind == m_spot.kind + "s")
                m_nav->setCurrentItem(*i);
    m_nav->setAnimated(true);
}

void MainWindow::fill()
{
    auto *lib = Library::self();
    const auto &s = m_spot;
    const auto words = m_search->text().simplified().split(' ', Qt::SkipEmptyParts);
    const auto has = [&](const QString &text) { return std::all_of(words.begin(), words.end(), [&](const QString &w) { return text.contains(w, Qt::CaseInsensitive); }); };
    const auto matches = [&](const Track &t) { return has(t.title + ' ' + t.artist + ' ' + t.albumArtist + ' ' + t.album + ' ' + t.genre); };
    const bool searching = !words.isEmpty();
    // the path
    QList<Crumb> path{{"Library", spotData({"music", ""})}};
    const bool lists = s.kind.startsWith("playlist");
    if (s.kind == "videos")
        path << Crumb{"Videos", spotData(s)};
    else if (s.kind == "pictures")
        path << Crumb{"Pictures", spotData(s)};
    else if (lists) {
        path << Crumb{"Playlists", spotData({"playlists", ""})};
        if (s.kind == "playlist")
            path << Crumb{playlist(s.key).name, spotData(s)};
    } else {
        path << Crumb{"Music", spotData({"music", ""})};
        if (s.kind == "music")
            path << Crumb{"All music", spotData(s)};
        else {
            const auto root = s.kind.endsWith('s') ? s.kind : s.kind + "s";
            path << Crumb{root == "artists" ? "Artist" : root == "albums" ? "Album" : "Genre", spotData({root, ""})};
            if (root != s.kind)
                path << Crumb{s.key.section('\n', -1), spotData(s)};
        }
    }
    if (searching)
        path << Crumb{"Search results", {}};
    m_crumbs->set(path);
    const QString nothing = searching ? "No items match your search." : lib->busy() ? "Looking for your music..." : "";
    // tiles or songs
    const bool pictures = s.kind == "videos" || s.kind == "pictures";
    if (pictures || (!searching && s.kind.endsWith('s'))) {
        QList<Tile> l;
        if (pictures) {
            for (const auto &t : songs(s))
                if (!searching || matches(t))
                    l << Tile{t.file, t.title, s.kind == "videos" ? lengthText(t.seconds) : t.year ? QString::number(t.year) : QString(), {t}, t.kind};
        } else if (s.kind == "playlists") {
            for (const auto &p : lib->playlists()) {
                const auto t = lib->load(p);
                QList<Track> covers;
                QSet<QString> seen;
                for (const auto &x : t)
                    if (!seen.contains(x.albumKey()) && covers.size() < 3)
                        seen << x.albumKey(), covers << x;
                l << Tile{spotData({"playlist", p.file}), p.name, QString("%1 song%2").arg(t.size()).arg(t.size() == 1 ? "" : "s"), covers, Track::Music, true};
            }
        } else {
            QHash<QString, int> at, count;
            QHash<QString, QSet<QString>> albums;
            for (const auto &t : lib->tracks(Track::Music)) {
                const auto key = s.kind == "artists" ? t.by() : s.kind == "genres" ? t.genre : t.albumKey();
                if (!at.contains(key)) {
                    at[key] = l.size();
                    l << Tile{spotData({s.kind.chopped(1), key}), key.section('\n', -1), {}, {}, Track::Music};
                }
                ++count[key];
                if (!albums[key].contains(t.albumKey())) {
                    albums[key] << t.albumKey();
                    if (l[at[key]].covers.size() < 3)
                        l[at[key]].covers << t;
                }
            }
            for (auto i = at.cbegin(); i != at.cend(); ++i)
                l[*i].sub = s.kind == "albums" ? l[*i].covers.first().by() : QString("%1 song%2").arg(count[i.key()]).arg(count[i.key()] == 1 ? "" : "s");
            std::sort(l.begin(), l.end(), [](const Tile &a, const Tile &b) { return a.title.localeAwareCompare(b.title) < 0; });
        }
        m_tiles->show(l, !nothing.isEmpty() ? nothing : s.kind == "playlists" ? "There are no playlists yet. Choose \"Create playlist\", or drag songs to the list at the right and save it." : s.kind == "videos" ? "There are no videos in your Videos library. Put some into your Videos folder, or choose Organize, Manage libraries to add another folder." : s.kind == "pictures" ? "There are no pictures in your Pictures library. Put some into your Pictures folder, or choose Organize, Manage libraries to add another folder." : "There is no music in your Music library.");
        m_pages->setCurrentWidget(m_tiles);
    } else {
        QList<Track> l;
        if (searching && s.kind != "playlist") {
            for (const auto &t : lib->tracks(Track::Music))
                if (matches(t))
                    l << t;
        } else
            for (const auto &t : songs(s))
                if (!searching || matches(t))
                    l << t;
        m_tracks->show(l, a_details->isChecked() || s.kind == "playlist" ? TrackView::Details : TrackView::Albums, !nothing.isEmpty() ? nothing : s.kind == "playlist" ? playlist(s.key).automatic() ? "No song in your library matches this auto playlist at the moment." : "This playlist is empty. Drag songs onto its name at the left." : "There is no music in your Music library. Put some into your Music folder, or choose Organize, Manage libraries to add another folder.");
        m_pages->setCurrentWidget(m_tracks);
    }
    m_viewButton->setEnabled(m_pages->currentWidget() == m_tracks && s.kind != "playlist");
    m_back->setEnabled(!m_past.isEmpty()), m_forward->setEnabled(!m_future.isEmpty());
    updateActions();
}

void MainWindow::updateActions()
{
    auto *k = Player::self();
    const auto l = chosen();
    const bool list = !k->list().isEmpty(), files = std::any_of(l.begin(), l.end(), [](const Track &t) { return t.local(); });
    a_play->setText(k->playing() ? "Pause" : "Play");
    a_play->setEnabled(list || !l.isEmpty());
    a_stop->setEnabled(!k->stopped()), a_previous->setEnabled(list), a_next->setEnabled(k->canNext());
    a_rewind->setEnabled(!k->stopped()), a_forward->setEnabled(!k->stopped());
    a_shuffle->setChecked(k->shuffle()), a_repeat->setChecked(k->repeat()), a_mute->setChecked(k->muted());
    (k->rate() < .9 ? a_slow : k->rate() > 1.1 ? a_fast : a_normal)->setChecked(true);
    a_save->setEnabled(list);
    a_info->setEnabled(files && m_spot.kind != "pictures" && m_spot.kind != "playlists");
    a_properties->setEnabled(l.size() == 1 && files);
    a_delete->setEnabled(!l.isEmpty() || (m_spot.kind == "playlists" && !m_tiles->selected().isEmpty()));
    a_delete->setText(m_spot.kind == "playlist" ? "Remove from list" : "Delete");
    a_nowPlaying->setChecked(m_stack->currentIndex() == 1);
}

void MainWindow::updateBar()
{
    auto *k = Player::self();
    const auto t = k->current();
    m_cover->setVisible(t.exists()), m_time->setVisible(t.exists());
    m_title->setText(QFontMetrics(m_title->font()).elidedText(t.title, Qt::ElideRight, 206));
    m_title->setToolTip(t.exists() ? t.title + "\n" + t.artist : QString());
    if (t.exists()) {
        const auto pic = Library::self()->cover(t, 44, devicePixelRatio());
        m_cover->setPixmap(pic);
        if (k->stopped())
            m_time->setText(lengthText(t.seconds));
    }
    m_seek->setRange(k->duration());
    // the frame names the song in Now Playing, and the taskbar everywhere
    setWindowTitle(t.exists() && !k->stopped() && m_stack->currentIndex() == 1 ? t.title + " - " + App::self()->info().name : App::self()->info().name);
}

/// The screen stays on while a video plays
void MainWindow::keepAwake()
{
    auto *k = Player::self();
    const bool on = k->playing() && k->isVideo() && App::config("Player").readEntry("Awake", true);
    if (on == bool(m_cookie))
        return;
    const Bus b{"org.freedesktop.ScreenSaver", "/ScreenSaver", true};
    if (on) {
        const QDBusReply<uint> r = b.call("org.freedesktop.ScreenSaver", "Inhibit", {QString("org.lin09.mediaplayer"), QString("Playing a video")}, 2000);
        m_cookie = r.isValid() ? r.value() : 0;
    } else
        b.call("org.freedesktop.ScreenSaver", "UnInhibit", {std::exchange(m_cookie, 0)}, 2000);
}

// ---------------------------------------------------------------- playing

void MainWindow::playNow(const QList<Track> &l, int at, const QString &name)
{
    if (!l.isEmpty())
        Player::self()->setList(l, at, name);
}

void MainWindow::open(const Track &t)
{
    if (t.kind == Track::Picture) {
        if (!run("lin09-photoviewer", {t.file})) // turned off
            QDesktopServices::openUrl(QUrl::fromLocalFile(t.file));
        return;
    }
    playNow(songs({"videos", ""}), 0);
    const auto &l = Player::self()->list();
    for (int i = 0; i < l.size(); ++i)
        if (l[i].file == t.file)
            Player::self()->play(i);
    showNow();
}

void MainWindow::openFiles()
{
    const auto l = QFileDialog::getOpenFileNames(this, "Open", QStandardPaths::writableLocation(QStandardPaths::MusicLocation), "Music and videos (*.mp3 *.m4a *.aac *.flac *.ogg *.oga *.opus *.wav *.wma *.mka *.mp4 *.m4v *.mkv *.webm *.avi *.mov *.mpg *.mpeg *.ogv *.wmv *.flv *.ts *.3gp *.m3u *.m3u8);;All files (*)");
    QList<Track> t;
    for (const auto &f : l)
        t << tracksIn(f);
    playNow(t, 0);
}

void MainWindow::openAddress()
{
    Dialog d(this, "Open URL");
    d.setMinimumWidth(440);
    d.body()->addWidget(label("Type the address of a radio station, a song or a video on the Internet:"));
    auto *e = new QLineEdit;
    d.body()->addWidget(e);
    d.addButton("OK", true);
    d.addButton("Cancel");
    if (d.choose() != 0 || e->text().trimmed().isEmpty())
        return;
    const auto u = QUrl::fromUserInput(e->text().trimmed(), QDir::homePath(), QUrl::AssumeLocalFile);
    playNow(u.isLocalFile() ? tracksIn(u.toLocalFile()) : QList<Track>{Library::self()->track(u.toString())}, 0);
}

void MainWindow::start(const QStringList &args, const QString &dir)
{
    QList<Track> l;
    auto *lib = Library::self();
    for (const auto &f : App::self()->files(args, dir))
        l << (QUrl(f).isLocalFile() ? tracksIn(QUrl(f).toLocalFile()) : f.startsWith('/') ? tracksIn(f) : QList<Track>{lib->track(f)});
    const auto later = [this, lib](const std::function<void()> &f) {
        if (!lib->tracks(Track::Music).isEmpty() || !lib->busy())
            return f();
        connect(lib, &Library::changed, this, f, Qt::ConnectionType(Qt::SingleShotConnection));
    };
    if (args.contains("--play-all") || args.contains("--shuffle-all"))
        return later([this, lib, mix = args.contains("--shuffle-all")] {
            if (mix)
                Player::self()->setShuffle(true);
            playNow(lib->tracks(Track::Music), mix ? -1 : 0);
        });
    if (args.contains("--resume")) // with a file: the list goes on with this one
        resume(l.value(0).file);
    else if (!l.isEmpty())
        playNow(l, 0);
    if (!l.isEmpty() && (App::config("Player").readEntry("NowOnOpen", true) || l.first().kind == Track::Video))
        showNow();
}

void MainWindow::keepList()
{
    auto *k = Player::self();
    auto g = App::config("LastList");
    if (k->list().isEmpty())
        return g.deleteGroup(), void(g.syncNow());
    QStringList l;
    for (const auto &t : k->list().mid(0, 2000))
        l << t.file;
    g.writeEntry("Files", l);
    g.writeEntry("At", k->at()), g.writeEntry("Position", k->stopped() ? 0 : k->position()), g.writeEntry("Name", k->name);
    g.syncNow();
}

void MainWindow::resume(const QString &file)
{
    auto g = App::config("LastList");
    QList<Track> l;
    auto files = g.readEntry("Files", QStringList());
    const bool gone = !file.isEmpty() && !files.contains(file); // somebody played something else since
    if (gone)
        files = {file};
    int at = file.isEmpty() ? g.readEntry("At", 0) : files.indexOf(file);
    for (int i = 0; i < files.size(); ++i)
        if (!files[i].startsWith('/') || QFileInfo::exists(files[i]))
            l << Library::self()->track(files[i]);
        else if (i < at)
            --at;
    if (l.isEmpty())
        return;
    Player::self()->restore(l, qBound(0, at, l.size() - 1), file.isEmpty() ? g.readEntry("Position", 0LL) : 0);
    if (!gone)
        Player::self()->name = g.readEntry("Name");
    Player::self()->play();
    if (!App::config("Player").readEntry("KeepList", true)) // it was only kept for a new start
        g.deleteGroup();
}

// ---------------------------------------------------------------- files that can't be played

/// Takes the failures one after the other. The player skips such a file when there is a next one, and nobody has to hear of
/// that, except when Lin09 can download what is missing.
void MainWindow::explain()
{
    const auto f = m_failures.first();
    const auto then = [this, f](const QString &codecs) {
        if (!codecs.isEmpty()) {
            offerCodecs(f.track, codecs);
            m_failures.clear(); // a list with many such files gets one question
            return;
        }
        if (!f.skipped)
            error(this, App::self()->info().name, "\"" + f.track.title + "\" can't be played", f.why);
        m_failures.removeFirst();
        if (!m_failures.isEmpty())
            explain();
    };
    if (!f.format || (f.skipped && m_offered))
        return then({});
    Codecs::needed(this, f.track.file, then);
}

void MainWindow::offerCodecs(const Track &t, const QString &codecs)
{
    if (m_downloads)
        return;
    m_offered = true;
    const auto name = App::self()->info().name;
    const auto again = [this, file = t.file] {
        keepList();
        startAgain({"--resume", file});
        close();
    };
    const auto uses = QString("\"%1\" uses %2").arg(t.title.toHtmlEscaped(), codecs.toHtmlEscaped());
    if (Codecs::there()) {
        if (ask(this, name, "Media Player has to start again to play this file", uses + ". The codecs for it were downloaded while Media Player was open.", {"Start again", "Cancel"}) == 0)
            again();
        return;
    }
    if (ask(this, name, "More codecs are needed to play this file",
            uses + ", and Lin09 has no codec for that yet. Do you want to download more codecs for videos and music?<br><br>" + Codecs::about(),
            {"Download", "Cancel"}) != 0)
        return;
    QPointer<Dialog> wait = new Dialog(this, name);
    wait->setAttribute(Qt::WA_DeleteOnClose);
    wait->setInstruction("Downloading codecs...");
    wait->body()->addWidget(label("This might take a few minutes. Then Media Player starts again and plays the file."));
    auto *bar = new QProgressBar;
    bar->setRange(0, 0);
    bar->setTextVisible(false);
    wait->body()->addWidget(bar);
    wait->show();
    m_downloads = true;
    Codecs::turn(this, true, [this, wait, again, name, t, codecs](const QString &e) {
        m_downloads = false;
        const bool waits = wait; // somebody who closed the window may play something else now
        if (wait)
            wait->close();
        if (!e.isEmpty() && e != cancelled)
            error(this, name, "The codecs could not be downloaded", e.toHtmlEscaped());
        else if (e.isEmpty())
            waits ? again() : offerCodecs(t, codecs);
    });
}

// ---------------------------------------------------------------- the two views

/// Only the page that can be seen decides how small the window may get
void MainWindow::turn(int page)
{
    for (int i : {0, 1}) {
        const auto p = i == page ? QSizePolicy::Preferred : QSizePolicy::Ignored;
        m_stack->widget(i)->setSizePolicy(p, p);
    }
    m_stack->setCurrentIndex(page);
}

void MainWindow::showLibrary()
{
    if (m_stack->currentIndex() == 0)
        return;
    if (isFullScreen())
        screen(false);
    App::config("Layout").writeEntry("NowSize", size());
    turn(0);
    if (!isMaximized() && m_librarySize.isValid())
        resize(m_librarySize);
    m_menus->setVisible(a_menuBar->isChecked());
    m_pages->currentWidget()->setFocus();
    updateBar();
    updateActions();
}

void MainWindow::showNow()
{
    if (m_stack->currentIndex() == 1)
        return;
    m_librarySize = size();
    turn(1);
    if (!isMaximized() && !isFullScreen())
        resize(App::config("Layout").readEntry("NowSize", QSize(560, 440)));
    m_now->setFocus();
    updateBar();
    updateActions();
}

void MainWindow::screen(bool full)
{
    if (full == isFullScreen())
        return;
    if (full)
        showNow();
    toggleFullScreen();
}

void MainWindow::changeEvent(QEvent *e)
{
    if (e->type() == QEvent::WindowStateChange)
        a_full->setText(isFullScreen() ? "Exit full screen" : "Full screen");
    Window::changeEvent(e);
}

void MainWindow::closeEvent(QCloseEvent *e)
{
    if (App::config("Player").readEntry("KeepList", true))
        keepList();
    if (isFullScreen())
        toggleFullScreen();
    if (m_stack->currentIndex() == 1) { // the size of the library is what counts at the next start
        App::config("Layout").writeEntry("NowSize", size());
        if (m_librarySize.isValid())
            resize(m_librarySize);
    }
    Player::self()->stop();
    keepAwake();
    Window::closeEvent(e);
}

// ---------------------------------------------------------------- menus

void MainWindow::addTo(QMenu *m, const QList<Track> &l)
{
    auto *a = m->addMenu("Add to");
    a->addAction("Play list", this, [l] { Player::self()->add(l); });
    a->addAction("Sync list", this, [this, l] {
        m_tabs->setCurrent(1);
        m_list->addSync(l);
    });
    a->addAction("New playlist...", this, [this, l] {
        Dialog d(this, "Create Playlist");
        auto *e = new QLineEdit("Untitled playlist");
        e->selectAll();
        d.setMinimumWidth(340);
        d.body()->addWidget(label("Name of the playlist:"));
        d.body()->addWidget(e);
        d.addButton("OK", true);
        d.addButton("Cancel");
        if (d.choose() == 0 && !e->text().trimmed().isEmpty())
            Library::self()->save(e->text().trimmed(), l);
    });
    a->addSeparator();
    for (const auto &p : Library::self()->playlists())
        if (!p.automatic())
            a->addAction(p.name, this, [p, l] { Library::self()->save(p.name, Library::self()->load(p) + l); });
}

void MainWindow::rate(QMenu *m, const QList<Track> &l)
{
    auto *r = m->addMenu("Rate");
    for (int s = 5; s >= 0; --s) {
        auto *a = r->addAction(s ? QString("%1 star%2").arg(s).arg(s == 1 ? "" : "s") : QStringLiteral("No rating"), this, [l, s] {
            for (Track t : l) {
                Library::self()->setStars(t.file, s);
                t.stars = s;
                Player::self()->changedTrack(t);
            }
        });
        a->setCheckable(true);
        a->setChecked(l.size() == 1 && l.first().stars == s);
    }
}

void MainWindow::tracksMenu(const QPoint &where, const QList<Track> &l)
{
    if (l.isEmpty())
        return;
    QMenu m;
    m.setDefaultAction(m.addAction("Play", this, [this, l] { playNow(l, 0); }));
    m.addAction("Play all", this, [this] { playNow(m_tracks->all(), 0); });
    m.addAction("Play next", this, [l] { Player::self()->add(l, Player::self()->at() + 1); })->setEnabled(!Player::self()->list().isEmpty());
    addTo(&m, l);
    rate(&m, l);
    m.addSeparator();
    m.addActions({a_info});
    m.addAction(a_delete);
    m.addSeparator();
    if (m_spot.kind != "artist")
        m.addAction("Go to artist", this, [this, t = l.first()] { go({"artist", t.by()}); });
    if (m_spot.kind != "album")
        m.addAction("Go to album", this, [this, t = l.first()] { go({"album", t.albumKey()}); });
    m.addAction("Open file location", this, [this, t = l.first()] { showInFolder(t); })->setEnabled(l.first().local());
    m.addAction(a_properties);
    m.exec(where);
}

void MainWindow::tilesMenu(const QPoint &where)
{
    const auto tiles = m_tiles->selected();
    if (tiles.isEmpty())
        return;
    const auto &t = tiles.first();
    const auto s = spotOf(t.key);
    if (t.list)
        return navMenu(where);
    const auto l = chosen();
    QMenu m;
    if (t.kind == Track::Picture) {
        m.setDefaultAction(m.addAction("Open", this, [this, t] { open(t.covers.first()); }));
        if (hasProgram("lin09-photoviewer"))
            m.addAction("Slide show", this, [t] { run("lin09-photoviewer", {"--slideshow", QFileInfo(t.covers.first().file).path()}); });
    } else {
        m.setDefaultAction(m.addAction("Play", this, [this, l, t] {
            playNow(l, 0);
            if (t.kind == Track::Video)
                showNow();
        }));
        if (t.kind == Track::Music)
            m.addAction("Open", this, [this, s] { go(s); });
        m.addAction("Play next", this, [l] { Player::self()->add(l, Player::self()->at() + 1); })->setEnabled(!Player::self()->list().isEmpty());
        addTo(&m, l);
        rate(&m, l);
        m.addSeparator();
        m.addAction(a_info);
    }
    m.addAction(a_delete);
    m.addSeparator();
    m.addAction("Open file location", this, [this, x = l.first()] { showInFolder(x); });
    if (t.kind != Track::Music)
        m.addAction(a_properties);
    m.exec(where);
}

void MainWindow::navMenu(const QPoint &where)
{
    const bool tile = QObject::sender() == m_tiles;
    Spot s;
    QPoint at = where;
    if (tile)
        s = spotOf(m_tiles->selected().first().key);
    else {
        const auto *i = m_nav->itemAt(where);
        if (!i)
            return;
        s = spotOf(i->data(0, Qt::UserRole));
        at = m_nav->viewport()->mapToGlobal(where);
    }
    QMenu m;
    if (s.kind == "playlist") {
        const auto p = playlist(s.key);
        const auto l = songs(s);
        m.setDefaultAction(m.addAction("Play", this, [this, l, p] { playNow(l, -1, p.name); }));
        m.addAction("Open", this, [this, s] { go(s); });
        addTo(&m, l);
        m.addSeparator();
        if (p.automatic())
            m.addAction("Edit...", this, [this, p] {
                auto name = p.name;
                auto o = Library::self()->rules(p);
                if (editRules(this, &name, &o)) {
                    if (name != p.name)
                        Library::self()->remove(p);
                    Library::self()->saveRules(name, o);
                }
            });
        m.addAction("Rename...", this, [this, p] { rename(p); });
        m.addAction("Delete", this, [this, p] { remove(p); });
        m.addAction("Open file location", this, [this, p] { showInFolder(Library::self()->track(p.file)); });
    } else {
        m.setDefaultAction(m.addAction("Open", this, [this, s] { go(s); }));
        if (s.kind == "playlists")
            m.addActions({a_new, a_auto});
        else {
            const auto name = s.kind == "videos" ? QStringLiteral("Videos") : s.kind == "pictures" ? QStringLiteral("Pictures") : QStringLiteral("Music");
            if (s.kind != "pictures")
                m.addAction("Play all", this, [this, s] {
                    playNow(songs(s.kind == "videos" ? s : Spot()), -1);
                    if (s.kind == "videos")
                        showNow();
                });
            m.addAction("Manage " + name + " library...", this, [this, name] { manage(name); });
        }
    }
    m.exec(at);
}

void MainWindow::listMenu(const QPoint &where, const QList<int> &rows)
{
    if (rows.isEmpty() || m_tabs->current() == 1)
        return;
    auto *k = Player::self();
    QList<Track> l;
    for (const int i : rows)
        l << k->list().value(i);
    QMenu m;
    m.setDefaultAction(m.addAction("Play", this, [k, rows] { k->play(rows.first()); }));
    m.addAction("Remove from list", this, [k, rows] { k->remove(rows); });
    m.addSeparator();
    m.addAction("Move up", this, [k, rows] { k->move(rows, rows.first() - 1); })->setEnabled(rows.first() > 0);
    m.addAction("Move down", this, [k, rows] { k->move(rows, rows.last() + 2); })->setEnabled(rows.last() < k->list().size() - 1);
    auto *sort = m.addMenu("Sort list by");
    using Less = std::function<bool(const Track &, const Track &)>;
    const QList<std::pair<QString, Less>> ways{{"Title", [](const Track &a, const Track &b) { return a.title.localeAwareCompare(b.title) < 0; }}, {"Artist", [](const Track &a, const Track &b) { return a.artist.localeAwareCompare(b.artist) < 0; }}, {"Album", [](const Track &a, const Track &b) { return std::pair(a.albumKey(), a.number) < std::pair(b.albumKey(), b.number); }}, {"Rating", [](const Track &a, const Track &b) { return a.stars > b.stars; }}, {"Length", [](const Track &a, const Track &b) { return a.seconds < b.seconds; }}};
    for (const auto &[text, less] : ways)
        sort->addAction(text, this, [k, less] { k->sort(less); });
    m.addSeparator();
    addTo(&m, l);
    rate(&m, l);
    m.addAction("Edit info...", this, [this, l] { editInfo(l); });
    m.addSeparator();
    m.addAction("Open file location", this, [this, t = l.first()] { showInFolder(t); })->setEnabled(l.first().local());
    m.addAction("Properties", this, [this, t = l.first()] { properties(t); })->setEnabled(l.first().local());
    m.exec(where);
}

void MainWindow::nowMenu(const QPoint &where)
{
    auto *k = Player::self();
    QMenu m;
    m.addActions({a_play, a_stop, a_previous, a_next});
    m.addSeparator();
    if (k->isVideo()) {
        fillVideoMenu(m.addMenu("Video"));
        fillTrackMenu(m.addMenu("Audio track"), false);
        fillTrackMenu(m.addMenu("Subtitles"), true);
    } else
        m.addMenu("Visualizations")->addActions(m_visuals->actions());
    m.addMenu("Play speed")->addActions({a_slow, a_normal, a_fast});
    m.addActions({a_shuffle, a_repeat});
    m.addSeparator();
    if (k->current().exists())
        rate(&m, {k->current()});
    m.addActions({a_info, a_full});
    m.addSeparator();
    m.addAction("Switch to Library", this, &MainWindow::showLibrary);
    m.addAction(a_options);
    m.exec(where);
}

// ---------------------------------------------------------------- playlists and files

void MainWindow::newPlaylist()
{
    Dialog d(this, "Create Playlist");
    auto *e = new QLineEdit("Untitled playlist");
    e->selectAll();
    d.setMinimumWidth(340);
    d.body()->addWidget(label("Name of the playlist:"));
    d.body()->addWidget(e);
    d.addButton("OK", true);
    d.addButton("Cancel");
    if (d.choose() != 0 || e->text().trimmed().isEmpty())
        return;
    for (const auto &p : Library::self()->playlists())
        if (p.name.compare(e->text().trimmed(), Qt::CaseInsensitive) == 0)
            return error(this, "Create Playlist", "There is a playlist with this name already", "Choose another name.");
    const auto p = Library::self()->save(e->text().trimmed(), {});
    go({"playlist", p.file});
}

void MainWindow::rename(const Library::Playlist &p)
{
    Dialog d(this, "Rename Playlist");
    auto *e = new QLineEdit(p.name);
    e->selectAll();
    d.setMinimumWidth(340);
    d.body()->addWidget(label("New name:"));
    d.body()->addWidget(e);
    d.addButton("OK", true);
    d.addButton("Cancel");
    const bool here = m_spot == Spot{"playlist", p.file};
    if (d.choose() != 0 || e->text().trimmed().isEmpty() || e->text().trimmed() == p.name)
        return;
    Library::self()->rename(p, e->text().trimmed());
    if (here)
        go({"playlists", ""});
}

void MainWindow::remove(const Library::Playlist &p)
{
    if (ask(this, "Delete Playlist", "Do you want to delete \"" + p.name.toHtmlEscaped() + "\"?", "The songs in it stay on your computer.", {"Delete", "Cancel"}, 0, icon("dialog-warning")) != 0)
        return;
    if (m_spot == Spot{"playlist", p.file})
        go({"playlists", ""});
    Library::self()->remove(p);
}

void MainWindow::deleteFiles(const QList<Track> &l)
{
    QList<QUrl> u;
    for (const auto &t : l)
        if (t.local())
            u << t.url();
    if (u.isEmpty())
        return;
    if (ask(this, "Delete", u.size() == 1 ? "Do you want to move this file to the Recycle Bin?" : QString("Do you want to move these %1 files to the Recycle Bin?").arg(u.size()), u.size() == 1 ? QFileInfo(l.first().file).fileName().toHtmlEscaped() : QStringLiteral("They are deleted from your library and from your computer."), {"Yes", "No"}, 0, icon("user-trash-full")) != 0)
        return;
    auto *k = Player::self();
    QList<int> rows;
    for (int i = 0; i < k->list().size(); ++i)
        if (u.contains(k->list()[i].url()))
            rows << i;
    k->remove(rows);
    auto *j = KIO::trash(u, KIO::HideProgressInfo);
    connect(j, &KJob::result, this, [this](KJob *j) {
        if (j->error())
            QTimer::singleShot(0, this, [this, why = j->errorString()] { error(this, "Delete", "The files were not deleted", why.toHtmlEscaped()); });
        Library::self()->refresh();
    });
}

void MainWindow::editInfo(const QList<Track> &l)
{
    if (editTracks(this, l))
        for (const auto &t : l)
            Player::self()->changedTrack(Library::self()->track(t.file));
}

void MainWindow::properties(const Track &t) { run("lin09-explorer", {"--do", "properties", t.url().toString()}); }
void MainWindow::showInFolder(const Track &t) { KIO::highlightInFileManager({t.url()}); }
void MainWindow::manage(const QString &library) { run("lin09-explorer", {"--locations", library}); }

// ---------------------------------------------------------------- keys and dropped files

void MainWindow::dragEnterEvent(QDragEnterEvent *e)
{
    if (e->mimeData()->hasUrls())
        e->acceptProposedAction();
}
void MainWindow::dropEvent(QDropEvent *e)
{
    e->setDropAction(Qt::CopyAction);
    e->accept();
    if (e->source() && static_cast<QWidget *>(e->source())->window() == this)
        return;
    playNow(dropped(e->mimeData()), 0);
}

bool MainWindow::eventFilter(QObject *o, QEvent *e)
{
    auto *w = qobject_cast<QWidget *>(o);
    if (w == m_nav->viewport() && (e->type() == QEvent::DragEnter || e->type() == QEvent::DragMove || e->type() == QEvent::Drop)) {
        // songs dropped onto the name of a playlist
        auto *d = static_cast<QDropEvent *>(e);
        const auto *i = m_nav->itemAt(d->position().toPoint());
        const auto s = i ? spotOf(i->data(0, Qt::UserRole)) : Spot();
        const bool ok = d->mimeData()->hasUrls() && (s.kind == "playlists" || (s.kind == "playlist" && !playlist(s.key).automatic()));
        if (e->type() == QEvent::Drop && ok) {
            const auto l = dropped(d->mimeData());
            const auto p = playlist(s.key);
            if (s.kind == "playlist")
                Library::self()->save(p.name, Library::self()->load(p) + l);
            else if (!l.isEmpty()) {
                QString name = "Untitled playlist";
                const auto lists = Library::self()->playlists();
                for (int n = 2; std::any_of(lists.begin(), lists.end(), [&](const auto &x) { return x.name == name; }); ++n)
                    name = QString("Untitled playlist (%1)").arg(n);
                Library::self()->save(name, l);
            }
        }
        d->setDropAction(Qt::CopyAction);
        ok || e->type() == QEvent::DragEnter ? d->accept() : d->ignore();
        return true;
    }
    if (!w || w->window() != this)
        return Window::eventFilter(o, e);
    if (e->type() == QEvent::MouseButtonPress) {
        const auto b = static_cast<QMouseEvent *>(e)->button();
        if (b == Qt::BackButton || b == Qt::ForwardButton) {
            step(b == Qt::BackButton ? -1 : 1);
            return true;
        }
        m_altAlone = false;
    }
    if (e->type() == QEvent::ShortcutOverride || e->type() == QEvent::KeyPress)
        m_altAlone = static_cast<QKeyEvent *>(e)->key() == Qt::Key_Alt;
    if (e->type() == QEvent::KeyRelease && static_cast<QKeyEvent *>(e)->key() == Qt::Key_Alt && m_altAlone && !static_cast<QKeyEvent *>(e)->isAutoRepeat() && m_stack->currentIndex() == 0) {
        m_altAlone = false;
        if (!a_menuBar->isChecked())
            m_menus->setVisible(!m_menus->isVisible());
        if (m_menus->isVisible()) {
            m_menus->setFocus();
            m_menus->setActiveAction(m_menus->actions().value(0));
        }
        return true;
    }
    if (o == m_menus && e->type() == QEvent::FocusOut && !a_menuBar->isChecked())
        QTimer::singleShot(150, this, [this] {
            if (!m_menus->hasFocus() && !QApplication::activePopupWidget() && !a_menuBar->isChecked())
                m_menus->hide();
        });
    if (e->type() == QEvent::KeyPress && !qobject_cast<QLineEdit *>(o)) {
        auto *k = static_cast<QKeyEvent *>(e);
        auto *p = Player::self();
        const bool now = m_stack->currentIndex() == 1, plain = !(k->modifiers() & ~Qt::KeypadModifier);
        if (plain && k->key() == Qt::Key_Space && (now || !p->stopped()) && !qobject_cast<QAbstractButton *>(o)) {
            p->toggle();
            return true;
        }
        if (now && plain)
            switch (k->key()) {
            case Qt::Key_Escape:
                if (isFullScreen())
                    screen(false);
                return true;
            case Qt::Key_F: screen(!isFullScreen()); return true;
            case Qt::Key_Left: p->seek(p->position() - 10000); return true;
            case Qt::Key_Right: p->seek(p->position() + 10000); return true;
            case Qt::Key_Up: p->setVolume(p->volume() + 5); return true;
            case Qt::Key_Down: p->setVolume(p->volume() - 5); return true;
            default: break;
            }
    }
    return Window::eventFilter(o, e);
}
