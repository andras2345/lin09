// SPDX-License-Identifier: GPL-2.0-or-later
// The look of the setup and of the first start: a whole screen with the wallpaper, one window of glass in its middle
// and the bar with the two steps at the bottom
#pragma once
#include "widgets.h"
#include <QPixmap>

class QPushButton;
class QStackedWidget;

namespace Setup
{
using namespace Lin09;

/// One page of the window. Its owner connects next() and back().
class Page : public QWidget
{
    Q_OBJECT
public:
    explicit Page(const QString &heading, QWidget *parent = nullptr);
    bool canGoBack = true;
    bool hasFooter = true;
    QVBoxLayout *body() const { return m_body; }
    QPushButton *addButton(const QString &text, bool isDefault = false); ///< at the right of the lower bar
    QPushButton *nextButton() const { return m_next; }
    void setHeading(const QString &text) { m_heading->setText(text); }
    virtual void shown() { } ///< the page comes to the front

Q_SIGNALS:
    void next();
    void back();

private:
    friend class Pane;
    QVBoxLayout *m_body;
    QLabel *m_heading;
    QList<QPushButton *> m_buttons;
    QPushButton *m_next = nullptr;
};

/// The window with its glass frame. It can be pulled around with the mouse.
class Pane : public QWidget
{
    Q_OBJECT
public:
    enum Kind {
        Picture, ///< the wallpaper is also the background of the contents, with a thin title bar
        Pages,   ///< white, with a back button beside the title
        First    ///< the same with more glass above, for the first start
    };
    Pane(Kind kind, const QString &title, const QSize &size, QWidget *stage);
    void add(QWidget *page);
    void show(QWidget *page);
    QWidget *page() const;
    bool closable = true;

Q_SIGNALS:
    void closed();

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *) override;
    void keyPressEvent(QKeyEvent *e) override;

private:
    int top() const;       ///< the height of the glass above the pages
    int titleLine() const; ///< the middle of the title in it
    QRect client() const;
    QRect closeButton() const;
    void updateFooter();
    Kind m_kind;
    QString m_title;
    OrbButton *m_back;
    QStackedWidget *m_pages;
    QWidget *m_footer;
    QHBoxLayout *m_foot;
    QPoint m_grab;
    bool m_pulled = false, m_closeHot = false, m_closeDown = false;
};

/// The whole screen
class Stage : public QWidget
{
    Q_OBJECT
public:
    explicit Stage(const QString &title);
    void setPane(Pane *pane);
    void setSteps(const QStringList &names); ///< "Collecting information", "Installing Lin09"
    void setProgress(int step, qreal part);  ///< the green line: 0 to 1 of the given step
    void setText(const QString &big, const QString &small = {}); ///< instead of a window, for "Preparing your desktop"
    const QPixmap &wallpaper() const { return m_wallpaper; }
    const QPixmap &blurred() const { return m_blurred; }

Q_SIGNALS:
    void consoleRequested(); ///< Shift+F10

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void keyPressEvent(QKeyEvent *e) override;
    void closeEvent(QCloseEvent *e) override;

private:
    void place();
    QRect bar() const;
    QImage m_source;
    QPixmap m_wallpaper, m_blurred;
    Pane *m_pane = nullptr;
    QStringList m_steps;
    QList<qreal> m_parts;
    QString m_big, m_small;
    QTimer *m_ring;
    int m_angle = 0;
};

/// The ring that turns while the computer is busy, as in the pointer
void paintRing(QPainter *p, const QRectF &r, int angle);

/// A picture, a blue title and lines of explanation, as in "Which type of installation do you want?"
class Choice : public QAbstractButton
{
    Q_OBJECT
public:
    Choice(const QIcon &icon, const QString &title, const QString &text, QWidget *parent = nullptr, int iconSize = 48);
    void setText(const QString &text) { m_text = text, updateGeometry(), update(); }
    void setTitle(const QString &title) { QAbstractButton::setText(title), update(); } ///< an & stands for the letter for the keyboard
    QColor titleColor, textColor; ///< blue and black without them
    int pictureSize = 0;           ///< when the picture is smaller than its column
    QSize sizeHint() const override;
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int w) const override;

protected:
    void paintEvent(QPaintEvent *) override;
    void keyPressEvent(QKeyEvent *e) override;

private:
    QIcon m_icon;
    QString m_text;
    int m_iconSize;
    Hover *m_hover;
};

/// "Lin09" with the leaves, in white for the wallpaper or dark for a white page
class Logo : public QWidget
{
    Q_OBJECT
public:
    Logo(bool large, QWidget *parent = nullptr);
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *) override;

private:
    bool m_large;
};

/// Shows a topic of Lin09's help in a small window, because the help program needs a desktop
void showTopic(QWidget *parent, const QString &topic);
}
