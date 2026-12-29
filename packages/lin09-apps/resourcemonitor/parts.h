// SPDX-License-Identifier: GPL-2.0-or-later
// What the pages are built of: sections that fold, and charts of the last minute
#pragma once
#include <QAbstractButton>
#include <QWidget>

class KConfigGroup;
class QLabel;
class QScrollArea;
class QToolButton;
class QVBoxLayout;
namespace Lin09
{
class Hover;
}

/// The round button that folds things
class Fold : public QAbstractButton
{
    Q_OBJECT
public:
    explicit Fold(bool sideways, QWidget *parent = nullptr);
    bool open = true;
    QSize sizeHint() const override { return {19, 19}; }

protected:
    void paintEvent(QPaintEvent *) override;

private:
    bool m_sideways;
    Lin09::Hover *m_hover;
};

/// A grey bar with a title and small numbers, and what belongs to it below. The lower edge can be pulled.
class Section : public QWidget
{
    Q_OBJECT
public:
    Section(const QString &id, const QString &title, QWidget *content, int height, QWidget *parent = nullptr);
    void setNumbers(const QString &green, const QString &blue = {}); ///< with a small square in front of each
    void setFilter(const QString &text);                             ///< the orange bar; nothing takes it away
    void addTool(QWidget *w);                                        ///< at the right side of the bar
    void setOpen(bool on);
    bool isOpen() const { return m_open; }
    QWidget *content() const { return m_content; }
    void save(KConfigGroup g) const;
    void load(const KConfigGroup &g);

Q_SIGNALS:
    void folded(bool open);

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override { lay(); }
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;

private:
    void lay();
    QString m_id, m_title, m_green, m_blue, m_filter;
    QWidget *m_content, *m_tool = nullptr;
    Fold *m_fold;
    int m_height, m_first, m_grab = -1;
    bool m_open = true, m_firstOpen = true;
    friend class Sections;
};

/// Sections below each other
class Sections : public QWidget
{
    Q_OBJECT
public:
    explicit Sections(QWidget *parent = nullptr);
    Section *add(const QString &id, const QString &title, QWidget *content, int height, bool open = true);
    void save(KConfigGroup g) const;
    void load(const KConfigGroup &g);

private:
    QVBoxLayout *m_layout;
    QList<Section *> m_all;
};

/// A minute of something: green and filled, a blue line, and an orange one for the programs that are checked
class Chart : public QWidget
{
    Q_OBJECT
public:
    explicit Chart(const QString &title, bool first = false, QWidget *parent = nullptr);
    void setTitle(const QString &t);
    void add(qreal green, qreal blue = -1, qreal orange = -1); ///< in percent of the top; below 0 is nothing
    void setTop(qreal top, const QString &text, const QString &bottom); ///< the green and orange values are divided by this
    qreal highest() const;                                              ///< of the green line
    void setPicture(int height);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return {90, sizeHint().height()}; }

protected:
    void paintEvent(QPaintEvent *) override;

private:
    QString m_title, m_text = "100%", m_bottom = "0%";
    QList<qreal> m_green, m_blue, m_orange;
    qreal m_top = 100;
    int m_picture = 96;
    quint64 m_count = 0;
    bool m_first;
};

/// The charts at the right side, with the button that folds them away and the one for their size
class Charts : public QWidget
{
    Q_OBJECT
public:
    explicit Charts(QWidget *parent = nullptr);
    Chart *add(const QString &title);
    void setSize(int size); ///< 0 is large, 2 is small

private:
    QVBoxLayout *m_layout;
    QList<Chart *> m_all;
    int m_size = 0;
};

void paintBar(class QPainter *p, const QRect &r); ///< the grey metal of the headers

/// "10 KB/sec" and "100 Mbps": the next round number above a value
struct Scale {
    qreal top;
    QString text;
    static Scale bytes(qreal most);
    static Scale bits(qreal most);
    static Scale number(qreal most, const QString &unit = {});
};
