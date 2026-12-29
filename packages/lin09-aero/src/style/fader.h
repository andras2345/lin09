// SPDX-License-Identifier: GPL-2.0-or-later
// Soft changes between the states of a widget (hovered, pressed, ...), and things that move all the time.
#pragma once
#include <QBasicTimer>
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QSet>

class QWidget;

class Fader : public QObject
{
    Q_OBJECT
public:
    explicit Fader(QObject *parent);
    /// Where the change towards @p target has got to. Without a widget (Qt Quick) or with animations off it is there at once.
    qreal value(const QWidget *w, int part, qreal target, int msUp = 180, int msDown = 420);
    /// The running time in ms, for things that move all the time
    qint64 time() const { return m_clock.elapsed(); }
    /// Asks for painting this widget once more after @p pause ms. It comes later where pictures take long, because there is
    /// no graphics driver: the movement must leave time for the work that goes on.
    void moveOn(const QWidget *w, qint64 pause = 40);

protected:
    void timerEvent(QTimerEvent *e) override;

private:
    struct Fade {
        qreal from = 0, to = 0;
        qint64 start = 0;
        int ms = 0;
    };
    struct Move {
        qint64 painted = 0, next = 0;
        bool asked = false; ///< the next time has come, and painting is on its way
    };
    void watch(const QWidget *w);
    void waitForNext();
    QHash<const QWidget *, QHash<int, Fade>> m_fades;
    QHash<const QWidget *, Move> m_moving;
    QSet<const QWidget *> m_running, m_watched;
    qint64 m_takes = 0; ///< ms until a picture is on the screen, where that is long
    bool m_waited = false;
    QBasicTimer m_timer, m_slowTimer;
    QElapsedTimer m_clock;
};
