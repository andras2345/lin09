// SPDX-License-Identifier: GPL-2.0-or-later
#include "widgets.h"
#include "glass.h"
#include "look.h"
#include <QAbstractTextDocumentLayout>
#include <QEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QTextDocument>
#include <QTextLayout>
#include <QTimer>
#include <QVBoxLayout>

namespace Lin09
{
using Look::c;
static void takePalette(const QWidget *w) { Look::dark = isDark(w); }

Hover::Hover(QWidget *w, int ms) : QVariantAnimation(w), m_widget(w), m_ms(ms)
{
    w->installEventFilter(this);
    connect(this, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { m_value = v.toReal(); m_widget->update(); });
}
void Hover::to(bool on)
{
    stop();
    setDuration(on ? m_ms / 2 : int(m_ms * 1.6));
    setStartValue(m_value);
    setEndValue(on ? 1.0 : 0.0);
    start();
}
bool Hover::eventFilter(QObject *, QEvent *e)
{
    if (e->type() == QEvent::Enter && m_widget->isEnabled())
        to(true);
    else if (e->type() == QEvent::Leave || (e->type() == QEvent::EnabledChange && !m_widget->isEnabled()))
        to(false);
    return false;
}

OrbButton::OrbButton(bool left, int size, QWidget *parent) : QAbstractButton(parent), m_left(left), m_size(size), m_hover(new Hover(this))
{
    setFocusPolicy(Qt::NoFocus);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}
void OrbButton::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const QRectF r = QRectF(rect()).adjusted(1, 1, -1, -1);
    paintOrb(&p, r, isEnabled(), m_hover->value(), isDown());
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(isEnabled() ? QColor(255, 255, 255) : QColor(255, 255, 255, 190));
    p.drawPath(arrowPath(r, m_left));
}

static QPainterPath poly(std::initializer_list<QPointF> l)
{
    QPainterPath q;
    q.addPolygon(QPolygonF(QList<QPointF>(l)));
    q.closeSubpath();
    return q;
}

