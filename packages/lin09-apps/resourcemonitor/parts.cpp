// SPDX-License-Identifier: GPL-2.0-or-later
#include "parts.h"
#include "widgets.h"
#include <KConfigGroup>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QVBoxLayout>
#include <cmath>

using namespace Lin09;

static constexpr int bar = 28, orange = 22, seconds = 60;
static const QColor edge(0x909090), green(0, 104, 0), greenLine(40, 220, 40), blueLine(64, 105, 235), orangeLine(255, 150, 40), gridLine(20, 96, 20);

void paintBar(QPainter *p, const QRect &r)
{
    const bool dark = qApp->palette().color(QPalette::Base).lightness() < 128;
    QLinearGradient g(0, r.top(), 0, r.bottom());
    g.setColorAt(0, dark ? QColor(0x5a5f66) : QColor(0xf7f7f7));
    g.setColorAt(.35, dark ? QColor(0x4c5157) : QColor(0xdcdcdc));
    g.setColorAt(1, dark ? QColor(0x33373c) : QColor(0xa8a8a8));
    p->fillRect(r, g);
    p->setPen(dark ? QColor(0x6c7279) : QColor(0xffffff));
    p->drawLine(r.left(), r.top(), r.right(), r.top());
}

// ---------------------------------------------------------------- folding

Fold::Fold(bool sideways, QWidget *parent) : QAbstractButton(parent), m_sideways(sideways), m_hover(new Hover(this))
{
    setFocusPolicy(Qt::TabFocus);
    setFixedSize(19, 19);
}
void Fold::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(1, 1, -1, -1);
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    const qreal h = isDown() ? 1 : m_hover->value();
    const auto mix = [h](const QColor &a, const QColor &b) { return QColor::fromRgbF(float(a.redF() + (b.redF() - a.redF()) * h), float(a.greenF() + (b.greenF() - a.greenF()) * h), float(a.blueF() + (b.blueF() - a.blueF()) * h)); };
    g.setColorAt(0, mix(QColor(0xffffff), QColor(0xeaf6fd)));
    g.setColorAt(1, mix(QColor(0xdadada), QColor(0xa9dbf5)));
    p.setBrush(g);
    p.setPen(mix(QColor(0x8c8c8c), QColor(0x3c7fb1)));
    p.drawEllipse(r);
    p.translate(QRectF(rect()).center());
    if (m_sideways)
        p.rotate(-90);
    if (open != m_sideways)
        p.rotate(180);
    p.setPen(QPen(QColor(0x202020), 1.9, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin));
    p.setBrush(Qt::NoBrush);
    p.drawPolyline(QPolygonF{{-3.8, -1.9}, {0, 1.9}, {3.8, -1.9}});
    if (hasFocus()) {
        p.setPen(QPen(QColor(0x3c7fb1), .8, Qt::DotLine));
        p.drawEllipse(QPointF(0, 0), 7, 7);
    }
}

