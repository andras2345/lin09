// SPDX-License-Identifier: GPL-2.0-or-later
// The ribbon of Paint and WordPad
#pragma once
#include "widgets.h"
#include <QSet>
#include <QToolButton>
#include <QWidget>

class QGridLayout;

namespace Lin09
{
class LIN09UI RibbonButton : public QToolButton
{
    Q_OBJECT
public:
    enum Kind { Large, Small, IconOnly };
    RibbonButton(Kind kind, QWidget *parent = nullptr);
    Kind kind() const { return m_kind; }
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;

private:
    QStringList lines() const;
    Kind m_kind;
    Hover *m_hover;
};

class LIN09UI RibbonGroup : public QWidget
{
    Q_OBJECT
public:
    RibbonGroup(const QString &title, const QIcon &icon, QWidget *parent);
    /// With @p menu the lower half of the button opens the menu; without an action's own work the whole button does.
    RibbonButton *addLarge(QAction *action, QMenu *menu = nullptr, bool menuOnly = false);
    RibbonButton *addSmall(QAction *action, QMenu *menu = nullptr, bool menuOnly = false, bool text = true); ///< three of them below each other
    void addWidget(QWidget *w);                  ///< full height
    void addRows(const QList<QList<QWidget *>> &rows);
    static RibbonButton *button(QAction *action, QMenu *menu = nullptr, RibbonButton::Kind kind = RibbonButton::IconOnly);
    static QWidget *gap(int px = 4);
    void setCollapsed(bool on);
    bool collapsed() const { return m_collapsed; }
    int fullWidth() const;
    int smallWidth() const;

protected:
    void paintEvent(QPaintEvent *) override;

private:
    QString m_title;
    QWidget *m_content;
    QHBoxLayout *m_row;
    QGridLayout *m_small = nullptr;
    int m_smallCount = 0;
    RibbonButton *m_button;
    bool m_collapsed = false;
};

class LIN09UI RibbonPage : public QWidget
{
    Q_OBJECT
public:
    explicit RibbonPage(QWidget *parent);
    RibbonGroup *addGroup(const QString &title, const QIcon &icon = {});

protected:
    void resizeEvent(QResizeEvent *) override;

private:
    QList<RibbonGroup *> m_groups;
    QHBoxLayout *m_layout;
};

class LIN09UI Ribbon : public QWidget
{
    Q_OBJECT
public:
    explicit Ribbon(QWidget *parent = nullptr);
    QMenu *fileMenu() const { return m_file; }
    RibbonPage *addPage(const QString &title);
    void setCurrent(int i);
    int current() const { return m_current; }
    void setPageShown(int i, bool on); ///< for tabs that only exist while something is being edited
    void setMinimized(bool on);
    void setHelp(const QString &topic) { m_help = topic; }
    static constexpr int TabHeight = 25, BodyHeight = 94;

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void wheelEvent(QWheelEvent *e) override;

private:
    void openFileMenu();
    QRect tabRect(int i) const;
    int at(const QPoint &p) const; ///< -2 file button, -3 minimise, -4 help, -1 nothing, else the tab
    QMenu *m_file;
    QStringList m_titles;
    QSet<int> m_hidden;
    QList<RibbonPage *> m_pages;
    int m_current = 0, m_hover = -1;
    bool m_min = false, m_fileOpen = false;
    QString m_help;
};

/// Pictures to choose from, as the shapes in Paint
class LIN09UI Gallery : public QWidget
{
    Q_OBJECT
public:
    Gallery(const QSize &cell, int columns, int rows, QWidget *parent = nullptr);
    void add(const QIcon &icon, const QString &tip);
    void setCurrent(int i) { m_current = i; update(); }
    int current() const { return m_current; }
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }

Q_SIGNALS:
    void picked(int i);

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *) override;
    void wheelEvent(QWheelEvent *e) override;
    bool event(QEvent *e) override;

private:
    int at(const QPoint &p) const;
    void showAll();
    QSize m_cell;
    int m_columns, m_rows, m_top = 0, m_hover = -1, m_current = -1;
    QList<QPair<QIcon, QString>> m_items;
};
}
