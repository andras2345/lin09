// SPDX-License-Identifier: GPL-2.0-or-later
#include "project.h"
#include "app.h"
#include "dialogs.h"
#include "glass.h"
#include "look.h"
#include <KWindowEffects>
#include <LayerShellQt/Window>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QWindow>

using namespace Lin09;

namespace
{
constexpr int Frame = 14, Side = 22, Cell = 132, Height = 150, Below = 30;

/// A laptop (or a projector screen); @p pic is what it shows: 0 nothing, 1 the left part, 2 the right part, 3 all
void device(QPainter *p, QPointF at, bool laptop, int pic)
{
    p->save();
    p->translate(at);
    const QRectF s = laptop ? QRectF(6, 4, 38, 26) : QRectF(0, 0, 48, 32);
    QLinearGradient body(0, 0, 0, 40);
    body.setColorAt(0, 0xf4f7fa), body.setColorAt(1, 0x9aa6b4);
    p->setPen(QPen(QColor(0x5f6976), 1));
    p->setBrush(body);
    if (laptop) {
        p->drawPath([] { QPainterPath a; a.moveTo(2, 33), a.lineTo(48, 33), a.lineTo(54, 41), a.lineTo(-4, 41), a.closeSubpath(); return a; }());
        p->drawRoundedRect(s.adjusted(-3, -3, 3, 3), 3, 3);
    } else {
        p->drawRoundedRect(QRectF(-4, -5, 56, 5), 2, 2);
        p->drawLine(QPointF(24, 33), QPointF(24, 40));
        p->drawRect(s.adjusted(-1, 0, 1, 2));
    }
    if (pic) {
        QLinearGradient wall(s.topLeft(), s.bottomRight());
        wall.setColorAt(0, 0x2aa7e8), wall.setColorAt(.6, 0x0d4fa6), wall.setColorAt(1, 0x12907c);
        p->fillRect(s, wall);
        p->setPen(Qt::NoPen);
        p->setClipRect(s);
        const qreal w = pic == 3 ? s.width() : s.width() * 2;
        const QPointF c = pic == 2 ? s.topLeft() - QPointF(s.width(), 0) : s.topLeft();
        p->setBrush(QColor(255, 255, 255, 60));
        QPainterPath ray;
        ray.moveTo(c.x() + w * .25, c.y()), ray.lineTo(c.x() + w * .45, c.y()), ray.lineTo(c.x() + w * .8, c.y() + s.height()), ray.lineTo(c.x() + w * .3, c.y() + s.height()), ray.closeSubpath();
        p->drawPath(ray);
        p->setBrush(QColor(255, 255, 255, 235));
        p->drawRoundedRect(QRectF(c.x() + w * .5 - s.height() * .33, c.y() + s.height() * .22, s.height() * .66, s.height() * .5), 1.5, 1.5);
        p->setBrush(QColor(20, 50, 110, 150));
        p->drawRect(QRectF(s.left(), s.bottom() - 4, s.width(), 4));
    } else
        p->fillRect(s, QColor(0x161b22));
    p->restore();
}
}

ProjectPanel::ProjectPanel() : m_screens(this), m_two(m_screens.connected().size() > 1)
{
    m_now = m_two ? int(m_screens.layout()) : 0;
    setWindowTitle("Connect to a projector");
    setWindowFlags(Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_DeleteOnClose);
    setMouseTracking(true);
    setFixedSize(2 * (Frame + Side) + 4 * Cell, 2 * Frame + Height + (m_two ? 0 : Below));
    create();
    if (auto *l = LayerShellQt::Window::get(windowHandle())) {
        l->setLayer(LayerShellQt::Window::LayerOverlay);
        l->setAnchors({});
        l->setExclusiveZone(-1);
        l->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityExclusive);
        l->setScope("on-screen-display");
    }
    QPainterPath shape;
    shape.addRoundedRect(rect(), 8, 8);
    KWindowEffects::enableBlurBehind(windowHandle(), Glass::self()->transparent(), QRegion(shape.toFillPolygon().toPolygon()));
}

QRect ProjectPanel::place(int i) const { return {Frame + Side + i * Cell, Frame + 8, Cell, Height - 16}; }

