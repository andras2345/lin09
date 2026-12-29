// SPDX-License-Identifier: GPL-2.0-or-later
// Colours and small drawings that the parts of the style share
#pragma once
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QStyleOption>
#include <cmath>

namespace Look
{
inline bool dark = false; // with a dark colour scheme everything gets turned round
inline void take(const QStyleOption *o) { dark = o && o->palette.color(QPalette::Window).lightness() < 110; }
inline QColor c(QRgb rgb, qreal alpha = 1)
{
    QColor q = QColor::fromRgb(rgb);
    if (dark) {
        float h, s, l;
        q.getHslF(&h, &s, &l);
        q.setHslF(qMax(0.f, h), s * .7f, .12f + (1 - l) * .66f);
    }
    q.setAlphaF(alpha);
    return q;
}
inline QColor light(qreal alpha) { return dark ? QColor::fromRgbF(1, 1, 1, alpha * .12) : QColor::fromRgbF(1, 1, 1, alpha); }
inline QColor mix(const QColor &a, const QColor &b, qreal t)
{
    if (t <= 0)
        return a;
    if (t >= 1)
        return b;
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t, a.blueF() + (b.blueF() - a.blueF()) * t, a.alphaF() + (b.alphaF() - a.alphaF()) * t);
}

struct Plate { // a line around, two bands of colour: the two halves of the glossy surface
    QColor border, a, b, c, d;
};
inline Plate plate(QRgb border, QRgb a, QRgb b, QRgb c1, QRgb d) { return {c(border), c(a), c(b), c(c1), c(d)}; }
inline Plate mix(const Plate &x, const Plate &y, qreal t) { return {mix(x.border, y.border, t), mix(x.a, y.a, t), mix(x.b, y.b, t), mix(x.c, y.c, t), mix(x.d, y.d, t)}; }

inline Plate normal() { return plate(0x707070, 0xf3f3f3, 0xebebeb, 0xdddddd, 0xcdcdcd); }
inline Plate hot() { return plate(0x3c7fb1, 0xeaf6fd, 0xd9f0fc, 0xbee6fd, 0xa7d9f5); }
inline Plate down() { return plate(0x2c628b, 0xe5f4fc, 0xc4e5f6, 0x98d1ef, 0x68b3db); }
inline Plate off() { return plate(0xadb2b5, 0xf4f4f4, 0xf4f4f4, 0xf4f4f4, 0xf4f4f4); }
inline Plate toolHot() { return plate(0xa3b8d2, 0xfafcff, 0xecf3fb, 0xd8e6f6, 0xc8daf0); }
inline Plate toolDown() { return plate(0x7f9bbf, 0xd9e5f4, 0xcadaee, 0xb9cde8, 0xcadcf2); }

/// Corners: top left, top right, bottom right, bottom left
inline QPainterPath rounded(const QRectF &r, qreal tl, qreal tr, qreal br, qreal bl)
{
    QPainterPath q;
    q.moveTo(r.left() + tl, r.top());
    q.lineTo(r.right() - tr, r.top());
    if (tr > 0)
        q.arcTo(QRectF(r.right() - 2 * tr, r.top(), 2 * tr, 2 * tr), 90, -90);
    q.lineTo(r.right(), r.bottom() - br);
    if (br > 0)
        q.arcTo(QRectF(r.right() - 2 * br, r.bottom() - 2 * br, 2 * br, 2 * br), 0, -90);
    q.lineTo(r.left() + bl, r.bottom());
    if (bl > 0)
        q.arcTo(QRectF(r.left(), r.bottom() - 2 * bl, 2 * bl, 2 * bl), 270, -90);
    q.lineTo(r.left(), r.top() + tl);
    if (tl > 0)
        q.arcTo(QRectF(r.left(), r.top(), 2 * tl, 2 * tl), 180, -90);
    q.closeSubpath();
    return q;
}

struct Corners {
    qreal tl = 3, tr = 3, br = 3, bl = 3;
};
inline void paint(QPainter *p, const QRectF &r, const Plate &l, const Corners &k = {}, qreal pressed = 0, const QColor &inner = {}, bool sideways = false)
{
    if (r.width() < 3 || r.height() < 3)
        return;
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    const QRectF o = r.adjusted(.5, .5, -.5, -.5);
    QLinearGradient g(r.topLeft(), sideways ? r.topRight() : r.bottomLeft());
    g.setColorAt(0, l.a);
    g.setColorAt(.4999, l.b);
    g.setColorAt(.5, l.c);
    g.setColorAt(1, l.d);
    p->setBrush(g);
    p->setPen(l.border);
    p->drawPath(rounded(o, k.tl, k.tr, k.br, k.bl));
    const auto less = [](qreal v) { return qMax(0.0, v - 1); };
    const QRectF i = o.adjusted(1, 1, -1, -1);
    p->setBrush(Qt::NoBrush);
    if (pressed < 1) { // light along the inner edge
        QLinearGradient h(i.topLeft(), i.bottomLeft());
        const QColor base = inner.isValid() ? inner : light(1);
        QColor t = base, b = base;
        t.setAlphaF(base.alphaF() * .92 * (1 - pressed));
        b.setAlphaF(base.alphaF() * .5 * (1 - pressed));
        h.setColorAt(0, t);
        h.setColorAt(1, b);
        p->setPen(QPen(QBrush(h), 1));
        p->drawPath(rounded(i, less(k.tl), less(k.tr), less(k.br), less(k.bl)));
    }
    if (pressed > 0) { // pushed in: shade at the top and left
        QPainterPath shade;
        shade.moveTo(i.left(), i.bottom());
        shade.lineTo(i.left(), i.top() + less(k.tl));
        shade.quadTo(i.topLeft(), QPointF(i.left() + less(k.tl), i.top()));
        shade.lineTo(i.right(), i.top());
        p->setPen(QColor::fromRgbF(0, .1, .2, .30 * pressed));
        p->drawPath(shade);
        p->setPen(QColor::fromRgbF(0, .1, .2, .12 * pressed));
        p->drawLine(i.topLeft() + QPointF(1, 1), i.topRight() + QPointF(-1, 1));
    }
    p->restore();
}

