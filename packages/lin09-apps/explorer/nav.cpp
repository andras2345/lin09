// SPDX-License-Identifier: GPL-2.0-or-later
#include "nav.h"
#include "autoplay.h"
#include "dialogs.h"
#include "jobs.h"
#include "look.h"
#include "panes.h"
#include <KIO/FileUndoManager>
#include <KIO/Global>
#include <KIO/SimpleJob>
#include <KUrlMimeData>
#include <KConfig>
#include <QCollator>
#include <QContextMenuEvent>
#include <QDirIterator>
#include <QDrag>
#include <QFileInfo>
#include <QHeaderView>
#include <QLineEdit>
#include <QMimeData>
#include <QPainter>
#include <QScroller>
#include <QStyledItemDelegate>

using namespace Lin09;

static const char favoriteMime[] = "application/x-lin09-favorite";

class NavEditor : public QStyledItemDelegate
{
public:
    explicit NavEditor(NavPane *p) : QStyledItemDelegate(p), m_pane(p) {}
    QSize sizeHint(const QStyleOptionViewItem &o, const QModelIndex &i) const override { return {o.fontMetrics.horizontalAdvance(i.data().toString()) + 30, i.data(Qt::UserRole).toInt() == NavPane::Gap ? 13 : qMax(22, o.fontMetrics.height() + 5)}; }
    void updateEditorGeometry(QWidget *w, const QStyleOptionViewItem &o, const QModelIndex &) const override { w->setGeometry(o.rect.adjusted(38, 0, -4, 0)); }
    void setModelData(QWidget *w, QAbstractItemModel *, const QModelIndex &i) const override { m_pane->rename(m_pane->itemFromIndex(i), static_cast<QLineEdit *>(w)->text().trimmed()); }

private:
    NavPane *m_pane;
};

NavPane::NavPane(QWidget *parent) : QTreeWidget(parent), m_dirs(new KCoreDirLister(this))
{
    setHeaderHidden(true);
    setColumnCount(1);
    header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    header()->setStretchLastSection(false);
    setFrameShape(NoFrame);
    setRootIsDecorated(true);
    setIndentation(12);
    setSelectionMode(NoSelection);
    setFocusPolicy(Qt::TabFocus);
    setAnimated(true);
    setExpandsOnDoubleClick(false);
    setEditTriggers(NoEditTriggers);
    setItemDelegate(new NavEditor(this));
    setMouseTracking(true);
    setAcceptDrops(true);
    viewport()->setAcceptDrops(true);
    setVerticalScrollMode(ScrollPerPixel);
    setHorizontalScrollMode(ScrollPerPixel);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    QScroller::grabGesture(viewport(), QScroller::TouchGesture);

    m_arrows.setStartValue(0.0);
    m_arrows.setEndValue(1.0);
    m_arrows.setDuration(350);
    connect(&m_arrows, &QVariantAnimation::valueChanged, viewport(), qOverload<>(&QWidget::update));
    m_keys.setSingleShot(true);
    m_keys.setInterval(350);
    connect(&m_keys, &QTimer::timeout, this, [this] { activate(currentItem(), false); });

    m_dirs->setDirOnlyMode(true);
    m_dirs->setAutoErrorHandlingEnabled(false);
    m_dirs->setDelayedMimeTypes(true);
    connect(m_dirs, &KCoreDirLister::itemsAdded, this, [this](const QUrl &dir, const KFileItemList &l) {
        QList<QTreeWidgetItem *> into;
        each([&](QTreeWidgetItem *i) {
            if (i->data(0, Qt::UserRole + 2).toBool() && Places::same(i->data(0, Qt::UserRole + 3).toUrl(), dir))
                into << i;
        });
        for (auto *i : into)
            addFolders(i, l);
        find();
    });
    connect(m_dirs, &KCoreDirLister::itemsDeleted, this, [this](const KFileItemList &l) {
        QSet<QUrl> gone;
        for (const auto &f : l)
            gone << f.url();
        QList<QTreeWidgetItem *> dead;
        each([&](QTreeWidgetItem *i) {
            if (kind(i) == Folder && gone.contains(urlOf(i)))
                dead << i;
        });
        m_here = m_hover = m_drop = m_pressed = nullptr;
        for (auto *i : dead)
            delete i;
        find();
    });
    connect(m_dirs, &KCoreDirLister::refreshItems, this, [this](const QList<std::pair<KFileItem, KFileItem>> &l) {
        for (const auto &[old, now] : l)
            if (old.url() != now.url())
                each([&](QTreeWidgetItem *i) {
                    if (kind(i) == Folder && urlOf(i) == old.url()) {
                        i->setData(0, Qt::UserRole + 1, now.url());
                        i->setData(0, Qt::UserRole + 3, now.url());
                        i->setText(0, now.text());
                    }
                });
    });
    connect(this, &QTreeWidget::itemExpanded, this, [this](QTreeWidgetItem *i) {
        fill(i);
        find();
    });
    connect(this, &QTreeWidget::itemCollapsed, this, &NavPane::find);
    connect(Drives::self(), &Drives::changed, this, &NavPane::fillDrives);
    rebuild();
}

