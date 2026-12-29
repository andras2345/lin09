// SPDX-License-Identifier: GPL-2.0-or-later
#include "clock.h"
#include "look.h"
#include <QKeyEvent>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QStyleOptionFocusRect>

namespace Setup
{
constexpr int Header = 24, Row = 20;

// Clock

Clock::Clock(QWidget *parent)
    : QWidget(parent)
{
    setFixedSize(sizeHint());
}

void Clock::setTime(const QTime &time)
{
    if (time.second() == m_time.second() && time.minute() == m_time.minute() && time.hour() == m_time.hour())
        return;
    m_time = time;
    setAccessibleName(QLocale().toString(time, QLocale::ShortFormat));
    update();
}

void Clock::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(rect().center() + QPointF(.5, .5));
    p.scale(width() / 152., height() / 152.);
    // the ring
    QLinearGradient ring(-60, -74, 60, 74);
    ring.setStops({{0, QColor(0xf4f6f8)}, {.4, QColor(0xb7bdc4)}, {.6, QColor(0x8e969f)}, {1, QColor(0xdfe3e7)}});
    p.setPen(QPen(QColor(0x7a828b), 1));
    p.setBrush(ring);
    p.drawEllipse(QPointF(), 74, 74);
    // the face, with the light from the upper left
    QLinearGradient face(-50, -60, 50, 60);
    face.setStops({{0, Qt::white}, {.45, QColor(0xe3e9ed)}, {.5, QColor(0xcfd8de)}, {1, QColor(0xf2f5f7)}});
    p.setPen(QPen(QColor(0x8a939c), 1));
    p.setBrush(face);
    p.drawEllipse(QPointF(), 68, 68);
    for (int i = 0; i < 60; i++) {
        const bool hour = i % 5 == 0;
        p.setPen(QPen(QColor(0x4b5964), hour ? 1.8 : .8));
        p.drawLine(QPointF(0, hour ? -56 : -61), QPointF(0, -64));
        p.rotate(6);
    }
    if (!m_time.isValid())
        return;
    const auto hand = [&p](qreal angle, qreal length, qreal tail, qreal width, const QColor &color) {
        p.save();
        p.rotate(angle);
        p.setPen(QPen(color, width, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(0, tail), QPointF(0, -length));
        p.restore();
    };
    hand((m_time.hour() % 12 + m_time.minute() / 60.) * 30, 37, 5, 3.2, QColor(0x2c3e4c));
    hand((m_time.minute() + m_time.second() / 60.) * 6, 56, 6, 2.2, QColor(0x2c3e4c));
    hand(m_time.second() * 6, 59, 14, .9, QColor(0x4b6272));
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0x2c3e4c));
    p.drawEllipse(QPointF(), 3.4, 3.4);
}

// Calendar

Calendar::Calendar(QWidget *parent)
    : QWidget(parent)
{
    setFixedSize(sizeHint());
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setDate(QDate::currentDate());
}

void Calendar::setDate(const QDate &date)
{
    if (date == m_date || !date.isValid())
        return;
    m_date = date;
    m_month = QDate(date.year(), date.month(), 1);
    setAccessibleName(QLocale().toString(date, QLocale::LongFormat));
    update();
}

QDate Calendar::first() const
{
    const int before = (m_month.dayOfWeek() - QLocale().firstDayOfWeek() + 7) % 7;
    return m_month.addDays(-(before ? before : 7));
}

QRectF Calendar::cell(int i) const
{
    const qreal w = (width() - 8) / 7.;
    return {4 + i % 7 * w, Header + Row + i / 7 * qreal(Row), w, Row};
}

QRect Calendar::arrow(bool next) const
{
    return {next ? width() - 24 : 2, 1, 22, 22};
}

