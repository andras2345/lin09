// SPDX-License-Identifier: GPL-2.0-or-later
// The slide show: the pictures of a folder, one after another on the whole screen
#pragma once
#include "canvas.h"
#include <QTimer>

class Slides : public QWidget
{
    Q_OBJECT
public:
    Slides(const QStringList &files, const QString &first, QWidget *parent);
    ~Slides() override;

Q_SIGNALS:
    void closed(const QString &at);

protected:
    void paintEvent(QPaintEvent *) override;
    void keyPressEvent(QKeyEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void contextMenuEvent(QContextMenuEvent *e) override;
    void closeEvent(QCloseEvent *e) override;

private:
    void to(int i);
    void step(int by);
    void take(const QString &file, const Picture &p);
    void pause(bool on);
    void draw(QPainter *p, const QImage &i, qreal age) const;
    int speed() const; ///< seconds
    QStringList m_files, m_order;
    int m_at = 0, m_misses = 0;
    QImage m_now, m_before;
    qint64 m_since = 0, m_beforeSince = 0;
    QHash<QString, QImage> m_ready;
    QVariantAnimation m_fade;
    QTimer m_next, m_hide, m_move;
    bool m_paused = false;
    uint m_cookie = 0;
    QPoint m_mouse;
};
