// SPDX-License-Identifier: GPL-2.0-or-later
#include "preview.h"
#include "app.h"
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <cmath>

QImage adjusted(QImage i, int brightness, int contrast)
{
    if ((!brightness && !contrast) || i.isNull())
        return i;
    const bool gray = i.isGrayscale() && i.depth() <= 16;
    i = i.convertToFormat(gray ? QImage::Format_Grayscale8 : QImage::Format_RGB888);
    uchar table[256];
    const double slope = std::tan((contrast + 100) * M_PI / 400.0 * (contrast > 0 ? .98 : 1)); // 1 in the middle
    for (int n = 0; n < 256; ++n)
        table[n] = uchar(qBound(0.0, (n - 127.5) * slope + 127.5 + brightness * 1.27, 255.0));
    const int bytes = i.width() * (gray ? 1 : 3);
    for (int y = 0; y < i.height(); ++y) {
        auto *l = i.scanLine(y);
        for (int x = 0; x < bytes; ++x)
            l[x] = table[l[x]];
    }
    return i;
}

Preview::Preview(QWidget *parent)
    : QWidget(parent)
{
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setMinimumSize(200, 280);
    setAccessibleName("Preview");
}

void Preview::setPicture(const QImage &image)
{
    // small enough to follow the sliders at once
    m_image = image.width() > 1200 ? image.scaledToWidth(1200, Qt::SmoothTransformation) : image;
    m_shown = adjusted(m_image, m_brightness, m_contrast);
    update();
}

void Preview::setPaper(const QSizeF &size)
{
    if (size.width() > 1 && size.height() > 1)
        m_paper = size;
    update();
}

void Preview::setLook(int brightness, int contrast)
{
    m_brightness = brightness, m_contrast = contrast;
    m_shown = adjusted(m_image, brightness, contrast);
    update();
}

void Preview::setPart(const QRectF &part)
{
    m_part = part & QRectF(0, 0, 1, 1);
    if (m_part.width() < .01 || m_part.height() < .01)
        m_part = {0, 0, 1, 1};
    update();
    Q_EMIT changed();
}

QRectF Preview::glass() const
{
    const QRectF r = QRectF(rect()).adjusted(5, 5, -5, -5);
    const auto s = m_paper.scaled(r.size(), Qt::KeepAspectRatio);
    return {r.left() + std::round((r.width() - s.width()) / 2), r.top() + std::round((r.height() - s.height()) / 2), std::round(s.width()), std::round(s.height())};
}

QRectF Preview::frame() const
{
    const auto g = glass();
    return {g.left() + m_part.left() * g.width(), g.top() + m_part.top() * g.height(), m_part.width() * g.width(), m_part.height() * g.height()};
}

int Preview::grip(const QPointF &p) const
{
    const auto f = frame();
    if (!f.adjusted(-7, -7, 7, 7).contains(p))
        return 0;
    const int r = (std::abs(p.x() - f.left()) < 7) | (std::abs(p.y() - f.top()) < 7) << 1 | (std::abs(p.x() - f.right()) < 7) << 2 | (std::abs(p.y() - f.bottom()) < 7) << 3;
    return r ? r : m_part.width() * m_part.height() < .99 ? 16 : 0;
}

