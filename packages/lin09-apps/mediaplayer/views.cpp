// SPDX-License-Identifier: GPL-2.0-or-later
#include "views.h"
#include "dialogs.h"
#include "look.h"
#include <KIO/CopyJob>
#include <KIO/MkpathJob>
#include <QApplication>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QDir>
#include <QDirIterator>
#include <QDrag>
#include <QFileInfo>
#include <QHeaderView>
#include <QListWidget>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollBar>
#include <QStandardItemModel>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QVBoxLayout>
#include <Solid/Device>
#include <Solid/DeviceNotifier>
#include <Solid/StorageAccess>
#include <Solid/StorageDrive>
#include <Solid/StorageVolume>

using namespace Lin09;
using Look::c;

static const int RowHeight = 22, CoverSize = 96;

// ---------------------------------------------------------------- stars

static QPainterPath star(const QPointF &m, qreal r)
{
    QPainterPath p;
    for (int i = 0; i < 10; ++i) {
        const qreal a = (i * 36 - 90) * M_PI / 180, k = i % 2 ? r * .42 : r;
        const QPointF q(m.x() + std::cos(a) * k, m.y() + std::sin(a) * k);
        i ? p.lineTo(q) : p.moveTo(q);
    }
    p.closeSubpath();
    return p;
}

void paintStars(QPainter *p, const QRectF &r, int stars, int hover)
{
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    const qreal step = qMin(15.0, r.width() / 5);
    for (int i = 0; i < 5; ++i) {
        const auto s = star({r.left() + step * (i + .5), r.center().y() + .5}, step * .46);
        const bool on = hover >= 0 ? i < hover : i < stars;
        QLinearGradient g(s.boundingRect().topLeft(), s.boundingRect().bottomLeft());
        if (on && hover >= 0)
            g.setColorAt(0, QColor(0x8fd0ff)), g.setColorAt(1, QColor(0x1f78d1));
        else if (on)
            g.setColorAt(0, QColor(0xffe27a)), g.setColorAt(1, QColor(0xf0a010));
        else
            g.setColorAt(0, c(0xe8edf3)), g.setColorAt(1, c(0xd0d8e2));
        p->setPen(QPen(on ? hover >= 0 ? QColor(0x1a62ad) : QColor(0xc07c08) : c(0xb4bfcc), .7));
        p->setBrush(g);
        p->drawPath(s);
    }
    p->restore();
}

int starsAt(const QRectF &r, qreal x)
{
    const qreal step = qMin(15.0, r.width() / 5);
    const qreal at = (x - r.left()) / step;
    return at < 0 || at >= 5 ? -1 : int(at) + 1;
}

// ---------------------------------------------------------------- dragging

QMimeData *dragData(const QList<Track> &l)
{
    auto *m = new QMimeData;
    QList<QUrl> u;
    for (const auto &t : l)
        u << t.url();
    m->setUrls(u);
    return m;
}

QList<Track> tracksIn(const QString &path)
{
    auto *lib = Library::self();
    const QFileInfo i(path);
    if (i.suffix().startsWith("m3u", Qt::CaseInsensitive))
        return lib->load({i.completeBaseName(), path});
    QList<Track> l;
    if (i.isDir()) {
        QStringList files;
        QDirIterator d(path, QDir::Files | QDir::Readable, QDirIterator::Subdirectories);
        while (d.hasNext()) {
            Track::Kind k;
            if (Library::plays(d.next(), &k) && k != Track::Picture)
                files << d.filePath();
        }
        files.sort(Qt::CaseInsensitive);
        for (const auto &f : std::as_const(files))
            l << lib->track(f);
        std::stable_sort(l.begin(), l.end(), [](const Track &a, const Track &b) { return a.albumKey() == b.albumKey() && std::pair(a.disc, a.number) < std::pair(b.disc, b.number); });
    } else if (i.exists())
        l << lib->track(path);
    return l;
}

QList<Track> dropped(const QMimeData *m)
{
    QList<Track> l;
    for (const auto &u : m->urls())
        l << (u.isLocalFile() ? tracksIn(u.toLocalFile()) : QList<Track>{Library::self()->track(u.toString())});
    return l;
}

// ---------------------------------------------------------------- songs

TrackView::TrackView(QWidget *parent) : QAbstractScrollArea(parent)
{
    setFrameShape(NoFrame);
    setFocusPolicy(Qt::StrongFocus);
    viewport()->setMouseTracking(true);
    verticalScrollBar()->setSingleStep(RowHeight * 2);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_header = new QHeaderView(Qt::Horizontal, this);
    m_header->setSectionsClickable(true);
    m_header->setHighlightSections(false);
    m_header->setStretchLastSection(false);
    m_header->setMinimumSectionSize(30);
    m_header->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    connect(m_header, &QHeaderView::sectionResized, viewport(), qOverload<>(&QWidget::update));
    connect(m_header, &QHeaderView::sectionClicked, this, [this](int i) {
        const bool same = m_header->isSortIndicatorShown() && m_header->sortIndicatorSection() == i;
        sortBy(i, same && m_header->sortIndicatorOrder() == Qt::AscendingOrder ? Qt::DescendingOrder : Qt::AscendingOrder);
    });
    connect(verticalScrollBar(), &QScrollBar::valueChanged, viewport(), qOverload<>(&QWidget::update));
    connect(Library::self(), &Library::coversChanged, viewport(), qOverload<>(&QWidget::update));
    connect(Player::self(), &Player::currentChanged, viewport(), qOverload<>(&QWidget::update));
    connect(Player::self(), &Player::stateChanged, viewport(), qOverload<>(&QWidget::update));
}

QList<TrackView::Column> TrackView::columns() const { return m_mode == Albums ? QList<Column>{Album, Number, Title, Length, Rating, Artist} : QList<Column>{Title, Length, Rating, Artist, Album, Genre, Year, Number}; }