void paintSign(QPainter *p, const QRectF &r, Sign s, const QColor &color)
{
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    p->translate(r.topLeft());
    p->scale(r.width() / 24, r.height() / 24);
    p->setPen(Qt::NoPen);
    p->setBrush(color);
    const QPen line(color, 2.2, Qt::SolidLine, Qt::FlatCap, Qt::RoundJoin);
    const auto stroke = [&] { p->setPen(line); p->setBrush(Qt::NoBrush); };
    const auto fill = [&] { p->setPen(Qt::NoPen); p->setBrush(color); };
    const auto turn = [&](bool left) {
        if (left) {
            p->translate(24, 0);
            p->scale(-1, 1);
        }
        stroke();
        p->drawArc(QRectF(5.5, 5.5, 13, 13), 40 * 16, 250 * 16);
        fill();
        p->drawPath(poly({{14.2, 9.6}, {20.6, 10.6}, {18.9, 4.4}}));
    };
    switch (s) {
    case Sign::Play: p->drawPath(poly({{7.5, 4.5}, {19.5, 12}, {7.5, 19.5}})); break;
    case Sign::Pause: p->drawRoundedRect(QRectF(6.5, 5, 4, 14), 1, 1); p->drawRoundedRect(QRectF(13.5, 5, 4, 14), 1, 1); break;
    case Sign::Stop: p->drawRoundedRect(QRectF(6.5, 6.5, 11, 11), 1, 1); break;
    case Sign::Previous: p->drawRect(QRectF(4, 6, 2.2, 12)); p->drawPath(poly({{13, 6}, {13, 18}, {6.5, 12}})); p->drawPath(poly({{20, 6}, {20, 18}, {13.2, 12}})); break;
    case Sign::Next: p->drawRect(QRectF(17.8, 6, 2.2, 12)); p->drawPath(poly({{11, 6}, {11, 18}, {17.5, 12}})); p->drawPath(poly({{4, 6}, {4, 18}, {10.8, 12}})); break;
    case Sign::Rewind: p->drawPath(poly({{12, 6}, {12, 18}, {4, 12}})); p->drawPath(poly({{20, 6}, {20, 18}, {12, 12}})); break;
    case Sign::Forward: p->drawPath(poly({{12, 6}, {12, 18}, {20, 12}})); p->drawPath(poly({{4, 6}, {4, 18}, {12, 12}})); break;
    case Sign::Shuffle: {
        stroke();
        QPainterPath a;
        a.moveTo(3.5, 7.5), a.lineTo(7, 7.5), a.cubicTo(12, 7.5, 11, 16.5, 16.5, 16.5);
        a.moveTo(3.5, 16.5), a.lineTo(7, 16.5), a.cubicTo(12, 16.5, 11, 7.5, 16.5, 7.5);
        p->drawPath(a);
        fill();
        p->drawPath(poly({{16, 3.8}, {21, 7.5}, {16, 11.2}}));
        p->drawPath(poly({{16, 12.8}, {21, 16.5}, {16, 20.2}}));
        break;
    }
    case Sign::Repeat: {
        stroke();
        p->drawArc(QRectF(5, 6, 14, 12), 20 * 16, 150 * 16);
        p->drawArc(QRectF(5, 6, 14, 12), 200 * 16, 150 * 16);
        fill();
        p->drawPath(poly({{15.5, 10.5}, {21.5, 10.5}, {19.2, 5}}));
        p->drawPath(poly({{8.5, 13.5}, {2.5, 13.5}, {4.8, 19}}));
        break;
    }
    case Sign::Volume:
    case Sign::Mute:
        p->drawPath(poly({{3, 9}, {7, 9}, {12, 4.5}, {12, 19.5}, {7, 15}, {3, 15}}));
        stroke();
        if (s == Sign::Volume) {
            p->drawArc(QRectF(10, 8, 6, 8), -60 * 16, 120 * 16);
            p->drawArc(QRectF(9, 5, 11.5, 14), -58 * 16, 116 * 16);
        } else {
            p->setPen(QPen(QColor(0xd02818), 2.6));
            p->drawLine(QPointF(14.5, 8.5), QPointF(21, 15.5));
            p->drawLine(QPointF(21, 8.5), QPointF(14.5, 15.5));
        }
        break;
    case Sign::Zoom:
        stroke();
        p->drawEllipse(QPointF(10, 10), 5.5, 5.5);
        p->setPen(QPen(color, 3.4, Qt::SolidLine, Qt::RoundCap));
        p->drawLine(QPointF(14.5, 14.5), QPointF(19.5, 19.5));
        break;
    case Sign::Fit:
        stroke();
        p->drawRect(QRectF(4.5, 5.5, 15, 13));
        p->setPen(QPen(color, 1.8));
        for (const QPointF &q : {QPointF(-1, -1), QPointF(1, -1), QPointF(1, 1), QPointF(-1, 1)}) {
            const QPointF e(12 + q.x() * 5, 12 + q.y() * 4);
            p->drawLine(QPointF(12 + q.x() * 1.6, 12 + q.y() * 1.3), e);
            p->drawLine(e, e - QPointF(q.x() * 2.6, 0));
            p->drawLine(e, e - QPointF(0, q.y() * 2.6));
        }
        break;
    case Sign::Actual:
        stroke();
        p->drawRect(QRectF(3.5, 5.5, 17, 13));
        p->setPen(QPen(color, 1.8));
        p->drawLine(QPointF(8, 9), QPointF(8, 15.5)); p->drawLine(QPointF(16, 9), QPointF(16, 15.5));
        fill();
        p->drawEllipse(QPointF(12, 10.6), 1.1, 1.1); p->drawEllipse(QPointF(12, 14), 1.1, 1.1);
        break;
    case Sign::RotateLeft: turn(true); break;
    case Sign::RotateRight: turn(false); break;
    case Sign::Delete:
    case Sign::Close:
        p->setPen(QPen(s == Sign::Delete ? QColor(0xd02818) : color, 3.6, Qt::SolidLine, Qt::RoundCap));
        p->drawLine(QPointF(6.5, 6.5), QPointF(17.5, 17.5)); p->drawLine(QPointF(17.5, 6.5), QPointF(6.5, 17.5));
        break;
    case Sign::Slideshow:
        p->drawRoundedRect(QRectF(3.5, 4, 17, 12), 1.5, 1.5);
        p->drawRect(QRectF(11, 16, 2, 2.5)); p->drawRect(QRectF(7, 18.5, 10, 1.8));
        p->setCompositionMode(QPainter::CompositionMode_SourceOver);
        p->setBrush(QColor(255, 255, 255, 60)); p->drawRect(QRectF(5, 5.5, 14, 9));
        p->setBrush(QColor(20, 70, 150)); p->drawPath(poly({{9.7, 6.8}, {15.6, 10}, {9.7, 13.2}}));
        break;
    case Sign::FullScreen:
        for (const QPointF &q : {QPointF(-1, -1), QPointF(1, -1), QPointF(1, 1), QPointF(-1, 1)}) {
            const QPointF e(12 + q.x() * 7.5, 12 + q.y() * 7.5);
            p->drawPath(poly({e, e - QPointF(q.x() * 6, 0), e - QPointF(0, q.y() * 6)}));
        }
        break;
    case Sign::Library:
        for (int i = 0; i < 9; i++)
            p->drawRoundedRect(QRectF(4 + i % 3 * 5.8, 4 + i / 3 * 5.8, 4.4, 4.4), .6, .6);
        break;
    case Sign::NowPlaying:
        p->drawRoundedRect(QRectF(3, 5, 5, 4.4), .6, .6); p->drawRoundedRect(QRectF(3, 14.6, 5, 4.4), .6, .6);
        p->drawRect(QRectF(9.5, 9.8, 5, 4.4)); p->drawPath(poly({{14, 6.2}, {21.5, 12}, {14, 17.8}}));
        break;
    case Sign::Eject: p->drawPath(poly({{5, 13}, {12, 5}, {19, 13}})); p->drawRect(QRectF(5, 15.5, 14, 3)); break;
    case Sign::Record: p->drawEllipse(QPointF(12, 12), 6.5, 6.5); break;
    case Sign::Plus: p->drawRect(QRectF(10.6, 5, 2.8, 14)); [[fallthrough]];
    case Sign::Minus: p->drawRect(QRectF(5, 10.6, 14, 2.8)); break;
    case Sign::None: break;
    }
    p->restore();
}

SignButton::SignButton(Sign sign, const QString &tip, bool dark, QWidget *parent, int size) : QAbstractButton(parent), m_sign(sign), m_dark(dark), m_hover(new Hover(this)), m_timer(new QTimer(this))
{
    setToolTip(tip);
    setAccessibleName(tip);
    setFocusPolicy(Qt::NoFocus);
    setFixedSize(size, 26);
    m_timer->setInterval(220);
    connect(this, &QAbstractButton::pressed, this, [this] {
        m_long = false;
        m_timer->start(500);
    });
    connect(m_timer, &QTimer::timeout, this, [this] {
        m_timer->setInterval(220);
        m_long = true;
        Q_EMIT held();
    });
    connect(this, &QAbstractButton::released, m_timer, &QTimer::stop);
    connect(this, &QAbstractButton::clicked, this, [this] {
        if (!m_long)
            Q_EMIT tapped();
    });
}

