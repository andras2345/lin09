// SPDX-License-Identifier: GPL-2.0-or-later
// Windows whose glass frame reaches into the contents, as in Windows 7's Explorer and Paint
#pragma once
#include "app.h"
#include <QAction>
#include <QMainWindow>
#include <QPointer>

namespace Lin09
{
/// A bar on the glass. Empty places move the window.
class LIN09UI GlassBar : public QWidget
{
    Q_OBJECT
public:
    explicit GlassBar(QWidget *parent = nullptr);
    bool edge = true; ///< the line below, where the contents start

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
};

/// Ctrl+Tab turns the pages of a window, wherever the focus is. True when the key was used.
LIN09UI bool turnPage(QWidget *window, QKeyEvent *e);

class LIN09UI Window : public QMainWindow
{
    Q_OBJECT
public:
    explicit Window(QWidget *parent = nullptr);
    ~Window() override;
    void setGlassBar(GlassBar *bar);                  ///< the top of the window becomes glass
    void setFrame(bool title, bool icon);             ///< what the frame shows
    void setCloseOnly();                              ///< no buttons for Minimize and Maximize
    bool closeOnly() const;
    void setBack(QAction *action);                    ///< the round button of a wizard, at the left in the title bar
    void addQuick(QChar letter, QAction *action);     ///< a button in the title bar: s save, u undo, r redo, n new, o open, p print
    void setStartSize(const QSize &size);             ///< and remembers what the user makes of it
    void toggleFullScreen();

protected:
    bool event(QEvent *e) override;
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *e) override;
    void showEvent(QShowEvent *e) override;
    void closeEvent(QCloseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;

private:
    void updateHints();
    void updateBlur();
    class Link;
    Link *m_link;
    QPointer<GlassBar> m_bar;
    friend class Link;
};
}