template<typename F>
void NavPane::each(F f) const
{
    for (QTreeWidgetItemIterator it(const_cast<NavPane *>(this)); *it; ++it)
        f(*it);
}

QTreeWidgetItem *NavPane::make(QTreeWidgetItem *parent, Kind k, const QString &text, const QString &iconName, const QUrl &url)
{
    auto *i = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(this);
    i->setText(0, text);
    i->setData(0, Qt::UserRole, int(k));
    i->setData(0, Qt::UserRole + 1, url);
    i->setData(0, Qt::UserRole + 3, url);
    i->setFlags(k == Gap ? Qt::NoItemFlags : Qt::ItemIsEnabled | Qt::ItemIsEditable);
    if (k != Gap)
        i->setIcon(0, icon(iconName, "folder"));
    return i;
}

QTreeWidgetItem *NavPane::root(Kind k) const
{
    for (int n = 0; n < topLevelItemCount(); ++n)
        if (kind(topLevelItem(n)) == k)
            return topLevelItem(n);
    return nullptr;
}

void NavPane::rebuild()
{
    QSet<int> closed;
    if (topLevelItemCount()) {
        for (Kind k : {Favorites, Libraries, Computer, Network})
            if (auto *r = root(k); r && !r->isExpanded())
                closed << k;
    } else {
        closed = {Computer, Network};
        const auto l = App::config("Navigation").readEntry("Closed", QList<int>{Network});
        closed = QSet<int>(l.begin(), l.end());
    }
    m_here = m_hover = m_drop = m_pressed = nullptr;
    clear();
    const bool all = App::config().readEntry("ShowAllFolders", false);
    const auto gap = [this] { make(nullptr, Gap, {}, {}, {}); };
    gap();
    make(nullptr, Favorites, "Favorites", "bookmarks", {});
    gap();
    make(nullptr, Libraries, "Libraries", "folder-library", Places::librariesUrl());
    gap();
    if (all) {
        auto *u = make(nullptr, Folder, Places::userName(), "user-home", Places::home());
        u->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
        gap();
    }
    make(nullptr, Computer, "Computer", "computer", Places::computer());
    gap();
    make(nullptr, Network, "Network", "network-workgroup", Places::network())->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
    if (all) {
        gap();
        make(nullptr, Other, "Control Panel", "preferences-system", QUrl("programs:/lin09-controlpanel"));
        gap();
        make(nullptr, Folder, "Recycle Bin", "user-trash", Places::trash());
    }
    fillFavorites();
    fillLibraries();
    fillDrives();
    setAnimated(false);
    for (Kind k : {Favorites, Libraries, Computer, Network})
        if (!closed.contains(k))
            root(k)->setExpanded(true);
    setAnimated(true);
    find();
}

void NavPane::applyOptions()
{
    m_dirs->setShowHiddenFiles(App::config().readEntry("ShowHidden", false));
    m_dirs->emitChanges();
    rebuild();
}

QList<QPair<QUrl, QString>> NavPane::favorites()
{
    const auto g = App::config("Favorites");
    if (!g.hasKey("Urls"))
        return {{Places::desktop(), {}}, {Places::downloads(), {}}, {Places::recent(), {}}};
    QList<QPair<QUrl, QString>> r;
    const auto urls = g.readEntry("Urls", QStringList()), names = g.readEntry("Names", QStringList());
    for (int n = 0; n < urls.size(); ++n)
        r << qMakePair(QUrl(urls[n]), names.value(n));
    return r;
}

