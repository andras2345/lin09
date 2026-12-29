// SPDX-License-Identifier: GPL-2.0-or-later
// Reads what the computer is doing right now, from /proc and /sys
#pragma once
#include <QMap>
#include <QObject>
#include <QTimer>

struct Process {
    int pid = 0, parent = 0, uid = -1, threads = 0, nice = 0;
    QString name, user, text, exe, command, unit;
    qreal cpu = 0;       ///< share of the whole processor in percent
    quint64 ticks = 0;   ///< processor time so far
    qint64 memory = 0, set = 0, peak = 0, swap = 0, read = -1, written = -1; ///< bytes; -1 is unknown
    qint64 commit = 0, shared = 0; ///< bytes: all that was asked for, and what other programs can use too
    quint64 faults = 0, start = 0; ///< @p start tells two programs with the same number apart
    int newFaults = 0;             ///< pages that had to come from a drive since the last time
    char state = 'S';              ///< as in /proc: R running, T stopped by somebody
    bool system = false; ///< the kernel itself
};

struct Adapter {
    QString id, name, state;
    bool wireless = false;
    qint64 in = 0, out = 0;         ///< bytes so far
    qreal inRate = 0, outRate = 0;  ///< bits a second
    qreal speed = 0;                ///< bits a second, 0 is unknown
};

struct Load {
    qreal cpu = 0, kernel = 0; ///< percent
    QList<qreal> cores, coreKernel;
    qint64 total = 0, cached = 0, available = 0, free = 0, committed = 0, limit = 0, reclaimable = 0, fixed = 0;
    qint64 handles = 0, threads = 0, seconds = 0;
    qint64 modified = 0, shmem = 0; ///< bytes that wait for a drive; memory that programs share
    int processes = 0, newFaults = 0;
    qreal memory() const { return total ? 100.0 * (total - available) / total : 0; }
};

class Sampler : public QObject
{
    Q_OBJECT
public:
    static Sampler *self();
    void setInterval(int ms); ///< 0 is a pause
    int interval() const { return m_timer.isActive() ? m_timer.interval() : 0; }
    void sample();
    void describe(const QMap<QString, QString> &units); ///< what the services of the system are for
    QMap<int, Process> processes;
    QList<Adapter> adapters;
    Load load;
    qreal ticksPerSecond;

Q_SIGNALS:
    void sampled();

private:
    Sampler();
    void readLoad();
    void readProcesses();
    void readAdapters();
    void identify(Process *p) const;
    struct Core {
        quint64 busy = 0, kernel = 0, all = 0;
    };
    QList<Core> m_cores;
    quint64 m_passed = 0; ///< ticks of all processors since the last time
    qint64 m_faults = -1;
    qint64 m_when = 0;
    QMap<QString, QString> m_units;
    QTimer m_timer;
};
