// SPDX-License-Identifier: GPL-2.0-or-later
// The parts that Windows 7 programs are made of
#pragma once
#include "app.h"
#include <QAbstractButton>
#include <QAction>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QToolButton>
#include <QVariantAnimation>
#include <functional>

class QTextDocument;
class QTimer;
class QVBoxLayout;

namespace Lin09
{
/// Goes softly from 0 to 1 while the pointer is over a widget, and repaints it.
class LIN09UI Hover : public QVariantAnimation
{
    Q_OBJECT
public:
    explicit Hover(QWidget *w, int ms = 180);
    qreal value() const { return m_value; }
    void to(bool on);

protected:
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    QWidget *m_widget;
    qreal m_value = 0;
    int m_ms;
};

/// Back and Forward
class LIN09UI OrbButton : public QAbstractButton
{
    Q_OBJECT
public:
    OrbButton(bool left, int size = 28, QWidget *parent = nullptr);
    QSize sizeHint() const override { return {m_size, m_size}; }

protected:
    void paintEvent(QPaintEvent *) override;

private:
    bool m_left;
    int m_size;
    Hover *m_hover;
};

/// Signs of the players and the viewer, drawn in a box of 24 by 24
enum class Sign { None, Play, Pause, Stop, Previous, Next, Shuffle, Repeat, Volume, Mute, Zoom, Fit, Actual, RotateLeft, RotateRight, Delete, Slideshow, FullScreen, Library, NowPlaying, Eject, Record, Plus, Minus, Close, Forward, Rewind };
LIN09UI void paintSign(QPainter *p, const QRectF &r, Sign s, const QColor &c);

/// A round glass button. @p glossy is the big blue one in the middle.
class LIN09UI RoundButton : public QAbstractButton
{
    Q_OBJECT
public:
    RoundButton(Sign sign, const QString &tip, int size = 26, bool glossy = false, QWidget *parent = nullptr);
    void setSign(Sign s) { m_sign = s; update(); }
    QSize sizeHint() const override { return {m_size, m_size}; }

protected:
    void paintEvent(QPaintEvent *) override;

private:
    Sign m_sign;
    int m_size;
    bool m_glossy;
    Hover *m_hover;
};

/// A sign without a button around it. Held down, it repeats.
class LIN09UI SignButton : public QAbstractButton
{
    Q_OBJECT
public:
    SignButton(Sign sign, const QString &tip, bool dark, QWidget *parent, int size = 26);
    void setSign(Sign s) { m_sign = s, update(); }
    bool white = false;

Q_SIGNALS:
    void tapped();
    void held();

protected:
    void paintEvent(QPaintEvent *) override;

private:
    Sign m_sign;
    bool m_dark, m_long = false;
    Hover *m_hover;
    QTimer *m_timer;
};

/// What the buttons of the players and the viewer lie on: a light capsule with thin lines, and the dark blue pill in its middle
LIN09UI void paintCapsule(QPainter *p, const QRectF &r, const QList<qreal> &lines = {});
LIN09UI void paintPill(QPainter *p, const QRectF &r, bool dark = false);

struct Crumb {
    QString text;
    QVariant data;
};

/// "Computer > Pictures > Holiday", with a menu behind every arrow
class LIN09UI AddressBar : public QWidget
{
    Q_OBJECT
public:
    explicit AddressBar(QWidget *parent = nullptr);
    void setCrumbs(const QIcon &icon, const QList<Crumb> &crumbs, const QString &editText = {});
    void setProgress(qreal p) { m_progress = p; update(); } ///< 0 to 1, below 0 for none
    void setEditable(bool on) { m_editable = on; }
    void edit();
    void addHistory(const QString &text);
    std::function<void(const QVariant &data, QMenu *menu)> fillMenu; ///< the menu behind an arrow; empty data for the first one
    QSize sizeHint() const override { return {300, 26}; }
    QSize minimumSizeHint() const override { return {120, 26}; }

Q_SIGNALS:
    void go(const QVariant &data);
    void typed(const QString &text);
    void refresh();

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *) override;
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    struct Part {
        QRect r;
        int crumb;
        bool arrow;
    };
    void lay();
    int partAt(const QPoint &p) const;
    QIcon m_icon;
    QList<Crumb> m_crumbs;
    QList<Part> m_parts;
    int m_first = 0, m_hoverPart = -1, m_open = -1;
    bool m_editable = true;
    qreal m_progress = -1;
    QString m_editText;
    QStringList m_history;
    QLineEdit *m_edit;
};