void Calendar::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), palette().color(QPalette::Base));
    p.setPen(Look::c(0xdfe3e8));
    p.setBrush(Qt::NoBrush);
    p.drawRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5));

    const QColor text = palette().color(QPalette::Text), grey = palette().color(QPalette::Disabled, QPalette::Text);
    p.setPen(text);
    p.drawText(QRect(0, 0, width(), Header), Qt::AlignCenter, QLocale().toString(m_month, "MMMM yyyy"));
    for (bool next : {false, true}) {
        const QPointF c = QRectF(arrow(next)).center();
        const qreal d = next ? 1 : -1;
        QPainterPath tri(c + QPointF(-2.5 * d, -4.5));
        tri.lineTo(c + QPointF(2.5 * d, 0));
        tri.lineTo(c + QPointF(-2.5 * d, 4.5));
        tri.closeSubpath();
        p.setPen(Qt::NoPen);
        p.setBrush(arrow(next).contains(m_mouse.toPoint()) ? Look::c(0x2f8fdc) : text);
        p.drawPath(tri);
    }

    const QLocale l;
    const QDate from = first();
    for (int i = 0; i < 7; i++) {
        p.setPen(text);
        p.drawText(cell(i).translated(0, -Row), Qt::AlignCenter, l.dayName(from.addDays(i).dayOfWeek(), QLocale::ShortFormat).left(3));
    }
    for (int i = 0; i < 42; i++) {
        const QDate day = from.addDays(i);
        const QRectF r = cell(i);
        const bool chosen = day == m_date, hot = r.contains(m_mouse);
        if (chosen || hot) {
            QLinearGradient g(r.topLeft(), r.bottomLeft());
            g.setStops({{0, Look::c(0xf6fbff)}, {1, chosen ? Look::c(0xcfe6fa) : Look::c(0xe4f2fd)}});
            p.setPen(QPen(chosen ? Look::c(0x2f8fdc) : Look::c(0xa8d3f2), 1));
            p.setBrush(g);
            p.drawRoundedRect(r.adjusted(1.5, 1.5, -1.5, -1.5), 2, 2);
        }
        p.setPen(chosen || hot ? Look::c(0x0a50a0) : day.month() == m_month.month() ? text : grey);
        p.drawText(r, Qt::AlignCenter, l.toString(day.day()));
    }
    if (hasFocus()) {
        QStyleOptionFocusRect o;
        o.initFrom(this);
        o.rect = rect().adjusted(2, 2, -2, -2);
        style()->drawPrimitive(QStyle::PE_FrameFocusRect, &o, &p, this);
    }
}

void Calendar::turn(int months)
{
    m_month = m_month.addMonths(months);
    update();
}

void Calendar::pick(const QDate &date)
{
    setDate(date);
    Q_EMIT picked(date);
}

void Calendar::mousePressEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton)
        return;
    for (bool next : {false, true}) {
        if (arrow(next).contains(e->position().toPoint()))
            return turn(next ? 1 : -1);
    }
    for (int i = 0; i < 42; i++) {
        if (cell(i).contains(e->position()))
            return pick(first().addDays(i));
    }
}

void Calendar::mouseMoveEvent(QMouseEvent *e)
{
    m_mouse = e->position();
    update();
}

void Calendar::leaveEvent(QEvent *)
{
    m_mouse = {-1, -1};
    update();
}

void Calendar::wheelEvent(QWheelEvent *e)
{
    if (e->angleDelta().y())
        turn(e->angleDelta().y() > 0 ? -1 : 1);
}

void Calendar::keyPressEvent(QKeyEvent *e)
{
    switch (e->key()) {
    case Qt::Key_Left: return pick(m_date.addDays(-1));
    case Qt::Key_Right: return pick(m_date.addDays(1));
    case Qt::Key_Up: return pick(m_date.addDays(-7));
    case Qt::Key_Down: return pick(m_date.addDays(7));
    case Qt::Key_PageUp: return pick(m_date.addMonths(-1));
    case Qt::Key_PageDown: return pick(m_date.addMonths(1));
    }
    QWidget::keyPressEvent(e);
}
}