int ProjectPanel::under(const QPointF &p) const
{
    for (int i = 0; i < 4; ++i)
        if (place(i).contains(p.toPoint()) && (m_two || i == 0))
            return i;
    return -1;
}

void ProjectPanel::paintEvent(QPaintEvent *)
{
    Look::dark = isDark(this);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath shape;
    shape.addRoundedRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5), 8, 8);
    paintGlass(&p, shape, rect(), true);
    p.setPen(QColor(20, 40, 70, 170));
    p.drawPath(shape);
    p.setPen(QColor(255, 255, 255, 170));
    p.drawRoundedRect(QRectF(rect()).adjusted(1.5, 1.5, -1.5, -1.5), 7, 7);
    const QRectF in = QRectF(rect()).adjusted(Frame, Frame, -Frame, -Frame);
    p.setPen(QColor(20, 40, 70, 170));
    p.setBrush(palette().window());
    p.drawRect(in.adjusted(-.5, -.5, .5, .5));
    static const char *const names[] = {"Computer only", "Duplicate", "Extend", "Projector only"};
    static const int pictures[][2] = {{3, 0}, {3, 3}, {1, 2}, {0, 3}};
    for (int i = 0; i < 4; ++i) {
        const QRectF r = place(i);
        if (i == m_now || i == m_over)
            Look::row(&p, r.adjusted(2, 2, -2, -2), i == m_now, i == m_over, true);
        p.setOpacity(m_two || i == 0 ? 1 : .4);
        device(&p, r.topLeft() + QPointF(i == 3 ? 41 : 10, i == 3 ? 24 : 44), i != 3, pictures[i][i == 3]);
        if (i != 3)
            device(&p, r.topLeft() + QPointF(70, 24), false, pictures[i][1]);
        else
            device(&p, r.topLeft() + QPointF(8, 50), true, 0);
        p.setPen(palette().windowText().color());
        p.drawText(r.adjusted(4, 0, -4, -14), Qt::AlignHCenter | Qt::AlignBottom, names[i]);
        p.setOpacity(1);
    }
    if (!m_two) {
        p.setPen(palette().placeholderText().color());
        p.drawText(QRectF(Frame, Frame + Height - 10, width() - 2 * Frame, Below), Qt::AlignCenter, "Only one screen is connected. Connect a projector or a second screen first.");
    }
}

void ProjectPanel::mouseMoveEvent(QMouseEvent *e)
{
    if (const int i = under(e->position()); i != m_over)
        m_over = i, update();
}
void ProjectPanel::leaveEvent(QEvent *) { m_over = -1, update(); }
void ProjectPanel::mousePressEvent(QMouseEvent *e)
{
    if (const int i = under(e->position()); i >= 0)
        use(i);
}
void ProjectPanel::next()
{
    if (m_two)
        m_now = (m_now + 1) % 4, update();
}
void ProjectPanel::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Escape)
        leave();
    else if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter || e->key() == Qt::Key_Space)
        use(m_now);
    else if ((e->key() == Qt::Key_Right || e->key() == Qt::Key_P || e->key() == Qt::Key_Tab) && m_two)
        next();
    else if (e->key() == Qt::Key_Left && m_two)
        m_now = (m_now + 3) % 4, update();
}
void ProjectPanel::keyReleaseEvent(QKeyEvent *e)
{
    if ((e->key() == Qt::Key_Meta || e->key() == Qt::Key_Super_L) && m_two && m_now != int(m_screens.layout()))
        use(m_now);
}
void ProjectPanel::focusOutEvent(QFocusEvent *) { leave(); }
void ProjectPanel::leave()
{
    if (!std::exchange(m_left, true))
        close(), qApp->quit();
}
void ProjectPanel::use(int i)
{
    if (std::exchange(m_left, true))
        return;
    hide();
    if (m_two && i != int(m_screens.layout()))
        if (const auto e = m_screens.set(Layout(i)); !e.isEmpty())
            error(nullptr, "Connect to a projector", "The screens could not be changed", e);
    qApp->quit(); // closing a hidden window does not end the program
}
