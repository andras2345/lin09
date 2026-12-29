// SPDX-License-Identifier: GPL-2.0-or-later
#include "view.h"
#include "look.h"
#include <KIO/Global>
#include <QApplication>
#include <QDrag>
#include <QLineEdit>
#include <QMimeDatabase>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QScroller>
#include <QStyledItemDelegate>
#include <QTextLayout>
#include <QToolTip>
#include <cmath>

using namespace Lin09;

/// The field for a new name: the name without its ending is selected
class NameEditor : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &, const QModelIndex &i) const override
    {
        auto *e = new QLineEdit(parent);
        e->setFrame(true);
        const bool dir = static_cast<const SortModel *>(i.model())->at(i).isDir();
        connect(e, &QLineEdit::textEdited, e, [this, e, i, parent] {
            const int w = e->fontMetrics().horizontalAdvance(e->text()) + 22;
            if (w <= e->width())
                return;
            QRect g = e->geometry();
            const auto mid = e->alignment() & Qt::AlignHCenter ? g.center().x() : -1;
            g.setWidth(qMin(w, parent->width() - 8));
            if (mid >= 0)
                g.moveCenter({mid, g.center().y()});
            g.moveLeft(qBound(4, g.left(), qMax(4, parent->width() - g.width() - 4)));
            e->setGeometry(g);
        });
        QTimer::singleShot(0, e, [e, dir] {
            const auto t = e->text();
            const auto suffix = dir ? QString() : QMimeDatabase().suffixForFileName(t);
            const int n = !suffix.isEmpty() ? t.size() - suffix.size() - 1 : dir ? t.size() : t.lastIndexOf('.') > 0 ? t.lastIndexOf('.') : t.size();
            e->setSelection(0, n);
        });
        return e;
    }
    void setEditorData(QWidget *w, const QModelIndex &i) const override
    {
        auto *e = static_cast<QLineEdit *>(w);
        if (e->text().isEmpty())
            e->setText(i.data(Qt::EditRole).toString());
    }
    void setModelData(QWidget *w, QAbstractItemModel *m, const QModelIndex &i) const override { m->setData(i, static_cast<QLineEdit *>(w)->text(), Qt::EditRole); }
    std::function<QRect(const QModelIndex &, QLineEdit *)> place;
    void updateEditorGeometry(QWidget *w, const QStyleOptionViewItem &, const QModelIndex &i) const override { w->setGeometry(place(i, static_cast<QLineEdit *>(w))); }
};

FileView::FileView(SortModel *model, QWidget *parent) : QAbstractItemView(parent), m_sort(model), m_header(new QHeaderView(Qt::Horizontal, this))
{
    setModel(model);
    setSelectionMode(ExtendedSelection);
    setSelectionBehavior(SelectRows);
    setEditTriggers(EditKeyPressed);
    setFrameShape(NoFrame);
    setMouseTracking(true);
    viewport()->setMouseTracking(true);
    viewport()->setAttribute(Qt::WA_OpaquePaintEvent);
    setDragEnabled(true);
    setAcceptDrops(true);
    viewport()->setAcceptDrops(true);
    setHorizontalScrollMode(ScrollPerPixel);
    setVerticalScrollMode(ScrollPerPixel);
    QScroller::grabGesture(viewport(), QScroller::TouchGesture);
    auto *d = new NameEditor(this);
    d->place = [this](const QModelIndex &i, QLineEdit *e) {
        QRect r = nameRect(i.row()).translated(-horizontalOffset(), -verticalOffset());
        const int h = fontMetrics().height() + 6;
        const bool mid = m_mode == Icons;
        e->setAlignment(mid ? Qt::AlignHCenter : Qt::AlignLeft);
        QRect g(r.x() - 4, mid || m_mode == Content || m_mode == Tiles ? r.y() - 2 : r.center().y() - h / 2, qMax(r.width() + 8, qMin(e->fontMetrics().horizontalAdvance(e->text()) + 22, viewport()->width() - 8)), h);
        if (mid)
            g.moveCenter({r.center().x(), g.center().y()});
        g.moveLeft(qBound(2, g.left(), qMax(2, viewport()->width() - g.width() - 2)));
        return g;
    };
    setItemDelegate(d);

    m_header->setModel(model);
    m_header->setSectionsClickable(true);
    m_header->setSectionsMovable(true);
    m_header->setFirstSectionMovable(false);
    m_header->setSortIndicatorShown(true);
    m_header->setHighlightSections(false);
    m_header->setStretchLastSection(false);
    m_header->setMinimumSectionSize(40);
    m_header->setContextMenuPolicy(Qt::CustomContextMenu);
    m_header->setFocusPolicy(Qt::NoFocus);
    const auto redo = [this] {
        updateGeometries();
        viewport()->update();
    };
    connect(m_header, &QHeaderView::sectionResized, this, redo);
    connect(m_header, &QHeaderView::sectionMoved, this, redo);
    connect(m_header, &QHeaderView::sectionCountChanged, this, redo);
    connect(m_header, &QHeaderView::sectionClicked, this, &FileView::sortWanted);
    connect(m_header, &QHeaderView::sectionHandleDoubleClicked, this, [this](int s) {
        int w = m_header->sectionSizeHint(s);
        for (int r = 0; r < qMin(2000, m_sort->rowCount()); ++r)
            w = qMax(w, fontMetrics().horizontalAdvance(m_sort->index(r, s).data().toString()) + (s == Name ? 34 : 16));
        m_header->resizeSection(s, w);
    });
    connect(m_header, &QWidget::customContextMenuRequested, this, [this](const QPoint &p) { Q_EMIT headerMenuWanted(m_header->mapToGlobal(p)); });

    m_anim.setDuration(140);
    m_anim.setStartValue(0.0);
    m_anim.setEndValue(1.0);
    connect(&m_anim, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
        m_fade = v.toReal();
        for (int r : {m_hover, m_leaving})
            if (r >= 0 && r < m_sort->rowCount())
                viewport()->update(cell(r).translated(-horizontalOffset(), -verticalOffset()));
    });
    m_later.setSingleShot(true);
    m_later.setInterval(40);
    connect(&m_later, &QTimer::timeout, this, &FileView::visibleChanged);
    connect(m_sort->model(), &Model::settled, &m_later, qOverload<>(&QTimer::start));
    connect(m_sort, &QAbstractItemModel::layoutChanged, this, [this] { doItemsLayout(); });
}

// ---------------------------------------------------------------- where everything is

void FileView::setMode(Mode m, int px)
{
    m_mode = m;
    m_px = m == Icons ? qBound(32, px ? px : 96, 256) : m == Tiles ? 48 : m == Content ? 48 : 16;
    m_header->setVisible(m == Details);
    setViewportMargins(0, m == Details ? m_header->sizeHint().height() : 0, 0, 0);
    setIconSize({m_px, m_px});
    const auto i = currentIndex();
    doItemsLayout();
    if (i.isValid())
        scrollTo(i);
}

