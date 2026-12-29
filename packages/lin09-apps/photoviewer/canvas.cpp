// SPDX-License-Identifier: GPL-2.0-or-later
#include "canvas.h"
#include "app.h"
#include "look.h"
#include <QColorSpace>
#include <QFileInfo>
#include <QImageReader>
#include <QMouseEvent>
#include <QMovie>
#include <QPainter>
#include <QPointer>
#include <QThreadPool>
#include <QTimer>
#include <QTouchEvent>
#include <cmath>

using namespace Lin09;
using Look::c;

Picture readPicture(const QString &file)
{
    Picture p;
    p.changed = QFileInfo(file).lastModified().toMSecsSinceEpoch();
    QImageReader::setAllocationLimit(2048);
    QImageReader r(file);
    r.setAutoTransform(true);
    r.setDecideFormatFromContent(true);
    p.moves = r.supportsAnimation() && r.imageCount() > 1;
    if (r.format().startsWith("svg")) { // drawings have no size of their own
        const auto s = r.size();
        if (s.isValid() && qMax(s.width(), s.height()) < 2400)
            r.setScaledSize(s.scaled(2400, 2400, Qt::KeepAspectRatio));
    }
    auto i = r.read();
    if (i.isNull()) {
        p.why = !QFileInfo::exists(file) ? QStringLiteral("The file is no longer there.") : !QFileInfo(file).isReadable() ? QStringLiteral("You don't have permission to open this file.") : r.errorString();
        return p;
    }
    if (i.colorSpace().isValid() && i.colorSpace() != QColorSpace(QColorSpace::SRgb))
        i.convertToColorSpace(QColorSpace::SRgb);
    i = i.convertToFormat(i.hasAlphaChannel() ? QImage::Format_ARGB32_Premultiplied : QImage::Format_RGB32);
    i.setDevicePixelRatio(1);
    p.levels << i;
    while (qMin(i.width(), i.height()) > 400) {
        i = i.scaled(i.width() / 2, i.height() / 2, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        p.levels << i;
    }
    return p;
}

Canvas::Canvas(QWidget *parent) : QWidget(parent)
{
    setMouseTracking(true);
    setMinimumSize(240, 160);
    setAttribute(Qt::WA_AcceptTouchEvents);
    setContextMenuPolicy(Qt::CustomContextMenu);
    m_way.setEasingCurve(QEasingCurve::OutCubic);
    connect(&m_way, &QVariantAnimation::finished, this, [this] { hand(), Q_EMIT zoomChanged(); });
}

void Canvas::ask(const QString &file)
{
    if (m_cache.contains(file) || m_asked.contains(file))
        return;
    m_asked << file;
    QThreadPool::globalInstance()->start([file, me = QPointer(this)] {
        auto p = readPicture(file);
        QMetaObject::invokeMethod(qApp, [me, file, p] {
            if (me)
                me->take(file, p);
        }, Qt::QueuedConnection);
    });
}

void Canvas::load(const QString &file, const QStringList &neighbours)
{
    m_file = file;
    // the last few stay in memory
    for (const auto &f : m_cache.keys())
        if (f != file && !neighbours.contains(f))
            m_cache.remove(f);
    if (const auto x = m_cache.constFind(file); x != m_cache.cend() && x->changed == QFileInfo(file).lastModified().toMSecsSinceEpoch())
        take(file, *x);
    else if (!file.isEmpty()) {
        m_cache.remove(file);
        m_busy = true;
        ask(file);
        // the one before stays until then, unless it takes long
        QTimer::singleShot(400, this, [this, file] {
            if (m_busy && m_file == file)
                m_picture = {}, delete std::exchange(m_movie, nullptr), unsetCursor(), update();
        });
    } else
        take(file, {});
    for (const auto &n : neighbours)
        ask(n);
}

void Canvas::reloadIfChanged()
{
    if (m_picture.changed != QFileInfo(m_file).lastModified().toMSecsSinceEpoch()) {
        m_cache.remove(m_file);
        ask(m_file);
    }
}

void Canvas::take(const QString &file, const Picture &p)
{
    m_asked.remove(file);
    if (!file.isEmpty())
        m_cache[file] = p;
    if (file != m_file)
        return;
    const bool same = !m_busy && p.levels.value(0).size() == m_picture.levels.value(0).size() && !p.levels.isEmpty();
    m_busy = false;
    m_picture = p;
    delete m_movie;
    m_movie = nullptr;
    if (p.moves) {
        m_movie = new QMovie(file, {}, this);
        connect(m_movie, &QMovie::frameChanged, this, [this] { update(); });
        m_movie->start();
    }
    if (!same) {
        m_way.stop();
        m_angle = 0, m_pos = {}, m_fit = true, m_zoom = fitZoom();
    }
    hand();
    update();
    Q_EMIT zoomChanged();
    Q_EMIT shown();
}

// ---- size and place

qreal Canvas::fitZoom() const
{
    const auto i = m_picture.levels.value(0);
    if (i.isNull())
        return 1;
    const qreal d = devicePixelRatio();
    return qMin(1.0, qMin((width() - 24) * d / i.width(), (height() - 24) * d / i.height()));
}
QSizeF Canvas::sizeAt(qreal z) const { return QSizeF(m_picture.levels.value(0).size()) * z / devicePixelRatio(); }
QPointF Canvas::scaled(qreal z, const QPointF &around) const { return around + (m_pos - around) * z / m_zoom; }
QPointF Canvas::inside(const QPointF &pos, qreal z) const
{
    const auto s = sizeAt(z);
    const qreal x = qMax(0.0, (s.width() - width()) / 2), y = qMax(0.0, (s.height() - height()) / 2);
    return {qBound(-x, pos.x(), x), qBound(-y, pos.y(), y)};
}

void Canvas::aim(qreal z, const QPointF &pos, bool fit, int ms)
{
    if (m_picture.levels.isEmpty())
        return;
    z = qBound(smallest(), z, largest());
    m_fit = fit || qFuzzyCompare(z, fitZoom());
    const auto to = inside(pos, z);
    const qreal z0 = m_zoom, a0 = m_angle;
    const auto p0 = m_pos;
    m_way.stop();
    m_way.disconnect(this);
    connect(&m_way, &QVariantAnimation::valueChanged, this, [=, this](const QVariant &v) {
        const qreal t = v.toReal();
        m_zoom = z0 * std::pow(z / z0, t), m_pos = p0 + (to - p0) * t, m_angle = a0 * (1 - t);
        update();
    });
    connect(&m_way, &QVariantAnimation::finished, this, [this] { hand(), Q_EMIT zoomChanged(); });
    if (ms <= 0) {
        m_zoom = z, m_pos = to, m_angle = 0;
        hand();
        update();
        Q_EMIT zoomChanged();
        return;
    }
    m_way.setStartValue(0.0), m_way.setEndValue(1.0);
    m_way.setDuration(ms);
    m_way.start();
    Q_EMIT zoomChanged();
}
void Canvas::fit() { aim(fitZoom(), {}, true); }
void Canvas::zoomBy(qreal f, const QPointF &around)
{
    const qreal z = qBound(smallest(), m_zoom * f, largest());
    aim(z, scaled(z, around), false, 140);
}

void Canvas::turn(int degrees)
{
    if (m_movie)
        return;
    for (auto &i : m_picture.levels)
        i = i.transformed(QTransform().rotate(degrees));
    m_cache.remove(m_file); // that one is not turned
    m_angle = m_angle - degrees;
    aim(fitZoom(), {}, true, 260);
}

void Canvas::resizeEvent(QResizeEvent *)
{
    m_way.stop();
    m_angle = 0;
    if (m_fit)
        m_zoom = fitZoom(), m_pos = {};
    else
        m_zoom = qMax(m_zoom, fitZoom()), m_pos = inside(m_pos, m_zoom);
    hand();
    Q_EMIT zoomChanged();
}

void Canvas::hand()
{
    const auto s = sizeAt(m_zoom);
    const bool moves = s.width() > width() + 1 || s.height() > height() + 1;
    if (moves)
        setCursor(m_drag ? Qt::ClosedHandCursor : Qt::OpenHandCursor);
    else
        unsetCursor();
}

// ---- drawing

void Canvas::paintEvent(QPaintEvent *)
{
    Look::dark = isDark(this);
    QPainter p(this);
    p.fillRect(rect(), c(0xeef3fa));
    if (m_picture.levels.isEmpty()) {
        p.setPen(c(0x50617a));
        const auto text = m_busy ? QStringLiteral("Loading...") : m_file.isEmpty() ? empty : "This picture can't be shown.\n\n" + m_picture.why;
        p.drawText(rect().adjusted(40, 0, -40, 0), Qt::AlignCenter | Qt::TextWordWrap, text);
        return;
    }
    const auto s = sizeAt(m_zoom);
    p.translate(QRectF(rect()).center() + m_pos);
    if (m_angle)
        p.rotate(m_angle), p.setRenderHint(QPainter::Antialiasing);
    QRectF r(QPointF(-s.width() / 2, -s.height() / 2), s);
    if (!m_angle && !m_way.state()) { // on whole points it is sharp
        const auto t = p.transform().map(r.topLeft());
        const qreal d = devicePixelRatio();
        r.translate(std::round(t.x() * d) / d - t.x(), std::round(t.y() * d) / d - t.y());
    }
    if (s.width() < width() - 4 && s.height() < height() - 4)
        for (int i = 5; i > 0; --i)
            p.fillRect(r.adjusted(i - 2, i - 1, i, i + 1), QColor(20, 40, 70, 12));
    if (m_picture.levels.first().hasAlphaChannel()) {
        p.save();
        p.setClipRect(r);
        QPixmap board(16, 16);
        board.fill(QColor(0xffffff));
        QPainter b(&board);
        b.fillRect(0, 0, 8, 8, QColor(0xe4e8ee)), b.fillRect(8, 8, 8, 8, QColor(0xe4e8ee));
        b.end();
        p.drawTiledPixmap(r, board, {});
        p.restore();
    }
    // the smallest copy that still has enough points
    QImage image;
    if (m_movie)
        image = m_movie->currentImage();
    if (image.isNull()) {
        const qreal need = s.width() * devicePixelRatio();
        for (const auto &i : m_picture.levels)
            if (image.isNull() || i.width() >= need)
                image = i;
    }
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    // only the part that can be seen
    QRectF part = r;
    if (!m_angle)
        part = r & p.transform().inverted().mapRect(QRectF(rect()).adjusted(-2, -2, 2, 2));
    const qreal k = image.width() / r.width(), l = image.height() / r.height();
    p.drawImage(part, image, QRectF((part.left() - r.left()) * k, (part.top() - r.top()) * l, part.width() * k, part.height() * l));
}

// ---- pointer and fingers

void Canvas::wheelEvent(QWheelEvent *e)
{
    if (e->angleDelta().y())
        zoomBy(std::pow(1.0018, e->angleDelta().y()), e->position() - QRectF(rect()).center());
    e->accept();
}
void Canvas::mousePressEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton)
        return e->ignore();
    m_way.stop();
    m_drag = true, m_press = e->position(), m_from = m_pos;
    hand();
}
void Canvas::mouseMoveEvent(QMouseEvent *e)
{
    if (!m_drag)
        return;
    m_pos = inside(m_from + e->position() - m_press, m_zoom);
    update();
}
void Canvas::mouseReleaseEvent(QMouseEvent *)
{
    m_drag = false;
    hand();
}
void Canvas::mouseDoubleClickEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton)
        return;
    if (!m_fit)
        return fit();
    const qreal z = fitZoom() < .99 ? 1 : 2;
    aim(z, scaled(z, e->position() - QRectF(rect()).center()), false);
}