static void saveFavorites(const QList<QPair<QUrl, QString>> &l)
{
    QStringList urls, names;
    for (const auto &[u, n] : l)
        urls << u.toString(), names << n;
    auto g = App::config("Favorites");
    g.writeEntry("Urls", urls);
    g.writeEntry("Names", names);
    g.config()->syncNow();
    for (auto *w : QApplication::topLevelWidgets())
        for (auto *p : w->findChildren<NavPane *>())
            p->rebuild();
}

void NavPane::addFavorite(const QUrl &url, const QString &name)
{
    auto l = favorites();
    for (const auto &f : l)
        if (Places::same(f.first, url))
            return;
    l << qMakePair(url, name);
    saveFavorites(l);
}

void NavPane::fillFavorites()
{
    auto *r = root(Favorites);
    qDeleteAll(r->takeChildren());
    for (const auto &[u, n] : favorites())
        make(r, Favorite, n.isEmpty() ? Places::name(u) : n, Places::iconName(u), u);
}

void NavPane::fillLibraries()
{
    auto *r = root(Libraries);
    qDeleteAll(r->takeChildren());
    for (const auto &l : Places::libraries()) {
        auto *i = make(r, LibraryItem, l.name, l.icon, Places::libraryUrl(l.id));
        i->setData(0, Qt::UserRole + 4, l.id);
        i->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
    }
}

void NavPane::fillDrives()
{
    auto *r = root(Computer);
    if (!r)
        return;
    QSet<QUrl> open;
    for (int n = 0; n < r->childCount(); ++n)
        if (r->child(n)->isExpanded())
            open << urlOf(r->child(n));
    m_here = m_hover = m_drop = m_pressed = nullptr;
    qDeleteAll(r->takeChildren());
    const auto drives = Drives::self()->list();
    for (int n = 0; n < drives.size(); ++n) {
        const auto &d = drives[n];
        auto *i = make(r, DriveItem, d.name, d.icon, d.url);
        i->setData(0, Qt::UserRole + 5, n);
        if (d.mounted)
            i->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
        if (open.contains(d.url))
            i->setExpanded(true);
    }
    find();
}

void NavPane::fill(QTreeWidgetItem *i)
{
    const auto k = kind(i);
    if (k == Favorites || k == Libraries || k == Computer || k == Gap || i->data(0, Qt::UserRole + 2).toBool())
        return;
    i->setData(0, Qt::UserRole + 2, true);
    QList<QUrl> dirs{urlOf(i)};
    if (k == LibraryItem) {
        dirs = Places::library(i->data(0, Qt::UserRole + 4).toString()).folders;
        if (dirs.size() > 1) {
            for (const auto &u : dirs) {
                auto *c = make(i, Folder, Places::name(u), "folder", u);
                c->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
            }
            return;
        }
        i->setData(0, Qt::UserRole + 3, dirs.value(0));
    }
    const QUrl u = dirs.value(0);
    if (!u.isValid())
        return;
    if (m_dirs->directories().contains(u.adjusted(QUrl::StripTrailingSlash)))
        addFolders(i, m_dirs->itemsForDir(u));
    else
        m_dirs->openUrl(u, KCoreDirLister::Keep);
    connect(m_dirs, &KCoreDirLister::listingDirCompleted, i->treeWidget(), [this, u](const QUrl &done) {
        if (Places::same(done, u))
            each([&](QTreeWidgetItem *x) {
                if (x->data(0, Qt::UserRole + 2).toBool() && !x->childCount() && Places::same(x->data(0, Qt::UserRole + 3).toUrl(), done))
                    x->setChildIndicatorPolicy(QTreeWidgetItem::DontShowIndicatorWhenChildless);
            });
    }, Qt::SingleShotConnection);
}

void NavPane::addFolders(QTreeWidgetItem *parent, const KFileItemList &l)
{
    static QCollator order = [] {
        QCollator c;
        c.setNumericMode(true);
        c.setCaseSensitivity(Qt::CaseInsensitive);
        return c;
    }();
    QSet<QUrl> have;
    for (int n = 0; n < parent->childCount(); ++n)
        have << urlOf(parent->child(n));
    for (const auto &f : l) {
        if (!f.isDir() || have.contains(f.url()))
            continue;
        int at = 0;
        while (at < parent->childCount() && order.compare(parent->child(at)->text(0), f.text()) < 0)
            ++at;
        auto *i = make(nullptr, Folder, f.text(), f.isLocalFile() ? Places::iconName(f.url()) : f.iconName(), f.isDesktopFile() ? f.targetUrl() : f.url());
        takeTopLevelItem(indexOfTopLevelItem(i));
        parent->insertChild(at, i);
        // an arrow only where there is something below
        if (!f.isLocalFile() || QDirIterator(f.localPath(), QDir::Dirs | QDir::NoDotAndDotDot).hasNext())
            i->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
    }
}