QStringList FileView::wrap(const QString &t, int width, int lines) const
{
    const auto fm = fontMetrics();
    if (fm.horizontalAdvance(t) <= width)
        return {t};
    QStringList r;
    QTextLayout l(t, font());
    QTextOption o;
    o.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    l.setTextOption(o);
    l.beginLayout();
    while (r.size() < lines) {
        auto line = l.createLine();
        if (!line.isValid())
            break;
        line.setLineWidth(width);
        if (r.size() == lines - 1)
            r << fm.elidedText(t.mid(line.textStart()), Qt::ElideRight, width);
        else
            r << t.mid(line.textStart(), line.textLength()).trimmed();
    }
    l.endLayout();
    return r;
}

void FileView::lay()
{
    m_dirty = false;
    m_lines.clear();
    m_sections.clear();
    const int n = m_sort->rowCount(), fh = fontMetrics().height();
    const int width = qMax(100, viewport()->width());
    const bool groups = n && m_sort->grouped();
    // sections
    if (groups) {
        SortModel::Group last;
        for (int r = 0; r < n; ++r) {
            const auto g = m_sort->groupOf(m_sort->index(r, 0));
            if (r == 0 || !(g == last)) {
                m_sections << Section{g.title, r, 0, 0, 0, 0};
                last = g;
            }
            m_sections.last().count++;
        }
    } else {
        m_sections << Section{{}, 0, n, 0, 0, 0};
    }
    int side = 0;
    switch (m_mode) {
    case Icons: m_cell = {qMax(m_px + (m_px >= 96 ? 14 : 28), 76), m_px + 12 + fh}; side = 6; break;
    case Small: m_cell = {210, qMax(22, fh + 5)}; side = 6; break;
    case List: {
        int w = 60;
        const auto fm = fontMetrics();
        const int step = qMax(1, n / 3000);
        for (int r = 0; r < n; r += step)
            w = qMax(w, fm.horizontalAdvance(at(r).name));
        m_cell = {qMin(w, 460) + 36, qMax(21, fh + 5)};
        side = 6;
        break;
    }
    case Details: m_cell = {m_header->length(), qMax(21, fh + 5)}; break;
    case Tiles: m_cell = {qBound(200, (width - 12) / qMax(1, (width - 12) / 250), 340), qMax(60, 3 * fh + 8)}; side = 6; break;
    case Content: m_cell = {width, qMax(62, 3 * fh + 14)}; break;
    }
    int y = groups ? 4 : m_mode == Details ? 2 : 6;
    const int titleHeight = fh + 14;
    int right = 0;
    if (m_mode == List && !groups) { // columns side by side
        const int rows = qMax(1, (viewport()->height() - 12) / m_cell.height());
        m_perLine = rows;
        for (int r = 0; r < n; r += rows)
            m_lines << Line{r / rows * m_cell.width() + side, m_cell.width(), r, qMin(rows, n - r), 0};
        m_sections[0].lines = m_lines.size();
        m_contents = {int(m_lines.size()) * m_cell.width() + side, rows * m_cell.height() + 12};
        return;
    }
    const bool one = m_mode == Details || m_mode == Content;
    m_perLine = one ? 1 : qMax(1, (width - 2 * side) / m_cell.width());
    const bool exact = n <= 3000;
    for (int s = 0; s < m_sections.size(); ++s) {
        auto &g = m_sections[s];
        g.y = y;
        g.line = m_lines.size();
        if (groups)
            y += titleHeight;
        if (!groups || !m_closed.contains(g.title)) {
            for (int r = g.first; r < g.first + g.count; r += m_perLine) {
                const int c = qMin(m_perLine, g.first + g.count - r);
                int h = m_cell.height();
                if (m_mode == Icons) {
                    int lines = 1;
                    for (int k = r; k < r + c && lines < 4; ++k)
                        lines = qMax<int>(lines, exact ? wrap(at(k).name, m_cell.width() - 8, 4).size() : at(k).name.size() * fontMetrics().averageCharWidth() > m_cell.width() ? 2 : 1);
                    h += (lines - 1) * fh;
                }
                m_lines << Line{y, h, r, c, s};
                y += h + (m_mode == Icons ? 6 : 0);
            }
            if (groups)
                y += 6;
        }
        g.lines = m_lines.size() - g.line;
        right = qMax(right, one ? m_cell.width() : 0);
    }
    m_contents = {right, y + 6};
}

void FileView::ensure() const
{
    if (m_dirty)
        const_cast<FileView *>(this)->lay();
}

int FileView::lineOf(int row) const
{
    ensure();
    const auto it = std::upper_bound(m_lines.cbegin(), m_lines.cend(), row, [](int r, const Line &l) { return r < l.first; });
    const int i = int(it - m_lines.cbegin()) - 1;
    return i >= 0 && row < m_lines[i].first + m_lines[i].count ? i : -1;
}

QRect FileView::cell(int row) const
{
    const int i = lineOf(row);
    if (i < 0)
        return {};
    const auto &l = m_lines[i];
    const int k = row - l.first;
    if (m_mode == List && !m_sort->grouped())
        return {l.y, 6 + k * m_cell.height(), m_cell.width() - 6, m_cell.height()};
    if (m_mode == Details || m_mode == Content)
        return {0, l.y, m_mode == Content ? viewport()->width() : m_cell.width(), l.h};
    return {6 + k * m_cell.width(), l.y, m_cell.width(), l.h};
}

QRect FileView::iconRect(int row) const
{
    const QRect c = cell(row);
    switch (m_mode) {
    case Icons: return {c.center().x() - m_px / 2 + 1, c.y() + 4, m_px, m_px};
    case Tiles: return {c.x() + 6, c.center().y() - 23, 48, 48};
    case Content: return {c.x() + 14, c.center().y() - 23, 48, 48};
    default: return {c.x() + 6 + (m_mode == Details ? m_header->sectionViewportPosition(Name) + m_header->offset() + (m_checks ? 18 : 0) : 0), c.center().y() - 7, 16, 16};
    }
}

QRect FileView::nameRect(int row) const
{
    const QRect c = cell(row), i = iconRect(row);
    const int fh = fontMetrics().height();
    switch (m_mode) {
    case Icons: return {c.x() + 4, i.bottom() + 5, c.width() - 8, c.bottom() - i.bottom() - 5};
    case Tiles: {
        const auto &e = at(row);
        const int lines = 1 + (e.used >= 0 ? 2 : e.place ? !e.line2.isEmpty() : 2);
        return {i.right() + 8, c.center().y() - lines * fh / 2 + 1, c.right() - i.right() - 14, fh};
    }
    case Content: return {i.right() + 10, c.center().y() - fh, c.width() * 45 / 100, fh + 2};
    case Details: return {i.right() + 6, c.y(), m_header->sectionViewportPosition(Name) + m_header->offset() + m_header->sectionSize(Name) - i.right() - 8, c.height()};
    default: return {i.right() + 6, c.y(), c.right() - i.right() - 8, c.height()};
    }
}