void Preview::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), palette().base());
    p.setPen(palette().color(QPalette::Mid));
    p.drawRect(rect().adjusted(0, 0, -1, -1));
    const auto g = glass();
    if (m_image.isNull()) {
        p.setPen(palette().color(QPalette::PlaceholderText));
        p.drawText(g.adjusted(12, 12, -12, -12), Qt::AlignCenter | Qt::TextWordWrap, m_hint);
        return;
    }
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(g, m_shown);
    const auto f = frame();
    QPainterPath out;
    out.addRect(g);
    out.addRect(f);
    p.fillPath(out, QColor(0, 0, 0, 90));
    QPen pen(Qt::white);
    p.setPen(pen);
    const auto line = f.adjusted(0, 0, -1, -1);
    p.drawRect(line);
    pen.setColor(Qt::black);
    pen.setDashPattern({3, 3});
    p.setPen(pen);
    p.drawRect(line);
    for (const auto &c : {line.topLeft(), line.topRight(), line.bottomLeft(), line.bottomRight()}) {
        p.fillRect(QRectF(c.x() - 3, c.y() - 3, 7, 7), Qt::white);
        p.fillRect(QRectF(c.x() - 2, c.y() - 2, 5, 5), Qt::black);
    }
    if (hasFocus()) {
        p.setPen(Lin09::linkBlue());
        p.drawRect(rect().adjusted(1, 1, -2, -2));
    }
}

void Preview::mousePressEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton || m_image.isNull())
        return;
    m_from = e->position();
    m_before = m_part;
    m_grip = grip(m_from);
    if (!m_grip) { // a new frame
        const auto g = glass();
        const QPointF at(qBound(0., (m_from.x() - g.left()) / g.width(), 1.), qBound(0., (m_from.y() - g.top()) / g.height(), 1.));
        m_before = {at, QSizeF(0, 0)};
        m_grip = 32;
    }
}

void Preview::mouseMoveEvent(QMouseEvent *e)
{
    if (!(e->buttons() & Qt::LeftButton) || !m_grip) {
        const int g = m_image.isNull() ? 0 : grip(e->position());
        setCursor(g == 0 ? Qt::CrossCursor : g == 16 ? Qt::SizeAllCursor : g == 3 || g == 12 ? Qt::SizeFDiagCursor : g == 6 || g == 9 ? Qt::SizeBDiagCursor : g & 5 ? Qt::SizeHorCursor : Qt::SizeVerCursor);
        if (m_image.isNull())
            unsetCursor();
        return;
    }
    const auto g = glass();
    const double dx = (e->position().x() - m_from.x()) / g.width(), dy = (e->position().y() - m_from.y()) / g.height();
    auto r = m_before;
    if (m_grip == 32)
        r = QRectF(r.topLeft(), QPointF(r.left() + dx, r.top() + dy)).normalized();
    else if (m_grip == 16)
        r.moveTo(qBound(0., r.left() + dx, 1 - r.width()), qBound(0., r.top() + dy, 1 - r.height()));
    else {
        if (m_grip & 1)
            r.setLeft(qBound(0., r.left() + dx, r.right() - .02));
        if (m_grip & 2)
            r.setTop(qBound(0., r.top() + dy, r.bottom() - .02));
        if (m_grip & 4)
            r.setRight(qBound(r.left() + .02, r.right() + dx, 1.));
        if (m_grip & 8)
            r.setBottom(qBound(r.top() + .02, r.bottom() + dy, 1.));
    }
    m_part = r & QRectF(0, 0, 1, 1);
    update();
}

void Preview::mouseReleaseEvent(QMouseEvent *)
{
    if (m_grip)
        setPart(m_part); // a click without a move takes the whole glass
    m_grip = 0;
}

void Preview::keyPressEvent(QKeyEvent *e)
{
    const double s = e->modifiers() & Qt::ControlModifier ? .002 : .01;
    const QPointF by(e->key() == Qt::Key_Left ? -s : e->key() == Qt::Key_Right ? s : 0, e->key() == Qt::Key_Up ? -s : e->key() == Qt::Key_Down ? s : 0);
    if (by.isNull() || m_image.isNull())
        return QWidget::keyPressEvent(e);
    auto r = m_part;
    if (e->modifiers() & Qt::ShiftModifier)
        r.setBottomRight({qBound(r.left() + .02, r.right() + by.x(), 1.), qBound(r.top() + .02, r.bottom() + by.y(), 1.)});
    else
        r.moveTo(qBound(0., r.left() + by.x(), 1 - r.width()), qBound(0., r.top() + by.y(), 1 - r.height()));
    setPart(r);
}
