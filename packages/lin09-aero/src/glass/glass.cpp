// SPDX-License-Identifier: GPL-2.0-or-later
#include "glass.h"
#include <KConfigGroup>
#include <KConfigWatcher>
#include <KSharedConfig>
#include <QCache>
#include <QCoreApplication>
#include <QFontMetricsF>
#include <QPainter>
#include <cmath>

namespace Lin09
{

class Glass::Private
{
public:
    KSharedConfig::Ptr config;
    KConfigWatcher::Ptr watcher;
};

Glass::Glass()
    : d(std::make_unique<Private>())
{
    d->config = KSharedConfig::openConfig(QStringLiteral("lin09glassrc"));
    d->watcher = KConfigWatcher::create(d->config);
    connect(d->watcher.data(), &KConfigWatcher::configChanged, this, [this] {
        d->config->reparseConfiguration();
        reload();
        Q_EMIT changed();
    });
    reload();
}
Glass::~Glass() = default;

Glass *Glass::self()
{
    static Glass *s = nullptr;
    if (!s) {
        s = new Glass;
        s->setParent(QCoreApplication::instance());
        QObject::connect(s, &QObject::destroyed, [] { s = nullptr; });
    }
    return s;
}

void Glass::reload()
{
    const KConfigGroup g(d->config, QStringLiteral("Glass"));
    m_color = g.readEntry("Color", QColor(0x74, 0xb8, 0xfc));
    m_intensity = qBound(0, g.readEntry("Intensity", 45), 100);
    m_transparent = g.readEntry("Transparency", true);
    m_shadows = g.readEntry("Shadows", true);
}

QColor Glass::tint(bool active) const
{
    QColor c = m_color;
    if (!active) { // paler, like frosted glass
        const QColor pale(0xc8, 0xd8, 0xea);
        c = QColor((c.red() + pale.red() * 2) / 3, (c.green() + pale.green() * 2) / 3, (c.blue() + pale.blue() * 2) / 3);
    }
    qreal a = 0.10 + m_intensity / 100. * 0.76;
    if (!m_transparent) {
        // without transparency: the colour as it would look on white
        c = QColor(255 + (c.red() - 255) * (.35 + a * .65), 255 + (c.green() - 255) * (.35 + a * .65), 255 + (c.blue() - 255) * (.35 + a * .65));
        a = 1;
    }
    c.setAlphaF(active ? a : qMin(1., a * (m_transparent ? .92 : 1)));
    return c;
}

static QColor white(qreal a) { return QColor::fromRgbF(1, 1, 1, a); }
static QColor ink(qreal a) { return QColor::fromRgbF(8 / 255., 32 / 255., 66 / 255., a); }

void paintGlass(QPainter *p, const QPainterPath &shape, const QRectF &f, bool active, qreal gloss)
{
    p->save();
    p->setPen(Qt::NoPen);
    p->fillPath(shape, Glass::self()->tint(active));

    // light streaks that run diagonally over the glass
    const qreal len = 420;
    const QPointF dir(std::cos(28 * M_PI / 180), std::sin(28 * M_PI / 180));
    QLinearGradient streaks(f.topLeft(), f.topLeft() + dir * len);
    streaks.setSpread(QGradient::RepeatSpread);
    const qreal k = active ? 1 : .75;
    streaks.setStops({{0, white(0)}, {.21, white(0)}, {.285, white(.17 * k)}, {.357, white(0)}, {.57, white(0)}, {.624, white(.11 * k)}, {.69, white(0)}, {1, white(0)}});
    p->fillPath(shape, streaks);

    if (gloss > 0) {
        QLinearGradient top(f.topLeft(), f.topLeft() + QPointF(0, gloss));
        top.setStops({{0, white(.44 * k)}, {.5, white(.11)}, {1, white(0)}});
        p->fillPath(shape, top);
    }
    p->restore();
}

void paintFrame(QPainter *p, const QRectF &frame, const QRectF &client, const FrameOptions &o)
{
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    const qreal px = o.pixel, r = o.maximized ? 0 : o.radius;
    QPainterPath outer, inner;
    if (r > 0)
        outer.addRoundedRect(frame, r, r);
    else
        outer.addRect(frame);
    inner.addRect(client);
    const QPainterPath ring = outer.subtracted(inner);
    paintGlass(p, ring, frame, o.active);

    // the outline: a dark line, and a bright one inside it
    p->setBrush(Qt::NoBrush);
    auto line = [&](qreal inset, const QBrush &b) {
        const QRectF q = frame.adjusted(inset, inset, -inset, -inset);
        p->setPen(QPen(b, px));
        p->drawRoundedRect(q, qMax(0., r - inset), qMax(0., r - inset));
    };
    if (!o.maximized) {
        QLinearGradient light(frame.topLeft(), frame.bottomLeft());
        light.setStops({{0, white(o.active ? .95 : .7)}, {.25, white(o.active ? .62 : .48)}, {.8, white(o.active ? .55 : .42)}, {1, white(o.active ? .8 : .6)}});
        line(px * 1.5, light);
        line(px * .5, ink(o.active ? .8 : .52));
    }

    if (o.clientEdge) {
        const QRectF c = client.adjusted(-px * .5, -px * .5, px * .5, px * .5);
        const QRectF b = client.adjusted(-px * 1.5, -px * 1.5, px * 1.5, px * 1.5);
        p->setRenderHint(QPainter::Antialiasing, false);
        if (o.maximized) {
            p->setPen(QPen(ink(.55), px));
            p->drawLine(c.topLeft(), c.topRight());
        } else if (o.glassTop > 0) {
            // the app goes on with the glass at the top, so the line starts below that
            const qreal y = client.top() + o.glassTop;
            p->setPen(QPen(white(.55), px));
            p->drawPolyline(QPolygonF({{b.left(), y}, b.bottomLeft(), b.bottomRight(), {b.right(), y}}));
            p->setPen(QPen(ink(o.active ? .62 : .42), px));
            p->drawPolyline(QPolygonF({{c.left(), y}, c.bottomLeft(), c.bottomRight(), {c.right(), y}}));
        } else {
            p->setPen(QPen(white(o.active ? .62 : .5), px));
            p->drawRect(b);
            p->setPen(QPen(ink(o.active ? .62 : .42), px));
            p->drawRect(c);
        }
    }
    p->restore();
}

static QPainterPath groupPath(const QRectF &r, bool first, bool last, qreal rad)
{
    QPainterPath path;
    path.moveTo(r.topLeft());
    path.lineTo(r.topRight());
    if (last) {
        path.lineTo(r.right(), r.bottom() - rad);
        path.quadTo(r.bottomRight(), {r.right() - rad, r.bottom()});
    } else {
        path.lineTo(r.bottomRight());
    }
    if (first) {
        path.lineTo(r.left() + rad, r.bottom());
        path.quadTo(r.bottomLeft(), {r.left(), r.bottom() - rad});
    } else {
        path.lineTo(r.bottomLeft());
    }
    path.closeSubpath();
    return path;
}

void paintCaptionGlow(QPainter *p, const QRectF &r, CaptionButton type, qreal strength)
{
    if (strength <= 0)
        return;
    const QColor c = type == CaptionButton::Close ? QColor(255, 70, 40) : QColor(80, 205, 255);
    const QRectF g = r.adjusted(-12, -10, 12, 14);
    p->save();
    p->setPen(Qt::NoPen);
    p->translate(g.center());
    p->scale(g.width() / 2, g.height() / 2);
    QRadialGradient grad({0, 0}, 1);
    QColor a = c, b = c;
    a.setAlphaF(.95 * strength);
    b.setAlphaF(0);
    grad.setStops({{0, a}, {.55, QColor::fromRgbF(c.redF(), c.greenF(), c.blueF(), .55 * strength)}, {1, b}});
    p->setBrush(grad);
    p->drawRect(QRectF(-1, -1, 2, 2));
    p->restore();
}

void paintCaptionButton(QPainter *p, const QRectF &r, CaptionButton type, const CaptionButtonState &s)
{
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    const bool close = type == CaptionButton::Close;
    const QPainterPath path = groupPath(r, s.first, s.last, 4.5);

    // body: two halves of glass
    auto halves = [&](QColor a, QColor b, QColor c, QColor d) {
        QLinearGradient g(r.topLeft(), r.bottomLeft());
        g.setStops({{0, a}, {.46, b}, {.5, c}, {1, d}});
        p->fillPath(path, g);
    };
    const qreal h = s.enabled ? s.hover : 0;
    if (close && s.active)
        halves(QColor(240, 186, 175, 240), QColor(214, 128, 112, 235), QColor(184, 54, 34, 240), QColor(224, 150, 128, 235));
    else
        halves(white(.62), white(.24), QColor(20, 40, 70, s.active ? 46 : 26), white(.3));
    if (h > 0) {
        p->save();
        p->setOpacity(h);
        if (close) {
            halves(QColor(255, 196, 180), QColor(238, 118, 92), QColor(212, 36, 8), QColor(240, 112, 64));
            QRadialGradient g({r.center().x(), r.bottom() + 1}, r.width() * .55);
            g.setStops({{0, QColor(255, 226, 150, 235)}, {.45, QColor(255, 150, 80, 150)}, {1, QColor(255, 90, 40, 0)}});
            p->fillPath(path, g);
        } else {
            halves(QColor(214, 238, 252), QColor(132, 194, 236), QColor(34, 116, 184), QColor(88, 178, 230));
            QRadialGradient g({r.center().x(), r.bottom() + 1}, r.width() * .75);
            g.setStops({{0, QColor(170, 250, 255, 240)}, {.5, QColor(90, 214, 255, 140)}, {1, QColor(60, 170, 255, 0)}});
            p->fillPath(path, g);
        }
        p->restore();
    }
    if (s.pressed && s.enabled)
        p->fillPath(path, close ? QColor(90, 8, 0, 110) : QColor(0, 34, 70, 110));

    // edges: bright inside, dark outside
    p->setBrush(Qt::NoBrush);
    p->setPen(QPen(white(close && s.active ? .42 : .58), 1));
    p->drawPath(groupPath(r.adjusted(s.first ? 1 : .5, -1, s.last ? -1 : -.5, -1), s.first, s.last, 3.5));
    p->setPen(QPen(ink(s.active ? .78 : .45), 1));
    QPainterPath edge;
    edge.moveTo(r.topRight());
    if (s.last) {
        edge.lineTo(r.right(), r.bottom() - 4.5);
        edge.quadTo(r.bottomRight(), {r.right() - 4.5, r.bottom()});
    } else {
        edge.lineTo(r.bottomRight());
    }
    if (s.first) {
        edge.lineTo(r.left() + 4.5, r.bottom());
        edge.quadTo(r.bottomLeft(), {r.left(), r.bottom() - 4.5});
        edge.lineTo(r.topLeft());
    } else {
        edge.lineTo(r.bottomLeft());
    }
    p->drawPath(edge);

    // the sign: white with a dark outline
    const QPointF c(std::round(r.center().x()), std::round(r.center().y()));
    QPainterPath sign;
    switch (type) {
    case CaptionButton::Minimize:
        sign.addRoundedRect(QRectF(c.x() - 5.5, c.y() + 1.5, 11, 3), .8, .8);
        break;
    case CaptionButton::Maximize:
        sign.addRoundedRect(QRectF(c.x() - 5.5, c.y() - 4.5, 11, 9), .8, .8);
        sign.addRect(QRectF(c.x() - 3, c.y() - 1.5, 6, 3.5));
        break;
    case CaptionButton::Restore:
        sign.addRoundedRect(QRectF(c.x() - 2.5, c.y() - 5.5, 8, 7), .6, .6);
        sign.addRect(QRectF(c.x() + .5, c.y() - 2.5, 2.4, 1.4));
        sign.addRoundedRect(QRectF(c.x() - 5.5, c.y() - 1.5, 8, 7), .6, .6);
        sign.addRect(QRectF(c.x() - 3, c.y() + 1.3, 3, 1.6));
        sign.setFillRule(Qt::OddEvenFill);
        break;
    case CaptionButton::Close: {
        QPainterPath x;
        x.moveTo(c + QPointF(-3.6, -3.4));
        x.lineTo(c + QPointF(3.6, 3.4));
        x.moveTo(c + QPointF(3.6, -3.4));
        x.lineTo(c + QPointF(-3.6, 3.4));
        QPainterPathStroker st;
        st.setWidth(2.8);
        st.setCapStyle(Qt::SquareCap);
        sign = st.createStroke(x).simplified();
        break;
    }
    case CaptionButton::Help: {
        QFont f;
        f.setBold(true);
        f.setPixelSize(13);
        sign.addText(c + QPointF(-3.6, 4.8), f, QStringLiteral("?"));
        break;
    }
    }
    const qreal a = s.enabled ? 1 : .35;
    if (type == CaptionButton::Restore) {
        // two boxes, the front one covers the back one
        for (const QRectF &q : {QRectF(c.x() - 2.5, c.y() - 5, 8, 7), QRectF(c.x() - 5.5, c.y() - 2, 8, 7)}) {
            QPainterPath b;
            b.addRoundedRect(q, .8, .8);
            b.addRect(q.adjusted(2.4, 2.6, -2.4, -2));
            p->strokePath(b, QPen(QColor(50, 60, 80, 205 * a), 1.4));
            p->fillPath(b, white(a));
        }
    } else {
        p->strokePath(sign, QPen(QColor(50, 60, 80, 205 * a), 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        QLinearGradient g(0, c.y() - 5, 0, c.y() + 5);
        g.setStops({{0, white(a)}, {1, QColor(226, 234, 244, 255 * a)}});
        p->fillPath(sign, g);
    }
    p->restore();
}

static QImage blurred(QImage img, int radius)
{
    // three passes of a box blur on the alpha channel are close to a real blur
    img = img.convertToFormat(QImage::Format_Alpha8);
    const int w = img.width(), h = img.height();
    QImage tmp(w, h, QImage::Format_Alpha8);
    for (int pass = 0; pass < 3; pass++) {
        const int r = qMax(1, radius / 2), n = 2 * r + 1;
        for (int y = 0; y < h; y++) {
            const uchar *s = img.constScanLine(y);
            uchar *t = tmp.scanLine(y);
            int sum = 0;
            for (int x = -r; x <= r; x++)
                sum += x >= 0 && x < w ? s[x] : 0;
            for (int x = 0; x < w; x++) {
                t[x] = sum / n;
                sum += (x + r + 1 < w ? s[x + r + 1] : 0) - (x - r >= 0 ? s[x - r] : 0);
            }
        }
        const int st = tmp.bytesPerLine(), dt = img.bytesPerLine();
        const uchar *s = tmp.constBits();
        uchar *t = img.bits();
        for (int x = 0; x < w; x++) {
            int sum = 0;
            for (int y = -r; y <= r; y++)
                sum += y >= 0 && y < h ? s[y * st + x] : 0;
            for (int y = 0; y < h; y++) {
                t[y * dt + x] = sum / n;
                sum += (y + r + 1 < h ? s[(y + r + 1) * st + x] : 0) - (y - r >= 0 ? s[(y - r) * st + x] : 0);
            }
        }
    }
    return img;
}

void paintGlowText(QPainter *p, const QRectF &r, const QString &text, int flags, const QColor &color, qreal glow, qreal scale)
{
    if (text.isEmpty() || r.width() < 4)
        return;
    if (glow > 0) {
        struct Glow {
            QImage image;
            QRectF rect;
        };
        static QCache<QString, Glow> cache(64);
        const QFontMetricsF fm(p->font());
        const QRectF b = fm.boundingRect(r, flags, text);
        const QString key = QStringLiteral("%1|%2|%3x%4|%5").arg(text, p->font().key()).arg(qRound(b.width())).arg(qRound(b.height())).arg(scale);
        Glow *g = cache.object(key);
        if (!g) {
            const int m = 14;
            const QSizeF sz(b.width() + 2 * m, b.height() + 2 * m);
            QImage a((sz * scale).toSize().expandedTo({1, 1}), QImage::Format_ARGB32_Premultiplied);
            a.fill(Qt::transparent);
            QPainter q(&a);
            q.scale(scale, scale);
            q.setFont(p->font());
            q.setPen(Qt::black);
            q.setBrush(Qt::black);
            QPainterPath t;
            for (const QPointF &o : {QPointF(0, 0), QPointF(1, 0), QPointF(-1, 0), QPointF(0, 1), QPointF(0, -1)})
                q.drawText(QRectF(QPointF(m, m) + o, b.size()), flags & ~(Qt::AlignVCenter | Qt::AlignRight | Qt::AlignHCenter), text);
            q.fillRect(QRectF(m - 2, m + b.height() * .3, b.width() + 4, b.height() * .4), QColor(0, 0, 0, 120));
            q.end();
            a = blurred(a, qRound(7 * scale));
            QImage out(a.size(), QImage::Format_ARGB32_Premultiplied);
            for (int y = 0; y < a.height(); y++) {
                const uchar *s = a.constScanLine(y);
                QRgb *o = reinterpret_cast<QRgb *>(out.scanLine(y));
                for (int x = 0; x < a.width(); x++) {
                    const int v = qMin(228, int(s[x] * 1.75));
                    o[x] = qRgba(v, v, v, v);
                }
            }
            out.setDevicePixelRatio(scale);
            g = new Glow{out, QRectF({-m, -m}, sz)};
            cache.insert(key, g);
        }
        p->save();
        p->setClipRect(r.adjusted(-12, -8, 12, 8), Qt::IntersectClip);
        p->setOpacity(p->opacity() * glow);
        p->drawImage(b.topLeft() + g->rect.topLeft(), g->image);
        p->restore();
    }
    p->setPen(color);
    p->drawText(r, flags, text);
}

QImage windowShadow(bool active, int margin, int corner, qreal radius)
{
    const int inner = 2 * corner + 8, size = inner + 2 * margin;
    QImage a(size, size, QImage::Format_Alpha8);
    a.fill(0);
    {
        QImage b(size, size, QImage::Format_ARGB32_Premultiplied);
        b.fill(Qt::transparent);
        QPainter p(&b);
        p.setRenderHint(QPainter::Antialiasing);
        p.setBrush(Qt::black);
        p.setPen(Qt::NoPen);
        const int in = active ? 2 : 4;
        p.drawRoundedRect(QRectF(margin + in, margin + in + 2, inner - 2 * in, inner - 2 * in), corner, corner);
        p.end();
        a = blurred(b, active ? margin * .52 : margin * .34);
    }
    QImage out(size, size, QImage::Format_ARGB32_Premultiplied);
    const qreal strength = active ? .74 : .46;
    for (int y = 0; y < size; y++) {
        const uchar *s = a.constScanLine(y);
        QRgb *o = reinterpret_cast<QRgb *>(out.scanLine(y));
        for (int x = 0; x < size; x++) {
            const qreal v = s[x] / 255. * strength;
            o[x] = qRgba(0, 8 * v, 26 * v, 255 * v);
        }
    }
    // nothing under the window itself: it would show through the glass as a darker frame around the title
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing);
    p.setCompositionMode(QPainter::CompositionMode_DestinationOut);
    p.setBrush(Qt::black);
    p.setPen(Qt::NoPen);
    p.drawRoundedRect(QRectF(margin, margin, inner, inner), radius, radius);
    return out;
}

void paintShadow(QPainter *p, const QRect &window, qreal radius)
{
    // stretched from its corners
    constexpr int margin = 34, corner = 10, cut = margin + corner;
    const QImage shadow = windowShadow(true, margin, corner, radius);
    const QRect r = window.adjusted(-margin, -margin, margin, margin);
    const int w = shadow.width(), h = shadow.height();
    const int xs[] = {r.left(), r.left() + cut, r.right() + 1 - cut, r.right() + 1}, ys[] = {r.top(), r.top() + cut, r.bottom() + 1 - cut, r.bottom() + 1};
    const int us[] = {0, cut, w - cut, w}, vs[] = {0, cut, h - cut, h};
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            if (i != 1 || j != 1)
                p->drawImage(QRect(QPoint(xs[i], ys[j]), QPoint(xs[i + 1] - 1, ys[j + 1] - 1)), shadow, QRect(QPoint(us[i], vs[j]), QPoint(us[i + 1] - 1, vs[j + 1] - 1)));
}

void paintOrb(QPainter *p, const QRectF &r, bool enabled, qreal hover, bool pressed)
{
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    p->setPen(Qt::NoPen);
    if (hover > 0 && enabled) {
        QRadialGradient g(r.center(), r.width() * .72);
        g.setStops({{.6, QColor(150, 220, 255, 210 * hover)}, {1, QColor(150, 220, 255, 0)}});
        p->setBrush(g);
        p->drawEllipse(r.center(), r.width() * .72, r.width() * .72);
    }
    p->setBrush(white(.5));
    p->drawEllipse(r);
    const QRectF q = r.adjusted(1, 1, -1, -1);
    QRadialGradient g({q.center().x(), q.top() + q.height() * .12}, q.height());
    if (enabled) {
        g.setStops({{0, QColor(222, 244, 255)}, {.42, QColor(96, 172, 240)}, {.52, QColor(32, 98, 188)}, {.72, QColor(22, 82, 172)}, {1, QColor(86, 172, 244)}});
    } else {
        g.setStops({{0, white(.75)}, {.5, QColor(222, 230, 240, 150)}, {1, QColor(190, 202, 216, 120)}});
    }
    p->setPen(QPen(enabled ? QColor(14, 52, 108) : QColor(110, 125, 145, 150), 1));
    p->setBrush(g);
    p->drawEllipse(q);
    if (enabled) {
        // light in the upper half, and a brighter ring
        QPainterPath gloss;
        gloss.addEllipse(q.adjusted(2, 1.5, -2, -q.height() * .52));
        QLinearGradient l(q.topLeft(), QPointF(q.left(), q.center().y()));
        l.setStops({{0, white(.8)}, {1, white(.12)}});
        p->fillPath(gloss, l);
        if (hover > 0) {
            p->setPen(Qt::NoPen);
            p->setBrush(white(.22 * hover));
            p->drawEllipse(q);
        }
        if (pressed) {
            p->setPen(Qt::NoPen);
            p->setBrush(QColor(0, 20, 60, 70));
            p->drawEllipse(q);
        }
    }
    p->restore();
}

QPainterPath arrowPath(const QRectF &r, bool left)
{
    // a thick arrow that fits into a round button
    const qreal w = r.width(), h = r.height();
    QPainterPath a;
    a.moveTo(.24 * w, .5 * h);
    a.lineTo(.50 * w, .24 * h);
    a.lineTo(.50 * w, .41 * h);
    a.lineTo(.77 * w, .41 * h);
    a.lineTo(.77 * w, .59 * h);
    a.lineTo(.50 * w, .59 * h);
    a.lineTo(.50 * w, .76 * h);
    a.closeSubpath();
    QTransform t;
    if (left)
        t.translate(r.x(), r.y());
    else {
        t.translate(r.right(), r.y());
        t.scale(-1, 1);
    }
    return t.map(a);
}

}
