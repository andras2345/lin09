// SPDX-License-Identifier: GPL-2.0-or-later
// The panel of Windows key + P: what a projector or a second screen shows
#pragma once
#include "screens.h"
#include <QWidget>

class ProjectPanel : public QWidget
{
    Q_OBJECT
public:
    ProjectPanel();
    void next(); ///< the key was pressed once more

protected:
    void paintEvent(QPaintEvent *) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *) override;
    void keyPressEvent(QKeyEvent *e) override;
    void keyReleaseEvent(QKeyEvent *e) override;
    void focusOutEvent(QFocusEvent *) override;

private:
    QRect place(int i) const;
    int under(const QPointF &p) const;
    void use(int i);
    void leave();
    Screens m_screens;
    int m_now, m_over = -1;
    bool m_two, m_left = false;
};
