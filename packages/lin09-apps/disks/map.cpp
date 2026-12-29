// SPDX-License-Identifier: GPL-2.0-or-later
#include "map.h"
#include <QHelpEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QRegularExpression>
#include <QScrollBar>
#include <QToolTip>

using namespace Lin09;

static constexpr int row = 92, header = 112, strip = 13, gap = 6;

QColor colorOf(const Part &v) { return v.empty() ? QColor(Qt::black) : v.logical ? QColor(0x3f7fe8) : QColor(0x000080); }

Map::Map(QWidget *parent) : QAbstractScrollArea(parent)
{
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setFocusPolicy(Qt::StrongFocus);
    setMinimumHeight(120);
    setAccessibleName("Drives");
}

void Map::load()
{
    m_boxes.clear();
    const auto &disks = Store::self()->disks();
    const int width = viewport()->width() - header - 4;
    int y = 4;
    for (int d = 0; d < disks.size(); ++d, y += row + gap) {
        m_boxes << Box{{4, y, header - 4, row}, {d, -1}};
        const auto &volumes = disks[d].volumes;
        if (volumes.isEmpty())
            continue;
        // each as wide as it is large, but wide enough for its text
        const int least = qMin(86, width / int(volumes.size()));
        double sum = 0;
        for (const auto &v : volumes)
            sum += double(v.size);
        QList<double> w;
        double wide = 0, small = 0;
        for (const auto &v : volumes) {
            const double x = sum > 0 ? width * double(v.size) / sum : width;
            w << qMax<double>(least, x);
            x < least ? small += least : wide += x;
        }
        for (auto &x : w)
            if (x > least)
                x = qMax<double>(least, x * (width - small) / wide);
        double total = 0;
        for (const auto x : std::as_const(w))
            total += x;
        double x = header;
        for (int i = 0; i < w.size(); ++i) {
            const double next = x + w[i] * width / total;
            m_boxes << Box{{int(x), y, int(next) - int(x), row}, {d, i}};
            x = next;
        }
    }
    verticalScrollBar()->setPageStep(viewport()->height());
    verticalScrollBar()->setSingleStep(24);
    verticalScrollBar()->setRange(0, qMax(0, y - viewport()->height()));
    if (m_current.disk >= disks.size() || (m_current.disk >= 0 && m_current.volume >= disks[m_current.disk].volumes.size()))
        m_current = {};
    viewport()->update();
}

void Map::choose(const Place &p)
{
    if (m_current == p)
        return;
    m_current = p;
    for (const auto &b : std::as_const(m_boxes))
        if (b.place == p) {
            const int top = verticalScrollBar()->value();
            if (b.at.top() < top + 4)
                verticalScrollBar()->setValue(b.at.top() - 4);
            else if (b.at.bottom() > top + viewport()->height() - 4)
                verticalScrollBar()->setValue(b.at.bottom() - viewport()->height() + 4);
        }
    viewport()->update();
}

Map::Place Map::under(const QPoint &p) const
{
    for (const auto &b : m_boxes)
        if (b.at.translated(0, -verticalScrollBar()->value()).contains(p))
            return b.place;
    return {};
}

void Map::paintEvent(QPaintEvent *)
{
    QPainter p(viewport());
    const bool dark = isDark(this);
    const auto back = palette().color(QPalette::Window), base = palette().color(QPalette::Base), ink = palette().color(QPalette::Text);
    const auto line = dark ? QColor(255, 255, 255, 70) : QColor(0xa0a0a0);
    p.fillRect(viewport()->rect(), back);
    p.translate(0, -verticalScrollBar()->value());
    const auto &disks = Store::self()->disks();
    auto bold = font();
    bold.setBold(true);
    for (const auto &b : std::as_const(m_boxes)) {
        const auto &d = disks[b.place.disk];
        const bool now = b.place == m_current;
        if (b.place.volume < 0) {
            p.setPen(line);
            p.setBrush(now ? back.darker(108) : back);
            p.drawRect(b.at.adjusted(0, 0, -1, -1));
            p.setPen(dark ? QColor(255, 255, 255, 30) : QColor(Qt::white));
            p.drawLine(b.at.left() + 1, b.at.top() + 1, b.at.right() - 1, b.at.top() + 1);
            const auto in = b.at.adjusted(8, 8, -4, -4);
            icon(d.optical ? "drive-optical" : d.removable ? "drive-removable-media-usb" : "drive-harddisk", "drive-harddisk").paint(&p, QRect(in.left(), in.top(), 16, 16));
            p.setPen(ink);
            p.setFont(bold);
            p.drawText(in.adjusted(20, 0, 0, 0), Qt::AlignLeft | Qt::AlignTop, QStringLiteral("%1 %2").arg(d.optical ? "CD-ROM" : "Disk").arg(d.number));
            p.setFont(font());
            const auto kind = d.optical ? "DVD" : d.removable ? "Removable" : d.table.isEmpty() && d.volumes.value(0).empty() ? "Not Initialized" : "Basic";
            const auto text = QStringList{kind, d.noMedia ? QString() : sizeText(d.size), d.noMedia ? "No Media" : d.readOnly && !d.optical ? "Read Only" : "Online"};
            p.drawText(in.adjusted(0, fontMetrics().height() + 2, 0, 0), Qt::AlignLeft | Qt::AlignTop, text.filter(QRegularExpression(".")).join('\n'));
            continue;
        }
        const auto &v = d.volumes[b.place.volume];
        const auto box = b.at.adjusted(1, 0, -1, -1);
        p.fillRect(QRect(box.left(), box.top(), box.width(), strip), colorOf(v));
        const QRect paper(box.left(), box.top() + strip, box.width(), box.height() - strip);
        p.fillRect(paper, v.logical && !v.empty() && !dark ? QColor(0xf4f8ff) : base);
        if (now) {
            p.fillRect(paper, QBrush(dark ? QColor(255, 255, 255, 60) : QColor(0xc0c0c0), Qt::BDiagPattern));
            p.setPen(QPen(line, 1));
            p.setBrush(Qt::NoBrush);
            p.drawRect(paper.adjusted(1, 1, -2, -2));
        }
        p.setPen(line);
        p.setBrush(Qt::NoBrush);
        p.drawRect(paper.adjusted(0, 0, -1, -1));
        QStringList lines{v.name(), (sizeText(v.size) + ' ' + v.fs).trimmed(), v.status()};
        int y = paper.top() + 6;
        for (int i = 0; i < lines.size(); ++i) {
            p.setFont(i ? font() : bold);
            const QFontMetrics m(p.font());
            const auto t = m.elidedText(lines[i], Qt::ElideRight, paper.width() - 10);
            if (!t.isEmpty()) {
                if (now)
                    p.fillRect(QRect(paper.left() + 4, y, m.horizontalAdvance(t) + 3, m.height()), base);
                p.setPen(ink);
                p.drawText(paper.left() + 5, y + m.ascent(), t);
            }
            y += m.height();
        }
    }
    if (hasFocus() && m_current.disk >= 0)
        for (const auto &b : std::as_const(m_boxes))
            if (b.place == m_current) {
                p.setPen(QPen(ink, 1, Qt::DotLine));
                p.setBrush(Qt::NoBrush);
                p.drawRect(b.at.adjusted(3, (b.place.volume < 0 ? 0 : strip) + 2, -5, -4));
            }
}

