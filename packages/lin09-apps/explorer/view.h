// SPDX-License-Identifier: GPL-2.0-or-later
// The list of files in all its forms: icons of any size, list, details, tiles and content
#pragma once
#include "model.h"
#include <QAbstractItemView>
#include <QElapsedTimer>
#include <QHeaderView>
#include <QScrollBar>
#include <QSet>
#include <QVariantAnimation>

class FileView : public QAbstractItemView
{
    Q_OBJECT
public:
    enum Mode { Icons, Small, List, Details, Tiles, Content };
    explicit FileView(SortModel *model, QWidget *parent = nullptr);
    void setMode(Mode m, int iconSize = 0);
    Mode mode() const { return m_mode; }
    int iconPx() const { return m_px; }
    QHeaderView *header() const { return m_header; }
    void setEmptyText(const QString &t) { m_empty = t; viewport()->update(); }
    void setMarked(const QString &t) { m_marked = t; } ///< found words get a yellow ground
    void setChecks(bool on) { m_checks = on; viewport()->update(); }
    void setSingleClick(bool on) { m_single = on; }
    void setThumbs(bool on) { m_thumbs = on; viewport()->update(); }
    QList<int> selectedRows() const;
    void selectRow(int row);
    void rename(int row);
    void collapseAll(bool close);

    QRect visualRect(const QModelIndex &i) const override;
    void scrollTo(const QModelIndex &i, ScrollHint hint = EnsureVisible) override;
    QModelIndex indexAt(const QPoint &p) const override;
    void doItemsLayout() override;
    void reset() override;

Q_SIGNALS:
    void open(const QModelIndex &i, Qt::KeyboardModifiers m, bool newWindow);
    void menuWanted(const QPoint &global, bool onItem);
    void headerMenuWanted(const QPoint &global);
    void zoomed(int steps);
    void urlsDropped(const QUrl &to, QDropEvent *e);
    void sortWanted(int column);

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void contextMenuEvent(QContextMenuEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void leaveEvent(QEvent *e) override;
    void focusInEvent(QFocusEvent *e) override;
    void focusOutEvent(QFocusEvent *e) override;
    bool viewportEvent(QEvent *e) override;
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dragMoveEvent(QDragMoveEvent *e) override;
    void dragLeaveEvent(QDragLeaveEvent *e) override;
    void dropEvent(QDropEvent *e) override;
    void startDrag(Qt::DropActions a) override;
    void timerEvent(QTimerEvent *e) override;
    QModelIndex moveCursor(CursorAction a, Qt::KeyboardModifiers m) override;
    int horizontalOffset() const override { return horizontalScrollBar()->value(); }
    int verticalOffset() const override { return verticalScrollBar()->value(); }
    bool isIndexHidden(const QModelIndex &) const override { return false; }
    void setSelection(const QRect &r, QItemSelectionModel::SelectionFlags f) override;
    QRegion visualRegionForSelection(const QItemSelection &s) const override;
    void updateGeometries() override;
    void dataChanged(const QModelIndex &a, const QModelIndex &b, const QList<int> &roles) override;
    void rowsInserted(const QModelIndex &p, int a, int b) override;
    void rowsAboutToBeRemoved(const QModelIndex &p, int a, int b) override;
    void scrollContentsBy(int dx, int dy) override;

private:
    struct Line { // one line of entries across, or one column of them in the list
        int y, h, first, count, group;
    };
    struct Section {
        QString title;
        int first, count, y, line, lines;
    };
    const Entry &at(int row) const { return m_sort->at(row); }
    void lay();
    void ensure() const;
    int lineOf(int row) const;
    QRect cell(int row) const;       ///< in contents coordinates
    QRect nameRect(int row) const;   ///< the text, in contents coordinates
    QRect iconRect(int row) const;
    int rowAt(const QPoint &contents, bool strict) const;
    int groupAt(const QPoint &contents) const;
    void paintRow(QPainter &p, int row, const QRect &r);
    void paintIcon(QPainter &p, int row, const QRect &r);
    void paintName(QPainter &p, int row, const QRect &r, int flags, int lines, const QFont &f, const QColor &c);
    void visibleChanged();
    QList<int> visibleRows() const;
    void setHover(int row);
    QStringList wrap(const QString &t, int width, int lines) const;

    SortModel *m_sort;
    QHeaderView *m_header;
    Mode m_mode = Details;
    int m_px = 16;
    bool m_dirty = true, m_checks = false, m_single = false, m_thumbs = true;
    QList<Line> m_lines;
    QList<Section> m_sections;
    QSet<QString> m_closed;
    QSize m_cell, m_contents;
    int m_perLine = 1;
    QString m_empty, m_marked;
    // pointer
    int m_hover = -1, m_leaving = -1, m_hoverGroup = -1, m_drop = -1, m_pressRow = -1;
    qreal m_fade = 1;
    QVariantAnimation m_anim;
    QPoint m_press, m_bandEnd;
    bool m_band = false, m_mayDrag = false, m_pickOnRelease = false, m_mayRename = false;
    QItemSelection m_before;
    QBasicTimer m_renameTimer, m_scrollTimer;
    QTimer m_later;
};