void TrackView::show(const QList<Track> &l, Mode mode, const QString &empty)
{
    const bool other = mode != m_mode || !m_header->model();
    QSet<QString> was;
    for (const auto &t : selected())
        was << t.file;
    const bool same = l.size() == m_all.size() && !l.isEmpty() && l.first().file == m_all.first().file;
    m_all = l, m_mode = mode, m_empty = empty, m_picked.clear(), m_at = m_from = m_hover = -1;
    if (other) {
        static const QHash<int, QString> names{{Number, "#"}, {Title, "Title"}, {Length, "Length"}, {Rating, "Rating"}, {Artist, "Contributing artist"}, {Album, "Album"}, {Genre, "Genre"}, {Year, "Release year"}};
        auto *m = new QStandardItemModel(0, columns().size(), m_header);
        for (int i = 0; i < columns().size(); ++i)
            m->setHorizontalHeaderItem(i, new QStandardItem(names[columns()[i]]));
        auto *old = m_header->model();
        m_header->setModel(m);
        delete old;
        m_header->setSortIndicatorShown(false);
    }
    for (int i = 0; i < m_all.size(); ++i)
        if (was.contains(m_all[i].file))
            m_picked << i, m_at = m_from = i;
    m_header->show();
    lay();
    if (!same)
        verticalScrollBar()->setValue(0);
    viewport()->update();
    Q_EMIT selectionChanged();
}

void TrackView::lay()
{
    const int w = viewport()->width();
    if (m_header->count()) {
        const QSignalBlocker b(m_header);
        if (m_mode == Albums) {
            // with little room the titles come first; the list at the right shows the lengths too
            const int artist = w > 700 ? qMin(230, w / 5) : 0, stars = w > 500 ? 92 : 0, length = w > 460 ? 58 : 0;
            const int album = qBound(length ? 226 : 196, w * 36 / 100, 330);
            const int sizes[] = {album, 34, w - album - 34 - length - stars - artist, length, stars, artist};
            for (int i = 0; i < 6; ++i) {
                m_header->setSectionHidden(i, sizes[i] <= 0);
                if (sizes[i] > 0)
                    m_header->resizeSection(i, sizes[i]);
            }
        } else {
            // what matters less goes when there is little room; the user's own widths stay as they are
            const bool hide[] = {false, false, false, false, false, w < 620, w < 760, w < 840};
            const int parts[] = {30, 0, 0, 22, 24, 14, 0, 0}, fixed[] = {0, 58, 92, 0, 0, 0, 86, 34};
            int rest = w - 8, all = 0;
            bool changed = !property("laid").toBool();
            for (int i = 0; i < 8; ++i) {
                changed |= m_header->isSectionHidden(i) != hide[i];
                m_header->setSectionHidden(i, hide[i]);
                if (!hide[i])
                    rest -= fixed[i], all += parts[i];
            }
            if (changed || m_header->length() > w || m_header->length() < w - 60)
                for (int i = 0; i < 8; ++i)
                    if (!hide[i])
                        m_header->resizeSection(i, fixed[i] ? fixed[i] : qMax(46, rest * parts[i] / all));
            setProperty("laid", true);
        }
    }
    m_groups.clear(), m_y.clear();
    int y = 0;
    if (m_mode == Albums)
        for (int i = 0; i < m_all.size();) {
            int n = 1;
            while (i + n < m_all.size() && m_all[i + n].albumKey() == m_all[i].albumKey())
                ++n;
            const int h = qMax(CoverSize + 24, n * RowHeight + 20);
            m_groups << Group{i, n, y, h};
            for (int k = 0; k < n; ++k)
                m_y << y + 9 + k * RowHeight;
            y += h, i += n;
        }
    else
        for (int i = 0; i < m_all.size(); ++i)
            m_y << y + 2, y += RowHeight;
    m_height = y + 4;
    verticalScrollBar()->setPageStep(viewport()->height());
    verticalScrollBar()->setRange(0, qMax(0, m_height - viewport()->height()));
}

void TrackView::resizeEvent(QResizeEvent *)
{
    const int h = m_header->sizeHint().height();
    setViewportMargins(0, h, 0, 0);
    m_header->setGeometry(viewport()->x(), 0, width(), h);
    lay();
}

QString TrackView::text(const Track &t, Column k) const
{
    switch (k) {
    case Number: return t.number ? QString::number(t.number) : QString();
    case Title: return t.title;
    case Length: return lengthText(t.seconds);
    case Artist: return t.artist;
    case Album: return t.album;
    case Genre: return t.genre;
    case Year: return t.year ? QString::number(t.year) : QString();
    default: return {};
    }
}

void TrackView::sortBy(int column, Qt::SortOrder order)
{
    const auto k = columns().value(column);
    const auto less = [&](const Track &a, const Track &b) {
        switch (k) {
        case Number: return a.number < b.number;
        case Length: return a.seconds < b.seconds;
        case Rating: return a.stars < b.stars;
        case Year: return a.year < b.year;
        default: return text(a, k).localeAwareCompare(text(b, k)) < 0;
        }
    };
    m_header->setSortIndicatorShown(true);
    m_header->setSortIndicator(column, order);
    const bool up = order == Qt::AscendingOrder;
    if (m_mode == Albums && k != Album) { // inside of the albums
        for (const auto &g : std::as_const(m_groups))
            std::stable_sort(m_all.begin() + g.first, m_all.begin() + g.first + g.count, [&](const Track &a, const Track &b) { return up ? less(a, b) : less(b, a); });
    } else
        std::stable_sort(m_all.begin(), m_all.end(), [&](const Track &a, const Track &b) { return up ? less(a, b) : less(b, a); });
    m_picked.clear();
    lay();
    viewport()->update();
}

QRect TrackView::columnRect(Column k) const
{
    const int i = columns().indexOf(k);
    if (i < 0 || m_header->isSectionHidden(i))
        return {};
    return {m_header->sectionViewportPosition(i), 0, m_header->sectionSize(i), RowHeight};
}

QRect TrackView::rowRect(int i) const
{
    const int left = m_mode == Albums ? columnRect(Number).left() - 4 : 2;
    return {left, m_y[i] - verticalScrollBar()->value(), viewport()->width() - left - 4, RowHeight};
}

int TrackView::rowAt(const QPoint &p) const
{
    const int y = p.y() + verticalScrollBar()->value();
    const auto i = std::upper_bound(m_y.cbegin(), m_y.cend(), y) - m_y.cbegin() - 1;
    return i >= 0 && i < m_y.size() && rowRect(int(i)).contains(p) ? int(i) : -1;
}

