// SPDX-License-Identifier: GPL-2.0-or-later
// The picture: fits into the window, can be made larger, pushed around and turned
#pragma once
#include <QHash>
#include <QImage>
#include <QVariantAnimation>
#include <QWidget>
#include <functional>

class QMovie;

struct Picture {
    QList<QImage> levels; ///< the picture, and smaller copies that make drawing quick and smooth
    QString why;          ///< when it can't be read
    qint64 changed = 0;
    bool moves = false;   ///< an animation
};
Picture readPicture(const QString &file);
QString turnFile(const QString &file, int degrees); ///< without loss; empty, or why it is not possible

class Canvas : public QWidget
{
    Q_OBJECT
public:
    explicit Canvas(QWidget *parent = nullptr);
    void load(const QString &file, const QStringList &neighbours);
    void reloadIfChanged();
    void forget(const QString &file) { m_cache.remove(file); }
    QImage image() const { return m_busy ? QImage() : m_picture.levels.value(0); }
    bool failed() const { return !m_busy && !m_file.isEmpty() && m_picture.levels.isEmpty(); }
    void fit();
    void actual() { aim(1, {}, false); }
    void turn(int degrees);
    bool isFit() const { return m_fit; }
    qreal zoom() const { return m_zoom; } ///< 1 is one point of the picture on one point of the screen
    void setZoom(qreal z) { aim(z, scaled(z, {}), false, 0); }
    void zoomBy(qreal f, const QPointF &around = {});
    qreal smallest() const { return fitZoom(); }
    qreal largest() const { return qMax(8.0, fitZoom() * 4); }
    QString empty;

Q_SIGNALS:
    void zoomChanged();
    void shown();
    void swiped(int by);

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void wheelEvent(QWheelEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    bool event(QEvent *e) override;

private:
    void take(const QString &file, const Picture &p);
    void ask(const QString &file);
    qreal fitZoom() const;
    QPointF scaled(qreal z, const QPointF &around) const; ///< where the middle goes so that this point stays
    QPointF inside(const QPointF &pos, qreal z) const;
    void aim(qreal z, const QPointF &pos, bool fit, int ms = 180);
    QSizeF sizeAt(qreal z) const;
    void hand();
    QHash<QString, Picture> m_cache;
    QStringList m_order;
    QSet<QString> m_asked;
    Picture m_picture;
    QString m_file;
    QMovie *m_movie = nullptr;
    qreal m_zoom = 1, m_angle = 0;
    QPointF m_pos, m_press, m_from;
    bool m_fit = true, m_drag = false, m_busy = false;
    QVariantAnimation m_way;
    qreal m_pinch = 0, m_pinchZoom = 1;
    QPointF m_touch;
};