void SignButton::paintEvent(QPaintEvent *)
{
    Look::dark = isDark(this);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal h = isEnabled() ? m_hover->value() : 0;
    if (h > 0 || isChecked()) {
        QRadialGradient g(rect().center() + QPointF(.5, .5), 14);
        const QColor glow = m_dark || white ? QColor(0x9be2ff) : QColor(0x74c4ff);
        g.setColorAt(0, QColor(glow.red(), glow.green(), glow.blue(), int(qMax(h * 200, isChecked() ? 130.0 : 0)))), g.setColorAt(1, QColor(glow.red(), glow.green(), glow.blue(), 0));
        p.setPen(Qt::NoPen);
        p.setBrush(g);
        p.drawEllipse(QRectF(rect().center().x() - 13.5, -1, 28, 28));
    }
    const qreal s = 17;
    QColor k = m_dark || white ? QColor(255, 255, 255, isEnabled() ? 215 + int(40 * h) : 90) : isEnabled() ? c(isChecked() ? 0x0a58c0 : 0x1f4f94) : c(0x9db0c6);
    const QRectF r((width() - s) / 2, (height() - s) / 2 + (isDown() ? .7 : 0), s, s);
    if (m_dark || white)
        paintSign(&p, r.translated(0, 1), m_sign, QColor(0, 0, 0, 90));
    paintSign(&p, r, m_sign, k);
}

void paintCapsule(QPainter *p, const QRectF &r, const QList<qreal> &lines)
{
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    const qreal k = r.height() / 2;
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    g.setColorAt(0, c(0xffffff)), g.setColorAt(.48, c(0xeef5fc)), g.setColorAt(.5, c(0xdbe7f4)), g.setColorAt(1, c(0xedf4fb));
    p->setPen(QPen(c(0x93aecd), 1));
    p->setBrush(g);
    p->drawRoundedRect(r, k, k);
    p->setPen(QPen(Look::light(.9), 1));
    p->setBrush(Qt::NoBrush);
    p->drawRoundedRect(r.adjusted(1, 1, -1, -1), k - 1, k - 1);
    p->setPen(QPen(c(0xafc3da), 1));
    for (const qreal x : lines)
        p->drawLine(QPointF(x, r.top() + 6), QPointF(x, r.bottom() - 6));
    p->restore();
}

void paintPill(QPainter *p, const QRectF &r, bool dark)
{
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    const qreal k = r.height() / 2;
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    if (dark)
        g.setColorAt(0, QColor(0x5a6470)), g.setColorAt(.5, QColor(0x2a3038)), g.setColorAt(.51, QColor(0x12161b)), g.setColorAt(1, QColor(0x2f3741));
    else
        g.setColorAt(0, QColor(0x8fc0ee)), g.setColorAt(.5, QColor(0x4a8dd6)), g.setColorAt(.51, QColor(0x2268ba)), g.setColorAt(1, QColor(0x4a9be4));
    p->setPen(QPen(dark ? QColor(255, 255, 255, 70) : QColor(0x1f5599), 1));
    p->setBrush(g);
    p->drawRoundedRect(r, k, k);
    p->setPen(QPen(QColor(255, 255, 255, dark ? 30 : 110), 1));
    p->setBrush(Qt::NoBrush);
    p->drawRoundedRect(r.adjusted(1, 1, -1, -1), k - 1, k - 1);
    p->restore();
}

RoundButton::RoundButton(Sign sign, const QString &tip, int size, bool glossy, QWidget *parent) : QAbstractButton(parent), m_sign(sign), m_size(size), m_glossy(glossy), m_hover(new Hover(this))
{
    setToolTip(tip);
    setAccessibleName(tip);
    setFocusPolicy(Qt::TabFocus);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}
void RoundButton::paintEvent(QPaintEvent *)
{
    takePalette(this);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal h = isEnabled() ? qMax(m_hover->value(), hasFocus() ? .5 : 0.0) : 0, d = isDown() ? 1 : 0;
    const QRectF r = QRectF(rect()).adjusted(3, 3, -3, -3);
    const qreal cx = r.center().x();
    if (h > 0) {
        QRadialGradient g(r.center(), r.width() / 2 + 3);
        g.setColorAt(.72, QColor(120, 208, 255, int(230 * h)));
        g.setColorAt(1, QColor(120, 208, 255, 0));
        p.setPen(Qt::NoPen);
        p.setBrush(g);
        p.drawEllipse(rect());
    }
    if (m_glossy) {
        p.setPen(QPen(QColor(255, 255, 255, 170), 1.6));
        p.setBrush(QColor(0x0d3e88));
        p.drawEllipse(r);
        QRadialGradient g(QPointF(cx, r.top() + r.height() * .98), r.height() * .95);
        const bool on = isEnabled();
        g.setColorAt(0, on ? Look::mix(QColor(0x59d3ff), QColor(0x9aecff), h) : QColor(0xc8d6e4));
        g.setColorAt(.55, on ? Look::mix(QColor(0x1565cc), QColor(0x2a86ea), h) : QColor(0x9fb4ca));
        g.setColorAt(1, on ? QColor(0x0c4aa6) : QColor(0x8ca4bd));
        p.setPen(Qt::NoPen);
        p.setBrush(g);
        const QRectF i = r.adjusted(1, 1, -1, -1);
        p.drawEllipse(i);
        QPainterPath top;
        top.moveTo(i.left() + 1, i.center().y());
        top.arcTo(i.adjusted(1, 1, -1, -1), 180, -180);
        top.quadTo(QPointF(cx, i.center().y() + i.height() * .14), QPointF(i.left() + 1, i.center().y()));
        QLinearGradient t(i.topLeft(), QPointF(i.left(), i.center().y() + 3));
        t.setColorAt(0, QColor(255, 255, 255, 235));
        t.setColorAt(1, QColor(255, 255, 255, 50));
        p.setBrush(t);
        p.drawPath(top);
        if (d) {
            p.setBrush(QColor(0, 20, 60, 60));
            p.drawEllipse(i);
        }
    } else if (h > 0 || isChecked()) {
        const qreal a = qMax(h, isChecked() ? .75 : 0.0);
        QLinearGradient g(r.topLeft(), r.bottomLeft());
        g.setColorAt(0, d ? c(0xbcdcf4, a) : c(0xffffff, a));
        g.setColorAt(.5, d ? c(0xa4cdee, a) : c(0xe2f1fd, a));
        g.setColorAt(.51, d ? c(0x90c0ea, a) : c(0xc3e0f8, a));
        g.setColorAt(1, c(0xe0f3ff, a));
        p.setPen(QPen(c(0x6fa4d8, a), 1));
        p.setBrush(g);
        p.drawEllipse(r);
    }
    const qreal s = r.width() * (m_glossy ? .56 : .74);
    const QRectF q(r.center() - QPointF(s / 2 - (m_sign == Sign::Play && m_glossy ? s * .04 : 0), s / 2 - d * .6), QSizeF(s, s));
    paintSign(&p, q, m_sign, m_glossy ? QColor(255, 255, 255, isEnabled() ? 255 : 200) : isEnabled() ? c(0x1f4f94) : c(0x9db0c6));
}

