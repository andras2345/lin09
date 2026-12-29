// SPDX-License-Identifier: GPL-2.0-or-later
#include "canvas.h"
#include <QApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QRandomGenerator>
#include <QScrollArea>
#include <QScrollBar>
#include <QTabletEvent>
#include <QTextBlock>
#include <cmath>
#include <stack>

static QPainterPath star(int n, qreal inner, qreal turn = -90)
{
    QPolygonF q;
    for (int i = 0; i < n * 2; i++) {
        const qreal a = (turn + i * 180. / n) * M_PI / 180, r = i % 2 ? inner * .5 : .5;
        q << QPointF(.5 + r * std::cos(a), .5 + r * std::sin(a));
    }
    QPainterPath p;
    p.addPolygon(q);
    p.closeSubpath();
    // fill the box
    const QRectF b = p.boundingRect();
    return QTransform().scale(1 / b.width(), 1 / b.height()).translate(-b.x(), -b.y()).map(p);
}
static QPainterPath poly(const QList<QPointF> &l)
{
    QPainterPath p;
    p.addPolygon(QPolygonF(l));
    p.closeSubpath();
    return p;
}
const QList<ShapeInfo> &shapes()
{
    static const QList<ShapeInfo> all = [] {
        QPainterPath oval, rect, round, heart, bubble, speech, cloud;
        oval.addEllipse(QRectF(0, 0, 1, 1));
        rect.addRect(QRectF(0, 0, 1, 1));
        round.addRoundedRect(QRectF(0, 0, 1, 1), .18, .18);
        heart.moveTo(.5, .28);
        heart.cubicTo(.4, -.06, 0, -.06, 0, .32), heart.cubicTo(0, .62, .34, .8, .5, 1), heart.cubicTo(.66, .8, 1, .62, 1, .32), heart.cubicTo(1, -.06, .6, -.06, .5, .28);
        bubble.addRoundedRect(QRectF(0, 0, 1, .76), .15, .15);
        bubble = bubble.united(poly({{.18, .7}, {.42, .7}, {.12, 1}}));
        speech.addEllipse(QRectF(0, 0, 1, .82));
        speech = speech.united(poly({{.14, .6}, {.38, .76}, {.1, 1}}));
        cloud.addEllipse(QRectF(0, .2, .45, .42));
        for (const QRectF &r : {QRectF(.16, .02, .4, .4), QRectF(.44, 0, .38, .4), QRectF(.62, .16, .38, .42), QRectF(.48, .36, .4, .4), QRectF(.16, .36, .44, .42)}) {
            QPainterPath e;
            e.addEllipse(r);
            cloud = cloud.united(e);
        }
        for (const QRectF &r : {QRectF(.14, .78, .14, .11), QRectF(.05, .91, .09, .08)}) {
            QPainterPath e;
            e.addEllipse(r);
            cloud.addPath(e);
        }
        return QList<ShapeInfo>{
            {"Line", {}}, {"Curve", {}}, {"Oval", oval}, {"Rectangle", rect}, {"Rounded rectangle", round}, {"Polygon", {}},
            {"Triangle", poly({{.5, 0}, {1, 1}, {0, 1}})}, {"Right triangle", poly({{0, 0}, {1, 1}, {0, 1}})}, {"Diamond", poly({{.5, 0}, {1, .5}, {.5, 1}, {0, .5}})},
            {"Pentagon", poly({{.5, 0}, {1, .38}, {.81, 1}, {.19, 1}, {0, .38}})}, {"Hexagon", poly({{.25, 0}, {.75, 0}, {1, .5}, {.75, 1}, {.25, 1}, {0, .5}})},
            {"Right arrow", poly({{0, .25}, {.5, .25}, {.5, 0}, {1, .5}, {.5, 1}, {.5, .75}, {0, .75}})}, {"Left arrow", poly({{1, .25}, {.5, .25}, {.5, 0}, {0, .5}, {.5, 1}, {.5, .75}, {1, .75}})},
            {"Up arrow", poly({{.25, 1}, {.25, .5}, {0, .5}, {.5, 0}, {1, .5}, {.75, .5}, {.75, 1}})}, {"Down arrow", poly({{.25, 0}, {.25, .5}, {0, .5}, {.5, 1}, {1, .5}, {.75, .5}, {.75, 0}})},
            {"Four-point star", star(4, .38)}, {"Five-point star", star(5, .4)}, {"Six-point star", star(6, .57)},
            {"Rounded rectangular callout", bubble}, {"Oval callout", speech}, {"Cloud callout", cloud}, {"Heart", heart},
            {"Lightning", poly({{.38, 0}, {.6, .28}, {.52, .33}, {.77, .57}, {.69, .62}, {1, 1}, {.46, .69}, {.57, .63}, {.23, .42}, {.35, .35}, {0, .13}})}};
    }();
    return all;
}

/// Grain of paper: a picture whose transparency gets multiplied into the stroke
static const QImage &grain(BrushKind k)
{
    static QHash<int, QImage> cache;
    QImage &g = cache[int(k)];
    if (g.isNull()) {
        g = QImage(256, 256, QImage::Format_ARGB32_Premultiplied);
        QRandomGenerator rnd(9);
        for (int y = 0; y < 256; y++)
            for (int x = 0; x < 256; x++) {
                qreal a = rnd.generateDouble();
                if (k == BrushKind::Crayon)
                    a = a < .34 ? 0 : a < .6 ? .55 : 1;
                else if (k == BrushKind::Pencil)
                    a = a < .3 ? .1 : .35 + a * .5;
                else
                    a = .8 + .2 * a;
                g.setPixel(x, y, qPremultiply(qRgba(0, 0, 0, int(a * 255))));
            }
    }
    return g;
}