void Map::mousePressEvent(QMouseEvent *e)
{
    choose(under(e->position().toPoint()));
    Q_EMIT chosen();
}

void Map::contextMenuEvent(QContextMenuEvent *e)
{
    auto at = e->globalPos();
    if (e->reason() == QContextMenuEvent::Keyboard)
        for (const auto &b : std::as_const(m_boxes))
            if (b.place == m_current)
                at = viewport()->mapToGlobal(b.at.center() - QPoint(0, verticalScrollBar()->value()));
    if (m_current.disk >= 0)
        Q_EMIT menu(at);
}

void Map::keyPressEvent(QKeyEvent *e)
{
    int now = -1;
    for (int i = 0; i < m_boxes.size(); ++i)
        if (m_boxes[i].place == m_current)
            now = i;
    int to = now;
    switch (e->key()) {
    case Qt::Key_Left: to = qMax(0, now - 1); break;
    case Qt::Key_Right: to = qMin(int(m_boxes.size()) - 1, now + 1); break;
    case Qt::Key_Down:
        while (++to < m_boxes.size() && (m_boxes[to].place.disk == m_current.disk || (m_current.volume >= 0 && m_boxes[to].place.volume < 0 && to + 1 < m_boxes.size() && m_boxes[to + 1].place.disk == m_boxes[to].place.disk)))
            ;
        break;
    case Qt::Key_Up:
        while (--to >= 0 && m_boxes[to].place.disk == m_current.disk)
            ;
        break;
    case Qt::Key_Return:
    case Qt::Key_Enter: Q_EMIT opened(); return;
    default: return QAbstractScrollArea::keyPressEvent(e);
    }
    if (to < 0 || to >= m_boxes.size() || to == now)
        return;
    choose(m_boxes[to].place);
    Q_EMIT chosen();
}

bool Map::viewportEvent(QEvent *e)
{
    if (e->type() == QEvent::ToolTip) {
        const auto *h = static_cast<QHelpEvent *>(e);
        const auto at = under(h->pos());
        QString t;
        if (at.disk >= 0) {
            const auto &d = Store::self()->disks()[at.disk];
            if (at.volume < 0)
                t = d.model + (d.model.isEmpty() ? "" : "\n") + d.device;
            else if (const auto &v = d.volumes[at.volume]; !v.empty())
                t = QStringList{v.name(), v.device, sizeText(v.size) + ' ' + v.fs, v.status()}.filter(QRegularExpression(".")).join('\n');
        }
        QToolTip::showText(h->globalPos(), t, this);
        return true;
    }
    return QAbstractScrollArea::viewportEvent(e);
}

void Legend::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setPen(palette().color(QPalette::WindowText));
    Part primary, logical;
    primary.path = logical.path = "x", logical.logical = true;
    bool any = false;
    for (const auto &d : Store::self()->disks())
        for (const auto &v : d.volumes)
            any |= v.logical;
    int x = 8;
    const auto add = [&](const Part &v, const QString &text) {
        p.fillRect(x, height() / 2 - 6, 12, 12, colorOf(v));
        p.drawText(QRect(x + 16, 0, 300, height()), Qt::AlignVCenter, text);
        x += 16 + fontMetrics().horizontalAdvance(text) + 12;
    };
    add({}, "Unallocated");
    add(primary, "Primary partition");
    if (any)
        add(logical, "Logical drive");
}