int TrackView::coverAt(const QPoint &p) const
{
    if (m_mode != Albums || p.x() >= columnRect(Number).left() - 4)
        return -1;
    const int y = p.y() + verticalScrollBar()->value();
    for (int i = 0; i < m_groups.size(); ++i)
        if (y >= m_groups[i].y && y < m_groups[i].y + m_groups[i].h)
            return i;
    return -1;
}

void TrackView::paintEvent(QPaintEvent *)
{
    Look::dark = isDark(this);
    QPainter p(viewport());
    const QRect v = viewport()->rect();
    QLinearGradient back(0, 0, 0, v.height());
    back.setColorAt(0, c(0xffffff)), back.setColorAt(.55, c(0xfbfdff)), back.setColorAt(1, c(0xe6effa));
    p.fillRect(v, back);
    if (m_all.isEmpty()) {
        p.setPen(c(0x50617a));
        p.drawText(v.adjusted(40, 50, -40, 0), Qt::AlignHCenter | Qt::TextWordWrap, m_empty);
        return;
    }
    const int top = verticalScrollBar()->value();
    const auto playing = Player::self()->current().file;
    const QFontMetrics fm(font());
    if (m_mode == Albums) {
        const QRect a = columnRect(Album);
        for (const auto &g : std::as_const(m_groups)) {
            const int y = g.y - top;
            if (y > v.height() || y + g.h < 0)
                continue;
            const auto &t = m_all[g.first];
            const QRect r(a.left() + 14, y + 11, CoverSize, CoverSize);
            for (int i = 4; i > 0; --i)
                p.fillRect(r.adjusted(-1 + i, -1 + i, i, i), QColor(30, 50, 80, 14));
            p.drawPixmap(r, Library::self()->cover(t, CoverSize, devicePixelRatio()));
            p.setPen(QColor(40, 60, 90, 120));
            p.drawRect(r.adjusted(0, 0, -1, -1));
            const QRect words(r.right() + 11, r.top() - 1, a.right() - r.right() - 16, 18);
            const QString lines[] = {t.album, t.by(), t.genre, t.year ? QString::number(t.year) : QString()};
            int n = 0;
            for (const auto &l : lines) {
                if (l.isEmpty())
                    continue;
                p.setPen(n ? c(0x52647c) : c(0x000000));
                p.drawText(words.translated(0, n++ * 19), Qt::AlignLeft | Qt::AlignVCenter, fm.elidedText(l, Qt::ElideRight, words.width()));
            }
            if (&g != &m_groups.last()) {
                QLinearGradient line(8, 0, v.width(), 0);
                line.setColorAt(0, c(0xc9d9ec)), line.setColorAt(1, c(0xc9d9ec, 0));
                p.fillRect(QRect(8, y + g.h - 1, v.width() - 16, 1), line);
            }
        }
    }
    const bool active = hasFocus() || !isActiveWindow();
    for (int i = 0; i < m_all.size(); ++i) {
        const QRect r = rowRect(i);
        if (r.bottom() < 0)
            continue;
        if (r.top() > v.height())
            break;
        const auto &t = m_all[i];
        if (m_picked.contains(i) || i == m_hover)
            Look::row(&p, r, m_picked.contains(i), i == m_hover, active);
        const bool now = t.file == playing;
        for (const auto k : columns()) {
            if (k == Album && m_mode == Albums)
                continue;
            QRect q = columnRect(k);
            if (q.isEmpty())
                continue;
            q = QRect(q.left() + 6, r.top(), q.width() - 10, r.height());
            if (k == Rating) {
                paintStars(&p, q, t.stars, i == m_hover ? m_star : -1);
                continue;
            }
            p.setPen(now ? linkBlue() : k == Title ? c(0x000000) : c(0x52647c));
            if (now && k == (m_mode == Albums ? Number : Title) && !Player::self()->stopped()) {
                paintSign(&p, QRectF(q.left() - 3, q.center().y() - 7, 15, 15), Player::self()->playing() ? Sign::Volume : Sign::Pause, linkBlue());
                if (k == Number)
                    continue;
                q.setLeft(q.left() + 16);
            }
            p.drawText(q, Qt::AlignVCenter | (k == Length ? Qt::AlignRight : Qt::AlignLeft), fm.elidedText(text(t, k), Qt::ElideRight, q.width()));
        }
    }
}

QList<Track> TrackView::selected() const
{
    auto rows = m_picked.values();
    std::sort(rows.begin(), rows.end());
    QList<Track> l;
    for (const int i : std::as_const(rows))
        l << m_all.value(i);
    return l;
}

void TrackView::selectAll()
{
    for (int i = 0; i < m_all.size(); ++i)
        m_picked << i;
    viewport()->update();
    Q_EMIT selectionChanged();
}

void TrackView::reveal(const QString &file)
{
    for (int i = 0; i < m_all.size(); ++i)
        if (m_all[i].file == file) {
            m_picked = {i}, m_at = m_from = i;
            verticalScrollBar()->setValue(m_y[i] - viewport()->height() / 2);
            viewport()->update();
            Q_EMIT selectionChanged();
            return;
        }
}

void TrackView::pick(int i, Qt::KeyboardModifiers m)
{
    if (i < 0)
        return;
    if (m & Qt::ShiftModifier && m_from >= 0) {
        if (!(m & Qt::ControlModifier))
            m_picked.clear();
        for (int k = qMin(i, m_from); k <= qMax(i, m_from); ++k)
            m_picked << k;
    } else if (m & Qt::ControlModifier) {
        m_picked.contains(i) ? void(m_picked.remove(i)) : void(m_picked << i);
        m_from = i;
    } else
        m_picked = {i}, m_from = i;
    m_at = i;
    const QRect r = rowRect(i);
    if (r.top() < 0)
        verticalScrollBar()->setValue(verticalScrollBar()->value() + r.top() - 4);
    else if (r.bottom() > viewport()->height())
        verticalScrollBar()->setValue(verticalScrollBar()->value() + r.bottom() - viewport()->height() + 4);
    viewport()->update();
    Q_EMIT selectionChanged();
}