QString NavPane::libraryAbove(const QTreeWidgetItem *i) const
{
    for (; i; i = i->parent())
        if (kind(i) == LibraryItem)
            return i->data(0, Qt::UserRole + 4).toString();
    return {};
}

void NavPane::setPlace(const QUrl &url, const QString &library)
{
    // a zipped folder is not in the list, the folder that it is in may be
    const auto archive = Places::archiveFile(url);
    m_url = archive.isEmpty() ? Places::clean(url) : QUrl::fromLocalFile(QFileInfo(archive).path());
    m_library = library;
    find();
}

/// Marks the entry that is the place of the window, or the nearest one above it that can be seen
void NavPane::find()
{
    const auto old = m_here;
    m_here = nullptr;
    const bool follow = App::config().readEntry("ExpandToCurrent", false);
    const auto fits = [this](const QTreeWidgetItem *i) {
        const QUrl u = i->data(0, Qt::UserRole + 3).toUrl();
        return u.isValid() && (Places::same(u, m_url) || (u.scheme() == m_url.scheme() && u.isParentOf(m_url)));
    };
    const auto down = [&](QTreeWidgetItem *i) {
        while (i) {
            m_here = i;
            if (Places::same(i->data(0, Qt::UserRole + 3).toUrl(), m_url))
                break;
            if (follow && !i->isExpanded() && i->childIndicatorPolicy() == QTreeWidgetItem::ShowIndicator && kind(i) != Gap) {
                QTimer::singleShot(0, this, [this, t = urlOf(i), k = kind(i)] {
                    each([&](QTreeWidgetItem *x) {
                        if (kind(x) == k && urlOf(x) == t && x == m_here)
                            x->setExpanded(true);
                    });
                });
            }
            if (!i->isExpanded())
                break;
            QTreeWidgetItem *next = nullptr;
            for (int n = 0; n < i->childCount(); ++n)
                if (fits(i->child(n)))
                    next = i->child(n);
            i = next;
        }
    };
    if (m_url.isValid()) {
        // the entry that was clicked, when it fits
        if (m_pressed && Places::same(urlOf(m_pressed), m_url))
            m_here = m_pressed;
        if (!m_here && !m_library.isEmpty()) {
            auto *r = root(Libraries);
            m_here = r;
            for (int n = 0; r && r->isExpanded() && n < r->childCount(); ++n)
                if (r->child(n)->data(0, Qt::UserRole + 4).toString() == m_library) {
                    auto *lib = r->child(n);
                    if (lib->childCount() && lib->isExpanded() && m_url.isLocalFile())
                        down(lib);
                    else
                        m_here = lib;
                }
        }
        if (!m_here && m_url.scheme() == "libraries")
            m_here = root(Libraries);
        if (!m_here && m_url.scheme() == "computer")
            m_here = root(Computer);
        if (!m_here)
            for (int n = 0; auto *f = root(Favorites) ? root(Favorites)->child(n) : nullptr; ++n)
                if (root(Favorites)->isExpanded() && Places::same(urlOf(f), m_url))
                    m_here = f;
        if (!m_here)
            for (int n = 0; n < topLevelItemCount(); ++n)
                if (kind(topLevelItem(n)) == Folder && fits(topLevelItem(n)))
                    down(topLevelItem(n));
        if (!m_here && (m_url.isLocalFile() || Places::ofDevice(m_url))) {
            const auto d = Drives::self()->of(m_url);
            auto *r = root(Computer);
            for (int n = 0; r && r->isExpanded() && n < r->childCount(); ++n)
                if (Places::same(urlOf(r->child(n)), d.url))
                    down(r->child(n));
            if (!m_here)
                m_here = r;
        }
        if (!m_here && m_url.scheme() != "trash" && m_url.scheme() != "filenamesearch" && m_url.scheme() != "games" && m_url.scheme() != "recentlyused") {
            down(root(Network));
            m_here = m_here ? m_here : root(Network);
        }
    }
    if (m_here != old) {
        if (m_here)
            setCurrentItem(m_here);
        viewport()->update();
    }
}