int FileView::rowAt(const QPoint &p, bool strict) const
{
    ensure();
    int found = -1;
    if (m_mode == List && !m_sort->grouped()) {
        for (const auto &l : m_lines)
            if (p.x() >= l.y && p.x() < l.y + l.h)
                found = l.first + (p.y() - 6) / m_cell.height() < l.first + l.count && p.y() >= 6 ? l.first + (p.y() - 6) / m_cell.height() : -1;
    } else {
        const auto it = std::upper_bound(m_lines.cbegin(), m_lines.cend(), p.y(), [](int y, const Line &l) { return y < l.y; });
        if (it == m_lines.cbegin())
            return -1;
        const auto &l = *(it - 1);
        if (p.y() >= l.y + l.h)
            return -1;
        const int k = m_mode == Details || m_mode == Content ? 0 : p.x() < 6 ? -1 : (p.x() - 6) / m_cell.width();
        found = k >= 0 && k < l.count ? l.first + k : -1;
    }
    if (found < 0)
        return -1;
    if (m_mode == Details && p.x() >= m_cell.width())
        return -1;
    if (strict && m_mode == Icons) // the empty space beside a picture belongs to nobody
        return iconRect(found).adjusted(-6, -4, 6, 4).contains(p) || nameRect(found).contains(p) ? found : -1;
    if (strict && (m_mode == List || m_mode == Small)) {
        const auto n = nameRect(found);
        return p.x() < n.x() + fontMetrics().horizontalAdvance(at(found).name) + 8 ? found : -1;
    }
    return found;
}

int FileView::groupAt(const QPoint &p) const
{
    ensure();
    if (!m_sort->grouped())
        return -1;
    for (int s = 0; s < m_sections.size(); ++s)
        if (p.y() >= m_sections[s].y && p.y() < m_sections[s].y + fontMetrics().height() + 14)
            return s;
    return -1;
}

QRect FileView::visualRect(const QModelIndex &i) const { return i.isValid() ? cell(i.row()).translated(-horizontalOffset(), -verticalOffset()) : QRect(); }

QModelIndex FileView::indexAt(const QPoint &p) const
{
    const int r = rowAt(p + QPoint(horizontalOffset(), verticalOffset()), true);
    return r < 0 ? QModelIndex() : m_sort->index(r, 0);
}

void FileView::scrollTo(const QModelIndex &i, ScrollHint hint)
{
    if (!i.isValid())
        return;
    const auto g = m_sort->grouped() ? m_sort->groupOf(i).title : QString();
    if (m_closed.remove(g))
        doItemsLayout();
    updateGeometries();
    const QRect r = cell(i.row());
    const int h = viewport()->height();
    int y = verticalOffset();
    if (hint == PositionAtTop)
        y = r.top();
    else if (hint == PositionAtCenter)
        y = r.center().y() - h / 2;
    else if (r.top() < y)
        y = r.top() - (r.top() < 40 ? 40 : 2);
    else if (r.bottom() > y + h)
        y = r.bottom() - h + 2;
    verticalScrollBar()->setValue(y);
    if (m_mode == List && !m_sort->grouped()) {
        if (r.left() < horizontalOffset())
            horizontalScrollBar()->setValue(r.left() - 6);
        else if (r.right() > horizontalOffset() + viewport()->width())
            horizontalScrollBar()->setValue(r.right() - viewport()->width() + 6);
    }
}

void FileView::updateGeometries()
{
    ensure();
    const QSize v = viewport()->size();
    if (m_mode == Details) {
        const int h = m_header->sizeHint().height();
        if (viewportMargins().top() != h)
            setViewportMargins(0, h, 0, 0);
        const QRect g(viewport()->x(), viewport()->y() - h, v.width(), h);
        if (m_header->geometry() != g)
            m_header->setGeometry(g);
        if (m_cell.width() != m_header->length()) {
            m_cell.setWidth(m_header->length());
            m_contents.setWidth(m_cell.width());
        }
    }
    const int line = m_mode == Icons ? m_cell.height() / 2 : m_mode == Tiles || m_mode == Content ? m_cell.height() / 2 : m_cell.height();
    verticalScrollBar()->setSingleStep(qMin(line, 60));
    verticalScrollBar()->setPageStep(v.height());
    verticalScrollBar()->setRange(0, qMax(0, m_contents.height() - v.height()));
    horizontalScrollBar()->setSingleStep(m_mode == List ? m_cell.width() : 20);
    horizontalScrollBar()->setPageStep(v.width());
    horizontalScrollBar()->setRange(0, m_mode == Details || (m_mode == List && !m_sort->grouped()) ? qMax(0, m_contents.width() - v.width()) : 0);
    m_header->setOffset(horizontalOffset());
    QAbstractItemView::updateGeometries();
}

void FileView::doItemsLayout()
{
    m_dirty = true;
    m_hover = m_leaving = -1;
    updateGeometries();
    QAbstractItemView::doItemsLayout();
    viewport()->update();
    m_later.start();
}

void FileView::reset()
{
    QAbstractItemView::reset();
    m_hover = m_leaving = m_pressRow = m_drop = -1;
    m_band = false;
    verticalScrollBar()->setValue(0);
    horizontalScrollBar()->setValue(0);
    doItemsLayout();
}

void FileView::rowsInserted(const QModelIndex &p, int a, int b)
{
    QAbstractItemView::rowsInserted(p, a, b);
    m_dirty = true;
    scheduleDelayedItemsLayout();
}

void FileView::rowsAboutToBeRemoved(const QModelIndex &p, int a, int b)
{
    QAbstractItemView::rowsAboutToBeRemoved(p, a, b);
    m_hover = m_leaving = m_drop = -1;
    m_dirty = true;
    scheduleDelayedItemsLayout();
}

void FileView::dataChanged(const QModelIndex &a, const QModelIndex &b, const QList<int> &roles)
{
    if (roles.isEmpty()) {
        m_dirty = m_dirty || m_mode == Icons || m_mode == List;
        QAbstractItemView::dataChanged(a, b, roles);
    }
    for (int r = a.row(); r <= b.row(); ++r)
        viewport()->update(cell(r).translated(-horizontalOffset(), -verticalOffset()));
}

void FileView::resizeEvent(QResizeEvent *e)
{
    if (m_mode != Details || e->size().width() != e->oldSize().width())
        m_dirty = true;
    QAbstractItemView::resizeEvent(e);
    updateGeometries();
    m_later.start();
}

void FileView::scrollContentsBy(int dx, int dy)
{
    QAbstractItemView::scrollContentsBy(dx, dy);
    m_header->setOffset(horizontalOffset());
    viewport()->update();
    m_later.start();
    setHover(underMouse() ? rowAt(viewport()->mapFromGlobal(QCursor::pos()) + QPoint(horizontalOffset(), verticalOffset()), true) : -1);
}

