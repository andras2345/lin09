// SPDX-License-Identifier: GPL-2.0-or-later
#include "fader.h"
#include <QStyle>
#include <QTimerEvent>
#include <QWidget>
#include <algorithm>

Fader::Fader(QObject *parent)
    : QObject(parent)
{
    m_clock.start();
}

void Fader::watch(const QWidget *w)
{
    if (m_watched.contains(w))
        return;
    m_watched.insert(w);
    connect(w, &QObject::destroyed, this, [this, w] {
        m_fades.remove(w);
        m_running.remove(w);
        m_moving.remove(w);
        m_watched.remove(w);
    });
}

qreal Fader::value(const QWidget *w, int part, qreal target, int msUp, int msDown)
{
    if (!w)
        return target;
    auto &fades = m_fades[w];
    auto it = fades.find(part);
    if (it == fades.end()) { // first time that it gets painted: no change to show
        fades.insert(part, {target, target, 0, 0});
        watch(w);
        return target;
    }
    const qint64 now = m_clock.elapsed();
    const auto at = [&](const Fade &f) {
        if (f.ms <= 0 || now >= f.start + f.ms)
            return f.to;
        const qreal t = qreal(now - f.start) / f.ms;
        return f.from + (f.to - f.from) * (1 - (1 - t) * (1 - t));
    };
    const qreal is = at(*it);
    if (!qFuzzyCompare(1 + it->to, 1 + target)) {
        const int ms = w->style()->styleHint(QStyle::SH_Widget_Animation_Duration, nullptr, w) > 0 ? int((target > is ? msUp : msDown) * qMin(1.0, qAbs(target - is) + .15)) : 0;
        *it = {is, target, now, ms};
        if (ms > 0) {
            m_running.insert(w);
            if (!m_timer.isActive())
                m_timer.start(16, this);
            return is;
        }
        return target;
    }
    return is;
}

void Fader::moveOn(const QWidget *w, qint64 pause)
{
    watch(w);
    const qint64 now = m_clock.elapsed();
    auto &m = m_moving[w];
    if (m.asked) {
        // On Wayland, a window is painted again only when its last picture is on the screen. One delay can have other causes,
        // and a long one means that the window was hidden.
        const qint64 late = now - m.next;
        const bool waited = late > 20 && late < 2000;
        m_takes = waited && m_waited ? std::min<qint64>(now - m.painted, 500) : m_takes * 19 / 20;
        m_waited = waited;
    }
    m = {now, now + std::max(pause, 3 * m_takes), false};
    waitForNext();
}

void Fader::waitForNext()
{
    qint64 next = -1;
    for (const auto &m : std::as_const(m_moving))
        if (!m.asked && (next < 0 || m.next < next))
            next = m.next;
    if (next < 0)
        m_slowTimer.stop();
    else
        m_slowTimer.start(int(std::max<qint64>(1, next - m_clock.elapsed())), this);
}

void Fader::timerEvent(QTimerEvent *e)
{
    if (e->timerId() == m_slowTimer.timerId()) {
        const qint64 now = m_clock.elapsed();
        for (auto [w, m] : m_moving.asKeyValueRange()) {
            if (m.asked || m.next > now)
                continue;
            m.asked = true;
            const_cast<QWidget *>(w)->update(); // painting asks for the next round
        }
        waitForNext();
        return;
    }
    const qint64 now = m_clock.elapsed();
    const auto list = m_running;
    for (const QWidget *w : list) {
        bool busy = false;
        for (const Fade &f : std::as_const(m_fades[w]))
            busy |= now < f.start + f.ms;
        if (!busy)
            m_running.remove(w);
        const_cast<QWidget *>(w)->update();
    }
    if (m_running.isEmpty())
        m_timer.stop();
}