// ---------------------------------------------------------------- looks

QRect NavPane::arrowRect(const QTreeWidgetItem *i) const
{
    const QRect r = visualItemRect(i);
    return {r.x() - 11, r.y(), 16, r.height()};
}

void NavPane::drawRow(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &index) const
{
    const auto *i = itemFromIndex(index);
    if (kind(i) == Gap)
        return;
    Look::dark = isDark(this);
    const QRect item = visualItemRect(i).translated(0, o.rect.y() - visualItemRect(i).y());
    const QRectF row(2, o.rect.y(), viewport()->width() - 5, o.rect.height());
    const bool here = i == m_here, hover = i == m_hover, key = hasFocus() && i == currentItem() && !here;
    if (i == m_drop)
        Look::row(p, row, true, true, true);
    else if (here || hover || key)
        Look::row(p, row, here, hover, hasFocus());
    const bool leaf = !(i->childCount() || i->childIndicatorPolicy() == QTreeWidgetItem::ShowIndicator);
    const qreal a = qMax(m_arrows.currentValue().toReal(), hasFocus() ? 1.0 : 0.0);
    if (!leaf && a > 0) {
        const QRectF r(item.x() - 11, item.y(), 16, item.height());
        const bool on = r.contains(viewport()->mapFromGlobal(QCursor::pos()));
        p->save();
        p->setOpacity(a);
        p->setRenderHint(QPainter::Antialiasing);
        p->translate(r.center());
        QPolygonF t;
        if (i->isExpanded()) {
            t << QPointF(-3.5, 3) << QPointF(3, -3.5) << QPointF(3, 3);
            p->setPen(QPen(on ? QColor(0x1cc4f7) : Look::c(0x262626), 1));
            p->setBrush(on ? QColor(0x82dffb) : Look::c(0x595959));
        } else {
            t << QPointF(-2, -4) << QPointF(2.4, 0) << QPointF(-2, 4);
            p->setPen(QPen(on ? QColor(0x1cc4f7) : Look::c(0xa6a6a6), 1));
            p->setBrush(on ? QColor(0xccecfb) : Look::c(0xffffff));
        }
        p->drawPolygon(t);
        p->restore();
    }
    i->icon(0).paint(p, QRect(item.x() + 7, item.center().y() - 7, 16, 16));
    p->setPen(Look::c(0x000000));
    const QRect text(item.x() + 28, item.y(), 2000, item.height());
    p->drawText(text, Qt::AlignVCenter | Qt::AlignLeft, i->text(0));
}

bool NavPane::viewportEvent(QEvent *e)
{
    if (e->type() == QEvent::Enter || e->type() == QEvent::Leave) {
        m_arrows.setDirection(e->type() == QEvent::Enter ? QAbstractAnimation::Forward : QAbstractAnimation::Backward);
        if (m_arrows.state() != QAbstractAnimation::Running)
            m_arrows.start();
        if (e->type() == QEvent::Leave) {
            m_hover = nullptr;
            viewport()->update();
        }
    }
    return QTreeWidget::viewportEvent(e);
}

// ---------------------------------------------------------------- pointer and keys

void NavPane::activate(QTreeWidgetItem *i, bool newWindow)
{
    const auto k = kind(i);
    if (k == Gap)
        return;
    m_pressed = newWindow ? m_pressed : i;
    if (k == Favorites) {
        i->setExpanded(!i->isExpanded());
    } else if (k == Other) {
        run("lin09-controlpanel");
    } else if (k == DriveItem) {
        Q_EMIT wantDrive(Drives::self()->list().value(i->data(0, Qt::UserRole + 5).toInt()), newWindow);
    } else {
        Q_EMIT go(urlOf(i), libraryAbove(i), newWindow);
    }
}

void NavPane::mousePressEvent(QMouseEvent *e)
{
    auto *i = itemAt(e->position().toPoint());
    m_press = e->position().toPoint();
    if (e->button() == Qt::LeftButton && i && arrowRect(i).contains(m_press) && (i->childCount() || i->childIndicatorPolicy() == QTreeWidgetItem::ShowIndicator)) {
        i->setExpanded(!i->isExpanded());
        m_press = {-1, -1};
        return;
    }
    if (kind(i) == Gap)
        m_press = {-1, -1};
    e->accept();
}