AddressBar::AddressBar(QWidget *parent) : QWidget(parent), m_edit(new QLineEdit(this))
{
    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_edit->setFrame(false);
    m_edit->hide();
    m_edit->installEventFilter(this);
    new Hover(this);
    connect(m_edit, &QLineEdit::returnPressed, this, [this] {
        const QString t = m_edit->text().trimmed();
        m_edit->hide();
        if (!t.isEmpty())
            Q_EMIT typed(t);
    });
}
void AddressBar::setCrumbs(const QIcon &icon, const QList<Crumb> &crumbs, const QString &editText)
{
    m_icon = icon;
    m_crumbs = crumbs;
    m_editText = editText;
    m_edit->hide();
    m_hoverPart = -1;
    lay();
    update();
}
void AddressBar::addHistory(const QString &text)
{
    m_history.removeAll(text);
    m_history.prepend(text);
    while (m_history.size() > 12)
        m_history.removeLast();
}
void AddressBar::lay()
{
    // from the right: as many places as fit, the last one always
    m_parts.clear();
    const QFontMetrics fm(font());
    const int arrow = 15, end = width() - 44, start = 25;
    QList<int> w;
    for (const Crumb &k : std::as_const(m_crumbs))
        w << fm.horizontalAdvance(k.text) + 9 + arrow;
    int total = arrow + start;
    m_first = m_crumbs.size();
    while (m_first > 0 && (total + w[m_first - 1] <= end || m_first == m_crumbs.size()))
        total += w[--m_first];
    int x = start;
    m_parts << Part{QRect(x, 2, arrow, height() - 4), m_first - 1, true};
    x += arrow;
    for (int i = m_first; i < m_crumbs.size(); i++) {
        const int t = qMin(w[i] - arrow, end - x - arrow);
        m_parts << Part{QRect(x, 2, t, height() - 4), i, false} << Part{QRect(x + t, 2, arrow, height() - 4), i, true};
        x += t + arrow;
    }
    m_edit->setGeometry(24, 3, width() - 24 - 46, height() - 6);
}
int AddressBar::partAt(const QPoint &p) const
{
    for (int i = 0; i < m_parts.size(); i++)
        if (m_parts[i].r.contains(p))
            return i;
    return p.x() >= width() - 22 ? 1000 : p.x() >= width() - 42 ? 1001 : -1; // refresh, history
}
void AddressBar::paintEvent(QPaintEvent *)
{
    takePalette(this);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(.5, .5, -.5, -.5);
    const bool open = m_edit->isVisible() || underMouse() || m_open >= 0;
    p.setPen(QColor(38, 66, 104, 175));
    p.setBrush(c(0xffffff, open ? 1 : .86));
    p.drawRect(r);
    if (m_progress >= 0) {
        QRectF g(1, 1, (width() - 2) * qMin(1.0, m_progress), height() - 2);
        QLinearGradient l(g.topLeft(), g.bottomLeft());
        l.setColorAt(0, QColor(0xe2f7dc)), l.setColorAt(.49, QColor(0xb8ebab)), l.setColorAt(.5, QColor(0x93dd84)), l.setColorAt(1, QColor(0xc6f0ba));
        p.fillRect(g, l);
    }
    m_icon.paint(&p, QRect(5, (height() - 16) / 2, 16, 16));
    const QColor text = c(0x000000);
    if (!m_edit->isVisible())
        for (int i = 0; i < m_parts.size(); i++) {
            const Part &q = m_parts[i];
            const bool on = m_hoverPart < 900 && (m_open >= 0 ? m_open / 2 == (i + 1) / 2 && m_open == i : m_hoverPart >= 0 && (i == m_hoverPart || (i > 0 && (m_hoverPart + 1) / 2 == (i + 1) / 2)));
            if (on)
                Look::paint(&p, QRectF(q.r).adjusted(i > 0 && q.arrow ? -1 : 0, 0, 0, 0), m_open == i ? Look::down() : Look::hot(), q.arrow ? Look::Corners{0, 1, 1, 0} : Look::Corners{1, 0, 0, 1}, m_open == i);
            if (q.arrow && i == 0 && m_first > 0) { // places that did not fit
                p.setPen(text);
                p.drawText(q.r, Qt::AlignCenter, QString(QChar(0xab)));
            } else if (q.arrow)
                Look::arrow(&p, q.r, m_open == i ? Qt::DownArrow : Qt::RightArrow, text, 6.5);
            else {
                p.setPen(text);
                p.drawText(q.r.adjusted(4, 0, -3, 0), Qt::AlignVCenter | Qt::AlignLeft, QFontMetrics(font()).elidedText(m_crumbs[q.crumb].text, Qt::ElideRight, q.r.width() - 6));
            }
        }
    const QRect re(width() - 22, 1, 21, height() - 2), hi(width() - 42, 2, 19, height() - 4);
    p.setPen(QColor(38, 66, 104, 90));
    p.drawLine(QPointF(width() - 22.5, 2), QPointF(width() - 22.5, height() - 2));
    if (m_hoverPart == 1000)
        Look::paint(&p, QRectF(re), Look::hot(), {1, 1, 1, 1});
    if (m_hoverPart == 1001)
        Look::paint(&p, QRectF(hi), Look::hot(), {1, 1, 1, 1});
    if (m_editable && !m_history.isEmpty())
        Look::arrow(&p, hi, Qt::DownArrow, text, 6.5);
    // refresh: two arrows
    p.translate(QRectF(re).center());
    p.setPen(Qt::NoPen);
    for (int i = 0; i < 2; i++, p.rotate(180)) {
        QPainterPath a;
        a.moveTo(-6, 1.2), a.lineTo(-2.6, -5), a.lineTo(-1.4, -2.6), a.quadTo(1.8, -3.6, 3.4, -.8), a.quadTo(.6, -1.4, -.4, -.6), a.lineTo(.8, 1.6);
        a.closeSubpath();
        p.setBrush(i ? QColor(0x2c86d6) : QColor(0x1a62b4));
        p.drawPath(a);
    }
}
void AddressBar::resizeEvent(QResizeEvent *) { lay(); }
void AddressBar::mouseMoveEvent(QMouseEvent *e)
{
    const int i = partAt(e->position().toPoint());
    if (i != m_hoverPart) {
        m_hoverPart = i;
        update();
    }
    setCursor(i < 0 && m_editable ? Qt::IBeamCursor : Qt::ArrowCursor);
}
void AddressBar::leaveEvent(QEvent *)
{
    m_hoverPart = -1;
    update();
}
void AddressBar::mousePressEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton)
        return;
    const int i = partAt(e->position().toPoint());
    if (i == 1000)
        return Q_EMIT refresh();
    if (i == 1001) {
        if (m_history.isEmpty())
            return;
        QMenu m(this);
        for (const QString &t : std::as_const(m_history))
            connect(m.addAction(QIcon(), QString(t).replace('&', "&&")), &QAction::triggered, this, [this, t] { Q_EMIT typed(t); });
        m.setMinimumWidth(width());
        m.exec(mapToGlobal(QPoint(0, height())));
        return;
    }
    if (i < 0)
        return edit();
    const Part q = m_parts[i];
    if (!q.arrow)
        return Q_EMIT go(m_crumbs[q.crumb].data);
    QMenu m(this);
    if (i == 0) {
        for (int k = m_first - 1; k >= 0; k--)
            connect(m.addAction(m_crumbs[k].text), &QAction::triggered, this, [this, k] { Q_EMIT go(m_crumbs[k].data); });
        if (m_first > 0)
            m.addSeparator();
        if (fillMenu)
            fillMenu(QVariant(), &m);
    } else if (fillMenu)
        fillMenu(m_crumbs[q.crumb].data, &m);
    if (m.isEmpty())
        return;
    m_open = i;
    update();
    m.exec(mapToGlobal(QPoint(q.r.left() - 8, height())));
    m_open = -1;
    update();
}
void AddressBar::edit()
{
    if (!m_editable)
        return;
    m_edit->setText(m_editText);
    m_edit->selectAll();
    m_edit->show();
    m_edit->setFocus();
}
bool AddressBar::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_edit && (e->type() == QEvent::FocusOut || (e->type() == QEvent::KeyPress && static_cast<QKeyEvent *>(e)->key() == Qt::Key_Escape))) {
        m_edit->hide();
        return e->type() == QEvent::KeyPress;
    }
    return QWidget::eventFilter(o, e);
}

