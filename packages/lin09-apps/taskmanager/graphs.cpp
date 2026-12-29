// SPDX-License-Identifier: GPL-2.0-or-later
#include "graphs.h"
#include <QPainter>
#include <cmath>

static constexpr int step = 3, cell = 12, most = 1400;
static const QColor grid(0, 96, 48), lamp(0, 255, 60), lampOff(0, 92, 28);

static void frame(QPainter *p, const QRect &r)
{
    p->fillRect(r, Qt::black);
    p->setPen(QColor(0x8e969f));
    p->drawRect(r.adjusted(0, 0, -1, -1));
}

Meter::Meter(QWidget *parent) : QWidget(parent) { setAttribute(Qt::WA_OpaquePaintEvent); }
void Meter::set(qreal percent, const QString &text, qreal kernel)
{
    m_value = percent, m_text = text, m_kernel = kernel;
    setToolTip(text);
    update();
}
void Meter::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    frame(&p, rect());
    auto f = font();
    f.setPointSizeF(f.pointSizeF() * .92);
    p.setFont(f);
    const int text = QFontMetrics(f).height();
    p.setPen(lamp);
    p.drawText(QRect(0, height() - text - 5, width(), text), Qt::AlignCenter, m_text);
    const QRect column(width() / 2 - 17, 8, 34, height() - text - 20);
    const int n = column.height() / 3;
    const int lit = m_value > 0 ? qMax(1, int(std::round(n * m_value / 100))) : 0, red = qMin(lit, int(std::round(n * m_kernel / 100)));
    for (int i = 0; i < n; ++i) {
        const int y = column.bottom() - 1 - i * 3;
        const QColor c = i < red ? QColor(255, 40, 30) : i < lit ? lamp : lampOff;
        p.fillRect(column.left(), y, 16, 2, c), p.fillRect(column.left() + 18, y, 16, 2, c);
        if (i >= lit) // a lamp that is off is only dots
            for (int x = 1; x < 34; x += 2)
                p.fillRect(column.left() + x, y, 1, 2, QColor(0, 40, 14));
    }
}

Graph::Graph(const QList<QColor> &colors, QWidget *parent) : QWidget(parent), m_colors(colors)
{
    setAttribute(Qt::WA_OpaquePaintEvent);
    for (int i = 0; i < colors.size(); ++i)
        m_shown << true, m_values << QList<qreal>();
}
void Graph::add(const QList<qreal> &values)
{
    for (int i = 0; i < m_values.size(); ++i) {
        m_values[i] << values.value(i);
        if (m_values[i].size() > most)
            m_values[i].remove(0, m_values[i].size() - most);
    }
    ++m_count;
    update();
}
void Graph::setTop(qreal top, const QStringList &labels)
{
    m_top = top, m_labels = labels;
    update();
}
void Graph::show(int line, bool on)
{
    m_shown[line] = on;
    update();
}
qreal Graph::highest() const
{
    qreal m = 0;
    for (int i = 0; i < m_values.size(); ++i)
        if (m_shown[i])
            for (int k = qMax(0, int(m_values[i].size()) - width() / step - 2); k < m_values[i].size(); ++k)
                m = qMax(m, m_values[i][k]);
    return m;
}
void Graph::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    frame(&p, rect());
    auto f = font();
    f.setPointSizeF(f.pointSizeF() * .82);
    p.setFont(f);
    const QFontMetrics fm(f);
    int left = 1;
    for (const auto &l : m_labels)
        left = qMax(left, fm.horizontalAdvance(l) + 9);
    const QRect r(left, 1, width() - 1 - left, height() - 2);
    p.setPen(QColor(0xd8dcc0));
    for (int i = 0; i < m_labels.size(); ++i) {
        const int y = r.top() + (r.height() - 1) * i / qMax(1, int(m_labels.size()) - 1);
        p.drawText(QRect(3, qBound(2, y - fm.height() / 2, height() - fm.height() - 2), left - 7, fm.height()), Qt::AlignRight | Qt::AlignVCenter, m_labels[i]);
    }
    p.setClipRect(r);
    p.setPen(grid);
    for (int x = r.right() - int(m_count * step % cell); x >= r.left(); x -= cell)
        p.drawLine(x, r.top(), x, r.bottom());
    if (m_labels.isEmpty())
        for (int y = r.bottom() - cell + 1; y >= r.top(); y -= cell)
            p.drawLine(r.left(), y, r.right(), y);
    else
        for (int i = 0; i <= 8; ++i)
            p.drawLine(r.left(), r.top() + (r.height() - 1) * i / 8, r.right(), r.top() + (r.height() - 1) * i / 8);
    p.setRenderHint(QPainter::Antialiasing);
    for (int i = int(m_values.size()) - 1; i >= 0; --i) {
        const auto &v = m_values[i];
        if (!m_shown[i] || v.isEmpty())
            continue;
        QPolygonF line;
        for (int k = int(v.size()) - 1, x = r.right(); k >= 0 && x >= r.left() - step; --k, x -= step)
            line << QPointF(x + .5, r.bottom() - .5 - (r.height() - 2) * qBound(0.0, v[k] / m_top, 1.0));
        p.setPen(QPen(m_colors[i], 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPolyline(line);
    }
}