void NavPane::mouseMoveEvent(QMouseEvent *e)
{
    auto *i = itemAt(e->position().toPoint());
    if (kind(i) == Gap)
        i = nullptr;
    if (i != m_hover) {
        m_hover = i;
    }
    viewport()->update();
    if (!(e->buttons() & Qt::LeftButton) || m_press.x() < 0 || (e->position().toPoint() - m_press).manhattanLength() < QApplication::startDragDistance())
        return;
    auto *from = itemAt(m_press);
    m_press = {-1, -1};
    const auto k = kind(from);
    if (k != Favorite && k != Folder && k != DriveItem)
        return;
    auto *m = new QMimeData;
    KUrlMimeData::setUrls({urlOf(from)}, {urlOf(from)}, m);
    if (k == Favorite)
        m->setData(favoriteMime, QByteArray::number(from->parent()->indexOfChild(from)));
    auto *d = new QDrag(this);
    d->setMimeData(m);
    d->setPixmap(from->icon(0).pixmap(QSize(32, 32), devicePixelRatio()));
    d->setHotSpot({16, 24});
    d->exec(Qt::CopyAction | Qt::MoveAction | Qt::LinkAction, Qt::LinkAction);
}

void NavPane::mouseReleaseEvent(QMouseEvent *e)
{
    auto *i = itemAt(e->position().toPoint());
    if (m_press.x() < 0 || !i || i != itemAt(m_press))
        return;
    if (e->button() == Qt::LeftButton)
        activate(i, e->modifiers() & Qt::ControlModifier);
    else if (e->button() == Qt::MiddleButton)
        activate(i, true);
}

void NavPane::mouseDoubleClickEvent(QMouseEvent *e)
{
    auto *i = itemAt(e->position().toPoint());
    if (i && e->button() == Qt::LeftButton && kind(i) != Favorites && !arrowRect(i).contains(e->position().toPoint()))
        i->setExpanded(!i->isExpanded());
    else
        mousePressEvent(e);
}

void NavPane::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) {
        activate(currentItem(), false);
        return;
    }
    auto *before = currentItem();
    QTreeWidget::keyPressEvent(e);
    while (kind(currentItem()) == Gap && currentItem()) { // jump over the empty space
        auto *n = e->key() == Qt::Key_Up ? itemAbove(currentItem()) : itemBelow(currentItem());
        if (!n)
            break;
        setCurrentItem(n);
    }
    if (currentItem() != before)
        m_keys.start();
    viewport()->update();
}

// ---------------------------------------------------------------- dropping

void NavPane::dragEnterEvent(QDragEnterEvent *e)
{
    if (e->mimeData()->hasUrls())
        e->acceptProposedAction();
}

void NavPane::dragMoveEvent(QDragMoveEvent *e)
{
    auto *i = itemAt(e->position().toPoint());
    const auto k = kind(i);
    const bool order = e->mimeData()->hasFormat(favoriteMime) && (k == Favorite || k == Favorites);
    if (i != m_drop) {
        m_drop = k == Gap || k == Libraries || k == Computer || k == Network || k == Other ? nullptr : i;
        m_open.start(900, this);
        viewport()->update();
    }
    if (order || k == Favorites || (m_drop && e->mimeData()->hasUrls())) {
        const auto m = e->modifiers();
        e->setDropAction(order || k == Favorites || m & Qt::AltModifier ? Qt::LinkAction : m & Qt::ControlModifier ? Qt::CopyAction : Qt::MoveAction);
        e->accept();
    } else
        e->ignore();
}

void NavPane::dragLeaveEvent(QDragLeaveEvent *)
{
    m_drop = nullptr;
    m_open.stop();
    viewport()->update();
}

void NavPane::timerEvent(QTimerEvent *e)
{
    if (e->timerId() != m_open.timerId())
        return QTreeWidget::timerEvent(e);
    m_open.stop();
    if (m_drop && !m_drop->isExpanded())
        m_drop->setExpanded(true);
}

