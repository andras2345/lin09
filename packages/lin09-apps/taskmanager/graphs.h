// SPDX-License-Identifier: GPL-2.0-or-later
// Green light on black: the meters and the curves
#pragma once
#include <QWidget>

/// A column of small green lamps with a value below
class Meter : public QWidget
{
    Q_OBJECT
public:
    explicit Meter(QWidget *parent = nullptr);
    void set(qreal percent, const QString &text, qreal kernel = 0);
    QSize sizeHint() const override { return {74, 96}; }

protected:
    void paintEvent(QPaintEvent *) override;

private:
    qreal m_value = 0, m_kernel = 0;
    QString m_text;
};

/// Curves that wander to the left
class Graph : public QWidget
{
    Q_OBJECT
public:
    explicit Graph(const QList<QColor> &colors, QWidget *parent = nullptr);
    void add(const QList<qreal> &values);
    void setTop(qreal top, const QStringList &labels = {}); ///< the value at the upper edge, and words for the edge, the middle and the bottom
    void show(int line, bool on);
    qreal highest() const; ///< of all that can be seen
    QSize sizeHint() const override { return {200, 96}; }
    QSize minimumSizeHint() const override { return {24, 50}; }

protected:
    void paintEvent(QPaintEvent *) override;

private:
    QList<QColor> m_colors;
    QList<bool> m_shown;
    QList<QList<qreal>> m_values; ///< the newest at the end
    qreal m_top = 100;
    QStringList m_labels;
    quint64 m_count = 0;
};
