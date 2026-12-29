// SPDX-License-Identifier: GPL-2.0-or-later
#include "cards.h"
#include <QPainter>
#include <QRandomGenerator>
#include <QSvgRenderer>
#include <cmath>

namespace Games
{
const QStringList CardArt::decks{"Classic", "Large print", "Four colors", "Night"};
const QStringList CardArt::backs{"Blue", "Red", "Green", "Orange", "Black"};
const QStringList CardArt::tables{"Green felt", "Blue felt", "Red felt", "Wood", "Night sky"};

static QPainterPath leaf()
{
    QPainterPath p(QPointF(0, -6));
    p.cubicTo(-6, -26, 6, -44, 30, -42);
    p.cubicTo(34, -22, 22, -6, 0, -6);
    return p;
}
static QPainterPath leaves()
{
    QPainterPath all;
    for (int i = 0; i < 3; ++i)
        all.addPath(QTransform().rotate(i * 120).map(leaf()));
    return all;
}

// In a square of 100
static QPainterPath pip(int suit)
{
    QPainterPath p;
    switch (suit) {
    case Spades:
        p.moveTo(50, 4);
        p.cubicTo(44, 24, 8, 40, 8, 63), p.cubicTo(8, 79, 22, 85, 32, 83), p.cubicTo(39, 82, 44, 78, 47, 72);
        p.cubicTo(46, 83, 42, 91, 33, 96), p.lineTo(67, 96), p.cubicTo(58, 91, 54, 83, 53, 72);
        p.cubicTo(56, 78, 61, 82, 68, 83), p.cubicTo(78, 85, 92, 79, 92, 63), p.cubicTo(92, 40, 56, 24, 50, 4);
        break;
    case Hearts:
        p.moveTo(50, 95);
        p.cubicTo(44, 75, 6, 57, 6, 30), p.cubicTo(6, 14, 18, 6, 29, 6), p.cubicTo(40, 6, 47, 14, 50, 23);
        p.cubicTo(53, 14, 60, 6, 71, 6), p.cubicTo(82, 6, 94, 14, 94, 30), p.cubicTo(94, 57, 56, 75, 50, 95);
        break;
    case Clubs: {
        p.setFillRule(Qt::WindingFill);
        p.addEllipse(QPointF(50, 26), 21.5, 21.5);
        p.addEllipse(QPointF(27, 58), 21.5, 21.5);
        p.addEllipse(QPointF(73, 58), 21.5, 21.5);
        QPainterPath stem(QPointF(44, 40));
        stem.cubicTo(47, 72, 45, 88, 33, 96), stem.lineTo(67, 96), stem.cubicTo(55, 88, 53, 72, 56, 40), stem.closeSubpath();
        return p.united(stem);
    }
    default:
        p.moveTo(50, 2);
        p.cubicTo(58, 21, 73, 39, 88, 50), p.cubicTo(73, 61, 58, 79, 50, 98), p.cubicTo(42, 79, 27, 61, 12, 50), p.cubicTo(27, 39, 42, 21, 50, 2);
    }
    return p;
}

static QColor ink(int suit, bool four, bool dark)
{
    if (four && suit == Clubs)
        return dark ? 0x6fd48a : 0x1c7a3e;
    if (four && suit == Diamonds)
        return dark ? 0x7db8ff : 0x1f5fc4;
    return suit & 1 ? QColor(dark ? 0xff6a5e : 0xc4161c) : QColor(dark ? 0xe6ecf5 : 0x16191f);
}

void CardArt::paintPip(QPainter *p, int suit, const QRectF &r, bool four, bool dark)
{
    static const QPainterPath paths[] = {pip(0), pip(1), pip(2), pip(3)};
    const auto c = ink(suit, four, dark);
    p->save();
    p->translate(r.topLeft());
    p->scale(r.width() / 100, r.height() / 100);
    QLinearGradient g(0, 0, 0, 100);
    g.setColorAt(0, c.lighter(suit & 1 || four ? 128 : 260)), g.setColorAt(.55, c), g.setColorAt(1, c.darker(125));
    p->setPen(Qt::NoPen);
    p->setBrush(g);
    p->drawPath(paths[suit]);
    p->restore();
}

void CardArt::setSize(const QSizeF &card, qreal scale)
{
    if (card == m_size && qFuzzyCompare(scale, m_scale))
        return;
    m_size = card, m_scale = scale;
    m_faces.clear(), m_back = {}, m_shadow = {};
}

QPixmap CardArt::make(const std::function<void(QPainter *)> &paint) const
{
    QPixmap x((m_size * m_scale).toSize());
    x.fill(Qt::transparent);
    QPainter p(&x);
    p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
    p.scale(x.width() / 100., x.height() / 140.);
    paint(&p);
    p.end();
    x.setDevicePixelRatio(m_scale);
    return x;
}

const QPixmap &CardArt::face(int suit, int rank)
{
    auto &x = m_faces[suit * 13 + rank];
    if (x.isNull())
        x = make([&](QPainter *p) { paintFace(p, suit, rank); });
    return x;
}
const QPixmap &CardArt::reverse()
{
    if (m_back.isNull())
        m_back = make([this](QPainter *p) { paintBack(p); });
    return m_back;
}
const QPixmap &CardArt::shadow()
{
    if (m_shadow.isNull()) {
        QPixmap x(((m_size + QSizeF(2 * Shade, 2 * Shade)) * m_scale).toSize());
        x.setDevicePixelRatio(m_scale);
        x.fill(Qt::transparent);
        QPainter p(&x);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        for (qreal i = Shade; i > 0; i -= .75) {
            p.setBrush(QColor(0, 0, 0, 13));
            p.drawRoundedRect(QRectF(Shade - i, Shade - i, m_size.width() + 2 * i, m_size.height() + 2 * i), 5 + i, 5 + i);
        }
        p.end();
        m_shadow = x;
    }
    return m_shadow;
}

void CardArt::paintFace(QPainter *p, int suit, int rank) const
{
    static const char *const names[] = {"A", "2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K"};
    const bool night = deck == 3, four = deck == 2, large = deck == 1;
    const QRectF card(.5, .5, 99, 139);
    QLinearGradient g(0, 0, 100, 140);
    g.setColorAt(0, night ? 0x3a4354 : 0xffffff), g.setColorAt(1, night ? 0x1d232f : 0xf1f3f6);
    p->setPen(QPen(night ? QColor(0x0b0e14) : QColor(0x8c939c), .9));
    p->setBrush(g);
    p->drawRoundedRect(card, 5.5, 5.5);
    if (night) {
        p->setPen(QPen(QColor(255, 255, 255, 46), .8));
        p->setBrush(Qt::NoBrush);
        p->drawRoundedRect(card.adjusted(1.2, 1.2, -1.2, -1.2), 4.6, 4.6);
    }
    QFont f("Noto Sans");
    f.setPixelSize(100);
    f.setWeight(QFont::DemiBold);
    const auto text = [&](const QRectF &r) { // fills the height, and narrows the 10
        QPainterPath t;
        t.addText(0, 0, f, names[rank]);
        const auto b = t.boundingRect();
        QPainterPath line;
        line.addText(0, 0, f, "7");
        const qreal k = r.height() / line.boundingRect().height(), wide = qMin(k, r.width() / b.width());
        p->save();
        p->translate(r.center().x() - b.center().x() * wide, r.bottom());
        p->scale(wide, k);
        p->fillPath(t, ink(suit, four, night));
        p->restore();
    };
    const auto pipAt = [&](qreal x, qreal y, qreal size) {
        p->save();
        p->translate(x, y);
        if (y > 70.5)
            p->rotate(180);
        paintPip(p, suit, {-size / 2, -size / 2, size, size}, four, night);
        p->restore();
    };
    if (large) {
        text({7, 9, 44, 44});
        paintPip(p, suit, {58, 9, 34, 34});
        paintPip(p, suit, {20, 66, 60, 60});
        return;
    }
    for (int side = 0; side < 2; ++side) {
        text({4.5, 6, 13.5, 14.5});
        paintPip(p, suit, {4.6, 23.5, 13, 13}, four, night);
        p->translate(100, 140), p->rotate(180);
    }
    if (rank >= 10) {
        static QSvgRenderer courts(QStringLiteral(":/games/courts.svg"));
        static const char *const who[] = {"jack", "queen", "king"}, *const suits[] = {"spade", "heart", "club", "diamond"};
        const QRectF frame(20.5, 26, 59, 88);
        p->save();
        p->setClipRect(frame);
        courts.render(p, QString("%1-%2").arg(who[rank - 10], suits[suit]), frame);
        p->restore();
        for (int side = 0; side < 2; ++side) {
            paintPip(p, suit, {suit & 1 ? 63.4 : 23., 28.6, 12.6, 12.6}, four);
            p->translate(100, 140), p->rotate(180);
        }
        p->setPen(QPen(QColor(night ? 0xe0b75a : 0xa87f2a), 1.1));
        p->setBrush(Qt::NoBrush);
        p->drawRect(frame);
        return;
    }
    if (rank == 0) {
        const qreal size = suit == Spades ? 58 : 42;
        paintPip(p, suit, {50 - size / 2, 70 - size / 2, size, size}, four, night);
        if (suit == Spades) {
            p->translate(50, 72);
            p->scale(.27, .27);
            p->fillPath(leaves(), night ? QColor(0x1d232f) : QColor(255, 255, 255, 235));
        }
        return;
    }
    const qreal L = 33, R = 67, T = 27, B = 113, M = 70;
    static const QList<QPointF> places[] = {{}, {{50, T}, {50, B}}, {{50, T}, {50, M}, {50, B}}, {{L, T}, {R, T}, {L, B}, {R, B}}, {{L, T}, {R, T}, {50, M}, {L, B}, {R, B}},
                                            {{L, T}, {R, T}, {L, M}, {R, M}, {L, B}, {R, B}}, {{L, T}, {R, T}, {50, 48.5}, {L, M}, {R, M}, {L, B}, {R, B}},
                                            {{L, T}, {R, T}, {50, 48.5}, {L, M}, {R, M}, {50, 91.5}, {L, B}, {R, B}},
                                            {{L, T}, {R, T}, {L, 55.7}, {R, 55.7}, {50, M}, {L, 84.3}, {R, 84.3}, {L, B}, {R, B}},
                                            {{L, T}, {R, T}, {50, 41.3}, {L, 55.7}, {R, 55.7}, {L, 84.3}, {R, 84.3}, {50, 98.7}, {L, B}, {R, B}}};
    for (const auto &at : places[rank])
        pipAt(at.x(), at.y(), 20.5);
}

void CardArt::paintBack(QPainter *p) const
{
    static const QColor colors[][3] = {{0x6fb2ff, 0x1f63c8, 0x0c337c}, {0xf58a7c, 0xb9252c, 0x660c14}, {0x86d99a, 0x1f8a4a, 0x0a4322}, {0xffc97a, 0xe07a1c, 0x86400a}, {0x7f8a9c, 0x333b49, 0x10141c}};
    const auto &c = colors[qBound(0, back, 4)];
    p->setPen(QPen(QColor(0x8c939c), .9));
    p->setBrush(Qt::white);
    p->drawRoundedRect(QRectF(.5, .5, 99, 139), 5.5, 5.5);
    const QRectF in(5, 5, 90, 130);
    QPainterPath area;
    area.addRoundedRect(in, 3.5, 3.5);
    QRadialGradient g(QPointF(38, 34), 125);
    g.setColorAt(0, c[0]), g.setColorAt(.5, c[1]), g.setColorAt(1, c[2]);
    p->setPen(Qt::NoPen);
    p->fillPath(area, g);
    p->save();
    p->setClipPath(area);
    // a lattice with a leaf in every field
    p->setPen(QPen(QColor(255, 255, 255, 58), .8));
    for (int i = -14; i < 26; ++i) {
        p->drawLine(QPointF(i * 10, 0), QPointF(i * 10 + 140, 140));
        p->drawLine(QPointF(i * 10, 140), QPointF(i * 10 + 140, 0));
    }
    const auto one = QTransform().scale(.105, .105).map(leaf().translated(-14, 24));
    for (int y = 0; y < 29; ++y)
        for (int x = 0; x < 11; ++x)
            p->fillPath(one.translated(x * 10 + (y % 2 ? 5 : 0), y * 5), QColor(255, 255, 255, 70));
    p->restore();
    p->setPen(QPen(QColor(255, 255, 255, 190), 1));
    p->setBrush(Qt::NoBrush);
    p->drawRoundedRect(in.adjusted(3, 3, -3, -3), 2, 2);
    // the leaves of the logo on a glass button in the middle
    const QPointF m(50, 70);
    QRadialGradient b(m - QPointF(0, 10), 30);
    b.setColorAt(0, c[0].lighter(112)), b.setColorAt(1, c[2]);
    p->setPen(QPen(QColor(255, 255, 255, 220), 1.6));
    p->setBrush(b);
    p->drawEllipse(m, 23, 23);
    p->save();
    p->translate(50, 71);
    p->scale(.40, .40);
    static const QColor leafColors[] = {0x5db4ff, 0x7be05a, 0xffc04a};
    for (int i = 0; i < 3; ++i) {
        p->setPen(QPen(QColor(255, 255, 255, 230), 1.6));
        p->setBrush(leafColors[i]);
        p->drawPath(QTransform().rotate(i * 120).map(leaf()));
    }
    p->restore();
    QPainterPath shine;
    shine.addEllipse(m - QPointF(0, 9.5), 18, 11.5);
    QLinearGradient s(0, 49, 0, 72);
    s.setColorAt(0, QColor(255, 255, 255, 150)), s.setColorAt(1, QColor(255, 255, 255, 14));
    p->fillPath(shine, s);
}

const QPixmap &CardArt::ground(const QSize &size)
{
    if (!m_ground.isNull() && m_ground.deviceIndependentSize().toSize() == size && qFuzzyCompare(m_ground.devicePixelRatio(), m_scale))
        return m_ground;
    QPixmap x(size * m_scale);
    x.setDevicePixelRatio(m_scale);
    QPainter p(&x);
    const qreal w = size.width(), h = size.height();
    static const QColor colors[][3] = {{0x37a457, 0x1b7a38, 0x0b4a20}, {0x4b93dc, 0x1f5da8, 0x0d2f63}, {0xc04a58, 0x8d2130, 0x4a0c17}, {0xb67a42, 0x8a5226, 0x532c10}, {0x1d5c8f, 0x123a6e, 0x08142e}};
    const auto &c = colors[qBound(0, table, 4)];
    QRadialGradient g(QPointF(w / 2, h * .32), qMax(w, h) * .78);
    g.setColorAt(0, c[0]), g.setColorAt(.45, c[1]), g.setColorAt(1, c[2]);
    p.fillRect(QRectF(0, 0, w, h), g);
    QRandomGenerator r(9);
    if (table < 3) { // the threads of the cloth
        QImage cloth(160, 160, QImage::Format_ARGB32);
        for (int y = 0; y < 160; ++y)
            for (int i = 0; i < 160; ++i) {
                const int v = r.bounded(64) - 32 + ((i + y) % 2 ? 10 : -10);
                cloth.setPixel(i, y, v > 0 ? qRgba(255, 255, 255, v / 2) : qRgba(0, 0, 0, -v / 2));
            }
        p.drawTiledPixmap(QRectF(0, 0, w, h), QPixmap::fromImage(cloth));
    } else if (table == 3) { // the grain of the wood
        p.setRenderHint(QPainter::Antialiasing);
        for (int i = 0; i < int(h / 2.4); ++i) {
            const qreal y = r.bounded(h), bend = r.bounded(14.) - 7;
            QPainterPath line(QPointF(0, y));
            line.cubicTo(w * .3, y + bend, w * .7, y - bend, w, y + r.bounded(8.) - 4);
            p.setPen(QPen(r.bounded(2) ? QColor(50, 22, 6, 18 + r.bounded(34)) : QColor(255, 214, 160, 10 + r.bounded(22)), .5 + r.bounded(1.6)));
            p.drawPath(line);
        }
        for (int i = 1; i < 5; ++i)
            p.fillRect(QRectF(0, h * i / 5, w, 1.6), QColor(38, 16, 4, 110)), p.fillRect(QRectF(0, h * i / 5 + 1.6, w, 1), QColor(255, 220, 170, 40));
    } else { // northern lights and stars
        p.setRenderHint(QPainter::Antialiasing);
        for (int i = 0; i < 4; ++i) {
            QRadialGradient a(QPointF(w * (.15 + .25 * i), h * (.95 - .1 * (i % 2))), h * .55);
            a.setColorAt(0, QColor(i % 2 ? 0x35d6a0 : 0x2fa8e0).lighter(105)), a.setColorAt(1, Qt::transparent);
            p.setOpacity(.30);
            p.fillRect(QRectF(0, 0, w, h), a);
        }
        for (int i = 0; i < 130; ++i) {
            p.setOpacity(.25 + r.bounded(.6));
            const qreal d = .5 + r.bounded(1.1);
            p.setPen(Qt::NoPen);
            p.setBrush(Qt::white);
            p.drawEllipse(QPointF(r.bounded(w), r.bounded(h * .8)), d, d);
        }
    }
    p.end();
    return m_ground = x;
}
}