void TrackView::mousePressEvent(QMouseEvent *e)
{
    setFocus();
    const auto p = e->position().toPoint();
    const int i = rowAt(p), g = coverAt(p);
    m_press = p, m_drag = false, m_wait = false;
    if (i >= 0 && e->button() == Qt::LeftButton && m_star >= 0) {
        const int s = m_all[i].stars == m_star ? 0 : m_star; // the same star again takes the rating away
        const auto l = m_picked.contains(i) ? selected() : QList<Track>{m_all[i]};
        for (const auto &t : l) {
            Library::self()->setStars(t.file, s);
            for (auto &x : m_all)
                if (x.file == t.file)
                    x.stars = s;
        }
        return;
    }
    if (i >= 0) {
        if (m_picked.contains(i) && !e->modifiers())
            m_wait = e->button() == Qt::LeftButton; // perhaps several are going to be dragged
        else
            pick(i, e->modifiers());
        m_drag = e->button() == Qt::LeftButton;
    } else if (g >= 0) {
        if (!(e->modifiers() & Qt::ControlModifier))
            m_picked.clear();
        for (int k = 0; k < m_groups[g].count; ++k)
            m_picked << m_groups[g].first + k;
        m_from = m_at = m_groups[g].first;
        m_drag = e->button() == Qt::LeftButton;
        viewport()->update();
        Q_EMIT selectionChanged();
    } else {
        m_picked.clear();
        viewport()->update();
        Q_EMIT selectionChanged();
    }
}

void TrackView::mouseMoveEvent(QMouseEvent *e)
{
    const auto p = e->position().toPoint();
    if (e->buttons() & Qt::LeftButton && m_drag && (p - m_press).manhattanLength() > QApplication::startDragDistance()) {
        m_drag = m_wait = false;
        const auto l = selected();
        if (l.isEmpty())
            return;
        auto *d = new QDrag(this);
        d->setMimeData(dragData(l));
        d->setPixmap(Library::self()->cover(l.first(), 48, devicePixelRatio()));
        d->exec(Qt::CopyAction);
        return;
    }
    const int i = rowAt(p);
    int s = -1;
    if (i >= 0)
        if (const QRect q = columnRect(Rating); !q.isEmpty() && p.x() >= q.left() + 4)
            s = starsAt(QRectF(q.left() + 6, 0, q.width() - 10, 1), p.x());
    if (i != m_hover || s != m_star) {
        m_hover = i, m_star = s;
        viewport()->update();
    }
}

void TrackView::mouseReleaseEvent(QMouseEvent *)
{
    if (m_wait)
        pick(rowAt(m_press), {});
    m_drag = m_wait = false;
}

void TrackView::mouseDoubleClickEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton || m_star >= 0)
        return;
    const auto p = e->position().toPoint();
    const int i = rowAt(p), g = coverAt(p);
    if (g >= 0)
        return Q_EMIT play(m_all.mid(m_groups[g].first, m_groups[g].count), 0);
    if (i < 0)
        return;
    if (m_mode == Albums) {
        for (const auto &x : std::as_const(m_groups))
            if (i >= x.first && i < x.first + x.count)
                return Q_EMIT play(m_all.mid(x.first, x.count), i - x.first);
    }
    Q_EMIT play(m_all, i);
}

void TrackView::contextMenuEvent(QContextMenuEvent *e)
{
    const bool key = e->reason() == QContextMenuEvent::Keyboard;
    if (key && m_at >= 0)
        return Q_EMIT menu(viewport()->mapToGlobal(rowRect(m_at).center()));
    if (rowAt(viewport()->mapFromGlobal(e->globalPos())) >= 0 || coverAt(viewport()->mapFromGlobal(e->globalPos())) >= 0)
        Q_EMIT menu(e->globalPos());
}

void TrackView::keyPressEvent(QKeyEvent *e)
{
    const int page = qMax(1, viewport()->height() / RowHeight - 1), last = m_all.size() - 1;
    if (last < 0)
        return QAbstractScrollArea::keyPressEvent(e);
    const auto m = e->modifiers() & Qt::ShiftModifier;
    switch (e->key()) {
    case Qt::Key_Up: return pick(qMax(0, m_at - 1), m);
    case Qt::Key_Down: return pick(qMin(last, m_at + 1), m);
    case Qt::Key_PageUp: return pick(qMax(0, m_at - page), m);
    case Qt::Key_PageDown: return pick(qMin(last, m_at + page), m);
    case Qt::Key_Home: return pick(0, m);
    case Qt::Key_End: return pick(last, m);
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (m_picked.size() > 1)
            Q_EMIT play(selected(), 0);
        else if (m_at >= 0)
            Q_EMIT play(m_all, m_at);
        return;
    case Qt::Key_Delete: return Q_EMIT remove();
    default: break;
    }
    if (e->matches(QKeySequence::SelectAll))
        return selectAll();
    // the first letters of a title
    if (e->text().size() == 1 && e->text()[0].isLetterOrNumber() && !(e->modifiers() & (Qt::ControlModifier | Qt::AltModifier))) {
        if (e->timestamp() - m_typedAt > 900)
            m_typed.clear();
        m_typedAt = e->timestamp();
        m_typed += e->text();
        for (int k = 0; k <= last; ++k) {
            const int i = (qMax(0, m_at) + (m_typed.size() == 1 ? 1 : 0) + k) % (last + 1);
            if (m_all[i].title.startsWith(m_typed, Qt::CaseInsensitive))
                return pick(i, {});
        }
        return;
    }
    QAbstractScrollArea::keyPressEvent(e);
}

bool TrackView::viewportEvent(QEvent *e)
{
    if (e->type() == QEvent::Leave && m_hover >= 0) {
        m_hover = m_star = -1;
        viewport()->update();
    }
    return QAbstractScrollArea::viewportEvent(e);
}

// ---------------------------------------------------------------- tiles