class LIN09UI SearchBox : public QLineEdit
{
    Q_OBJECT
public:
    explicit SearchBox(const QString &hint, QWidget *parent = nullptr);
    QSize sizeHint() const override { return {220, 26}; }

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;

private:
    Hover *m_hover;
};

/// The light blue bar with "Organize", "Open" and so on. Buttons that do not fit wait behind "»".
class LIN09UI CommandBar : public QWidget
{
    Q_OBJECT
public:
    explicit CommandBar(QWidget *parent = nullptr);
    QToolButton *add(QAction *action, bool text = true);
    QToolButton *addMenu(const QString &text, QMenu *menu, const QIcon &icon = {});
    void addWidget(QWidget *w) { m_layout->addWidget(w); }
    void addStretch() { m_layout->addStretch(1); }
    void addSpace(int px) { m_layout->addSpacing(px); }
    void addHelp(const QString &topic);
    void clear();
    QSize minimumSizeHint() const override { return {150, height()}; }

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override { fit(); }
    bool event(QEvent *e) override;

private:
    void fit();
    void showRest(); ///< the menu of "»"
    QHBoxLayout *m_layout;
    QToolButton *m_more;
    QList<QToolButton *> m_rest; ///< the buttons that do not fit
};

/// Blue text that does something
class LIN09UI Link : public QAbstractButton
{
    Q_OBJECT
public:
    explicit Link(const QString &text, QWidget *parent = nullptr, std::function<void()> action = {});
    QColor color;
    bool wrap = true;
    bool mnemonic = false; // an & in the text stands for an underlined letter
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;
    bool hasHeightForWidth() const override { return wrap; }
    int heightForWidth(int w) const override;

protected:
    void paintEvent(QPaintEvent *) override;
    bool event(QEvent *e) override;

private:
    QRect textRect(int width) const;
};

/// The pane at the left of the Control Panel with its links
class LIN09UI TaskPane : public QWidget
{
    Q_OBJECT
public:
    explicit TaskPane(QWidget *parent = nullptr);
    Link *add(const QString &text, std::function<void()> action, const QIcon &icon = {});
    void addHeading(const QString &text);
    void addGap(int px = 10);
    void addStretch();
    void addWidget(QWidget *w);
    void clear();

protected:
    void paintEvent(QPaintEvent *) override;

private:
    QVBoxLayout *m_layout;
};

/// The pane at the bottom that tells about the selected file or program
class LIN09UI DetailsPane : public QWidget
{
    Q_OBJECT
public:
    explicit DetailsPane(QWidget *parent = nullptr);
    void show(const QPixmap &picture, const QString &title, const QString &subtitle, const QList<QPair<QString, QString>> &fields);
    void setPicture(const QPixmap &p);
    QSize sizeHint() const override { return {400, 72}; }

protected:
    void paintEvent(QPaintEvent *) override;

private:
    QPixmap m_picture;
    QString m_title, m_subtitle;
    QList<QPair<QString, QString>> m_fields;
};

/// The thin line that shows the place in a song and can be pulled
class LIN09UI SeekBar : public QWidget
{
    Q_OBJECT
public:
    explicit SeekBar(QWidget *parent = nullptr);
    void setRange(qint64 max) { m_max = max; update(); }
    void setValue(qint64 v) { if (!m_drag) m_value = v; update(); }
    bool dark = false;
    QSize sizeHint() const override { return {200, 12}; }

Q_SIGNALS:
    void moved(qint64 value);

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;

private:
    qint64 m_value = 0, m_max = 0;
    bool m_drag = false;
    Hover *m_hover;
};

/// Blue words with a thin line after them
class LIN09UI Heading : public QWidget
{
    Q_OBJECT
public:
    explicit Heading(const QString &text, QWidget *parent = nullptr);
    void setText(const QString &t) { m_text = t; update(); }
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *) override;

private:
    QString m_text;
};

LIN09UI QLabel *label(const QString &text, qreal factor = 1, const QColor &color = {}, bool wrap = true);
LIN09UI void paintPane(QPainter *p, const QRectF &r); ///< the light blue gradient of details panes and players
LIN09UI void help(const QString &topic);              ///< opens Help and Support
LIN09UI void drawOnPaper(const QTextDocument *doc, QPainter *p, const QRectF &part); ///< for printing: black text, also in the dark theme
}