Section::Section(const QString &id, const QString &title, QWidget *content, int height, QWidget *parent) : QWidget(parent), m_id(id), m_title(title), m_content(content), m_fold(new Fold(false, this)), m_height(height), m_first(height)
{
    content->setParent(this);
    m_fold->setAccessibleName(title);
    m_fold->setToolTip("Hide or show");
    connect(m_fold, &QAbstractButton::clicked, this, [this] { setOpen(!m_open); });
    setMouseTracking(true);
    lay();
}
void Section::lay()
{
    const int top = bar + (m_filter.isEmpty() ? 0 : orange);
    m_fold->move(width() - 28, (bar - 19) / 2);
    if (m_tool) {
        m_tool->setGeometry(width() - 38 - m_tool->sizeHint().width(), (bar - 21) / 2, m_tool->sizeHint().width(), 21);
        m_tool->setVisible(m_open);
    }
    m_content->setVisible(m_open);
    m_content->setGeometry(1, top, width() - 2, qMax(0, height() - top - 5));
    setFixedHeight(m_open ? top + m_height + 5 : bar + 4);
}
void Section::setOpen(bool on)
{
    if (on == m_open)
        return;
    m_open = m_fold->open = on;
    m_fold->update();
    lay();
    update();
    Q_EMIT folded(on);
}
void Section::setNumbers(const QString &green, const QString &blue)
{
    m_green = green, m_blue = blue;
    update(0, 0, width(), bar);
}
void Section::setFilter(const QString &text)
{
    if (text == m_filter)
        return;
    m_filter = text;
    lay();
    update();
}
void Section::addTool(QWidget *w)
{
    m_tool = w;
    w->setParent(this);
    lay();
}
void Section::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const int bottom = height() - 5;
    p.fillRect(QRect(0, 0, width(), bottom), palette().base());
    paintBar(&p, QRect(1, 1, width() - 2, bar - 2));
    p.setPen(edge);
    p.drawRect(0, 0, width() - 1, m_open ? bottom : bar - 1);
    p.drawLine(0, bar - 1, width() - 1, bar - 1);
    auto f = font();
    f.setBold(true);
    p.setFont(f);
    p.setPen(palette().color(QPalette::Text));
    p.drawText(QRect(6, 0, width(), bar - 1), Qt::AlignVCenter, m_title);
    p.setFont(font());
    // the numbers stand below each other in all sections
    int x = qMax(int(width() * .28), fontMetrics().horizontalAdvance(m_title) + 40);
    const int right = m_tool && m_open ? m_tool->x() : m_fold->x();
    for (const auto &[text, color, light] : {std::tuple(m_green, QColor(0, 120, 0), QColor(60, 210, 60)), {m_blue, QColor(24, 60, 190), QColor(110, 160, 255)}}) {
        const int w = fontMetrics().horizontalAdvance(text);
        if (!text.isEmpty() && x + 15 + w < right) {
            const QRect box(x, (bar - 11) / 2, 10, 10);
            QLinearGradient g(box.topLeft(), box.bottomRight());
            g.setColorAt(0, light), g.setColorAt(1, color);
            p.fillRect(box, g);
            p.setPen(QColor(0x404040));
            p.drawRect(box);
            p.setPen(palette().color(QPalette::Text));
            p.drawText(QRect(x + 15, 0, w + 4, bar - 1), Qt::AlignVCenter, text);
        }
        x += int(width() * .34);
    }
    if (m_filter.isEmpty() || !m_open)
        return;
    const QRect r(1, bar, width() - 2, orange);
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    g.setColorAt(0, QColor(0xfef3ea)), g.setColorAt(.5, QColor(0xfdc791)), g.setColorAt(1, QColor(0xf98f22));
    p.fillRect(r, g);
    p.setPen(QColor(0xb87333));
    p.drawLine(r.left(), r.bottom(), r.right(), r.bottom());
    p.setPen(Qt::black);
    p.drawText(r.adjusted(5, 0, -5, 0), Qt::AlignVCenter, fontMetrics().elidedText(m_filter, Qt::ElideRight, r.width() - 10));
}
void Section::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && m_open && e->pos().y() >= height() - 6)
        m_grab = m_height - int(e->globalPosition().y());
}
void Section::mouseMoveEvent(QMouseEvent *e)
{
    if (m_grab != -1) {
        m_height = qMax(48, m_grab + int(e->globalPosition().y()));
        return lay();
    }
    setCursor(m_open && e->pos().y() >= height() - 6 ? Qt::SizeVerCursor : Qt::ArrowCursor);
}
void Section::mouseReleaseEvent(QMouseEvent *e)
{
    if (m_grab == -1 && e->button() == Qt::LeftButton && e->pos().y() < bar && rect().contains(e->pos()))
        setOpen(!m_open);
    m_grab = -1;
}
void Section::mouseDoubleClickEvent(QMouseEvent *e) { mousePressEvent(e); }
void Section::save(KConfigGroup g) const
{
    g.writeEntry(m_id + "Open", m_open);
    g.writeEntry(m_id + "Height", m_height);
}
void Section::load(const KConfigGroup &g)
{
    m_height = qBound(48, g.readEntry(m_id + "Height", m_first), 4000);
    setOpen(g.readEntry(m_id + "Open", m_firstOpen));
    lay();
}

Sections::Sections(QWidget *parent) : QWidget(parent), m_layout(new QVBoxLayout(this))
{
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(0);
    m_layout->addStretch(1);
}
Section *Sections::add(const QString &id, const QString &title, QWidget *content, int height, bool open)
{
    auto *s = new Section(id, title, content, height, this);
    s->m_firstOpen = open;
    s->setOpen(open);
    m_layout->insertWidget(m_layout->count() - 1, s);
    m_all << s;
    return s;
}
void Sections::save(KConfigGroup g) const
{
    for (const auto *s : m_all)
        s->save(g);
}
void Sections::load(const KConfigGroup &g)
{
    for (auto *s : m_all)
        s->load(g);
}

// ---------------------------------------------------------------- charts