Canvas::Canvas(QWidget *parent) : QWidget(parent)
{
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_AcceptTouchEvents, false);
    m_ants.setInterval(120);
    connect(&m_ants, &QTimer::timeout, this, [this] { m_antsPhase++; update(toWidget(m_rect).toAlignedRect().adjusted(-6, -6, 6, 6)); });
    m_spray.setInterval(25);
    connect(&m_spray, &QTimer::timeout, this, [this] { stroke(m_last, m_last, 1); });
}
QSize Canvas::sizeHint() const { return QSizeF(m_img.size() * m_zoom + QSizeF(2 * Margin + 6, 2 * Margin + 6)).toSize(); }
void Canvas::setImage(const QImage &img)
{
    delete m_text;
    m_floating = false;
    m_ants.stop();
    m_undo.clear(), m_redo.clear();
    m_img = img.convertToFormat(img.hasAlphaChannel() ? QImage::Format_ARGB32_Premultiplied : QImage::Format_RGB32);
    m_img.setDevicePixelRatio(1);
    resize(sizeHint());
    update();
    Q_EMIT changed();
}
QImage Canvas::image()
{
    putDown();
    return m_img;
}
void Canvas::push(Step s)
{
    m_undo << s;
    m_redo.clear();
    qint64 bytes = 0;
    for (int i = m_undo.size() - 1; i >= 0; i--)
        if ((bytes += m_undo[i].before.sizeInBytes() + m_undo[i].after.sizeInBytes()) > 400ll << 20 && i > 0) {
            m_undo.remove(0, i);
            break;
        }
    Q_EMIT modified();
    Q_EMIT changed();
}
void Canvas::commit(const QRect &r, const QImage &before)
{
    const QRect c = r.intersected(m_img.rect());
    if (!c.isEmpty())
        push({c, before.copy(c), m_img.copy(c), false});
}
void Canvas::replace(const QImage &img)
{
    putDown();
    const QImage old = m_img;
    m_img = img.convertToFormat(m_img.format() == QImage::Format_RGB32 && !img.hasAlphaChannel() ? QImage::Format_RGB32 : QImage::Format_ARGB32_Premultiplied);
    push({{}, old, m_img, true});
    resize(sizeHint());
    update();
}
void Canvas::undo()
{
    if (m_floating) { // the thing that floats goes away
        const bool lifted = m_lifted;
        if (lifted)
            m_img = m_beforeLift;
        delete m_text;
        m_floating = false, m_lifted = false;
        m_ants.stop();
        update();
        Q_EMIT sizing({});
        Q_EMIT changed();
        return;
    }
    if (m_undo.isEmpty())
        return;
    const Step s = m_undo.takeLast();
    m_redo << s;
    if (s.whole)
        m_img = s.before, resize(sizeHint());
    else {
        QPainter p(&m_img);
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.drawImage(s.rect.topLeft(), s.before);
    }
    update();
    Q_EMIT modified();
    Q_EMIT changed();
}
void Canvas::redo()
{
    if (m_redo.isEmpty())
        return;
    putDown();
    if (m_redo.isEmpty())
        return;
    const Step s = m_redo.takeLast();
    m_undo << s;
    if (s.whole)
        m_img = s.after, resize(sizeHint());
    else {
        QPainter p(&m_img);
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.drawImage(s.rect.topLeft(), s.after);
    }
    update();
    Q_EMIT modified();
    Q_EMIT changed();
}
void Canvas::setTool(Tool t)
{
    putDown();
    m_tool = t;
    updateCursor(mapFromGlobal(QCursor::pos()));
}
void Canvas::setZoom(qreal z, const QPointF &fixed)
{
    z = qBound(.125, z, 8.0);
    if (z == m_zoom)
        return;
    auto area = qobject_cast<QScrollArea *>(parentWidget() ? parentWidget()->parentWidget() : nullptr);
    const QPointF view = area ? QPointF(area->viewport()->width() / 2., area->viewport()->height() / 2.) : QPointF();
    const QPointF at = fixed.x() >= 0 ? fixed : toImage(area ? mapFrom(area->viewport(), view) : QPointF());
    m_zoom = z;
    resize(sizeHint());
    if (area) {
        const QPointF w = toWidget(QRectF(at, QSizeF())).topLeft() - view;
        area->horizontalScrollBar()->setValue(qRound(w.x()));
        area->verticalScrollBar()->setValue(qRound(w.y()));
    }
    if (m_text)
        m_text->setGeometry(toWidget(m_rect).toRect());
    update();
    Q_EMIT zoomed(z);
}

