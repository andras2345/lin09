// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "look.h"
#include <QApplication>
#include <QIcon>
#include <QLabel>
#include <QPainter>
#include <QVBoxLayout>

/// The box with the colored strip: how things stand
class StatusBox : public QWidget
{
public:
    enum Level { None, Good, Look, Bad };
    explicit StatusBox(Level l, const QIcon &icon) : m_level(l)
    {
        auto *h = new QHBoxLayout(this);
        h->setContentsMargins(l == None ? 16 : 52, 16, 16, 14);
        h->setSpacing(14);
        auto *pic = new QLabel;
        const int px = l == None ? 40 : 52;
        pic->setPixmap(icon.pixmap(QSize(px, px), qApp->devicePixelRatio()));
        pic->setFixedWidth(px);
        h->addWidget(pic, 0, Qt::AlignTop);
        body = new QVBoxLayout;
        body->setSpacing(7);
        h->addLayout(body, 1);
        setMinimumHeight(118);
    }
    QVBoxLayout *body;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const bool dark = Lin09::isDark(this);
        p.setPen(dark ? QColor(255, 255, 255, 60) : QColor(0xc3c8ce));
        p.drawRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5));
        if (m_level == None)
            return;
        const QColor a = m_level == Good ? QColor(0x4e9e36) : m_level == Look ? QColor(0xf0ae00) : QColor(0xb4201c);
        const QColor b = m_level == Good ? QColor(0x8fce70) : m_level == Look ? QColor(0xffd25e) : QColor(0xe2625a);
        QLinearGradient g(0, 0, 0, height());
        g.setColorAt(0, a), g.setColorAt(1, b);
        p.fillRect(QRect(1, 1, 35, height() - 2), g);
        QLinearGradient s(1, 0, 36, 0);
        s.setColorAt(0, QColor(255, 255, 255, 70)), s.setColorAt(.4, QColor(255, 255, 255, 0)), s.setColorAt(1, QColor(0, 0, 0, 22));
        p.fillRect(QRect(1, 1, 35, height() - 2), s);
    }

private:
    Level m_level;
};