SearchBox::SearchBox(const QString &hint, QWidget *parent) : QLineEdit(parent), m_hover(new Hover(this))
{
    setPlaceholderText(hint);
    setFrame(false);
    setTextMargins(6, 0, 24, 0);
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    setMouseTracking(true);
    QPalette q = palette();
    q.setColor(QPalette::Base, Qt::transparent);
    setPalette(q);
    auto slant = [this] {
        QFont f = font();
        f.setItalic(text().isEmpty());
        setFont(f);
        update();
    };
    connect(this, &QLineEdit::textChanged, this, slant);
    slant();
}
void SearchBox::paintEvent(QPaintEvent *e)
{
    takePalette(this);
    {
        QPainter p(this);
        const qreal a = hasFocus() ? 1 : .72 + .2 * m_hover->value();
        p.setPen(QColor(38, 66, 104, 175));
        p.setBrush(c(0xffffff, a));
        p.drawRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5));
        const QRectF q(width() - 22, (height() - 16) / 2., 16, 16);
        if (text().isEmpty())
            icon("edit-find").paint(&p, q.toRect());
        else
            paintSign(&p, q.adjusted(2, 2, -2, -2), Sign::Close, c(0x50617a));
    }
    QLineEdit::paintEvent(e);
}
void SearchBox::mouseMoveEvent(QMouseEvent *e)
{
    setCursor(e->position().x() > width() - 24 ? Qt::ArrowCursor : Qt::IBeamCursor);
    QLineEdit::mouseMoveEvent(e);
}
void SearchBox::mousePressEvent(QMouseEvent *e)
{
    if (e->position().x() > width() - 24 && !text().isEmpty())
        clear();
    QLineEdit::mousePressEvent(e);
}
void SearchBox::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Escape && !text().isEmpty())
        clear();
    else
        QLineEdit::keyPressEvent(e);
}