class TileView::Model : public QAbstractListModel
{
public:
    using QAbstractListModel::QAbstractListModel;
    QList<Tile> list;
    int rowCount(const QModelIndex &p) const override { return p.isValid() ? 0 : list.size(); }
    QVariant data(const QModelIndex &i, int role) const override
    {
        if (role == Qt::DisplayRole)
            return list[i.row()].title;
        if (role == Qt::ToolTipRole)
            return list[i.row()].title + (list[i.row()].sub.isEmpty() ? QString() : "\n" + list[i.row()].sub);
        return {};
    }
    Qt::ItemFlags flags(const QModelIndex &) const override { return Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled; }
    void set(const QList<Tile> &l)
    {
        beginResetModel();
        list = l;
        endResetModel();
    }
};

class TileView::Delegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override { return {136, 160}; }
    void paint(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i) const override
    {
        Look::dark = isDark(o.widget);
        const auto &t = static_cast<const Model *>(i.model())->list[i.row()];
        const bool on = o.state & QStyle::State_Selected, hover = o.state & QStyle::State_MouseOver;
        const QRect r = o.rect.adjusted(3, 3, -3, -3);
        if (on || hover)
            Look::row(p, r, on, hover, o.state & QStyle::State_Active);
        p->save();
        p->setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        const qreal dpr = o.widget->devicePixelRatio();
        const QRect pic(r.left() + (r.width() - 100) / 2, r.top() + 8, 100, 100);
        if (t.kind == Track::Music) {
            // a pile of covers for artists, genres and playlists
            const int n = qMin(3, int(t.covers.size()));
            for (int k = n - 1; k >= 0; --k) {
                const int s = n > 1 ? 82 : 98;
                const QRect q(pic.left() + (n > 1 ? k * 8 : 1), pic.bottom() - s + 1 - (n > 1 ? k * 8 : 1), s, s);
                for (int z = 3; z > 0; --z)
                    p->fillRect(q.adjusted(z - 1, z - 1, z, z), QColor(20, 40, 70, 20));
                p->drawPixmap(q, Library::self()->cover(t.covers[k], s, dpr));
                p->setPen(QPen(QColor(255, 255, 255, 200), 1));
                p->setBrush(Qt::NoBrush);
                p->drawRect(QRectF(q).adjusted(1.5, 1.5, -1.5, -1.5));
                p->setPen(QPen(QColor(30, 50, 80, 150), 1));
                p->drawRect(QRectF(q).adjusted(.5, .5, -.5, -.5));
                // the glass of the case
                QPainterPath g;
                g.moveTo(q.left() + 2, q.top() + 2), g.lineTo(q.right() - 1, q.top() + 2), g.lineTo(q.left() + 2, q.top() + q.height() * .72), g.closeSubpath();
                QLinearGradient l(q.topLeft(), q.bottomLeft());
                l.setColorAt(0, QColor(255, 255, 255, 80)), l.setColorAt(.7, QColor(255, 255, 255, 14));
                p->fillPath(g, l);
            }
            if (!n)
                p->drawPixmap(pic.adjusted(1, 1, -1, -1), Library::general(Track::Music, 98, dpr));
        } else {
            const auto m = Library::self()->cover(t.covers.value(0), 116, dpr);
            const QSizeF s = m.deviceIndependentSize();
            const QRectF q(r.center().x() - s.width() / 2, r.top() + 8 + 100 - s.height(), s.width(), s.height());
            const QRectF at = s.height() > 100 ? QRectF(r.center().x() - s.width() * 50 / s.height(), r.top() + 8, s.width() * 100 / s.height(), 100) : q;
            p->fillRect(at.translated(2, 2), QColor(20, 40, 70, 40));
            p->drawPixmap(at, m, QRectF(m.rect()));
            p->setPen(QPen(QColor(30, 50, 80, 130), 1));
            p->setBrush(Qt::NoBrush);
            p->drawRect(at.adjusted(-.5, -.5, .5, .5));
        }
        const QFontMetrics fm(o.font);
        QRect w(r.left() + 5, pic.bottom() + 8, r.width() - 10, fm.height());
        p->setPen(c(0x000000));
        p->drawText(w, Qt::AlignHCenter, fm.elidedText(t.title, Qt::ElideRight, w.width()));
        p->setPen(c(0x5a6b82));
        p->drawText(w.translated(0, fm.height()), Qt::AlignHCenter, fm.elidedText(t.sub, Qt::ElideRight, w.width()));
        p->restore();
    }
};

TileView::TileView(QWidget *parent) : QListView(parent), m_model(new Model(this))
{
    setModel(m_model);
    setItemDelegate(new Delegate(this));
    setViewMode(IconMode);
    setResizeMode(Adjust);
    setMovement(Static);
    setSelectionMode(ExtendedSelection);
    setUniformItemSizes(true);
    setSpacing(4);
    setFrameShape(NoFrame);
    setMouseTracking(true);
    setDragEnabled(true);
    setVerticalScrollMode(ScrollPerPixel);
    verticalScrollBar()->setSingleStep(24);
    viewport()->setAutoFillBackground(false);
    connect(this, &QListView::doubleClicked, this, [this](const QModelIndex &i) { Q_EMIT open(m_model->list[i.row()]); });
    connect(selectionModel(), &QItemSelectionModel::selectionChanged, this, &TileView::picked);
    connect(Library::self(), &Library::coversChanged, viewport(), qOverload<>(&QWidget::update));
}
TileView::~TileView() = default;

void TileView::show(const QList<Tile> &l, const QString &empty)
{
    m_empty = empty;
    const int at = verticalScrollBar()->value(), n = m_model->list.size();
    m_model->set(l);
    if (n == l.size()) {
        doItemsLayout();
        verticalScrollBar()->setValue(at);
    }
    Q_EMIT picked();
}
const QList<Tile> &TileView::all() const { return m_model->list; }
QList<Tile> TileView::selected() const
{
    auto x = selectionModel()->selectedIndexes();
    std::sort(x.begin(), x.end());
    QList<Tile> l;
    for (const auto &i : std::as_const(x))
        l << m_model->list[i.row()];
    return l;
}

void TileView::paintEvent(QPaintEvent *e)
{
    Look::dark = isDark(this);
    {
        QPainter p(viewport());
        QLinearGradient back(0, 0, 0, viewport()->height());
        back.setColorAt(0, c(0xffffff)), back.setColorAt(.55, c(0xfbfdff)), back.setColorAt(1, c(0xe6effa));
        p.fillRect(viewport()->rect(), back);
        if (m_model->list.isEmpty()) {
            p.setPen(c(0x50617a));
            p.drawText(viewport()->rect().adjusted(40, 50, -40, 0), Qt::AlignHCenter | Qt::TextWordWrap, m_empty);
        }
    }
    QListView::paintEvent(e);
}