void NavPane::dropEvent(QDropEvent *e)
{
    auto *i = itemAt(e->position().toPoint());
    const auto k = kind(i);
    m_drop = nullptr;
    m_open.stop();
    viewport()->update();
    if (e->mimeData()->hasFormat(favoriteMime) && (k == Favorite || k == Favorites)) { // a new order
        auto l = favorites();
        const int from = e->mimeData()->data(favoriteMime).toInt();
        const int to = k == Favorites ? 0 : i->parent()->indexOfChild(i);
        if (from >= 0 && from < l.size()) {
            l.move(from, qBound(0, to, int(l.size()) - 1));
            e->setDropAction(Qt::LinkAction);
            e->accept();
            QTimer::singleShot(0, this, [l] { saveFavorites(l); });
        }
        return;
    }
    if (k == Favorites) {
        const auto urls = KUrlMimeData::urlsFromMimeData(e->mimeData());
        e->setDropAction(Qt::LinkAction);
        e->accept();
        QTimer::singleShot(0, this, [urls] {
            for (const auto &u : urls)
                if (!u.isLocalFile() || QFileInfo(u.toLocalFile()).isDir())
                    addFavorite(u);
        });
        return;
    }
    QUrl to = urlOf(i);
    if (k == LibraryItem)
        to = Places::library(i->data(0, Qt::UserRole + 4).toString()).folders.value(0);
    if (k == Gap || !to.isValid() || k == Libraries || k == Computer || k == Network)
        return;
    Files::drop(e, to, window());
}

// ---------------------------------------------------------------- menus

void NavPane::rename(QTreeWidgetItem *i, const QString &name)
{
    if (!i || name.isEmpty() || name == i->text(0))
        return;
    if (kind(i) == Favorite) {
        auto l = favorites();
        const int n = i->parent()->indexOfChild(i);
        if (n < l.size()) {
            l[n].second = name;
            QTimer::singleShot(0, this, [l] { saveFavorites(l); });
        }
    } else if (kind(i) == LibraryItem) {
        const auto id = i->data(0, Qt::UserRole + 4).toString();
        QTimer::singleShot(0, this, [this, id, name] {
            renameLibrary(id, name, window(), [this] {
                fillLibraries();
                find();
            });
        });
    } else if (kind(i) == Folder) {
        const QUrl from = urlOf(i);
        QUrl to = from.adjusted(QUrl::StripTrailingSlash | QUrl::RemoveFilename);
        to.setPath(to.path() + KIO::encodeFileName(name));
        auto *job = KIO::rename(from, to, KIO::HideProgressInfo);
        Files::attach(job, window());
        KIO::FileUndoManager::self()->recordJob(KIO::FileUndoManager::Rename, {from}, to, job);
    }
}