CommandBar::CommandBar(QWidget *parent) : QWidget(parent), m_layout(new QHBoxLayout(this))
{
    m_layout->setContentsMargins(8, 2, 8, 3);
    m_layout->setSpacing(4);
    setFixedHeight(33);
    m_more = new QToolButton(this);
    m_more->setText("»");
    m_more->setToolTip("Display additional commands");
    m_more->setAutoRaise(true);
    m_more->setFocusPolicy(Qt::NoFocus);
    m_more->hide();
    connect(m_more, &QToolButton::clicked, this, &CommandBar::showRest);
}
bool CommandBar::event(QEvent *e)
{
    if (e->type() == QEvent::LayoutRequest)
        fit();
    return QWidget::event(e);
}
void CommandBar::fit()
{
    // what stands after the free space (view, help) always stays
    int before = 0, after = 0;
    bool free = false;
    QList<QToolButton *> buttons;
    for (int i = 0; i < m_layout->count(); ++i) {
        auto *item = m_layout->itemAt(i);
        auto *w = item->widget();
        if (!w && item->spacerItem()->expandingDirections() & Qt::Horizontal) {
            free = true;
            continue;
        }
        auto *b = qobject_cast<QToolButton *>(w);
        const bool rest = m_rest.contains(b);
        if (w && w->isHidden() && !(rest && (!b->defaultAction() || b->defaultAction()->isVisible())))
            continue;
        (free ? after : before) += (w ? w->sizeHint().width() : item->sizeHint().width()) + m_layout->spacing();
        if (b && !free)
            buttons << b;
    }
    const auto m = m_layout->contentsMargins();
    int room = width() - m.left() - m.right() - after;
    QList<QToolButton *> rest;
    if (before > room)
        for (room -= m_more->sizeHint().width(); before > room && buttons.size() > 1;) {
            rest.prepend(buttons.takeLast());
            before -= rest[0]->sizeHint().width() + m_layout->spacing();
        }
    const auto was = std::exchange(m_rest, rest);
    for (auto *b : std::as_const(buttons))
        if (was.contains(b))
            b->show();
    for (auto *b : std::as_const(rest))
        b->hide();
    m_more->setVisible(!rest.isEmpty());
    if (rest.isEmpty())
        return;
    m_layout->activate();
    m_more->resize(m_more->sizeHint().width(), buttons.last()->height());
    m_more->move(buttons.last()->geometry().right() + 1 + m_layout->spacing(), buttons.last()->y());
}
void CommandBar::showRest()
{
    QMenu menu;
    for (auto *b : std::as_const(m_rest)) {
        if (b->defaultAction())
            menu.addAction(b->defaultAction());
        else if (b->menu()) {
            auto *a = new QAction(b->icon(), b->text(), &menu);
            a->setMenu(b->menu());
            menu.addAction(a);
        }
    }
    menu.exec(m_more->mapToGlobal(QPoint(0, m_more->height())));
}
QToolButton *CommandBar::add(QAction *action, bool text)
{
    auto b = new QToolButton(this);
    b->setDefaultAction(action);
    b->setAutoRaise(true);
    b->setFocusPolicy(Qt::NoFocus);
    b->setToolButtonStyle(!text ? Qt::ToolButtonIconOnly : action->icon().isNull() ? Qt::ToolButtonTextOnly : Qt::ToolButtonTextBesideIcon);
    b->setIconSize(QSize(16, 16));
    connect(action, &QAction::changed, b, [b, action] { b->setVisible(action->isVisible()); });
    m_layout->addWidget(b);
    return b;
}
QToolButton *CommandBar::addMenu(const QString &text, QMenu *menu, const QIcon &icon)
{
    auto b = new QToolButton(this);
    b->setText(text);
    b->setIcon(icon);
    b->setMenu(menu);
    b->setPopupMode(QToolButton::InstantPopup);
    b->setAutoRaise(true);
    b->setFocusPolicy(Qt::NoFocus);
    b->setIconSize(QSize(16, 16));
    b->setToolButtonStyle(icon.isNull() ? Qt::ToolButtonTextOnly : text.isEmpty() ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);
    m_layout->addWidget(b);
    return b;
}
void CommandBar::addHelp(const QString &topic)
{
    auto a = new QAction(icon("help-contents"), "Get help", this);
    connect(a, &QAction::triggered, this, [topic] { help(topic); });
    add(a, false);
}
void CommandBar::clear()
{
    m_rest.clear();
    while (QLayoutItem *i = m_layout->takeAt(0)) {
        if (i->widget()) {
            i->widget()->hide();
            i->widget()->deleteLater();
        }
        delete i;
    }
    for (QObject *o : children()) // the actions and menus of the old buttons
        if (qobject_cast<QAction *>(o) || qobject_cast<QMenu *>(o))
            o->deleteLater();
}
void CommandBar::paintEvent(QPaintEvent *)
{
    takePalette(this);
    QPainter p(this);
    QLinearGradient g(0, 0, 0, height());
    g.setColorAt(0, c(0xfafcfe)), g.setColorAt(.46, c(0xe9f1fa)), g.setColorAt(.48, c(0xdce8f5)), g.setColorAt(1, c(0xdfeaf6));
    p.fillRect(rect(), g);
    p.fillRect(0, height() - 2, width(), 1, c(0xe9f1f9));
    p.fillRect(0, height() - 1, width(), 1, c(0xa0b4cc));
}