QList<int> FileView::visibleRows() const
{
    ensure();
    QList<int> r;
    const QRect v(QPoint(horizontalOffset(), verticalOffset()), viewport()->size());
    const bool cols = m_mode == List && !m_sort->grouped();
    for (const auto &l : m_lines) {
        if (cols ? l.y + l.h < v.left() || l.y > v.right() : l.y + l.h < v.top())
            continue;
        if (!cols && l.y > v.bottom())
            break;
        for (int k = 0; k < l.count; ++k)
            r << l.first + k;
    }
    return r;
}

void FileView::visibleChanged()
{
    QList<int> rows;
    for (int r : visibleRows())
        rows << m_sort->mapToSource(m_sort->index(r, 0)).row();
    m_sort->model()->prepare(rows);
    if (m_px >= 32 && m_thumbs)
        m_sort->model()->wantThumbs(rows, m_px, devicePixelRatioF());
    else
        m_sort->model()->stopThumbs();
    if (m_mode == Details) {
        bool meta = false;
        for (int c = Title; c <= Taken; ++c)
            meta |= !m_header->isSectionHidden(c);
        if (meta)
            for (int r : std::as_const(rows))
                m_sort->model()->wantMeta(r);
    }
}

// ---------------------------------------------------------------- painting

void FileView::paintIcon(QPainter &p, int row, const QRect &r)
{
    const auto &e = at(row);
    p.save();
    if (e.cut || (e.isFile() && e.item.isHidden()))
        p.setOpacity(.5);
    const qreal dpr = devicePixelRatioF();
    if (!e.thumb.isNull() && m_px >= 32 && m_thumbs) {
        QSizeF s = e.thumb.deviceIndependentSize();
        if (s.width() > r.width() || s.height() > r.height() || (qMax(s.width(), s.height()) < m_px * .9 && e.thumb.width() >= m_px))
            s.scale(r.size(), Qt::KeepAspectRatio);
        const bool photo = !e.isDir() && !e.thumb.hasAlphaChannel();
        if (photo)
            s.scale(QSizeF(r.size()) - QSizeF(8, 8), Qt::KeepAspectRatio);
        QRectF t(QPointF(r.center().x() + .5 - s.width() / 2, r.center().y() + .5 - s.height() / 2), s);
        if (m_mode == Icons)
            t.moveBottom(r.bottom() + 1 - (photo ? 4 : 0));
        t = QRectF(t.topLeft().toPoint(), t.size().toSize());
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        if (photo) { // a print with a white edge and a soft shadow
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(Qt::NoPen);
            for (int k = 0; k < 4; ++k) {
                p.setBrush(QColor(0, 0, 0, 16));
                p.drawRoundedRect(t.adjusted(-3 - k * .4, -2.5 - k * .2, 4 + k * .6, 4.5 + k * .6), 2, 2);
            }
            p.setRenderHint(QPainter::Antialiasing, false);
            p.setBrush(Qt::white);
            p.setPen(QColor(0, 0, 0, 60));
            p.drawRect(t.adjusted(-3, -3, 2, 2));
        }
        p.drawPixmap(t, e.thumb, QRectF(QPointF(), e.thumb.size()));
    } else {
        const auto ic = m_sort->model()->iconOf(m_sort->mapToSource(m_sort->index(row, 0)).row());
        p.drawPixmap(r, ic.pixmap(r.size(), dpr));
    }
    if (e.isFile()) {
        const auto o = e.item.overlays();
        int at = 0;
        const int s = m_px >= 96 ? 32 : m_px >= 48 ? 20 : 10;
        for (const auto &n : o) {
            if (n == "hidden" || at > 1)
                continue;
            const QRect q(at ? r.right() - s + 1 : r.left(), r.bottom() - s + 1, s, s);
            p.drawPixmap(q, icon(n).pixmap(q.size(), dpr));
            ++at;
        }
    }
    p.restore();
}

void FileView::paintName(QPainter &p, int row, const QRect &r, int flags, int lines, const QFont &f, const QColor &c)
{
    const auto &name = at(row).name;
    p.setFont(f);
    const QFontMetrics fm(f, this);
    const auto l = lines > 1 ? wrap(name, r.width(), lines) : QStringList{fm.elidedText(name, Qt::ElideRight, r.width())};
    int y = r.y() + (flags & Qt::AlignVCenter ? qRound((r.height() - l.size() * fm.height()) / 2.0) : 0);
    for (const auto &t : l) {
        const int w = fm.horizontalAdvance(t);
        const int x = flags & Qt::AlignHCenter ? r.x() + (r.width() - w) / 2 : r.x();
        if (!m_marked.isEmpty()) {
            for (int k = t.indexOf(m_marked, 0, Qt::CaseInsensitive); k >= 0; k = t.indexOf(m_marked, k + 1, Qt::CaseInsensitive))
                p.fillRect(x + fm.horizontalAdvance(t.left(k)), y, fm.horizontalAdvance(t.mid(k, m_marked.size())), fm.height(), Look::dark ? QColor(0x7a, 0x68, 0) : QColor(0xff, 0xee, 0x80));
        }
        p.setPen(c);
        p.drawText(QRect(x, y, w + 4, fm.height()), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, t);
        y += fm.height();
    }
}

