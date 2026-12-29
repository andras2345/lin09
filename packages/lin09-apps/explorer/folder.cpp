// SPDX-License-Identifier: GPL-2.0-or-later
#include "folder.h"
#include <QPainter>
#include <QPainterPath>
#include <QTransform>

static QPolygonF quad(QPointF tl, QPointF tr, QPointF br, QPointF bl) { return QPolygonF({tl, tr, br, bl}); }

static void page(QPainter &p, const Page &g, const QPolygonF &q, qreal scale)
{
    // drawn flat first, then turned into the shape of the page
    const QSizeF flat(QLineF(q[0], q[1]).length() * 1.05, QLineF(q[0], q[3]).length());
    QTransform t;
    if (!QTransform::quadToQuad(quad({0, 0}, {flat.width(), 0}, {flat.width(), flat.height()}, {0, flat.height()}), q, t))
        return;
    p.save();
    p.setTransform(t, true);
    const QRectF r(QPointF(), flat);
    const QPen edge(QColor(0x8f9aa8), .9 / scale);
    if (g.kind == Page::Folder) {
        QLinearGradient f(r.topLeft(), r.bottomRight());
        f.setColorAt(0, QColor(0xfff3b8)), f.setColorAt(1, QColor(0xe9c457));
        p.setPen(QPen(QColor(0xa87f24), .9 / scale));
        p.setBrush(f);
        p.drawRect(r);
        p.setPen(QPen(QColor(255, 255, 255, 150), 1 / scale));
        p.drawLine(QPointF(.6, 1), QPointF(flat.width() - .6, 1));
    } else if (g.kind == Page::Picture) {
        const QSizeF s = g.pic.size();
        // fills the page; what is too much gets cut off
        QSizeF part = flat.scaled(s, Qt::KeepAspectRatio);
        const QRectF from(QPointF((s.width() - part.width()) / 2, (s.height() - part.height()) / 2), part);
        p.setPen(edge);
        p.setBrush(Qt::white);
        p.drawRect(r);
        p.drawPixmap(r.adjusted(.7, .7, -.7, -.7), g.pic, from);
    } else {
        p.setPen(edge);
        p.setBrush(QColor(0xfcfdff));
        p.drawRect(r);
        const qreal s = flat.width() * .74;
        if (!g.pic.isNull())
            p.drawPixmap(QRectF((flat.width() - s) / 2 + .8, (flat.height() - s) / 2, s, s), g.pic, g.pic.rect());
    }
    // a little shade where the page goes into the folder
    QLinearGradient d(0, 0, flat.width() * .35, 0);
    d.setColorAt(0, QColor(60, 40, 0, 90)), d.setColorAt(1, QColor(60, 40, 0, 0));
    p.fillRect(r, d);
    p.restore();
}

QPixmap paintFolder(const QList<Page> &pages, int px, qreal dpr)
{
    QPixmap m(QSize(px, px) * dpr);
    m.setDevicePixelRatio(dpr);
    m.fill(Qt::transparent);
    QPainter p(&m);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    const qreal k = px / 48.0;
    p.scale(k, k);
    const qreal w = 1 / k;
    // the shadow on the ground, to the right
    for (int n = 0; n < 6; ++n) {
        QPainterPath s;
        s.moveTo(15, 46.5 - n * .15);
        s.quadTo(QPointF(33, 47.5 - n * .4), QPointF(46.5 - n * 1.1, 36 + n * .5));
        s.lineTo(36, 34);
        s.lineTo(14, 38);
        p.fillPath(s, QColor(0, 0, 0, 9));
    }
    const QColor line(0xa87f24);
    QPainterPath back;
    back.moveTo(8.5, 3.2);
    back.lineTo(31.6, 6.6);
    back.quadTo(33.4, 7, 33.4, 8.8);
    back.lineTo(33.4, 38);
    back.lineTo(8.5, 34.5);
    back.closeSubpath();
    QLinearGradient b(8, 4, 34, 36);
    b.setColorAt(0, QColor(0xd9b24a)), b.setColorAt(.3, QColor(0xf0d784)), b.setColorAt(1, QColor(0xd2a53e));
    p.setPen(QPen(line, w));
    p.setBrush(b);
    p.drawPath(back);

    if (pages.size() > 1) {
        page(p, pages[1], quad({15, 12.5}, {38.5, 16.8}, {38.5, 42.2}, {15, 37.2}), k);
        page(p, pages[0], quad({15.5, 14.2}, {28.4, 20.6}, {28.4, 44.6}, {15.5, 37.5}), k);
    } else if (pages.size() == 1)
        page(p, pages[0], quad({15, 9.6}, {37, 14.6}, {37, 43.4}, {15, 38}), k);

    QPainterPath front;
    front.moveTo(8.5, 3.2);
    front.lineTo(16.2, 9.3);
    front.quadTo(17, 10, 17, 11.4);
    front.lineTo(17, 30);
    front.lineTo(16, 31.2);
    front.lineTo(16, 45.6);
    front.lineTo(8.5, 35);
    front.closeSubpath();
    QLinearGradient f(8.5, 4, 17, 44);
    f.setColorAt(0, QColor(0xfff9d2)), f.setColorAt(.5, QColor(0xfaea9c)), f.setColorAt(1, QColor(0xedc954));
    p.setBrush(f);
    p.drawPath(front);
    p.setPen(QPen(QColor(255, 255, 255, 170), w));
    p.drawLine(QPointF(8.5 + w, 5.5), QPointF(8.5 + w, 34));
    p.setPen(QPen(QColor(255, 255, 255, 120), w));
    p.drawLine(QPointF(17 - w, 11.6), QPointF(17 - w, 29.6));
    return m;
}
