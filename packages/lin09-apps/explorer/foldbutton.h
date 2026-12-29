// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QAbstractButton>
#include <QPainter>

/// "More details" or "Browse Folders" with a small round arrow: opens and closes a part of a window
class FoldButton : public QAbstractButton
{
public:
    FoldButton(const QString &closed, const QString &open, QWidget *parent = nullptr) : QAbstractButton(parent), m_open(open)
    {
        setCheckable(true);
        setText(closed);
        setCursor(Qt::ArrowCursor);
    }
    QSize sizeHint() const override { return {qMax(fontMetrics().horizontalAdvance(text()), fontMetrics().horizontalAdvance(m_open)) + 34, 24}; }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF c(1.5, height() / 2.0 - 9.5, 19, 19);
        QLinearGradient g(c.topLeft(), c.bottomLeft());
        g.setColorAt(0, Qt::white), g.setColorAt(1, underMouse() ? QColor(0xbfe2fa) : QColor(0xdce6f0));
        p.setBrush(g);
        p.setPen(QColor(underMouse() || hasFocus() ? 0x3c7fb1 : 0x8c9db0));
        p.drawEllipse(c);
        p.setPen(QPen(QColor(0x2c4a6e), 1.8));
        const QPointF m = c.center();
        const qreal d = isChecked() ? 1 : -1;
        for (qreal y : {-1.5, 2.5})
            p.drawPolyline(QPolygonF({m + QPointF(-3.5, y + d * 1.6), m + QPointF(0, y - d * 1.6), m + QPointF(3.5, y + d * 1.6)}));
        p.setPen(palette().color(QPalette::WindowText));
        p.drawText(rect().adjusted(28, 0, 0, 0), Qt::AlignVCenter, isChecked() ? m_open : text());
    }

private:
    QString m_open;
};