void NavPane::contextMenuEvent(QContextMenuEvent *e)
{
    auto *i = e->reason() == QContextMenuEvent::Keyboard ? currentItem() : itemAt(e->pos());
    const auto k = kind(i);
    if (k == Gap)
        return;
    const QUrl url = urlOf(i);
    const QPersistentModelIndex kept = indexFromItem(i);
    const auto again = [this, kept](auto f) { // the tree may have been filled anew while the menu was open
        return [this, kept, f] {
            if (auto *x = kept.isValid() ? itemFromIndex(kept) : nullptr)
                f(x);
        };
    };
    QMenu m(this);
    if (k != Favorite && (i->childCount() || i->childIndicatorPolicy() == QTreeWidgetItem::ShowIndicator)) {
        m.addAction(i->isExpanded() ? "Collapse" : "Expand", this, again([](QTreeWidgetItem *x) { x->setExpanded(!x->isExpanded()); }));
        m.addSeparator();
    }
    if (k != Favorites) {
        auto *a = m.addAction(k == Other ? "Open" : "Open in new window", this, again([this](QTreeWidgetItem *x) { activate(x, true); }));
        if (k == Favorite || k == Other)
            m.setDefaultAction(a);
    }
    if (k == Favorites) {
        const QUrl here = m_url;
        if (here.isValid())
            m.addAction("Add current location to Favorites", this, [here] { addFavorite(here); });
        m.addAction("Sort by name", this, [] {
            auto l = favorites();
            std::sort(l.begin(), l.end(), [](const auto &a, const auto &b) { return (a.second.isEmpty() ? Places::name(a.first) : a.second).localeAwareCompare(b.second.isEmpty() ? Places::name(b.first) : b.second) < 0; });
            saveFavorites(l);
        });
        m.addAction("Restore favorite links", this, [] {
            auto l = favorites();
            for (const auto &u : {Places::recent(), Places::downloads(), Places::desktop()}) {
                bool have = false;
                for (const auto &f : l)
                    have |= Places::same(f.first, u);
                if (!have)
                    l.prepend({u, {}});
            }
            saveFavorites(l);
        });
    } else if (k == Favorite) {
        m.addSeparator();
        m.addAction("Remove", this, again([](QTreeWidgetItem *x) {
            auto l = favorites();
            l.removeAt(x->parent()->indexOfChild(x));
            saveFavorites(l);
        }));
        m.addAction("Rename", this, again([this](QTreeWidgetItem *x) { edit(indexFromItem(x)); }));
        m.addSeparator();
        m.addAction("Properties", this, [this, url] { Q_EMIT wantProperties(url); });
    } else if (k == Libraries) {
        m.addSeparator();
        m.addAction("New library", this, [this] {
            QString n = "New Library";
            for (int c = 2; !Places::library(n).id.isEmpty(); ++c)
                n = QStringLiteral("New Library (%1)").arg(c);
            Places::addLibrary(n);
            fillLibraries();
            auto *r = root(Libraries);
            r->setExpanded(true);
            edit(indexFromItem(r->child(r->childCount() - 1)));
        });
        m.addAction("Restore default libraries", this, [this] {
            Places::restoreLibraries();
            fillLibraries();
            find();
        });
    } else if (k == LibraryItem) {
        const auto id = i->data(0, Qt::UserRole + 4).toString();
        m.addSeparator();
        m.addAction("Rename", this, again([this](QTreeWidgetItem *x) { edit(indexFromItem(x)); }));
        m.addAction("Delete", this, [this, id] {
            deleteLibrary(id, window(), [this] {
                fillLibraries();
                find();
            });
        });
        m.addSeparator();
        m.addAction("Properties", this, [this, id] { Q_EMIT wantLibrary(id); });
    } else if (k == DriveItem) {
        const auto d = Drives::self()->list().value(i->data(0, Qt::UserRole + 5).toInt());
        if (AutoPlayWindow::fits(d))
            m.addAction("Open AutoPlay...", this, [d] { new AutoPlayWindow(d, true); });
        if (d.ejectable) {
            m.addSeparator();
            m.addAction(icon("media-eject"), "Eject", this, [this, d] { Drives::self()->eject(d, window()); });
        } else if (d.type == "Network Location") {
            m.addSeparator();
            m.addAction("Disconnect", this, [d] { Drives::self()->remove(d); });
        }
        if (d.mounted) {
            m.addSeparator();
            m.addAction("Add to Favorites", this, [url] { addFavorite(url); });
            m.addAction("Properties", this, [this, url] { Q_EMIT wantProperties(url); });
        }
    } else if (k == Computer) {
        m.addSeparator();
        m.addAction("Map network drive...", this, [this] { Files::mapDrive(window()); });
        m.addAction("Manage disks", this, [] { run("lin09-disks"); });
        m.addSeparator();
        m.addAction("Properties", this, [] { run("lin09-controlpanel", {"system"}); });
    } else if (k == Network) {
        m.addSeparator();
        m.addAction("Map network drive...", this, [this] { Files::mapDrive(window()); });
        m.addAction("Properties", this, [] { run("lin09-controlpanel", {"network"}); });
    } else if (k == Folder && url.scheme() == "trash") {
        m.addAction("Empty Recycle Bin", this, [this] { Files::emptyTrash(window()); });
    } else if (k == Folder) {
        m.addSeparator();
        m.addAction("Add to Favorites", this, [url] { addFavorite(url); });
        m.addSeparator();
        const bool loose = Places::removable(url), writable = Places::writable(url); // nothing of this on a CD
        if (loose)
            m.addAction("Cut", this, [url] { Files::toClipboard({url}, true); });
        m.addAction("Copy", this, [url] { Files::toClipboard({url}, false); });
        if (writable)
            m.addAction("Paste", this, [this, url] { Files::paste(url, window()); })->setEnabled(Files::canPaste());
        m.addSeparator();
        if (i->parent() && loose) {
            m.addAction("Delete", this, [this, url] { Files::remove({url}, false, window()); });
            m.addAction("Rename", this, again([this](QTreeWidgetItem *x) { edit(indexFromItem(x)); }));
            m.addSeparator();
        }
        if (writable)
            m.addAction("New folder", this, again([this, url](QTreeWidgetItem *x) {
                x->setExpanded(true);
                Files::newFolder(url, window(), [](const QUrl &) {});
            }));
        m.addSeparator();
        m.addAction("Properties", this, [this, url] { Q_EMIT wantProperties(url); });
    }
    m.exec(e->globalPos());
}
