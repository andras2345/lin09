// SPDX-License-Identifier: GPL-2.0-or-later
#include "shadow.h"
#include <QEvent>
#include <QMenu>
#include <QPainter>
#include <QWindow>

namespace
{
constexpr int reach = 6, corner = 10; // how far the shadow reaches, size of the corner tiles inside the window
QImage picture(qreal dpr)
{
    // darker at the right and bottom, as if the light came from the top left
    const int inner = 40, side = 2 * reach + inner;
    QImage img(QSize(side, side) * dpr, QImage::Format_ARGB32_Premultiplied);
    img.setDevicePixelRatio(dpr);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    for (int i = 0; i < reach; ++i) {
        const qreal d = i;
        p.setBrush(QColor(0, 0, 0, 10 + i * 5));
        p.drawRoundedRect(QRectF(reach - 1 + d * .35, reach - 1 + d * .35, inner + reach - d * 1.15, inner + reach - d * 1.15), 5, 5);
    }
    p.setCompositionMode(QPainter::CompositionMode_Clear);
    p.setRenderHint(QPainter::Antialiasing, false);
    p.fillRect(QRect(reach, reach, inner, inner), Qt::transparent);
    return img;
}
}

PopupShadows::PopupShadows(QObject *parent)
    : QObject(parent)
{
}

bool PopupShadows::wants(const QWidget *w)
{
    return qobject_cast<const QMenu *>(w) || w->inherits("QComboBoxPrivateContainer") || w->inherits("QTipLabel") || (w->windowFlags() & Qt::WindowType_Mask) == Qt::ToolTip || w->property("lin09_popup").toBool();
}

void PopupShadows::add(QWidget *w)
{
    w->removeEventFilter(this);
    w->installEventFilter(this);
    if (w->isVisible())
        install(w);
}

void PopupShadows::install(QWidget *w)
{
    QWindow *win = w->windowHandle();
    if (!win || m_shadows.contains(w))
        return;
    if (!m_tiles[0]) {
        constexpr qreal dpr = 1; // KWin takes the size of the pictures as it is
        const QImage img = picture(dpr);
        const int all = 2 * reach + 40, c = reach + corner, m = all - 2 * c;
        const QRect parts[8] = {{c, 0, m, reach}, {all - c, 0, c, c}, {all - reach, c, reach, m}, {all - c, all - c, c, c}, {c, all - reach, m, reach}, {0, all - c, c, c}, {0, c, reach, m}, {0, 0, c, c}};
        for (int i = 0; i < 8; ++i) {
            m_tiles[i] = KWindowShadowTile::Ptr::create();
            QImage t = img.copy(QRect(parts[i].topLeft() * dpr, parts[i].size() * dpr));
            t.setDevicePixelRatio(dpr);
            m_tiles[i]->setImage(t);
            m_tiles[i]->create();
        }
    }
    auto *s = new KWindowShadow(this);
    s->setTopTile(m_tiles[0]);
    s->setTopRightTile(m_tiles[1]);
    s->setRightTile(m_tiles[2]);
    s->setBottomRightTile(m_tiles[3]);
    s->setBottomTile(m_tiles[4]);
    s->setBottomLeftTile(m_tiles[5]);
    s->setLeftTile(m_tiles[6]);
    s->setTopLeftTile(m_tiles[7]);
    s->setPadding(QMargins(reach, reach, reach, reach));
    s->setWindow(win);
    s->create();
    m_shadows.insert(w, s);
}

bool PopupShadows::eventFilter(QObject *o, QEvent *e)
{
    if (e->type() == QEvent::Paint) {
        install(static_cast<QWidget *>(o)); // the surface exists for sure when it gets painted
    } else if (e->type() == QEvent::Hide || e->type() == QEvent::WinIdChange || e->type() == QEvent::Destroy) {
        delete m_shadows.take(o);
    }
    return QObject::eventFilter(o, e);
}
