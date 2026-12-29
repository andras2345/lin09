// SPDX-License-Identifier: GPL-2.0-or-later
// The glass of the scanner, with the frame around the part that is wanted
#pragma once
#include <QImage>
#include <QWidget>

class Preview : public QWidget
{
    Q_OBJECT
public:
    explicit Preview(QWidget *parent = nullptr);
    void setPicture(const QImage &image); ///< the whole glass; an empty one clears it
    void setPaper(const QSizeF &size);    ///< of the glass in millimetres
    void setLook(int brightness, int contrast);
    void setHint(const QString &text) { m_hint = text, update(); } ///< shown while there is no picture
    QRectF part() const { return m_part; } ///< from 0 to 1
    void setPart(const QRectF &part);
    bool empty() const { return m_image.isNull(); }
    QSize sizeHint() const override { return {240, 330}; }

Q_SIGNALS:
    void changed();

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void keyPressEvent(QKeyEvent *e) override;

private:
    QRectF glass() const;
    QRectF frame() const;
    int grip(const QPointF &p) const; ///< bits: 1 left, 2 top, 4 right, 8 bottom, 16 the inside; 0 nothing
    QImage m_image, m_shown;
    QString m_hint;
    QSizeF m_paper{216, 297};
    QRectF m_part{0, 0, 1, 1}, m_before;
    QPointF m_from;
    int m_brightness = 0, m_contrast = 0, m_grip = 0;
};

/// Brightness and contrast from -100 to 100, for the preview and for the finished scan
QImage adjusted(QImage image, int brightness, int contrast);
