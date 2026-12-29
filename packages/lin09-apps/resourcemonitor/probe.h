// SPDX-License-Identifier: GPL-2.0-or-later
// What single programs do with files and networks, from /proc. A user can look into their own programs,
// the administrator into all of them: then lin09-resource-probe does the same as root and sends the answers.
#pragma once
#include <QHash>
#include <QJsonObject>

struct FileUse {
    int pid = 0;
    QString path;
    qint64 read = 0, written = 0; ///< bytes since the last look
};
struct Handle {
    int pid = 0;
    QString type, name;
};
using Bytes = std::pair<qint64, qint64>; ///< in and out
struct Snapshot {
    QHash<int, Bytes> io;        ///< bytes read from drives and written to them so far
    QHash<quint32, int> sockets; ///< whose socket it is
    QList<FileUse> files;
    QHash<int, Bytes> udp;       ///< by the port on this computer; only the administrator can count these
};

/// Looks into the programs that this user may look into
class Probe
{
public:
    Snapshot look();
    static QList<Handle> handles(int pid);
    static QStringList modules(int pid);
    static QList<Handle> search(const QString &words); ///< all open files and other things with these words in the name
    /// The kernel counts the bytes of TCP connections, but not those of UDP (video calls, HTTP/3). This sees every
    /// packet's head and counts them; it never looks at what is inside.
    void countPackets();

private:
    struct Open {
        quint64 file = 0;
        qint64 at = 0;
    };
    QHash<quint64, Open> m_open; ///< how far each program was in its files
    QHash<int, qint64> m_bytes;
};

QJsonObject toJson(const Snapshot &l);
QJsonArray toJson(const QList<Handle> &l);
