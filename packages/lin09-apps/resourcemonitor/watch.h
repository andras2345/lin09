// SPDX-License-Identifier: GPL-2.0-or-later
// Everything that the pages show: looked at once a second, with averages of the last minute
#pragma once
#include "eyes.h"
#include "sampler.h"
#include "services.h"
#include <QSet>

/// Bytes a second of many things, on average over the last minute
class Minute
{
public:
    void begin(qreal seconds); ///< a new look, so many seconds after the last one
    void add(const QString &key, qreal in, qreal out);
    std::pair<qreal, qreal> of(const QString &key) const;
    QStringList keys() const { return m_sum.keys(); }

private:
    struct Sum {
        qreal in = 0, out = 0;
        int count = 0;
    };
    QList<QHash<QString, std::pair<qreal, qreal>>> m_looks;
    QList<qreal> m_seconds;
    QHash<QString, Sum> m_sum;
    qreal m_passed = 0;
};

class Watch : public QObject
{
    Q_OBJECT
public:
    explicit Watch(QObject *parent = nullptr);
    void setRunning(bool on);
    bool running() const { return m_timer.isActive(); }

    Eyes eyes;
    Gate gate;
    /// The programs whose boxes are checked. The other lists then show only what belongs to them.
    QStringList chosen;
    void choose(const QStringList &pids);
    bool wanted(int pid) const { return chosen.isEmpty() || m_chosen.contains(pid); }
    QString filterText() const; ///< for the orange bar
    static QString name(int pid);

    qreal average(int pid) const; ///< of the processor, in percent
    qreal cpuOf(const Service &s, qreal *average) const;
    QMap<QString, Service> services;
    qreal servicesCpu = 0, chosenCpu = 0, frequency = -1; ///< percent
    Minute io, files, net;                                ///< by "pid", "pid|file" and "pid|address"
    qreal read = 0, written = 0, chosenIo = 0;            ///< bytes a second, right now
    qreal in = 0, out = 0, chosenNet = 0, busyNet = 0;    ///< bits a second, right now; percent of the fastest adapter
    int newFaults = 0, chosenFaults = 0;                  ///< a second
    QList<Drive> drives;
    QList<LogicalDisk> volumes;
    QList<Connection> tcp;
    QList<Listener> listeners;
    QHash<quint32, int> owner; ///< of the sockets

Q_SIGNALS:
    void ticked();
    void filtered();

private:
    void tick();
    void take(const Snapshot &l);
    QTimer m_timer;
    Drives m_drives;
    QHash<int, QList<qreal>> m_cpu;
    QSet<int> m_chosen;
    QHash<int, Bytes> m_io, m_udp;
    QHash<quint32, std::pair<quint64, quint64>> m_tcp;
    qint64 m_when = 0;
    int m_turn = 0;
    bool m_busy = false, m_loading = false;
};