void FileView::paintRow(QPainter &p, int row, const QRect &r)
{
    const auto &e = at(row);
    const auto index = m_sort->index(row, 0);
    const bool sel = selectionModel()->isSelected(index), active = hasFocus() || viewport()->hasFocus() || state() == EditingState;
    const qreal hot = row == m_hover ? m_fade : row == m_leaving ? 1 - m_fade : 0;
    const bool drop = row == m_drop;
    const QRectF plate = m_mode == Details || m_mode == Content ? QRectF(r.adjusted(1, 0, -1, 0)) : QRectF(r.adjusted(1, 1, -1, -1));
    if (m_mode == Content && !sel) {
        p.fillRect(r.x() + 12, r.bottom(), r.width() - 24, 1, Look::c(0xe8eef5));
    }
    if (sel || drop) {
        Look::row(&p, plate, true, hot > .5, active || drop);
    } else if (hot > 0) {
        p.setOpacity(hot);
        Look::row(&p, plate, false, true, true);
        p.setOpacity(1);
    }
    if (currentIndex().row() == row && !sel && active && selectionModel()->hasSelection() == false && m_pressRow < 0) {
        p.setPen(QPen(Look::c(0x7da2ce), 1));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(plate.adjusted(.5, .5, -.5, -.5), 2, 2);
    }
    const QPoint o(horizontalOffset(), verticalOffset());
    const QRect ir = iconRect(row).translated(-o), nr = nameRect(row).translated(-o);
    const bool editing = state() == EditingState && currentIndex().row() == row;
    const QColor ink = Look::c(0x000000), soft = Look::c(0x6d6d6d);
    paintIcon(p, row, ir);
    const auto fm = fontMetrics();
    const int fh = fm.height();
    if (m_checks && (sel || hot > 0) && !e.place) {
        QStyleOptionButton b;
        b.initFrom(this);
        b.rect = m_mode == Details ? QRect(r.x() + 5, r.center().y() - 6, 13, 13) : QRect(r.x() + 5, r.y() + 5, 13, 13);
        b.state = QStyle::State_Enabled | (sel ? QStyle::State_On : QStyle::State_Off);
        style()->drawPrimitive(QStyle::PE_IndicatorCheckBox, &b, &p, this);
    }
    const auto text = [&](const QRect &q, const QString &t, const QColor &c, int flags = Qt::AlignLeft | Qt::AlignVCenter) {
        p.setPen(c);
        p.drawText(q, flags | Qt::TextSingleLine, fm.elidedText(t, Qt::ElideRight, q.width()));
    };
    p.setFont(font());
    switch (m_mode) {
    case Icons:
        if (!editing)
            paintName(p, row, nr, Qt::AlignHCenter, 4, font(), ink);
        break;
    case Small:
    case List:
        if (!editing)
            paintName(p, row, nr, Qt::AlignVCenter, 1, font(), ink);
        break;
    case Details:
        for (int v = 0; v < m_header->count(); ++v) {
            const int c = m_header->logicalIndex(v);
            if (m_header->isSectionHidden(c))
                continue;
            if (c == Name) {
                if (!editing)
                    paintName(p, row, nr, Qt::AlignVCenter, 1, font(), ink);
                continue;
            }
            const QRect q(m_header->sectionViewportPosition(c) + 6, r.y(), m_header->sectionSize(c) - 12, r.height());
            const auto i = m_sort->index(row, c);
            text(q, i.data().toString(), soft, i.data(Qt::TextAlignmentRole).toInt());
        }
        break;
    case Tiles: {
        if (!editing)
            paintName(p, row, nr, Qt::AlignVCenter, 1, font(), ink);
        QRect q = nr.translated(0, fh + 1);
        if (e.used >= 0) { // how full the drive is
            const QRectF b(q.x(), q.y() + 1, qMin(q.width(), 190), 14);
            const bool full = e.used > .9;
            Look::Plate bed = Look::plate(0xbcbcbc, 0xe4e4e4, 0xeaeaea, 0xf0f0f0, 0xf6f6f6);
            Look::paint(&p, b, bed, {1, 1, 1, 1});
            QRectF f = b.adjusted(1, 1, -1, -1);
            f.setWidth(qMax(2.0, f.width() * qMin(1.0, e.used)));
            QLinearGradient g(f.topLeft(), f.bottomLeft());
            const auto col = [&](QRgb blue, QRgb red) { return QColor::fromRgb(full ? red : blue); };
            g.setColorAt(0, col(0x9fe0ee, 0xf0a6a6));
            g.setColorAt(.45, col(0x4fbfd8, 0xdf5a5a));
            g.setColorAt(.5, col(0x26a0c6, 0xd23030));
            g.setColorAt(1, col(0x35b3d6, 0xe25050));
            p.fillRect(f, g);
            q.translate(0, 17);
            text(q, e.line3, soft);
        } else if (e.place) {
            text(q, e.line2, soft);
        } else {
            text(q, m_sort->index(row, Type).data().toString(), soft);
            text(q.translated(0, fh), m_sort->index(row, Size).data().toString(), soft);
        }
        break;
    }
    case Content: {
        QFont f = big(1.12);
        if (!editing)
            paintName(p, row, nr, Qt::AlignVCenter, 1, f, ink);
        p.setFont(font());
        const bool found = m_sort->model()->url().scheme() == "filenamesearch";
        QRect q(nr.x(), nr.bottom() + 1, nr.width(), fh);
        text(q, e.place ? e.line2 : found ? m_sort->index(row, Where).data().toString() : QString(m_sort->index(row, Type).data().toString()), soft);
        const int x = r.x() + r.width() * 58 / 100, w = r.right() - x - 12;
        const auto line = [&](int n, const QString &label, const QString &value) {
            if (value.isEmpty())
                return;
            const int lw = fm.horizontalAdvance(label) + 6;
            text({x, r.center().y() - fh + n * (fh + 1), lw, fh}, label, soft);
            text({x + lw, r.center().y() - fh + n * (fh + 1), w - lw, fh}, value, ink);
        };
        line(0, "Date modified:", m_sort->index(row, Modified).data().toString());
        line(1, found ? "Type:" : "Size:", m_sort->index(row, found ? Type : Size).data().toString());
        break;
    }
    }
}

void FileView::paintEvent(QPaintEvent *e)
{
    ensure();
    Look::dark = isDark(this);
    QPainter p(viewport());
    p.fillRect(e->rect(), palette().color(QPalette::Base));
    const QPoint o(horizontalOffset(), verticalOffset());
    const int fh = fontMetrics().height();
    if (!m_sort->rowCount()) {
        if (!m_empty.isEmpty() && !m_sort->model()->isLoading()) {
            p.setPen(Look::c(0x6d6d6d));
            p.drawText(QRect(0, 26, viewport()->width(), fh * 2), Qt::AlignHCenter | Qt::AlignTop, m_empty);
        }
        return;
    }
    if (m_sort->grouped()) {
        for (int s = 0; s < m_sections.size(); ++s) {
            const auto &g = m_sections[s];
            const QRect r(0, g.y - o.y(), viewport()->width(), fh + 14);
            if (!r.intersects(e->rect()))
                continue;
            const bool open = !m_closed.contains(g.title);
            if (m_hoverGroup == s)
                Look::row(&p, r.adjusted(2, 1, -2, -1), false, true, true);
            const auto t = QStringLiteral("%1 (%2)").arg(g.title).arg(g.count);
            Look::arrow(&p, QRectF(8, r.y(), 14, r.height()), open ? Qt::DownArrow : Qt::RightArrow, Look::c(m_hoverGroup == s ? 0x1c5f9c : 0x8a9cb4), 8);
            p.setFont(font());
            p.setPen(Look::c(0x1e3287));
            p.drawText(r.adjusted(26, 0, 0, 0), Qt::AlignVCenter | Qt::AlignLeft, t);
            const int x = 26 + fontMetrics().horizontalAdvance(t) + 10;
            if (x < r.width() - 10)
                p.fillRect(x, r.center().y() + 1, r.width() - x - 10, 1, Look::c(0xd6e5f5));
        }
    }
    for (int row : visibleRows()) {
        const QRect r = cell(row).translated(-o);
        if (r.intersects(e->rect()))
            paintRow(p, row, r);
    }
    if (m_band) {
        const QRect b = QRect(m_press, m_bandEnd).normalized().translated(-o);
        p.setPen(QColor(0x33, 0x99, 0xff));
        p.setBrush(QColor(0x33, 0x99, 0xff, 70));
        p.drawRect(b.adjusted(0, 0, -1, -1));
    }
}

// ---------------------------------------------------------------- pointer and keys