Link::Link(const QString &text, QWidget *parent, std::function<void()> action) : QAbstractButton(parent)
{
    setText(text);
    setFocusPolicy(Qt::TabFocus);
    setCursor(Qt::PointingHandCursor);
    QSizePolicy s(QSizePolicy::Preferred, QSizePolicy::Preferred);
    s.setHeightForWidth(true);
    setSizePolicy(s);
    if (action)
        connect(this, &QAbstractButton::clicked, this, [action] { action(); });
}
QRect Link::textRect(int width) const
{
    const int left = icon().isNull() ? 0 : iconSize().width() + 6;
    return QFontMetrics(font()).boundingRect(QRect(left, 1, qMax(10, width - left), 2000), (wrap ? int(Qt::TextWordWrap) : 0) | (mnemonic ? int(Qt::TextShowMnemonic) : 0) | Qt::AlignLeft | Qt::AlignTop, text());
}
QSize Link::sizeHint() const { return {(icon().isNull() ? 0 : iconSize().width() + 6) + QFontMetrics(font()).size(mnemonic ? Qt::TextShowMnemonic : 0, text()).width() + 2, qMax(icon().isNull() ? 0 : iconSize().height(), QFontMetrics(font()).height()) + 2}; }
QSize Link::minimumSizeHint() const { return wrap ? QSize(40, sizeHint().height()) : sizeHint(); }
int Link::heightForWidth(int w) const { return qMax(textRect(w).height(), icon().isNull() ? 0 : iconSize().height()) + 3; }
bool Link::event(QEvent *e)
{
    if (e->type() == QEvent::Enter || e->type() == QEvent::Leave)
        update();
    return QAbstractButton::event(e);
}
void Link::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const QColor base = color.isValid() ? color : linkBlue();
    QFont f = font();
    f.setUnderline(underMouse() && isEnabled());
    p.setFont(f);
    p.setPen(!isEnabled() ? palette().color(QPalette::Disabled, QPalette::Text) : underMouse() ? (color.isValid() ? base.lighter(125) : QColor(0x3399ff)) : base);
    const QRect t = textRect(width());
    if (!icon().isNull())
        icon().paint(&p, QRect(QPoint(0, 1), iconSize()), Qt::AlignCenter, isEnabled() ? QIcon::Normal : QIcon::Disabled);
    const int dy = icon().isNull() || t.height() > iconSize().height() ? 0 : (iconSize().height() - t.height()) / 2;
    p.drawText(QRect(t.left(), t.top() + dy, width() - t.left(), height()), (wrap ? int(Qt::TextWordWrap) : 0) | (mnemonic ? int(Qt::TextShowMnemonic) : 0) | Qt::AlignLeft | Qt::AlignTop, text());
    if (hasFocus()) {
        QStyleOptionFocusRect o;
        o.initFrom(this);
        style()->drawPrimitive(QStyle::PE_FrameFocusRect, &o, &p, this);
    }
}

TaskPane::TaskPane(QWidget *parent) : QWidget(parent), m_layout(new QVBoxLayout(this))
{
    m_layout->setContentsMargins(16, 16, 10, 14);
    m_layout->setSpacing(6);
    setFixedWidth(196);
}
Link *TaskPane::add(const QString &text, std::function<void()> action, const QIcon &icon)
{
    auto l = new Link(text, this, action);
    l->setIcon(icon);
    l->setIconSize(QSize(16, 16));
    m_layout->addWidget(l);
    return l;
}
void TaskPane::addHeading(const QString &text) { m_layout->addWidget(label(text, 1, QColor(0x45576f))); }
void TaskPane::addGap(int px) { m_layout->addSpacing(px); }
void TaskPane::addStretch() { m_layout->addStretch(1); }
void TaskPane::addWidget(QWidget *w) { m_layout->addWidget(w); }
void TaskPane::clear()
{
    while (QLayoutItem *i = m_layout->takeAt(0)) {
        if (i->widget())
            i->widget()->deleteLater();
        delete i;
    }
}
void TaskPane::paintEvent(QPaintEvent *)
{
    takePalette(this);
    QPainter p(this);
    QLinearGradient g(0, 0, 0, height());
    g.setColorAt(0, c(0xe4eefa)), g.setColorAt(.35, c(0xf0f6fc)), g.setColorAt(.8, c(0xe2edf9)), g.setColorAt(1, c(0xcfdff1));
    p.fillRect(rect(), g);
    QLinearGradient s(width() - 10, 0, width(), 0);
    s.setColorAt(0, QColor(80, 120, 170, 0)), s.setColorAt(1, QColor(80, 120, 170, 34));
    p.fillRect(rect(), s);
    p.fillRect(width() - 1, 0, 1, height(), c(0xc3d5e9));
}

void paintPane(QPainter *p, const QRectF &r)
{
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    g.setColorAt(0, c(0xf4f9fe)), g.setColorAt(.48, c(0xe6f0fa)), g.setColorAt(.5, c(0xdbe8f6)), g.setColorAt(1, c(0xe1ecf8));
    p->fillRect(r, g);
    p->fillRect(QRectF(r.left(), r.top(), r.width(), 1), c(0xb0c4dc));
    p->fillRect(QRectF(r.left(), r.top() + 1, r.width(), 1), Look::light(.9));
}

DetailsPane::DetailsPane(QWidget *parent) : QWidget(parent) { setFixedHeight(72); }
void DetailsPane::setPicture(const QPixmap &p) { m_picture = p; update(); }
void DetailsPane::show(const QPixmap &picture, const QString &title, const QString &subtitle, const QList<QPair<QString, QString>> &fields)
{
    m_picture = picture, m_title = title, m_subtitle = subtitle, m_fields = fields;
    m_fields.removeIf([](const auto &f) { return f.second.isEmpty(); });
    update();
}
void DetailsPane::paintEvent(QPaintEvent *)
{
    takePalette(this);
    QPainter p(this);
    paintPane(&p, rect());
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    const QSizeF s = m_picture.isNull() ? QSizeF() : m_picture.deviceIndependentSize().scaled(QSizeF(84, 56).boundedTo(m_picture.deviceIndependentSize()), Qt::KeepAspectRatio);
    if (!m_picture.isNull())
        p.drawPixmap(QRectF(12 + (56 - qMin(56., s.width())) / 2, (height() - s.height()) / 2 + 1, s.width(), s.height()), m_picture, m_picture.rect());
    int x = 12 + qMax(56, int(s.width())) + 14;
    const QFont tf = big(1.12);
    const QFontMetrics fm(font()), tm(tf);
    const int line = fm.height() + 3, top = 9;
    int w = qMax(tm.horizontalAdvance(m_title), fm.horizontalAdvance(m_subtitle)) + 3;
    w = qMin(w, qMax(140, m_fields.isEmpty() ? width() - x - 10 : (width() - x) / 2));
    p.setFont(tf);
    p.setPen(c(0x1e395b));
    p.drawText(QRect(x, top - 2, w, tm.height()), Qt::AlignVCenter, tm.elidedText(m_title, Qt::ElideRight, w));
    p.setFont(font());
    p.setPen(c(0x45576f));
    p.drawText(QRect(x, top + tm.height(), w, line), Qt::AlignVCenter, fm.elidedText(m_subtitle, Qt::ElideRight, w));
    x += w + 28;
    const int rows = qMax(1, (height() - 12) / line);
    for (int i = 0; i < m_fields.size() && x < width() - 60; i += rows) {
        int k = 0, v = 0;
        for (int j = i; j < qMin(i + rows, int(m_fields.size())); j++)
            k = qMax(k, fm.horizontalAdvance(m_fields[j].first + ":")), v = qMax(v, fm.horizontalAdvance(m_fields[j].second));
        v = qMin(v, width() - x - k - 14);
        for (int j = i; j < qMin(i + rows, int(m_fields.size())); j++) {
            const int y = top - 2 + (j - i) * line;
            p.setPen(c(0x5a6b84));
            p.drawText(QRect(x, y, k, line), Qt::AlignRight | Qt::AlignVCenter, m_fields[j].first + ":");
            p.setPen(c(0x1e395b));
            p.drawText(QRect(x + k + 6, y, v + 2, line), Qt::AlignVCenter, fm.elidedText(m_fields[j].second, Qt::ElideRight, v + 2));
        }
        x += k + v + 34;
    }
}