void Canvas::beginStroke()
{
    m_raw = QImage(m_img.size(), QImage::Format_ARGB32_Premultiplied);
    m_raw.fill(Qt::transparent);
    m_shown = m_tool == Tool::Brush && (m_brush == BrushKind::Crayon || m_brush == BrushKind::Pencil || m_brush == BrushKind::Watercolor) ? m_raw.copy() : QImage();
    m_dirty = QRect();
    m_opacity = m_tool != Tool::Brush ? 1 : m_brush == BrushKind::Marker ? .5 : m_brush == BrushKind::Watercolor ? .45 : 1;
    m_bristles.clear();
    if (m_brush == BrushKind::Oil) {
        auto r = QRandomGenerator::global();
        const int n = qBound(6, m_width * 2, 60);
        for (int i = 0; i < n; i++) {
            const qreal a = r->generateDouble() * 2 * M_PI, d = std::sqrt(r->generateDouble()) * m_width * 1.1;
            m_bristles << QPointF(std::cos(a) * d, std::sin(a) * d);
        }
    }
}
void Canvas::stroke(const QPointF &a, const QPointF &b, qreal pressure)
{
    const QColor col = m_tool == Tool::Eraser ? (m_second ? color1 : color2) : (m_second ? color2 : color1);
    qreal w = m_width;
    QPainter p(&m_raw);
    QRectF r = QRectF(a, QSizeF()).united(QRectF(b, QSizeF()));
    if (m_tool == Tool::Pencil) {
        p.setPen(QPen(col, w, Qt::SolidLine, w > 1 ? Qt::RoundCap : Qt::SquareCap, Qt::RoundJoin));
        const QPointF h(w > 1 ? 0 : -.5, w > 1 ? 0 : -.5);
        const QPoint x = QPointF(std::floor(a.x()), std::floor(a.y())).toPoint(), y = QPointF(std::floor(b.x()), std::floor(b.y())).toPoint();
        Q_UNUSED(h)
        x == y && w <= 1 ? p.drawPoint(x) : p.drawLine(x, y);
        if (x == y && w > 1)
            p.drawPoint(x);
    } else if (m_tool == Tool::Eraser) {
        // a square, as in Windows
        const qreal s = w;
        const int n = qMax(1, int(QLineF(a, b).length()));
        for (int i = 0; i <= n; i++) {
            const QPointF c = a + (b - a) * i / n;
            p.fillRect(QRectF(std::floor(c.x() - s / 2), std::floor(c.y() - s / 2), s, s), col);
        }
    } else {
        p.setRenderHint(QPainter::Antialiasing);
        switch (m_brush) {
        case BrushKind::Calligraphy1:
        case BrushKind::Calligraphy2: {
            const qreal n = w * 1.4 * (.4 + .6 * pressure), s = m_brush == BrushKind::Calligraphy1 ? 1 : -1;
            const QPointF d(n / 2, -s * n / 2), t(.6, s * .6);
            p.setPen(QPen(col, 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(col);
            QPainterPath q;
            q.setFillRule(Qt::WindingFill);
            q.addPolygon(QPolygonF({a - d - t, a + d - t, b + d + t, b - d + t}));
            p.drawPath(q);
            p.drawLine(b - d, b + d);
            w = n * 2;
            break;
        }
        case BrushKind::Airbrush: {
            auto g = QRandomGenerator::global();
            p.setRenderHint(QPainter::Antialiasing, false);
            p.setPen(Qt::NoPen);
            const qreal rad = w * 2.2 + 6;
            const int n = 14 + w * 3;
            for (int i = 0; i < n; i++) {
                const qreal t = g->generateDouble(), an = g->generateDouble() * 2 * M_PI, d = std::sqrt(g->generateDouble()) * rad;
                const QPointF c = a + (b - a) * t + QPointF(std::cos(an) * d, std::sin(an) * d);
                p.fillRect(QRectF(std::floor(c.x()), std::floor(c.y()), 1, 1), col);
            }
            w = rad * 2 + 4;
            break;
        }
        case BrushKind::Oil: {
            for (int i = 0; i < m_bristles.size(); i++) {
                const int v = (i * 37 % 41) - 20;
                QColor k = v > 0 ? col.lighter(100 + v) : col.darker(100 - v);
                k.setAlphaF(.75);
                p.setPen(QPen(k, 1 + i % 3 * .7, Qt::SolidLine, Qt::RoundCap));
                p.drawLine(a + m_bristles[i], b + m_bristles[i]);
            }
            w = w * 2.4 + 6;
            break;
        }
        case BrushKind::Marker: w *= 2; [[fallthrough]];
        case BrushKind::Watercolor:
            if (m_brush == BrushKind::Watercolor)
                w *= 2.6;
            [[fallthrough]];
        case BrushKind::Crayon:
            if (m_brush == BrushKind::Crayon)
                w = w * 1.5 + 2;
            [[fallthrough]];
        default:
            w *= m_brush == BrushKind::Marker ? 1 : .35 + .65 * pressure;
            p.setPen(QPen(col, w, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            a == b ? p.drawPoint(a) : p.drawLine(a, b);
        }
    }
    p.end();
    const QRect d = r.adjusted(-w - 3, -w - 3, w + 3, w + 3).toAlignedRect().intersected(m_img.rect());
    m_dirty |= d;
    if (!m_shown.isNull() && !d.isEmpty()) {
        QPainter q(&m_shown);
        q.setCompositionMode(QPainter::CompositionMode_Source);
        q.drawImage(d, m_raw, d);
        q.setCompositionMode(QPainter::CompositionMode_DestinationIn);
        q.setBrushOrigin(0, 0);
        q.fillRect(d, QBrush(grain(m_brush)));
    }
    update(toWidget(QRectF(d)).toAlignedRect().adjusted(-2, -2, 2, 2));
}
void Canvas::endStroke()
{
    m_spray.stop();
    if (m_raw.isNull())
        return;
    if (!m_dirty.isEmpty()) {
        const QImage before = m_img.copy(m_dirty);
        QPainter p(&m_img);
        p.setOpacity(m_opacity);
        p.drawImage(m_dirty, m_shown.isNull() ? m_raw : m_shown, m_dirty);
        p.end();
        push({m_dirty, before, m_img.copy(m_dirty), false});
    }
    m_raw = m_shown = QImage();
    update();
}

void Canvas::fill(const QPoint &at, const QColor &c)
{
    if (!m_img.rect().contains(at))
        return;
    const QImage before = m_img;
    m_img.detach();
    const int w = m_img.width(), h = m_img.height();
    const QRgb to = m_img.format() == QImage::Format_RGB32 ? (c.rgb() | 0xff000000) : qPremultiply(c.rgba());
    auto line = [this](int y) { return reinterpret_cast<QRgb *>(m_img.scanLine(y)); };
    const QRgb from = line(at.y())[at.x()];
    if (from == to)
        return;
    QRect d(at, QSize(1, 1));
    std::stack<QPoint> todo;
    todo.push(at);
    while (!todo.empty()) {
        const QPoint q = todo.top();
        todo.pop();
        QRgb *l = line(q.y());
        if (l[q.x()] != from)
            continue;
        int a = q.x(), b = q.x();
        while (a > 0 && l[a - 1] == from) a--;
        while (b < w - 1 && l[b + 1] == from) b++;
        for (int x = a; x <= b; x++) l[x] = to;
        d |= QRect(a, q.y(), b - a + 1, 1);
        for (int y : {q.y() - 1, q.y() + 1})
            if (y >= 0 && y < h) {
                const QRgb *n = line(y);
                for (int x = a; x <= b; x++)
                    if (n[x] == from && (x == a || n[x - 1] != from))
                        todo.push({x, y});
            }
    }
    // Soft edges: a pixel between the old color and a stronger neighbour becomes the same mixture with the new color.
    auto old = [&before](int x, int y) { return reinterpret_cast<const QRgb *>(before.constScanLine(y))[x]; };
    auto far = [from](QRgb k) { return qMax(qMax(qAbs(qRed(k) - qRed(from)), qAbs(qGreen(k) - qGreen(from))), qMax(qAbs(qBlue(k) - qBlue(from)), qAbs(qAlpha(k) - qAlpha(from)))); };
    d = d.adjusted(-1, -1, 1, 1) & m_img.rect();
    for (int y = d.top(); y <= d.bottom(); y++)
        for (int x = d.left(); x <= d.right(); x++) {
            const QRgb k = old(x, y);
            if (k == from)
                continue;
            bool edge = false;
            QRgb strong = k;
            for (int j = qMax(0, y - 1); j <= qMin(h - 1, y + 1); j++)
                for (int i = qMax(0, x - 1); i <= qMin(w - 1, x + 1); i++) {
                    const QRgb o = old(i, j);
                    edge |= o == from && line(j)[i] == to;
                    if (far(o) > far(strong)) strong = o;
                }
            const int a = far(k), b = far(strong);
            if (!edge || b - a < 12)
                continue;
            auto mix = [a, b](int n, int s) { return n + (s - n) * a / b; };
            line(y)[x] = qRgba(mix(qRed(to), qRed(strong)), mix(qGreen(to), qGreen(strong)), mix(qBlue(to), qBlue(strong)), mix(qAlpha(to), qAlpha(strong)));
        }
    commit(d, before);
    update();
}

QList<QRectF> Canvas::handles() const
{
    const QRectF r = toWidget(m_rect);
    QList<QRectF> l;
    for (const QPointF &p : {r.topLeft(), QPointF(r.center().x(), r.top()), r.topRight(), QPointF(r.right(), r.center().y()), r.bottomRight(), QPointF(r.center().x(), r.bottom()), r.bottomLeft(), QPointF(r.left(), r.center().y())})
        l << QRectF(p.x() - 3, p.y() - 3, 6, 6);
    return l;
}
int Canvas::handleAt(const QPointF &w) const
{
    if (!m_floating)
        return -1;
    if (!m_points.isEmpty()) {
        for (int i = 0; i < m_points.size(); i++)
            if (QRectF(toWidget(QRectF(m_points[i], QSizeF())).topLeft() - QPointF(6, 6), QSizeF(12, 12)).contains(w))
                return 10 + i;
    } else {
        const auto l = handles();
        for (int i = 0; i < 8; i++)
            if (l[i].adjusted(-3, -3, 3, 3).contains(w))
                return i;
    }
    return toWidget(m_rect).adjusted(-2, -2, 2, 2).contains(w) ? 8 : -1;
}

void Canvas::floatImage(const QImage &img, const QRectF &r)
{
    putDown();
    m_kind = Tool::SelectRect;
    m_sel = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    m_sel.setDevicePixelRatio(1);
    m_rect = r, m_selPath = {}, m_points.clear();
    m_mirrorX = m_mirrorY = false;
    m_floating = true, m_lifted = true;
    m_beforeLift = m_img;
    m_ants.start();
    update();
    Q_EMIT sizing(m_rect.size().toSize());
    Q_EMIT changed();
}
void Canvas::paste(const QImage &img)
{
    if (img.isNull())
        return;
    // the sheet grows when the picture is larger
    putDown();
    if (img.width() > m_img.width() || img.height() > m_img.height()) {
        QImage n(m_img.size().expandedTo(img.size()), m_img.format());
        n.fill(color2);
        QPainter p(&n);
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.drawImage(0, 0, m_img);
        p.end();
        replace(n);
    }
    QPointF at(0, 0);
    if (auto v = parentWidget()) {
        const QPointF q = toImage(mapFrom(v, QPointF(0, 0)));
        at = {qMax(0., std::ceil(q.x())), qMax(0., std::ceil(q.y()))};
    }
    m_tool = Tool::SelectRect;
    floatImage(img, QRectF(at, img.size()));
}
void Canvas::selectAll()
{
    putDown();
    m_tool = Tool::SelectRect;
    m_kind = Tool::SelectRect, m_rect = QRectF(m_img.rect()), m_sel = m_img.convertToFormat(QImage::Format_ARGB32_Premultiplied), m_selPath = {}, m_points.clear();
    m_floating = true, m_lifted = false;
    m_mirrorX = m_mirrorY = false;
    m_ants.start();
    update();
    Q_EMIT sizing(m_img.size());
    Q_EMIT changed();
}
QImage Canvas::selected() const
{
    if (!hasSelection())
        return {};
    return m_sel.size() == m_rect.size().toSize() ? m_sel : m_sel.scaled(m_rect.size().toSize(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}
void Canvas::removeSelection()
{
    if (!m_floating)
        return;
    if (m_kind == Tool::SelectRect && !m_lifted) {
        const QImage before = m_img;
        QPainter p(&m_img);
        m_selPath.isEmpty() ? p.fillRect(m_rect, color2) : p.fillPath(m_selPath, color2);
        p.end();
        m_floating = false;
        commit(m_rect.toAlignedRect(), before);
    } else if (m_lifted && m_beforeLift.constBits() != m_img.constBits()) {
        m_floating = false;
        commit(m_img.rect(), m_beforeLift);
    }
    delete m_text;
    m_floating = false, m_lifted = false;
    m_ants.stop();
    update();
    Q_EMIT sizing({});
    Q_EMIT changed();
}
void Canvas::invertSelection()
{
    if (!hasSelection())
        return selectAll();
    QPainterPath all, in = m_selPath;
    if (in.isEmpty())
        in.addRect(m_rect);
    putDown();
    all.addRect(m_img.rect());
    const QPainterPath q = all.subtracted(in);
    QImage s(m_img.size(), QImage::Format_ARGB32_Premultiplied);
    s.fill(Qt::transparent);
    QPainter p(&s);
    p.setClipPath(q);
    p.drawImage(0, 0, m_img);
    p.end();
    m_kind = Tool::SelectRect, m_tool = Tool::SelectRect, m_rect = QRectF(m_img.rect()), m_sel = s, m_selPath = q, m_points.clear();
    m_floating = true, m_lifted = false;
    m_ants.start();
    update();
    Q_EMIT changed();
}
void Canvas::crop()
{
    if (!hasSelection())
        return;
    QImage s = selected();
    if (!m_selPath.isEmpty()) {
        QImage n(s.size(), QImage::Format_RGB32);
        n.fill(color2);
        QPainter(&n).drawImage(0, 0, s);
        s = n;
    }
    if (m_lifted)
        m_img = m_beforeLift;
    m_floating = false, m_lifted = false;
    m_ants.stop();
    replace(m_img.format() == QImage::Format_RGB32 ? s.convertToFormat(QImage::Format_RGB32) : s);
    Q_EMIT sizing({});
}
void Canvas::turn(int degrees)
{
    const QTransform t = QTransform().rotate(degrees);
    if (hasSelection()) {
        if (!m_lifted)
            press(m_rect.center(), Qt::NoButton, {}, 1); // lifts the pixels
        m_sel = selected().transformed(t);
        m_rect = QRectF(m_rect.topLeft(), QSizeF(m_sel.size()));
        m_selPath = {};
        update();
    } else
        replace(m_img.transformed(t));
}
void Canvas::flip(bool horizontal)
{
    if (hasSelection()) {
        if (!m_lifted)
            press(m_rect.center(), Qt::NoButton, {}, 1);
        m_sel = m_sel.flipped(horizontal ? Qt::Horizontal : Qt::Vertical);
        m_selPath = {};
        update();
    } else
        replace(m_img.flipped(horizontal ? Qt::Horizontal : Qt::Vertical));
}
void Canvas::resizeImage(const QSize &size, qreal sx, qreal sy)
{
    const auto work = [&](const QImage &in) {
        QImage i = in.size() == size ? in : in.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        if (sx != 0 || sy != 0) {
            const QTransform t = QTransform().shear(std::tan(sx * M_PI / 180), std::tan(sy * M_PI / 180));
            const QRectF b = t.mapRect(QRectF(i.rect()));
            QImage n(b.size().toSize(), i.format());
            n.fill(color2);
            QPainter p(&n);
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            p.translate(-b.topLeft());
            p.setTransform(t, true);
            p.drawImage(0, 0, i);
            p.end();
            i = n;
        }
        return i;
    };
    if (hasSelection()) {
        if (!m_lifted)
            press(m_rect.center(), Qt::NoButton, {}, 1);
        m_sel = work(selected());
        m_rect = QRectF(m_rect.topLeft(), QSizeF(m_sel.size()));
        update();
    } else
        replace(work(m_img));
}

void Canvas::paintShape(QPainter *p) const
{
    p->setRenderHint(QPainter::Antialiasing);
    const auto brush = [this](int kind, QColor c) -> QBrush {
        if (kind == 2) { // crayon
            QImage g = grain(BrushKind::Crayon).copy();
            QPainter q(&g);
            q.setCompositionMode(QPainter::CompositionMode_SourceIn);
            q.fillRect(g.rect(), c);
            return QBrush(g);
        }
        if (kind > 2)
            c.setAlphaF(.5);
        return kind ? QBrush(c) : QBrush(Qt::NoBrush);
    };
    QPen pen(brush(m_outline, m_second ? color2 : color1), m_width, Qt::SolidLine, Qt::RoundCap, m_points.isEmpty() ? Qt::MiterJoin : Qt::RoundJoin);
    p->setPen(m_outline ? pen : QPen(Qt::NoPen));
    p->setBrush(brush(m_fill, m_second ? color1 : color2));
    if (m_shape == ShapeLine && m_points.size() > 1) {
        p->setBrush(Qt::NoBrush);
        p->drawLine(m_points[0], m_points[1]);
    } else if (m_shape == ShapeCurve && m_points.size() > 1) {
        QPainterPath q(m_points[0]);
        m_points.size() == 2 ? q.lineTo(m_points[1]) : m_points.size() == 3 ? q.quadTo(m_points[2], m_points[1]) : q.cubicTo(m_points[2], m_points[3], m_points[1]);
        p->setBrush(Qt::NoBrush);
        p->drawPath(q);
    } else if (m_shape == ShapePolygon && m_points.size() > 1) {
        m_closed ? p->drawPolygon(QPolygonF(m_points)) : p->drawPolyline(QPolygonF(m_points));
    } else if (!shapes()[m_shape].path.isEmpty()) {
        QRectF r = m_rect;
        if (m_outline)
            r.adjust(m_width / 2., m_width / 2., -m_width / 2., -m_width / 2.);
        if (r.width() <= 0 || r.height() <= 0)
            return;
        QTransform t;
        t.translate(r.x(), r.y()).scale(r.width(), r.height());
        if (m_mirrorX) t.translate(1, 0).scale(-1, 1);
        if (m_mirrorY) t.translate(0, 1).scale(1, -1);
        const QPainterPath q = m_shape == 4 ? [&] { QPainterPath k; const qreal d = qMin(r.width(), r.height()) * .18; k.addRoundedRect(r, d, d); return k; }() : t.map(shapes()[m_shape].path);
        p->drawPath(q);
    }
}
void Canvas::putDown()
{
    if (!m_floating)
        return;
    m_floating = false;
    m_ants.stop();
    if (m_kind == Tool::SelectRect) {
        if (m_lifted) {
            const QImage before = m_beforeLift;
            QPainter p(&m_img);
            p.setRenderHint(QPainter::SmoothPixmapTransform, m_sel.size() != m_rect.size().toSize());
            QImage s = m_sel;
            if (m_transparent) {
                const QRgb key = color2.rgb() & 0xffffff;
                for (int y = 0; y < s.height(); y++)
                    for (QRgb *l = reinterpret_cast<QRgb *>(s.scanLine(y)), *e = l + s.width(); l < e; l++)
                        if ((*l & 0xffffff) == key)
                            *l = 0;
            }
            p.drawImage(m_rect, s);
            p.end();
            m_beforeLift = QImage();
            commit(m_img.rect(), before);
        }
    } else if (m_kind == Tool::Text && m_text) {
        QTextDocument *d = m_text->document();
        if (!d->isEmpty()) {
            const QImage before = m_img;
            QPainter p(&m_img);
            if (textOpaque)
                p.fillRect(m_rect, color2);
            p.setRenderHint(QPainter::TextAntialiasing);
            p.setClipRect(m_rect);
            p.translate(m_rect.topLeft());
            // the text was laid out in the size on the screen
            p.scale(1 / m_zoom, 1 / m_zoom);
            d->drawContents(&p);
            p.end();
            commit(m_rect.toAlignedRect(), before);
        }
        m_text->deleteLater();
        m_text = nullptr;
    } else if (m_kind == Tool::Shape) {
        const QImage before = m_img;
        QPainter p(&m_img);
        paintShape(&p);
        p.end();
        commit(m_rect.adjusted(-m_width * 3, -m_width * 3, m_width * 3, m_width * 3).toAlignedRect(), before);
    }
    m_lifted = false;
    m_points.clear();
    update();
    Q_EMIT sizing({});
    Q_EMIT changed();
}
void Canvas::restyle()
{
    if (m_text) {
        QPalette q = m_text->palette();
        QColor bg = color2;
        if (!textOpaque)
            bg.setAlpha(0);
        q.setColor(QPalette::Base, bg);
        m_text->setPalette(q);
        QTextCharFormat f;
        f.setForeground(color1);
        m_text->mergeCurrentCharFormat(f);
    }
    update();
}
void Canvas::startText(const QRectF &r)
{
    m_rect = r, m_kind = Tool::Text, m_floating = true, m_points.clear();
    m_text = new QTextEdit(this);
    m_text->setFrameShape(QFrame::NoFrame);
    m_text->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_text->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_text->document()->setDocumentMargin(2);
    m_text->setGeometry(toWidget(r).toRect());
    m_text->viewport()->setAutoFillBackground(true);
    m_text->installEventFilter(this);
    m_text->show();
    m_text->setFocus();
    connect(m_text->document(), &QTextDocument::contentsChanged, this, [this] {
        if (!m_text)
            return;
        // the box grows with the text
        const qreal h = m_text->document()->size().height() / m_zoom;
        if (h > m_rect.height())
            m_rect.setHeight(h), m_text->setGeometry(toWidget(m_rect).toRect()), update();
    });
    restyle();
    update();
    Q_EMIT changed();
}
bool Canvas::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_text && e->type() == QEvent::KeyPress && static_cast<QKeyEvent *>(e)->key() == Qt::Key_Escape) {
        putDown();
        return true;
    }
    return QWidget::eventFilter(o, e);
}

void Canvas::press(const QPointF &p, Qt::MouseButton b, Qt::KeyboardModifiers mod, qreal pressure)
{
    const QPointF w = toWidget(QRectF(p, QSizeF())).topLeft();
    const auto lift = [&] {
        if (m_kind != Tool::SelectRect || m_lifted)
            return;
        m_beforeLift = m_img;
        QPainter q(&m_img);
        m_selPath.isEmpty() ? q.fillRect(m_rect, color2) : q.fillPath(m_selPath, color2);
        m_lifted = true;
        m_selPath = {};
    };
    if (b == Qt::NoButton)
        return lift();
    if (m_down) // the other button cancels
        return;
    m_second = b == Qt::RightButton;
    if (m_floating) {
        const int h = handleAt(w);
        if (m_kind == Tool::Shape && m_shape == ShapePolygon && !m_closed) { // the next corner
            if (QLineF(p, m_points.first()).length() * m_zoom < 9 && m_points.size() > 2)
                m_closed = true;
            else {
                m_points << p;
                m_grab = 10 + m_points.size() - 1, m_down = true;
            }
            m_rect = QPolygonF(m_points).boundingRect();
            return update();
        }
        if (m_kind == Tool::Shape && m_shape == ShapeCurve && m_points.size() < 4 && h < 10) { // bends
            m_points << p;
            m_grab = 10 + m_points.size() - 1, m_down = true;
            m_rect = QPolygonF(m_points).boundingRect();
            return update();
        }
        if (h >= 0) {
            if (mod & Qt::ControlModifier && m_kind == Tool::SelectRect && h == 8) { // leaves a copy behind
                if (!m_lifted)
                    m_beforeLift = m_img, m_lifted = true, m_selPath = {};
                else {
                    QPainter q(&m_img);
                    q.drawImage(m_rect, m_sel);
                }
            }
            lift();
            m_grab = h, m_grabRect = m_rect, m_grabPos = p, m_down = true;
            return;
        }
        putDown();
        if (m_tool == Tool::Text)
            return;
    }
    // the edge of the sheet
    if (m_paper >= 0) {
        m_paperSize = m_img.size();
        m_down = true;
        return;
    }
    m_start = m_last = p;
    switch (m_tool) {
    case Tool::Fill: return fill(QPoint(std::floor(p.x()), std::floor(p.y())), m_second ? color2 : color1);
    case Tool::Picker:
        if (m_img.rect().contains(p.toPoint())) {
            Q_EMIT picked(m_img.pixelColor(QPoint(std::floor(p.x()), std::floor(p.y()))), m_second);
            Q_EMIT toolDone();
        }
        return;
    case Tool::Magnifier: return setZoom(m_second ? m_zoom / 2 : m_zoom * 2, p);
    case Tool::Pencil:
    case Tool::Eraser:
    case Tool::Brush:
        m_down = true;
        beginStroke();
        stroke(p, p, pressure);
        if (m_tool == Tool::Brush && m_brush == BrushKind::Airbrush)
            m_spray.start();
        return;
    case Tool::Shape:
        m_kind = Tool::Shape, m_closed = false, m_mirrorX = m_mirrorY = false;
        m_points.clear();
        if (m_shape == ShapeLine || m_shape == ShapeCurve || m_shape == ShapePolygon)
            m_points = {p, p};
        m_rect = QRectF(p, QSizeF());
        m_floating = true, m_down = true, m_grab = m_points.isEmpty() ? 9 : 11;
        return;
    case Tool::Text:
    case Tool::SelectRect:
        m_kind = m_tool, m_rect = QRectF(p, QSizeF()), m_selPath = {}, m_points.clear();
        m_down = true, m_grab = 9;
        return;
    case Tool::SelectFree:
        m_selPath = QPainterPath(p);
        m_points.clear();
        m_down = true, m_grab = 9;
        return;
    }
}
void Canvas::move(const QPointF &p, Qt::KeyboardModifiers mod, qreal pressure)
{
    if (!m_down)
        return;
    const bool shift = mod & Qt::ShiftModifier;
    if (m_paper >= 0) {
        if (m_paper != 1) m_paperSize.setWidth(qBound(1, qRound(p.x()), 20000));
        if (m_paper != 0) m_paperSize.setHeight(qBound(1, qRound(p.y()), 20000));
        update();
        return Q_EMIT sizing(m_paperSize);
    }
    if (!m_raw.isNull()) {
        QPointF to = p;
        if (shift) // straight lines
            to = std::abs(p.x() - m_start.x()) > std::abs(p.y() - m_start.y()) ? QPointF(p.x(), m_start.y()) : QPointF(m_start.x(), p.y());
        stroke(m_last, to, pressure);
        m_last = to;
        return;
    }
    if (m_tool == Tool::SelectFree && m_grab == 9) {
        m_selPath.lineTo(p);
        return update();
    }
    if (m_grab >= 10) {
        QPointF q = p;
        if (shift && m_points.size() > 1) { // steps of 45 degrees
            const QPointF o = m_points[m_grab == 10 ? 1 : m_grab - 11];
            const QLineF l(o, p);
            q = o + QPointF(std::cos(qRound(l.angle() / 45) * 45 * M_PI / 180), -std::sin(qRound(l.angle() / 45) * 45 * M_PI / 180)) * l.length();
        }
        m_points[m_grab - 10] = q;
        m_rect = QPolygonF(m_points).boundingRect();
        update();
        return Q_EMIT sizing(m_rect.size().toSize());
    }
    if (m_grab == 8) {
        const QPointF d = p - m_grabPos, step(std::round(d.x()), std::round(d.y()));
        const QPointF old = m_rect.topLeft();
        m_rect.moveTopLeft(m_grabRect.topLeft() + step);
        for (QPointF &q : m_points)
            q += m_rect.topLeft() - old;
        if (m_text)
            m_text->setGeometry(toWidget(m_rect).toRect());
        return update();
    }
    QRectF r;
    if (m_grab == 9) {
        QPointF q = p;
        if (shift) {
            const qreal s = qMax(std::abs(p.x() - m_start.x()), std::abs(p.y() - m_start.y()));
            q = m_start + QPointF(p.x() < m_start.x() ? -s : s, p.y() < m_start.y() ? -s : s);
        }
        r = QRectF(m_start, q).normalized();
        m_mirrorX = q.x() < m_start.x(), m_mirrorY = q.y() < m_start.y();
    } else {
        r = m_grabRect;
        if (m_grab == 0 || m_grab == 6 || m_grab == 7) r.setLeft(qMin(p.x(), r.right() - 1));
        if (m_grab >= 2 && m_grab <= 4) r.setRight(qMax(p.x(), r.left() + 1));
        if (m_grab <= 2) r.setTop(qMin(p.y(), r.bottom() - 1));
        if (m_grab >= 4 && m_grab <= 6) r.setBottom(qMax(p.y(), r.top() + 1));
        if (shift && m_grab % 2 == 0) {
            const qreal k = m_grabRect.width() / m_grabRect.height();
            const qreal wd = qMax(r.width(), r.height() * k);
            if (m_grab == 0 || m_grab == 6) r.setLeft(r.right() - wd); else r.setRight(r.left() + wd);
            if (m_grab <= 2) r.setTop(r.bottom() - wd / k); else r.setBottom(r.top() + wd / k);
        }
    }
    r = QRectF(QPointF(std::round(r.left()), std::round(r.top())), QPointF(std::round(r.right()), std::round(r.bottom())));
    if (m_kind == Tool::SelectRect && m_grab == 9)
        r = r.intersected(QRectF(m_img.rect()));
    m_rect = r;
    if (m_text)
        m_text->setGeometry(toWidget(m_rect).toRect());
    update();
    Q_EMIT sizing(m_rect.size().toSize());
}
void Canvas::release(const QPointF &p, Qt::KeyboardModifiers mod)
{
    Q_UNUSED(mod)
    if (!m_down)
        return;
    m_down = false;
    if (m_paper >= 0) {
        const QSize s = m_paperSize;
        m_paper = -1;
        if (s != m_img.size()) {
            QImage n(s, m_img.format());
            n.fill(color2);
            QPainter q(&n);
            q.setCompositionMode(QPainter::CompositionMode_Source);
            q.drawImage(0, 0, m_img);
            q.end();
            replace(n);
        }
        return Q_EMIT sizing({});
    }
    if (!m_raw.isNull())
        return endStroke();
    const int grab = m_grab;
    m_grab = -1;
    if (m_tool == Tool::SelectFree && grab == 9) {
        m_selPath.closeSubpath();
        const QRect b = m_selPath.boundingRect().toAlignedRect().intersected(m_img.rect());
        if (b.width() < 2 || b.height() < 2) {
            m_selPath = {};
            return update();
        }
        QImage s(b.size(), QImage::Format_ARGB32_Premultiplied);
        s.fill(Qt::transparent);
        QPainter q(&s);
        q.translate(-b.topLeft());
        q.setClipPath(m_selPath);
        q.drawImage(0, 0, m_img);
        q.end();
        m_kind = Tool::SelectRect, m_rect = b, m_sel = s, m_floating = true, m_lifted = false;
        m_mirrorX = m_mirrorY = false;
        m_ants.start();
    } else if (m_kind == Tool::SelectRect && grab == 9) {
        if (m_rect.width() < 1 || m_rect.height() < 1) {
            m_floating = false;
            Q_EMIT sizing({});
        } else {
            m_sel = m_img.copy(m_rect.toRect()).convertToFormat(QImage::Format_ARGB32_Premultiplied);
            m_floating = true, m_lifted = false;
            m_mirrorX = m_mirrorY = false;
            m_ants.start();
        }
    } else if (m_kind == Tool::Text && grab == 9) {
        QRectF r = m_rect;
        const QFontMetrics fm(font());
        if (r.width() < 20) r.setWidth(180 / m_zoom);
        if (r.height() < fm.height()) r.setHeight((fm.height() + 6) / m_zoom);
        startText(r);
    } else if (m_kind == Tool::Shape && grab == 9 && m_rect.width() < 2 && m_rect.height() < 2)
        m_floating = false;
    else if (m_kind == Tool::Shape && m_points.size() == 2 && QLineF(m_points[0], m_points[1]).length() < 1)
        m_floating = false, m_points.clear();
    else if (m_kind == Tool::Shape && m_shape == ShapePolygon && !m_closed && m_points.size() > 3 && QLineF(p, m_points.first()).length() * m_zoom < 9)
        m_points.removeLast(), m_closed = true;
    update();
    Q_EMIT changed();
}

void Canvas::mousePressEvent(QMouseEvent *e)
{
    if (e->source() != Qt::MouseEventNotSynthesized && m_tablet)
        return;
    if (e->button() == Qt::LeftButton || e->button() == Qt::RightButton) {
        updateCursor(e->position());
        press(toImage(e->position()), e->button(), e->modifiers(), 1);
    }
}
void Canvas::mouseMoveEvent(QMouseEvent *e)
{
    if (m_tablet)
        return;
    const QPointF p = toImage(e->position());
    Q_EMIT cursorAt(m_img.rect().contains(p.toPoint()) ? QPoint(std::floor(p.x()), std::floor(p.y())) : QPoint(-1, -1));
    if (m_down)
        move(p, e->modifiers(), 1);
    else
        updateCursor(e->position());
}
void Canvas::mouseReleaseEvent(QMouseEvent *e)
{
    if (!m_tablet)
        release(toImage(e->position()), e->modifiers());
}
void Canvas::mouseDoubleClickEvent(QMouseEvent *e)
{
    if (m_floating && m_kind == Tool::Shape && m_shape == ShapePolygon && !m_closed) {
        m_closed = true, m_down = false;
        update();
    } else
        mousePressEvent(e);
}
void Canvas::tabletEvent(QTabletEvent *e)
{
    // the pen: pressure, and the other end erases
    const QPointF p = toImage(e->position());
    static Tool before = Tool::Pencil;
    switch (e->type()) {
    case QEvent::TabletPress:
        m_tablet = true;
        before = m_tool;
        if (e->pointerType() == QPointingDevice::PointerType::Eraser)
            m_tool = Tool::Eraser;
        updateCursor(e->position());
        press(p, e->button() == Qt::RightButton ? Qt::RightButton : Qt::LeftButton, e->modifiers(), qMax(.05, e->pressure()));
        break;
    case QEvent::TabletMove:
        Q_EMIT cursorAt(p.toPoint());
        m_down ? move(p, e->modifiers(), qMax(.05, e->pressure())) : updateCursor(e->position());
        break;
    case QEvent::TabletRelease:
        release(p, e->modifiers());
        m_tablet = false;
        if (e->pointerType() == QPointingDevice::PointerType::Eraser)
            m_tool = before;
        break;
    default: break;
    }
    e->accept();
}
void Canvas::leaveEvent(QEvent *) { Q_EMIT cursorAt({-1, -1}); }
void Canvas::keyPressEvent(QKeyEvent *e)
{
    if (m_floating && m_kind != Tool::Text) {
        const QPointF d = e->key() == Qt::Key_Left ? QPointF(-1, 0) : e->key() == Qt::Key_Right ? QPointF(1, 0) : e->key() == Qt::Key_Up ? QPointF(0, -1) : e->key() == Qt::Key_Down ? QPointF(0, 1) : QPointF();
        if (!d.isNull()) {
            press(m_rect.center(), Qt::NoButton, {}, 1);
            m_rect.translate(d);
            for (QPointF &p : m_points)
                p += d;
            return update();
        }
        if (e->key() == Qt::Key_Delete)
            return removeSelection();
        if (e->key() == Qt::Key_Escape || e->key() == Qt::Key_Return)
            return putDown();
    }
    QWidget::keyPressEvent(e);
}
void Canvas::updateCursor(const QPointF &w)
{
    static const auto symbol = [](Tool t) {
        static QHash<int, QCursor> cache;
        if (cache.contains(int(t)))
            return cache[int(t)];
        const char *n = t == Tool::Fill ? "fill-color" : t == Tool::Picker ? "color-picker" : "page-zoom";
        const QPixmap x = QIcon::fromTheme(n).pixmap(QSize(24, 24), qApp->devicePixelRatio());
        const QCursor c = t == Tool::Fill ? QCursor(x, 20, 20) : t == Tool::Picker ? QCursor(x, 2, 22) : QCursor(x, 10, 10);
        return cache[int(t)] = c;
    };
    const int h = handleAt(w);
    m_paper = -1;
    if (!m_down && h < 0) { // the sheet's own handles
        const QRectF r = toWidget(QRectF(m_img.rect()));
        const QRectF k[] = {{r.right() - 1, r.center().y() - 5, 10, 10}, {r.center().x() - 5, r.bottom() - 1, 10, 10}, {r.right() - 1, r.bottom() - 1, 10, 10}};
        for (int i = 0; i < 3; i++)
            if (k[i].contains(w))
                m_paper = i;
    }
    if (m_paper >= 0)
        return setCursor(m_paper == 0 ? Qt::SizeHorCursor : m_paper == 1 ? Qt::SizeVerCursor : Qt::SizeFDiagCursor);
    if (h >= 0 && h < 8) {
        const Qt::CursorShape s[] = {Qt::SizeFDiagCursor, Qt::SizeVerCursor, Qt::SizeBDiagCursor, Qt::SizeHorCursor};
        return setCursor(s[h % 4]);
    }
    if (h >= 8)
        return setCursor(Qt::SizeAllCursor);
    if (m_tool == Tool::Eraser) {
        const int s = qBound(4, int(m_width * m_zoom), 200);
        QPixmap x(s, s);
        x.fill(color2);
        QPainter p(&x);
        p.drawRect(0, 0, s - 1, s - 1);
        p.end();
        return setCursor(QCursor(x, s / 2, s / 2));
    }
    if (m_tool == Tool::Fill || m_tool == Tool::Picker || m_tool == Tool::Magnifier)
        return setCursor(symbol(m_tool));
    setCursor(m_tool == Tool::Text ? Qt::IBeamCursor : Qt::CrossCursor);
}

void Canvas::paintEvent(QPaintEvent *e)
{
    QPainter p(this);
    const QRectF paper = toWidget(QRectF(m_img.rect()));
    // shadow of the sheet
    for (int i = 0; i < 4; i++)
        p.fillRect(paper.translated(1 + i * .5, 1 + i * .5).adjusted(1, 1, i, i), QColor(20, 40, 80, 22));
    p.save();
    p.setClipRect(paper.intersected(QRectF(e->rect())));
    if (m_img.format() != QImage::Format_RGB32) {
        QPixmap t(16, 16);
        t.fill(Qt::white);
        QPainter q(&t);
        q.fillRect(0, 0, 8, 8, QColor(0xdddddd)), q.fillRect(8, 8, 8, 8, QColor(0xdddddd));
        q.end();
        p.drawTiledPixmap(paper, t);
    }
    p.setRenderHint(QPainter::SmoothPixmapTransform, m_zoom < 1);
    p.translate(Margin, Margin);
    p.scale(m_zoom, m_zoom);
    const QRectF part = QRectF(toImage(e->rect().topLeft()), toImage(e->rect().bottomRight() + QPoint(1, 1))).adjusted(-2, -2, 2, 2).toAlignedRect().intersected(m_img.rect());
    p.drawImage(part, m_img, part);
    if (!m_raw.isNull()) {
        p.setOpacity(m_opacity);
        p.drawImage(part, m_shown.isNull() ? m_raw : m_shown, part);
        p.setOpacity(1);
    }
    if (m_floating) {
        if (m_kind == Tool::SelectRect && m_lifted)
            p.drawImage(m_rect, m_sel);
        else if (m_kind == Tool::Shape)
            paintShape(&p);
    }
    p.restore();
    if (grid && m_zoom >= 1) {
        const qreal step = m_zoom >= 4 ? 1 : 10;
        p.setPen(QColor(120, 140, 170, 110));
        for (qreal x = step; x < m_img.width(); x += step)
            p.drawLine(QPointF(Margin + x * m_zoom, Margin), QPointF(Margin + x * m_zoom, paper.bottom()));
        for (qreal y = step; y < m_img.height(); y += step)
            p.drawLine(QPointF(Margin, Margin + y * m_zoom), QPointF(paper.right(), Margin + y * m_zoom));
    }
    const auto dashed = [&](const QPainterPath &q) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(Qt::white, 1));
        p.drawPath(q);
        QPen k(QColor(0x1e5fae), 1, Qt::CustomDashLine);
        k.setDashPattern({4, 4});
        k.setDashOffset(m_antsPhase % 8);
        p.setPen(k);
        p.drawPath(q);
    };
    const auto knob = [&](const QRectF &r) {
        p.setPen(QColor(0x44608a));
        p.setBrush(Qt::white);
        p.drawRect(r.adjusted(.5, .5, -.5, -.5));
    };
    if (m_down && m_paper >= 0) {
        QPainterPath q;
        q.addRect(toWidget(QRectF(QPointF(), QSizeF(m_paperSize))));
        dashed(q);
    } else if (m_down && m_grab == 9 && m_tool == Tool::SelectFree) {
        dashed(QTransform().translate(Margin, Margin).scale(m_zoom, m_zoom).map(m_selPath));
    } else if (m_floating || (m_down && m_grab == 9 && m_kind != Tool::Shape)) {
        QPainterPath q;
        if (m_points.isEmpty()) {
            if (!m_selPath.isEmpty() && m_kind == Tool::SelectRect)
                q = QTransform().translate(Margin, Margin).scale(m_zoom, m_zoom).map(m_selPath);
            else
                q.addRect(toWidget(m_rect).translated(.5, .5));
            if (!(m_kind == Tool::Shape && m_down && m_grab == 9))
                dashed(q);
            if (!m_down)
                for (const QRectF &r : handles())
                    knob(r);
        } else if (!m_down)
            for (const QPointF &c : std::as_const(m_points)) {
                const QPointF w = toWidget(QRectF(c, QSizeF())).topLeft();
                knob(QRectF(w.x() - 3, w.y() - 3, 6, 6));
            }
    }
    for (const QPointF &c : {QPointF(paper.right() + 3, paper.center().y()), QPointF(paper.center().x(), paper.bottom() + 3), QPointF(paper.right() + 3, paper.bottom() + 3)})
        knob(QRectF(c.x() - 3, c.y() - 3, 6, 6));
}