void FileView::setHover(int row)
{
    if (row == m_hover)
        return;
    m_leaving = m_hover;
    m_hover = row;
    m_anim.stop();
    m_anim.start();
    if (m_single)
        viewport()->setCursor(row >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
}

void FileView::mousePressEvent(QMouseEvent *e)
{
    m_renameTimer.stop();
    if (state() == EditingState) { // a click elsewhere takes the new name
        viewport()->setFocus();
        setFocus();
    }
    const QPoint c = e->pos() + QPoint(horizontalOffset(), verticalOffset());
    m_press = m_bandEnd = c;
    m_mayDrag = m_pickOnRelease = m_mayRename = false;
    const int row = rowAt(c, true);
    m_pressRow = row;
    if (e->button() == Qt::MiddleButton && row >= 0) {
        Q_EMIT open(m_sort->index(row, 0), e->modifiers(), true);
        return;
    }
    if (e->button() == Qt::RightButton) {
        if (row >= 0 && !selectionModel()->isSelected(m_sort->index(row, 0)))
            selectionModel()->setCurrentIndex(m_sort->index(row, 0), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        else if (row < 0)
            clearSelection();
        return;
    }
    if (e->button() != Qt::LeftButton)
        return;
    const int g = row < 0 ? groupAt(c) : -1;
    if (g >= 0) {
        const auto t = m_sections[g].title;
        if (c.x() < 26) {
            if (!m_closed.remove(t))
                m_closed.insert(t);
            doItemsLayout();
        } else {
            const QItemSelection s(m_sort->index(m_sections[g].first, 0), m_sort->index(m_sections[g].first + m_sections[g].count - 1, 0));
            selectionModel()->select(s, (e->modifiers() & Qt::ControlModifier ? QItemSelectionModel::Select : QItemSelectionModel::ClearAndSelect) | QItemSelectionModel::Rows);
        }
        return;
    }
    const auto i = m_sort->index(row, 0);
    const bool onCheck = m_checks && row >= 0 && (m_mode == Details ? QRect(cell(row).topLeft(), QSize(22, cell(row).height())) : QRect(cell(row).topLeft(), QSize(22, 22))).contains(c);
    if (row < 0) {
        m_before = e->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier) ? selectionModel()->selection() : QItemSelection();
        if (m_before.isEmpty())
            clearSelection();
        m_band = true;
        return;
    }
    const bool many = selectionMode() != SingleSelection;
    if (many && e->modifiers() & Qt::ShiftModifier && currentIndex().isValid()) {
        const auto anchor = selectionModel()->currentIndex();
        const QItemSelection s(m_sort->index(qMin(row, anchor.row()), 0), m_sort->index(qMax(row, anchor.row()), 0));
        selectionModel()->select(s, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    } else if (many && (e->modifiers() & Qt::ControlModifier || onCheck)) {
        selectionModel()->setCurrentIndex(i, QItemSelectionModel::Toggle | QItemSelectionModel::Rows);
    } else if (!selectionModel()->isSelected(i)) {
        // in the details the columns after the name start a frame when pulled
        selectionModel()->setCurrentIndex(i, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        if (m_mode == Details && c.x() > nameRect(row).x() + fontMetrics().horizontalAdvance(at(row).name) + 10) {
            m_before = {};
            m_mayDrag = false;
            m_pressRow = -2;
            return;
        }
    } else {
        m_pickOnRelease = true;
        m_mayRename = selectedRows().size() == 1 && currentIndex() == i && hasFocus() && nameRect(row).contains(c);
    }
    m_mayDrag = true;
}

void FileView::mouseMoveEvent(QMouseEvent *e)
{
    const QPoint c = e->pos() + QPoint(horizontalOffset(), verticalOffset());
    if (!(e->buttons() & Qt::LeftButton)) {
        setHover(rowAt(c, true));
        const int g = m_hover < 0 ? groupAt(c) : -1;
        if (g != m_hoverGroup) {
            m_hoverGroup = g;
            viewport()->update();
        }
        return;
    }
    if (!m_band && (c - m_press).manhattanLength() < QApplication::startDragDistance())
        return;
    if (m_mayDrag) {
        m_mayDrag = m_pickOnRelease = false;
        startDrag(m_sort->supportedDragActions());
        return;
    }
    if (m_pressRow == -2)
        m_band = selectionMode() != SingleSelection;
    if (!m_band)
        return;
    m_bandEnd = {qBound(0, c.x(), qMax(m_contents.width(), viewport()->width() + horizontalOffset())), qBound(0, c.y(), qMax(m_contents.height(), viewport()->height()))};
    setHover(-1);
    setSelection(QRect(m_press, m_bandEnd).normalized().translated(-horizontalOffset(), -verticalOffset()), QItemSelectionModel::ClearAndSelect);
    if (e->pos().y() < 4 || e->pos().y() > viewport()->height() - 4)
        m_scrollTimer.start(30, this);
    else
        m_scrollTimer.stop();
    viewport()->update();
}

void FileView::mouseReleaseEvent(QMouseEvent *e)
{
    m_scrollTimer.stop();
    const int row = m_pressRow;
    m_pressRow = -1;
    if (m_band) {
        m_band = false;
        viewport()->update();
        return;
    }
    if (e->button() != Qt::LeftButton || row < 0 || row >= m_sort->rowCount())
        return;
    const auto i = m_sort->index(row, 0);
    if (m_pickOnRelease)
        selectionModel()->setCurrentIndex(i, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    if (m_single && !(e->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier)))
        Q_EMIT open(i, e->modifiers(), false);
    else if (m_mayRename && (m_sort->flags(i) & Qt::ItemIsEditable))
        m_renameTimer.start(QApplication::doubleClickInterval() + 50, this);
    m_mayDrag = m_pickOnRelease = m_mayRename = false;
}

void FileView::mouseDoubleClickEvent(QMouseEvent *e)
{
    m_renameTimer.stop();
    m_mayRename = m_pickOnRelease = m_mayDrag = false;
    m_pressRow = -1;
    if (e->button() != Qt::LeftButton)
        return;
    const QPoint c = e->pos() + QPoint(horizontalOffset(), verticalOffset());
    const int row = rowAt(c, true), g = row < 0 ? groupAt(c) : -1;
    if (g >= 0) {
        if (!m_closed.remove(m_sections[g].title))
            m_closed.insert(m_sections[g].title);
        doItemsLayout();
    } else if (row >= 0 && !m_single) {
        Q_EMIT open(m_sort->index(row, 0), e->modifiers(), false);
    }
}

void FileView::wheelEvent(QWheelEvent *e)
{
    if (e->modifiers() & Qt::ControlModifier) {
        static int rest = 0;
        rest += e->angleDelta().y();
        if (std::abs(rest) >= 120) {
            Q_EMIT zoomed(rest / 120);
            rest %= 120;
        }
        e->accept();
        return;
    }
    if (m_mode == List && !m_sort->grouped()) { // the list goes sideways
        horizontalScrollBar()->setValue(horizontalScrollBar()->value() - (e->pixelDelta().isNull() ? e->angleDelta().y() / 120 * m_cell.width() : e->pixelDelta().y()));
        e->accept();
        return;
    }
    QAbstractItemView::wheelEvent(e);
}

void FileView::contextMenuEvent(QContextMenuEvent *e)
{
    if (e->reason() == QContextMenuEvent::Keyboard) {
        const auto s = selectedRows();
        const QPoint p = s.isEmpty() ? QPoint(20, 20) : visualRect(m_sort->index(s.first(), 0)).center();
        Q_EMIT menuWanted(viewport()->mapToGlobal(p), !s.isEmpty());
        return;
    }
    const QPoint p = viewport()->mapFrom(this, e->pos());
    Q_EMIT menuWanted(e->globalPos(), rowAt(viewport()->mapFromGlobal(e->globalPos()) + QPoint(horizontalOffset(), verticalOffset()), true) >= 0);
    Q_UNUSED(p)
}

void FileView::keyPressEvent(QKeyEvent *e)
{
    if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) && state() != EditingState && !(e->modifiers() & Qt::AltModifier)) {
        for (int r : selectedRows())
            Q_EMIT open(m_sort->index(r, 0), e->modifiers(), e->modifiers() & Qt::ControlModifier);
        return;
    }
    if (e->key() == Qt::Key_Space && e->modifiers() & Qt::ControlModifier) {
        selectionModel()->select(currentIndex(), QItemSelectionModel::Toggle | QItemSelectionModel::Rows);
        return;
    }
    if (e->key() == Qt::Key_Escape) {
        clearSelection();
        e->ignore();
        return;
    }
    if (e->matches(QKeySequence::Copy) || e->matches(QKeySequence::Cut) || e->matches(QKeySequence::Paste)) {
        e->ignore(); // the window does it
        return;
    }
    QAbstractItemView::keyPressEvent(e);
}

void FileView::leaveEvent(QEvent *e)
{
    setHover(-1);
    if (m_hoverGroup >= 0) {
        m_hoverGroup = -1;
        viewport()->update();
    }
    QAbstractItemView::leaveEvent(e);
}

void FileView::focusInEvent(QFocusEvent *e)
{
    QAbstractItemView::focusInEvent(e);
    viewport()->update();
}

void FileView::focusOutEvent(QFocusEvent *e)
{
    QAbstractItemView::focusOutEvent(e);
    viewport()->update();
}

bool FileView::viewportEvent(QEvent *e)
{
    if (e->type() == QEvent::Leave)
        setHover(-1);
    if (e->type() == QEvent::ToolTip) {
        auto *h = static_cast<QHelpEvent *>(e);
        const int r = rowAt(h->pos() + QPoint(horizontalOffset(), verticalOffset()), true);
        if (r < 0) {
            QToolTip::hideText();
            return true;
        }
        const auto &x = at(r);
        m_sort->model()->wantMeta(m_sort->mapToSource(m_sort->index(r, 0)).row());
        QStringList l;
        const bool shortened = m_mode != Tiles && m_mode != Icons ? fontMetrics().horizontalAdvance(x.name) > nameRect(r).width() : wrap(x.name, nameRect(r).width(), 4).last().endsWith(QChar(0x2026));
        if (shortened)
            l << x.name;
        const auto add = [&](int c) {
            const auto v = m_sort->index(r, c).data().toString();
            if (!v.isEmpty())
                l << columnTitle(c) + ": " + v;
        };
        if (x.place) {
            if (!x.line2.isEmpty())
                l << x.line2;
            if (x.total >= 0)
                l << "Space free: " + sizeText(x.free) << "Total size: " + sizeText(x.total);
        } else {
            for (int c : {int(Type), int(Artist), int(Album), int(Length), int(Taken), int(Dimensions), int(Modified), int(Size)})
                add(c);
        }
        QToolTip::showText(h->globalPos(), l.join('\n'), viewport(), visualRect(m_sort->index(r, 0)));
        return true;
    }
    return QAbstractItemView::viewportEvent(e);
}

QModelIndex FileView::moveCursor(CursorAction a, Qt::KeyboardModifiers)
{
    ensure();
    const int n = m_sort->rowCount();
    if (!n || m_lines.isEmpty())
        return {};
    int row = currentIndex().isValid() ? currentIndex().row() : -1;
    int l = row < 0 ? -1 : lineOf(row);
    if (l < 0)
        return m_sort->index(m_lines.first().first, 0);
    const bool cols = m_mode == List && !m_sort->grouped();
    const int k = row - m_lines[l].first;
    const auto line = [&](int to) {
        to = qBound(0, to, int(m_lines.size()) - 1);
        return m_lines[to].first + qMin(k, m_lines[to].count - 1);
    };
    const auto step = [&](int d) {
        const int r = row + d;
        if (r < 0 || r >= n)
            return row;
        if (lineOf(r) >= 0)
            return r;
        const int to = l + d;
        return to < 0 || to >= m_lines.size() ? row : d > 0 ? m_lines[to].first : m_lines[to].first + m_lines[to].count - 1;
    };
    const int page = qMax(1, cols ? viewport()->width() / m_cell.width() : (viewport()->height() - 10) / qMax(1, m_cell.height()) - 1);
    switch (a) {
    case MoveUp: row = cols ? step(-1) : l > 0 ? line(l - 1) : row; break;
    case MoveDown: row = cols ? step(1) : line(l + 1); break;
    case MoveLeft: row = cols ? l > 0 ? line(l - 1) : row : step(-1); break;
    case MoveRight: row = cols ? line(l + 1) : step(1); break;
    case MovePrevious: row = step(-1); break;
    case MoveNext: row = step(1); break;
    case MoveHome: row = m_lines.first().first; break;
    case MoveEnd: row = m_lines.last().first + m_lines.last().count - 1; break;
    case MovePageUp: row = line(l - page); break;
    case MovePageDown: row = line(l + page); break;
    }
    return m_sort->index(row, 0);
}

void FileView::setSelection(const QRect &rect, QItemSelectionModel::SelectionFlags f)
{
    ensure();
    if (!m_band) { // from the keys: everything between the two corners
        const auto a = indexAt(rect.topLeft()), b = indexAt(rect.bottomRight());
        QItemSelection s;
        const int x = a.isValid() ? a.row() : currentIndex().row(), y = b.isValid() ? b.row() : x;
        if (x >= 0)
            s.select(m_sort->index(qMin(x, y), 0), m_sort->index(qMax(x, y), 0));
        selectionModel()->select(s, f | QItemSelectionModel::Rows);
        return;
    }
    const QRect r = rect.normalized().translated(horizontalOffset(), verticalOffset());
    QItemSelection s;
    int from = -1, to = -2;
    const bool cols = m_mode == List && !m_sort->grouped();
    for (const auto &l : m_lines) {
        if (cols ? l.y > r.right() || l.y + l.h < r.left() : l.y > r.bottom() || l.y + l.h < r.top())
            continue;
        for (int row = l.first; row < l.first + l.count; ++row) {
            const bool hit = m_mode == Icons ? r.intersects(iconRect(row)) || r.intersects(nameRect(row)) : m_mode == Details || m_mode == Content || m_mode == Tiles ? r.intersects(cell(row)) : r.intersects(cell(row).adjusted(0, 2, 0, -2));
            if (!hit)
                continue;
            if (row != to + 1) {
                if (from >= 0)
                    s.select(m_sort->index(from, 0), m_sort->index(to, 0));
                from = row;
            }
            to = row;
        }
    }
    if (from >= 0)
        s.select(m_sort->index(from, 0), m_sort->index(to, 0));
    s.merge(m_before, QItemSelectionModel::Select);
    selectionModel()->select(s, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
}

QRegion FileView::visualRegionForSelection(const QItemSelection &s) const
{
    QRegion g;
    int n = 0;
    for (const auto &r : s) {
        if ((n += r.height()) > 400)
            return viewport()->rect();
        for (int k = r.top(); k <= r.bottom(); ++k)
            g += cell(k).translated(-horizontalOffset(), -verticalOffset());
    }
    return g;
}

QList<int> FileView::selectedRows() const
{
    QList<int> l;
    for (const auto &r : selectionModel()->selection())
        for (int k = r.top(); k <= r.bottom(); ++k)
            l << k;
    std::sort(l.begin(), l.end());
    l.erase(std::unique(l.begin(), l.end()), l.end());
    return l;
}

void FileView::selectRow(int row)
{
    const auto i = m_sort->index(row, 0);
    selectionModel()->setCurrentIndex(i, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    scrollTo(i);
}

void FileView::rename(int row)
{
    const auto i = m_sort->index(row, 0);
    if (!i.isValid() || !(m_sort->flags(i) & Qt::ItemIsEditable))
        return;
    scrollTo(i);
    selectionModel()->setCurrentIndex(i, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    edit(i);
}

void FileView::collapseAll(bool close)
{
    m_closed.clear();
    if (close)
        for (const auto &s : std::as_const(m_sections))
            m_closed.insert(s.title);
    doItemsLayout();
}

void FileView::timerEvent(QTimerEvent *e)
{
    if (e->timerId() == m_renameTimer.timerId()) {
        m_renameTimer.stop();
        if (selectedRows().size() == 1)
            rename(selectedRows().first());
    } else if (e->timerId() == m_scrollTimer.timerId()) {
        const int y = viewport()->mapFromGlobal(QCursor::pos()).y();
        const int d = y < 24 ? -12 : y > viewport()->height() - 24 ? 12 : 0;
        if (!d) {
            if (!m_band)
                m_scrollTimer.stop();
            return;
        }
        verticalScrollBar()->setValue(verticalScrollBar()->value() + d);
        if (m_band) {
            m_bandEnd.setY(qBound(0, m_bandEnd.y() + d, qMax(m_contents.height(), viewport()->height())));
            setSelection(QRect(m_press, m_bandEnd).normalized().translated(-horizontalOffset(), -verticalOffset()), QItemSelectionModel::ClearAndSelect);
            viewport()->update();
        }
    } else {
        QAbstractItemView::timerEvent(e);
    }
}

// ---------------------------------------------------------------- drag and drop

void FileView::startDrag(Qt::DropActions a)
{
    QModelIndexList l;
    for (int r : selectedRows())
        if (m_sort->flags(m_sort->index(r, 0)) & Qt::ItemIsDragEnabled)
            l << m_sort->index(r, 0);
    if (l.isEmpty())
        return;
    auto *d = new QDrag(this);
    d->setMimeData(m_sort->mimeData(l));
    // the first file, half transparent, with the number of files on it
    const qreal dpr = devicePixelRatioF();
    const int px = 96;
    QPixmap pic(QSize(px + 8, px + 8) * dpr);
    pic.setDevicePixelRatio(dpr);
    pic.fill(Qt::transparent);
    QPainter p(&pic);
    p.setOpacity(.72);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    const int first = l.first().row();
    const auto &e = at(first);
    if (!e.thumb.isNull()) {
        QSizeF s = e.thumb.size();
        s.scale(px, px, Qt::KeepAspectRatio);
        p.drawPixmap(QRectF(QPointF(4 + (px - s.width()) / 2, 4 + (px - s.height()) / 2), s), e.thumb, QRectF(QPointF(), e.thumb.size()));
    } else {
        p.drawPixmap(QRect(4, 4, px, px), m_sort->model()->iconOf(m_sort->mapToSource(l.first()).row()).pixmap(QSize(px, px), dpr));
    }
    if (l.size() > 1) {
        p.setOpacity(1);
        p.setRenderHint(QPainter::Antialiasing);
        const auto t = QString::number(l.size());
        const int w = qMax(26, fontMetrics().horizontalAdvance(t) + 14);
        const QRectF b((px + 8 - w) / 2, px / 2 - 9, w, 26);
        QLinearGradient g(b.topLeft(), b.bottomLeft());
        g.setColorAt(0, QColor(0x4f9be8)), g.setColorAt(.5, QColor(0x2a78d0)), g.setColorAt(1, QColor(0x1a5cb0));
        p.setBrush(g);
        p.setPen(QPen(Qt::white, 1.5));
        p.drawRoundedRect(b, 3, 3);
        p.setFont(big(1, true));
        p.drawText(b, Qt::AlignCenter, t);
    }
    p.end();
    d->setPixmap(pic);
    d->setHotSpot({px / 2 + 4, px - 12});
    setHover(-1);
    d->exec(a, Qt::MoveAction);
}

void FileView::dragEnterEvent(QDragEnterEvent *e)
{
    if (e->mimeData()->hasUrls() || e->mimeData()->hasImage() || e->mimeData()->hasText())
        e->acceptProposedAction();
}

void FileView::dragMoveEvent(QDragMoveEvent *e)
{
    const QPoint c = e->position().toPoint() + QPoint(horizontalOffset(), verticalOffset());
    int r = rowAt(c, true);
    if (r >= 0 && (!at(r).isDir() || (e->source() == this && selectionModel()->isSelected(m_sort->index(r, 0)))))
        r = -1;
    if (r != m_drop) {
        m_drop = r;
        viewport()->update();
    }
    const int y = e->position().toPoint().y();
    if (y < 24 || y > viewport()->height() - 24)
        m_scrollTimer.start(30, this);
    const auto s = m_sort->model()->url().scheme();
    const bool here = s != "computer" && s != "libraries" && s != "games" && s != "filenamesearch";
    if (r >= 0 || (here && e->source() != this) || (s == "libraries" && m_sort->model()->url().path().size() > 1 && e->source() != this) || (here && e->modifiers() & Qt::ControlModifier))
        e->acceptProposedAction();
    else
        e->ignore();
}

void FileView::dragLeaveEvent(QDragLeaveEvent *)
{
    m_drop = -1;
    m_scrollTimer.stop();
    viewport()->update();
}

void FileView::dropEvent(QDropEvent *e)
{
    const int r = m_drop;
    m_drop = -1;
    m_scrollTimer.stop();
    viewport()->update();
    Q_EMIT urlsDropped(r >= 0 ? at(r).url : QUrl(), e);
}
