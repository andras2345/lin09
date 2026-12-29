// SPDX-License-Identifier: GPL-2.0-or-later
// The drives as rows of boxes: one box for each volume
#pragma once
#include "store.h"
#include <QAbstractScrollArea>

class Map : public QAbstractScrollArea
{
    Q_OBJECT
public:
    explicit Map(QWidget *parent = nullptr);
    void load();
    /// The chosen volume, or a whole drive (then @p volume is -1). Nothing is chosen when @p disk is -1.
    struct Place {
        int disk = -1, volume = -1;
        bool operator==(const Place &) const = default;
    };
    Place current() const { return m_current; }
    void choose(const Place &p);

Q_SIGNALS:
    void chosen();
    void opened();
    void menu(const QPoint &at);

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override { load(); }
    void mousePressEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *) override { Q_EMIT opened(); }
    void contextMenuEvent(QContextMenuEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    bool viewportEvent(QEvent *e) override;

private:
    struct Box {
        QRect at;
        Place place;
    };
    Place under(const QPoint &p) const;
    QList<Box> m_boxes; ///< in the coordinates of the whole map
    Place m_current;
};

/// "■ Unallocated  ■ Primary partition"
class Legend : public QWidget
{
public:
    explicit Legend(QWidget *parent = nullptr) : QWidget(parent) { setFixedHeight(24); }

protected:
    void paintEvent(QPaintEvent *) override;
};
QColor colorOf(const Part &v);