/// The three-coloured line around text fields
inline void editFrame(QPainter *p, const QRectF &r, qreal hover, qreal focus, bool enabled, const QBrush &fill = Qt::NoBrush)
{
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    const auto pick = [&](QRgb n, QRgb h, QRgb f) { return enabled ? mix(mix(c(n), c(h), hover), c(f), focus) : c(0xc3c7cb); };
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    const qreal px = 1.2 / qMax(3.0, r.height());
    g.setColorAt(0, pick(0xabadb3, 0x5794bf, 0x3d7bad));
    g.setColorAt(qMin(.4, px * 1.5), pick(0xd6d9e1, 0xb7d5ea, 0xa4c9e3));
    g.setColorAt(1 - px, pick(0xd6d9e1, 0xb7d5ea, 0xa4c9e3));
    g.setColorAt(1, pick(0xcfd8e2, 0xc7e2f1, 0xb7d9ed));
    p->setBrush(fill);
    p->setPen(QPen(QBrush(g), 1));
    p->drawRoundedRect(r.adjusted(.5, .5, -.5, -.5), 1, 1);
    p->restore();
}

inline void arrow(QPainter *p, const QRectF &r, Qt::ArrowType type, const QColor &color, qreal size = 7)
{
    const qreal a = size / 2, b = size * .29;
    QPolygonF t;
    switch (type) {
    case Qt::UpArrow: t << QPointF(-a, b) << QPointF(0, -b) << QPointF(a, b); break;
    case Qt::LeftArrow: t << QPointF(b, -a) << QPointF(-b, 0) << QPointF(b, a); break;
    case Qt::RightArrow: t << QPointF(-b, -a) << QPointF(b, 0) << QPointF(-b, a); break;
    default: t << QPointF(-a, -b) << QPointF(0, b) << QPointF(a, -b); break;
    }
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    p->translate(r.center());
    p->setPen(Qt::NoPen);
    p->setBrush(color);
    p->drawPolygon(t);
    p->restore();
}

/// Selected and hovered entries of lists
inline void row(QPainter *p, const QRectF &r, bool selected, bool hover, bool active, const Corners &k = {2.5, 2.5, 2.5, 2.5}, bool openLeft = false, bool openRight = false)
{
    QColor border, a, b;
    if (selected && active) {
        border = c(hover ? 0x6d96c8 : 0x7da2ce), a = c(hover ? 0xd3e6fc : 0xdcebfc), b = c(hover ? 0xb2d2fb : 0xc1dbfc);
    } else if (selected) {
        border = c(hover ? 0xb8d6fb : 0xd0d0d0), a = c(0xf8f8f8), b = c(hover ? 0xdfe9f5 : 0xe5e5e5);
    } else {
        border = c(0xb8d6fb), a = c(0xfafbfd), b = c(0xebf3fd);
    }
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    p->setClipRect(r, Qt::IntersectClip);
    const QRectF o = r.adjusted(openLeft ? -4 : .5, .5, openRight ? 4 : -.5, -.5);
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    g.setColorAt(0, a);
    g.setColorAt(1, b);
    p->setBrush(g);
    p->setPen(border);
    p->drawPath(rounded(o, k.tl, k.tr, k.br, k.bl));
    p->setBrush(Qt::NoBrush);
    p->setPen(light(selected && active ? .45 : .7));
    p->drawPath(rounded(o.adjusted(1, 1, -1, -1), qMax(0.0, k.tl - 1), qMax(0.0, k.tr - 1), qMax(0.0, k.br - 1), qMax(0.0, k.bl - 1)));
    p->restore();
}

inline void check(QPainter *p, const QRectF &r, const QColor &color, qreal grow = 1)
{
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    p->translate(r.center());
    const qreal s = qMin(r.width(), r.height()) / 13 * grow;
    p->scale(s, s);
    QPainterPath t;
    t.moveTo(-3.6, -.4);
    t.lineTo(-1.2, 2.6);
    t.lineTo(3.8, -4.2);
    p->setPen(QPen(color, 2, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin));
    p->setBrush(Qt::NoBrush);
    p->drawPath(t);
    p->restore();
}
}