Chart::Chart(const QString &title, bool first, QWidget *parent) : QWidget(parent), m_title(title), m_first(first)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}
QSize Chart::sizeHint() const { return {184, m_picture + 2 * fontMetrics().height() + 4}; }
void Chart::setTitle(const QString &t)
{
    m_title = t;
    update();
}
void Chart::add(qreal g, qreal b, qreal o)
{
    for (const auto &[list, value] : {std::pair(&m_green, g), {&m_blue, b}, {&m_orange, o}}) {
        *list << value;
        if (list->size() > seconds + 2)
            list->removeFirst();
    }
    ++m_count;
    update();
}
void Chart::setTop(qreal top, const QString &text, const QString &bottom)
{
    m_top = qMax(1e-9, top), m_text = text, m_bottom = bottom;
}
qreal Chart::highest() const
{
    qreal m = 0;
    for (const qreal v : m_green)
        m = qMax(m, v);
    return m;
}
void Chart::setPicture(int height)
{
    m_picture = height;
    updateGeometry();
    update();
}
void Chart::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const int line = fontMetrics().height();
    const QRect r(1, line, width() - 11, m_picture);
    p.setPen(palette().color(QPalette::Text));
    p.drawText(QRect(0, 0, r.width() - fontMetrics().horizontalAdvance(m_text) - 4, line), Qt::AlignLeft, fontMetrics().elidedText(m_title, Qt::ElideRight, r.width() - fontMetrics().horizontalAdvance(m_text) - 4));
    p.drawText(QRect(0, 0, r.width() + 1, line), Qt::AlignRight, m_text);
    if (m_first)
        p.drawText(QRect(0, r.bottom() + 1, r.width(), line), Qt::AlignLeft, "60 Seconds");
    p.drawText(QRect(0, r.bottom() + 1, r.width() + 1, line), Qt::AlignRight, m_bottom);
    // the bracket at the right belongs to both numbers
    p.setPen(QColor(0x404040));
    p.drawPolyline(QPolygon{{r.right() + 3, line / 2}, {r.right() + 7, line / 2}, {r.right() + 7, r.bottom() + 1 + line / 2}, {r.right() + 3, r.bottom() + 1 + line / 2}});
    p.fillRect(r, Qt::black);
    p.setClipRect(r);
    const qreal step = qreal(r.width()) / seconds, cell = qreal(r.width()) / 11.3;
    p.setPen(gridLine);
    for (qreal x = r.right() - std::fmod(m_count * step, cell); x > r.left(); x -= cell)
        p.drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
    for (int i = 1; i < 10; ++i)
        p.drawLine(QPointF(r.left(), r.top() + r.height() * i / 10.), QPointF(r.right(), r.top() + r.height() * i / 10.));
    p.setRenderHint(QPainter::Antialiasing);
    const auto curve = [&](const QList<qreal> &l, qreal top) {
        QPolygonF c;
        qreal x = r.right() + 1;
        for (int i = int(l.size()) - 1; i >= 0 && l[i] >= 0 && x > r.left() - step; --i, x -= step)
            c << QPointF(x, r.bottom() + .5 - (r.height() - 1) * qBound(0., l[i] / top, 1.));
        return c;
    };
    if (auto c = curve(m_green, m_top); c.size() > 1) {
        QPainterPath area;
        area.moveTo(c.first().x(), r.bottom() + 1);
        for (const auto &q : std::as_const(c))
            area.lineTo(q);
        area.lineTo(c.last().x(), r.bottom() + 1);
        QLinearGradient g(r.topLeft(), r.bottomLeft());
        g.setColorAt(0, QColor(0, 150, 0, 225)), g.setColorAt(1, QColor(green.red(), green.green(), green.blue(), 225));
        p.fillPath(area, g);
        p.setPen(QPen(greenLine, 1));
        p.drawPolyline(c);
    }
    if (const auto c = curve(m_orange, m_top); c.size() > 1) {
        p.setPen(QPen(orangeLine, 1.3));
        p.drawPolyline(c);
    }
    if (const auto c = curve(m_blue, 100); c.size() > 1) {
        p.setPen(QPen(blueLine, 1.5));
        p.drawPolyline(c);
    }
    p.setClipping(false);
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setPen(QColor(0x808488));
    p.drawRect(r.adjusted(0, 0, -1, -1));
}

Charts::Charts(QWidget *parent) : QWidget(parent), m_layout(new QVBoxLayout(this))
{
    m_layout->setContentsMargins(9, 5, 4, 5);
    m_layout->setSpacing(1);
    m_layout->addStretch(1);
}
Chart *Charts::add(const QString &title)
{
    auto *c = new Chart(title, m_all.isEmpty());
    m_layout->insertWidget(m_layout->count() - 1, c);
    m_all << c;
    setSize(m_size);
    return c;
}
void Charts::setSize(int size)
{
    m_size = size;
    for (auto *c : std::as_const(m_all))
        c->setPicture(size == 2 ? 44 : size ? 68 : 96);
}

Scale Scale::number(qreal most, const QString &unit)
{
    qreal top = 1;
    while (top < most)
        top *= 10;
    return {top, QLocale().toString(top, 'f', 0) + unit};
}
Scale Scale::bytes(qreal most)
{
    qreal top = 100 * 1024.;
    int n = 0;
    for (; top < most; ++n)
        top *= n % 3 == 0 ? 10.24 : 10;
    static const QStringList texts{"100 KB/sec", "1 MB/sec", "10 MB/sec", "100 MB/sec", "1 GB/sec", "10 GB/sec", "100 GB/sec"};
    return {top, texts.value(n, texts.last())};
}
Scale Scale::bits(qreal most)
{
    qreal top = 1e3;
    int n = 0;
    for (; top < most; ++n)
        top *= 10;
    static const QStringList texts{"1 Kbps", "10 Kbps", "100 Kbps", "1 Mbps", "10 Mbps", "100 Mbps", "1 Gbps", "10 Gbps", "100 Gbps"};
    return {top, texts.value(n, texts.last())};
}