void TileView::contextMenuEvent(QContextMenuEvent *e)
{
    if (e->reason() == QContextMenuEvent::Keyboard ? currentIndex().isValid() : indexAt(viewport()->mapFromGlobal(e->globalPos())).isValid())
        Q_EMIT menu(e->reason() == QContextMenuEvent::Keyboard ? viewport()->mapToGlobal(visualRect(currentIndex()).center()) : e->globalPos());
}

void TileView::startDrag(Qt::DropActions)
{
    QList<Track> l;
    for (const auto &t : selected())
        l << t.covers;
    // all songs of the tiles, not only those that are drawn
    QSet<QString> keys;
    for (const auto &t : selected())
        keys << t.key;
    if (l.isEmpty())
        return;
    auto *d = new QDrag(this);
    d->setMimeData(dragData(l));
    d->setPixmap(Library::self()->cover(l.first(), 64, devicePixelRatio()));
    d->exec(Qt::CopyAction);
}

void TileView::keyPressEvent(QKeyEvent *e)
{
    if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) && currentIndex().isValid())
        return Q_EMIT open(m_model->list[currentIndex().row()]);
    QListView::keyPressEvent(e);
}

// ---------------------------------------------------------------- the list at the right

class ListPane::List : public QListWidget
{
public:
    class Draw : public QStyledItemDelegate
    {
    public:
        using QStyledItemDelegate::QStyledItemDelegate;
        QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override { return {60, RowHeight}; }
        void paint(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i) const override
        {
            Look::dark = isDark(o.widget);
            const bool on = o.state & QStyle::State_Selected, hover = o.state & QStyle::State_MouseOver, now = i.data(Qt::UserRole + 1).toBool();
            const QRect r = o.rect.adjusted(2, 0, -2, 0);
            if (on || hover)
                Look::row(p, r, on, hover, o.state & QStyle::State_Active);
            const QFontMetrics fm(o.font);
            const auto time = i.data(Qt::UserRole).toString();
            const int w = fm.horizontalAdvance(time) + 10;
            p->setPen(now ? linkBlue() : c(0x000000));
            p->drawText(r.adjusted(8, 0, -w - 6, 0), Qt::AlignVCenter | Qt::AlignLeft, fm.elidedText(i.data().toString(), Qt::ElideRight, r.width() - w - 14));
            p->setPen(now ? linkBlue() : c(0x52647c));
            p->drawText(r.adjusted(0, 0, -8, 0), Qt::AlignVCenter | Qt::AlignRight, time);
        }
    };
    explicit List(ListPane *pane) : m_pane(pane)
    {
        setItemDelegate(new Draw(this));
        setFrameShape(NoFrame);
        setSelectionMode(ExtendedSelection);
        setDragEnabled(true);
        setAcceptDrops(true);
        setDropIndicatorShown(true);
        setMouseTracking(true);
        setUniformItemSizes(true);
        setContextMenuPolicy(Qt::CustomContextMenu);
        viewport()->setAutoFillBackground(false);
    }
    QList<int> rows() const
    {
        QList<int> l;
        for (const auto &i : selectionModel()->selectedIndexes())
            l << i.row();
        std::sort(l.begin(), l.end());
        return l;
    }

protected:
    void startDrag(Qt::DropActions) override
    {
        const auto &all = m_pane->m_sync ? m_pane->m_syncList : Player::self()->list();
        QList<Track> l;
        for (const int i : rows())
            l << all.value(i);
        if (l.isEmpty())
            return;
        auto *d = new QDrag(this);
        d->setMimeData(dragData(l));
        d->exec(Qt::CopyAction | Qt::MoveAction, Qt::MoveAction);
    }
    void dragEnterEvent(QDragEnterEvent *e) override { e->mimeData()->hasUrls() ? e->acceptProposedAction() : e->ignore(); }
    void dragMoveEvent(QDragMoveEvent *e) override
    {
        QListWidget::dragMoveEvent(e);
        if (e->mimeData()->hasUrls())
            e->acceptProposedAction();
    }
    void dropEvent(QDropEvent *e) override
    {
        const auto p = e->position().toPoint();
        const auto i = indexAt(p);
        const int to = !i.isValid() ? count() : i.row() + (p.y() > visualRect(i).center().y());
        if (e->source() == this) {
            if (m_pane->m_sync)
                return;
            Player::self()->move(rows(), to);
        } else if (m_pane->m_sync)
            m_pane->addSync(dropped(e->mimeData()));
        else
            Player::self()->add(dropped(e->mimeData()), to);
        e->setDropAction(Qt::CopyAction);
        e->accept();
        setState(NoState);
        viewport()->update();
    }
    void keyPressEvent(QKeyEvent *e) override
    {
        if (e->key() == Qt::Key_Delete) {
            if (!m_pane->m_sync)
                return Player::self()->remove(rows());
            auto l = rows();
            while (!l.isEmpty())
                m_pane->m_syncList.removeAt(l.takeLast());
            return m_pane->fill();
        }
        QListWidget::keyPressEvent(e);
    }

private:
    ListPane *m_pane;
};

