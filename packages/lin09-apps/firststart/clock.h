// SPDX-License-Identifier: GPL-2.0-or-later
// The calendar and the clock of "Review your time and date settings"
#pragma once
#include <QDateTime>
#include <QWidget>

namespace Setup
{
class Clock : public QWidget
{
    Q_OBJECT
public:
    explicit Clock(QWidget *parent = nullptr);
    void setTime(const QTime &time);
    QSize sizeHint() const override { return {152, 152}; }

protected:
    void paintEvent(QPaintEvent *) override;

private:
    QTime m_time;
};

class Calendar : public QWidget
{
    Q_OBJECT
public:
    explicit Calendar(QWidget *parent = nullptr);
    QDate date() const { return m_date; }
    void setDate(const QDate &date);
    QSize sizeHint() const override { return {212, 172}; }

Q_SIGNALS:
    void picked(const QDate &date); ///< by the person, not by setDate()

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *) override;
    void wheelEvent(QWheelEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;

private:
    QDate first() const; ///< the day in the upper left corner
    QRectF cell(int i) const;
    QRect arrow(bool next) const;
    void turn(int months);
    void pick(const QDate &date);
    QDate m_date, m_month; ///< the selected day, and the first day of the month that shows
    QPointF m_mouse{-1, -1};
};
}