SeekBar::SeekBar(QWidget *parent) : QWidget(parent), m_hover(new Hover(this))
{
    setFixedHeight(12);
    setCursor(Qt::PointingHandCursor);
}
void SeekBar::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal h = m_hover->value(), t = 3 + 2 * h, y = height() / 2. - t / 2;
    const QRectF r(1, y, width() - 2, t);
    p.setPen(QPen(dark ? QColor(255, 255, 255, 60) : QColor(0x9db6d2), 1));
    p.setBrush(dark ? QColor(255, 255, 255, 40) : QColor(0xc9daec));
    p.drawRoundedRect(r, t / 2, t / 2);
    if (m_max <= 0)
        return;
    const qreal x = r.width() * qBound(0.0, double(m_value) / m_max, 1.0);
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    g.setColorAt(0, QColor(0x8ad4ff)), g.setColorAt(1, QColor(0x1c7bd8));
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    p.drawRoundedRect(QRectF(r.left(), r.top(), qMax(t, x), t), t / 2, t / 2);
    if (h > 0) {
        QRadialGradient k(QPointF(r.left() + x, height() / 2.), 6);
        k.setColorAt(0, QColor(255, 255, 255, int(255 * h))), k.setColorAt(.55, QColor(120, 200, 255, int(255 * h))), k.setColorAt(1, QColor(20, 90, 190, int(200 * h)));
        p.setBrush(k);
        p.drawEllipse(QPointF(qBound(6.0, r.left() + x, width() - 6.0), height() / 2.), 5.5, 5.5);
    }
}
void SeekBar::mousePressEvent(QMouseEvent *e)
{
    m_drag = m_max > 0;
    mouseMoveEvent(e);
}
void SeekBar::mouseMoveEvent(QMouseEvent *e)
{
    if (!m_drag)
        return;
    m_value = qint64(qBound(0.0, e->position().x() / width(), 1.0) * m_max);
    update();
}
void SeekBar::mouseReleaseEvent(QMouseEvent *)
{
    if (m_drag)
        Q_EMIT moved(m_value);
    m_drag = false;
}

Heading::Heading(const QString &text, QWidget *parent) : QWidget(parent), m_text(text) { setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed); }
QSize Heading::sizeHint() const { return {QFontMetrics(font()).horizontalAdvance(m_text) + 40, QFontMetrics(font()).height() + 6}; }
void Heading::paintEvent(QPaintEvent *)
{
    takePalette(this);
    QPainter p(this);
    p.setPen(blue());
    p.drawText(rect(), Qt::AlignVCenter, m_text);
    p.fillRect(QFontMetrics(font()).horizontalAdvance(m_text) + 10, height() / 2, width(), 1, c(0xd5dfe5));
}

namespace
{
/// A text in a color of its own, which gets lighter in dark themes
class TintedLabel : public QLabel
{
public:
    TintedLabel(const QString &text, const QColor &color) : QLabel(text), m_color(color), m_kind(color == blue() ? Title : color == linkBlue() ? LinkText : Other) { tint(); }

protected:
    void changeEvent(QEvent *e) override
    {
        QLabel::changeEvent(e);
        if (e->type() == QEvent::PaletteChange)
            tint();
    }

private:
    enum Kind { Title, LinkText, Other };
    void tint()
    {
        QColor want = m_kind == Title ? blue() : m_kind == LinkText ? linkBlue() : m_color;
        if (m_kind == Other && isDark(nullptr) && want.lightness() < 150)
            want.setHsl(want.hslHue(), want.hslSaturation() * 7 / 10, 178);
        if (palette().color(QPalette::WindowText) == want)
            return;
        QPalette p = palette();
        p.setColor(QPalette::WindowText, want);
        p.setColor(QPalette::Text, want); // on white
        setPalette(p);
    }
    QColor m_color;
    Kind m_kind;
};
}

QLabel *label(const QString &text, qreal factor, const QColor &color, bool wrap)
{
    auto l = color.isValid() ? new TintedLabel(text, color) : new QLabel(text);
    l->setWordWrap(wrap);
    l->setOpenExternalLinks(true);
    if (factor != 1)
        l->setFont(big(factor));
    return l;
}

void help(const QString &topic) { run("lin09-help", {topic}); }

void drawOnPaper(const QTextDocument *doc, QPainter *p, const QRectF &part)
{
    // QTextDocument::drawContents() would take the text's color from the theme.
    QAbstractTextDocumentLayout::PaintContext context;
    context.palette.setColor(QPalette::Text, Qt::black);
    context.clip = part;
    p->save();
    p->setClipRect(part);
    doc->documentLayout()->draw(p, context);
    p->restore();
}
}