ListPane::ListPane(QWidget *parent) : QWidget(parent)
{
    setFixedWidth(238);
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(1, 4, 0, 0);
    v->setSpacing(0);
    auto *h = new QHBoxLayout;
    h->setContentsMargins(6, 0, 6, 2);
    const auto button = [&](const QString &text, const QString &pic) {
        auto *b = new QToolButton;
        b->setText(text);
        b->setIcon(icon(pic));
        b->setAutoRaise(true);
        b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        b->setIconSize({16, 16});
        h->addWidget(b);
        return b;
    };
    m_save = button("Save list", "document-save");
    m_clear = button("Clear list", "edit-clear-list");
    h->addStretch(1);
    v->addLayout(h);
    // the device, when songs are copied to one
    m_device = new QWidget;
    auto *d = new QVBoxLayout(m_device);
    d->setContentsMargins(10, 4, 10, 8);
    m_drive = new QComboBox;
    m_start = new QPushButton("Start sync");
    m_bar = new QProgressBar;
    m_bar->setTextVisible(false);
    m_bar->hide();
    d->addWidget(m_drive);
    d->addWidget(m_bar);
    d->addWidget(m_start, 0, Qt::AlignRight);
    m_device->hide();
    v->addWidget(m_device);
    // what is playing
    m_now = new QWidget;
    auto *n = new QHBoxLayout(m_now);
    n->setContentsMargins(12, 6, 8, 8);
    n->setSpacing(10);
    m_cover = new QLabel;
    m_cover->setFixedSize(72, 72);
    n->addWidget(m_cover);
    auto *w = new QVBoxLayout;
    w->setSpacing(2);
    m_title = label({}), m_artist = label({}, 1, QColor(0x52647c));
    for (auto *l : {m_title, m_artist})
        l->setTextFormat(Qt::PlainText), w->addWidget(l);
    w->addStretch(1);
    n->addLayout(w, 1);
    v->addWidget(m_now);
    m_name = label({}, 1, QColor(0x1e395b), false);
    m_name->setTextFormat(Qt::PlainText);
    m_name->setContentsMargins(12, 3, 8, 5);
    v->addWidget(m_name);
    m_hint = label({}, 1, QColor(0x52647c));
    m_hint->setContentsMargins(26, 24, 26, 0);
    m_hint->setAlignment(Qt::AlignHCenter);
    m_hint->setTextFormat(Qt::RichText);
    m_hint->setOpenExternalLinks(false);
    // afterwards, because a list that fills changes this text
    connect(m_hint, &QLabel::linkActivated, this, [this](const QString &l) {
        if (l == "last")
            return Q_EMIT resume();
        auto t = Library::self()->tracks(Track::Music);
        if (l == "stars")
            t.removeIf([](const Track &x) { return x.stars < 4; });
        if (!t.isEmpty()) {
            Player::self()->setShuffle(true);
            Player::self()->setList(t, -1);
        }
    }, Qt::QueuedConnection);
    v->addWidget(m_hint);
    m_list = new List(this);
    v->addWidget(m_list, 1);
    m_foot = label({}, 1, QColor(0x52647c), false);
    m_foot->setContentsMargins(12, 5, 8, 7);
    v->addWidget(m_foot);
    setAcceptDrops(true);
    connect(m_list, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *i) {
        if (!m_sync)
            Player::self()->play(m_list->row(i));
    });
    connect(m_list, &QWidget::customContextMenuRequested, this, [this](const QPoint &p) {
        if (m_list->itemAt(p))
            Q_EMIT menu(m_list->viewport()->mapToGlobal(p), m_list->rows());
    });
    connect(m_save, &QToolButton::clicked, this, &ListPane::saveList);
    connect(m_clear, &QToolButton::clicked, this, [this] {
        if (m_sync)
            m_syncList.clear(), fill();
        else
            Player::self()->clear();
    });
    connect(m_start, &QPushButton::clicked, this, &ListPane::sync);
    for (auto s : {&Player::listChanged, &Player::currentChanged})
        connect(Player::self(), s, this, &ListPane::fill);
    connect(Library::self(), &Library::coversChanged, this, [this] {
        if (const auto t = Player::self()->current(); t.exists())
            m_cover->setPixmap(Library::self()->cover(t, 72, devicePixelRatio()));
    });
    auto *n2 = Solid::DeviceNotifier::instance();
    connect(n2, &Solid::DeviceNotifier::deviceAdded, this, &ListPane::devices);
    connect(n2, &Solid::DeviceNotifier::deviceRemoved, this, &ListPane::devices);
    fill();
}

void ListPane::setSync(bool on)
{
    m_sync = on;
    m_device->setVisible(on);
    m_save->setVisible(!on);
    if (on)
        devices();
    fill();
}

void ListPane::offerLast(bool on)
{
    m_last = on;
    fill();
}

void ListPane::fill()
{
    const auto *p = Player::self();
    const auto &l = m_sync ? m_syncList : p->list();
    const int at = m_list->verticalScrollBar()->value();
    // the same songs: only colors and times change, so that the selection stays
    const bool same = m_list->count() == l.size();
    if (!same)
        m_list->clear();
    int all = 0;
    for (int i = 0; i < l.size(); ++i) {
        auto *x = same ? m_list->item(i) : new QListWidgetItem(m_list);
        x->setText(l[i].title);
        x->setData(Qt::UserRole, lengthText(l[i].seconds));
        x->setData(Qt::UserRole + 1, !m_sync && i == p->at());
        x->setToolTip(l[i].title + "\n" + l[i].artist + (l[i].album.isEmpty() ? QString() : "\n" + l[i].album));
        all += l[i].seconds;
    }
    m_list->verticalScrollBar()->setValue(at);
    const auto t = p->current();
    m_now->setVisible(!m_sync && t.exists());
    if (t.exists()) {
        m_cover->setPixmap(Library::self()->cover(t, 72, devicePixelRatio()));
        m_title->setText(t.title);
        m_artist->setText(t.kind == Track::Music ? t.artist + "\n" + t.album : t.album);
    }
    m_name->setText(m_sync ? QStringLiteral("Sync list") : p->name.isEmpty() ? QStringLiteral("Unsaved list") : p->name + (p->dirty ? " *" : ""));
    m_name->setVisible(!l.isEmpty() || m_sync);
    m_save->setEnabled(!l.isEmpty()), m_clear->setEnabled(!l.isEmpty()), m_start->setEnabled(!l.isEmpty() && m_drive->isEnabled());
    const auto link = QString("<a style=\"color:%1; text-decoration:none\" href=\"%2\">%3</a>").arg(linkBlue().name());
    m_hint->setText(m_sync ? "Drag songs and albums here to copy them to a USB stick, a phone or another drive." : "Drag items here<br>to create a playlist.<br><br>or<br><br>" + link.arg("all", "Play all music shuffled") + "<br><br>" + link.arg("stars", "Play favorites") + (m_last ? "<br><br>" + link.arg("last", "Resume previous list") : QString()));
    m_hint->setVisible(l.isEmpty());
    m_foot->setText(QString("%1 item%2%3").arg(l.size()).arg(l.size() == 1 ? "" : "s").arg(all >= 3600 ? QString(", %1 h %2 min").arg(all / 3600).arg(all / 60 % 60) : all >= 60 ? QString(", %1 minute%2").arg(all / 60).arg(all / 60 == 1 ? "" : "s") : QString()));
    m_foot->setVisible(!l.isEmpty());
    if (!same && p->at() >= 0 && !m_sync)
        m_list->scrollToItem(m_list->item(p->at()));
}

