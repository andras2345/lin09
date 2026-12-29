// SPDX-License-Identifier: GPL-2.0-or-later
// Where the numbers come from: the probe, the kernel's list of sockets, the drives and the firewall
#pragma once
#include "probe.h"
#include <QObject>
#include <functional>

class QProcess;

/// Asks the own eyes, or those of the administrator
class Eyes : public QObject
{
    Q_OBJECT
public:
    explicit Eyes(QObject *parent = nullptr);
    void openAll(QWidget *window); ///< asks for the password of an administrator
    bool all() const { return m_helper; }
    void look(std::function<void(const Snapshot &)> then);
    void handles(const QList<int> &pids, std::function<void(const QList<Handle> &)> then);
    void modules(const QList<int> &pids, std::function<void(const QList<Handle> &)> then); ///< the path is in "name"
    void search(const QString &words, std::function<void(const QList<Handle> &)> then);

Q_SIGNALS:
    void changed(); ///< all programs can be seen now, or no longer

private:
    void ask(const QString &line, std::function<void(const QByteArray &)> then);
    Probe m_probe;
    QProcess *m_helper = nullptr;
    QList<std::function<void(const QByteArray &)>> m_waiting;
};

// ---- what everybody can see

struct Connection {
    quint32 socket = 0;
    QString local, remote;
    int localPort = 0, remotePort = 0;
    quint64 in = 0, out = 0; ///< bytes so far
    qreal loss = 0, wait = 0; ///< percent and milliseconds
};
struct Listener {
    quint32 socket = 0;
    QString address, protocol;
    int port = 0;
    bool inside = false; ///< only programs on this computer can reach it
    QString partner;     ///< UDP only: the one address that it talks to, if there is one
};
struct Drive {
    QString id;                     ///< "nvme0n1"
    qreal active = 0, queue = 0;    ///< percent of the time, and how many requests wait
    qreal read = 0, written = 0;    ///< bytes a second
    qreal response = 0;             ///< milliseconds
};
struct LogicalDisk {
    QString name, drive;
    qint64 free = 0, total = 0;
};
QList<Connection> connections();
QList<Listener> listeners();
QString driveOf(const QString &device); ///< "nvme0n1" for "/dev/nvme0n1p3"; also through encryption
QList<LogicalDisk> volumes();
class Drives
{
public:
    QList<Drive> look();

private:
    QHash<QString, QList<quint64>> m_before;
    qint64 m_when = 0;
};
/// What the firewall lets in from the networks that the computer is in now
class Gate
{
public:
    void look();
    bool open(int port, const QString &protocol) const;

private:
    struct Range {
        int from, to;
        QString protocol;
    };
    void addService(const QString &name, int depth);
    QList<Range> m_open;
    bool m_all = true;
};