bool Canvas::event(QEvent *e)
{
    if (e->type() != QEvent::TouchBegin && e->type() != QEvent::TouchUpdate && e->type() != QEvent::TouchEnd)
        return QWidget::event(e);
    const auto &l = static_cast<QTouchEvent *>(e)->points();
    if (l.size() == 2) {
        const auto mid = (l[0].position() + l[1].position()) / 2 - QRectF(rect()).center();
        const qreal far = QLineF(l[0].position(), l[1].position()).length();
        if (!m_pinch)
            m_pinch = far, m_pinchZoom = m_zoom;
        else if (far > 1) {
            const qreal z = qBound(smallest(), m_pinchZoom * far / m_pinch, largest());
            aim(z, scaled(z, mid) + mid - m_touch, false, 0);
        }
        m_touch = mid;
    } else if (l.size() == 1 && !m_pinch) {
        const auto way = l[0].position() - l[0].pressPosition();
        if (e->type() == QEvent::TouchBegin)
            m_from = m_pos;
        else if (!m_fit)
            m_pos = inside(m_from + way, m_zoom), update();
        else if (e->type() == QEvent::TouchEnd && qAbs(way.x()) > 60 && qAbs(way.x()) > qAbs(way.y()) * 2)
            Q_EMIT swiped(way.x() < 0 ? 1 : -1);
    }
    if (e->type() == QEvent::TouchEnd)
        m_pinch = 0;
    e->accept();
    return true;
}