void ListPane::saveList()
{
    auto *p = Player::self();
    if (p->list().isEmpty())
        return;
    auto name = p->name;
    if (name.isEmpty()) {
        Dialog d(window(), App::self()->info().name);
        auto *e = new QLineEdit("Untitled playlist");
        e->selectAll();
        d.body()->addWidget(label("Name of the playlist:"));
        d.body()->addWidget(e);
        d.setMinimumWidth(340);
        d.addButton("Save", true);
        d.addButton("Cancel");
        if (d.choose() != 0 || e->text().trimmed().isEmpty())
            return;
        name = e->text().trimmed();
        for (const auto &x : Library::self()->playlists())
            if (x.name == name && ask(window(), App::self()->info().name, "Do you want to replace \"" + name + "\"?", "There is a playlist with this name already.", {"Replace", "Cancel"}, 0) != 0)
                return;
    }
    p->name = Library::self()->save(name, p->list()).name;
    p->dirty = false;
    fill();
}

// ---------------------------------------------------------------- copying to a device

void ListPane::addSync(const QList<Track> &l)
{
    m_syncList << l;
    fill();
}

void ListPane::devices()
{
    if (!m_sync || m_bar->isVisible())
        return;
    const auto was = m_drive->currentData();
    m_drive->clear();
    for (const auto &d : Solid::Device::listFromType(Solid::DeviceInterface::StorageAccess)) {
        // a stick, a card or a drive in a USB port; not the disk with the system
        bool out = false;
        for (Solid::Device p = d; p.isValid(); p = p.parent())
            if (const auto *s = p.as<Solid::StorageDrive>())
                out |= s->isRemovable() || s->isHotpluggable();
        if (!out)
            continue;
        const auto *v = d.as<Solid::StorageVolume>();
        m_drive->addItem(icon(d.icon(), "drive-removable-media"), v && !v->label().isEmpty() ? v->label() : d.displayName(), d.udi());
    }
    m_drive->setEnabled(m_drive->count());
    if (!m_drive->count())
        m_drive->addItem("Connect a device");
    else
        m_drive->setCurrentIndex(qMax(0, m_drive->findData(was)));
    m_start->setEnabled(m_drive->isEnabled() && !m_syncList.isEmpty());
}

void ListPane::sync()
{
    Solid::Device d(m_drive->currentData().toString());
    auto *a = d.as<Solid::StorageAccess>();
    if (!a)
        return;
    if (!a->isAccessible()) {
        connect(a, &Solid::StorageAccess::setupDone, this, [this](Solid::ErrorType e, const QVariant &why, const QString &) {
            if (e == Solid::NoError)
                sync();
            else
                error(window(), App::self()->info().name, "The device can't be opened", why.toString());
        }, Qt::ConnectionType(Qt::QueuedConnection | Qt::SingleShotConnection));
        a->setup();
        return;
    }
    const auto clean = [](QString s) {
        for (auto &x : s)
            if (QString("/\\:*?\"<>|").contains(x))
                x = '_';
        return s.trimmed().isEmpty() ? QStringLiteral("Unknown") : s.trimmed();
    };
    struct Copy {
        QUrl from, dir, to;
    };
    auto todo = std::make_shared<QList<Copy>>();
    for (const auto &t : std::as_const(m_syncList)) {
        if (!t.local())
            continue;
        const auto dir = a->filePath() + (t.kind == Track::Music ? "/Music/" + clean(t.by()) + "/" + clean(t.album) : QStringLiteral("/Videos"));
        const auto file = QFileInfo(t.file).fileName();
        if (QFileInfo(dir + "/" + file).size() != t.size) // what is there already stays
            *todo << Copy{t.url(), QUrl::fromLocalFile(dir), QUrl::fromLocalFile(dir + "/" + file)};
    }
    m_bar->setRange(0, qMax(1, int(todo->size())));
    m_bar->setValue(0);
    m_bar->show();
    m_start->setEnabled(false);
    m_foot->setText("Copying...");
    auto step = std::make_shared<std::function<void()>>();
    *step = [this, todo, step, name = m_drive->currentText()] {
        if (todo->isEmpty()) {
            m_bar->hide();
            devices();
            m_foot->setText("Done. You can remove \"" + name + "\" after ejecting it.");
            QTimer::singleShot(0, this, [step] { *step = {}; });
            return;
        }
        const auto x = todo->takeFirst();
        auto *k = KIO::mkpath(x.dir);
        connect(k, &KJob::result, this, [this, x, todo, step](KJob *) {
            auto *j = KIO::copyAs(x.from, x.to, KIO::HideProgressInfo | KIO::Overwrite);
            connect(j, &KJob::result, this, [this, todo, step](KJob *j) {
                if (j->error()) {
                    todo->clear();
                    const auto why = j->errorString();
                    QTimer::singleShot(0, this, [this, why] { error(window(), App::self()->info().name, "The songs were not copied", why); });
                }
                m_bar->setValue(m_bar->value() + 1);
                (*step)();
            });
        });
    };
    (*step)();
}

void ListPane::paintEvent(QPaintEvent *)
{
    Look::dark = isDark(this);
    QPainter p(this);
    QLinearGradient g(0, 0, 0, height());
    g.setColorAt(0, c(0xfafdff)), g.setColorAt(.4, c(0xf1f6fc)), g.setColorAt(1, c(0xdfe9f6));
    p.fillRect(rect(), g);
    p.fillRect(0, 0, 1, height(), c(0xb7c9de));
    if (m_name->isVisible())
        p.fillRect(8, m_name->y(), width() - 16, 1, c(0xc9d9ec));
}
