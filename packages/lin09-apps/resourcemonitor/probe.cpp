// SPDX-License-Identifier: GPL-2.0-or-later
#include "probe.h"
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <dirent.h>
#include <fcntl.h>
#include <linux/filter.h>
#include <linux/if_ether.h>
#include <linux/if_packet.h>
#include <mutex>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>

static QByteArray all(const QByteArray &file)
{
    const int f = open(file.constData(), O_RDONLY | O_CLOEXEC);
    if (f < 0)
        return {};
    QByteArray r;
    char part[16384];
    for (ssize_t n; (n = read(f, part, sizeof part)) > 0;)
        r.append(part, n);
    close(f);
    return r;
}
static qint64 number(const QByteArray &text, const QByteArray &name, int base = 10)
{
    const int i = text.startsWith(name) ? 0 : text.indexOf('\n' + name) + 1;
    return i || text.startsWith(name) ? text.mid(i + name.size(), 24).split('\n')[0].trimmed().toLongLong(nullptr, base) : 0;
}

/// Calls @p f with the numbers and the targets of all open files of a process. false: not allowed.
static bool each(const char *pid, const std::function<void(const char *fd, const QByteArray &target)> &f)
{
    const QByteArray dir = QByteArray("/proc/") + pid + "/fd";
    auto *d = opendir(dir.constData());
    if (!d)
        return false;
    char target[4096];
    while (const auto *e = readdir(d)) {
        if (e->d_name[0] == '.')
            continue;
        const auto n = readlinkat(dirfd(d), e->d_name, target, sizeof target);
        if (n > 0)
            f(e->d_name, QByteArray(target, n));
    }
    closedir(d);
    return true;
}
static bool isFile(const QByteArray &target) { return target.startsWith('/') && !target.startsWith("/dev/") && !target.startsWith("/proc/") && !target.startsWith("/sys/") && !target.startsWith("/memfd:"); }

static void eachProcess(const std::function<void(const char *pid)> &f)
{
    auto *d = opendir("/proc");
    if (!d)
        return;
    while (const auto *e = readdir(d))
        if (e->d_name[0] >= '1' && e->d_name[0] <= '9')
            f(e->d_name);
    closedir(d);
}

static QHash<int, Bytes> packets();

Snapshot Probe::look()
{
    Snapshot l;
    QHash<quint64, Open> now;
    eachProcess([&](const char *name) {
        const int pid = atoi(name);
        const QByteArray dir = QByteArray("/proc/") + name;
        bool busy = false;
        if (const auto io = all(dir + "/io"); !io.isEmpty()) {
            const auto r = number(io, "read_bytes:"), w = number(io, "write_bytes:"), c = number(io, "rchar:") + number(io, "wchar:");
            l.io[pid] = {r, w};
            // it is enough to look closely at those that do something
            busy = !m_bytes.contains(pid) || m_bytes[pid] != c;
            m_bytes[pid] = c;
        }
        each(name, [&](const char *fd, const QByteArray &target) {
            if (target.startsWith("socket:[")) {
                l.sockets[target.mid(8, target.size() - 9).toUInt()] = pid;
                return;
            }
            if (!isFile(target))
                return;
            const quint64 key = quint64(pid) << 32 | quint32(atoi(fd));
            const auto before = m_open.constFind(key);
            if (!busy && before != m_open.constEnd()) {
                now.insert(key, *before);
                return;
            }
            const auto info = all(dir + "/fdinfo/" + fd);
            const Open o{quint64(number(info, "ino:")) + (quint64(number(info, "mnt_id:")) << 48), number(info, "pos:")};
            now.insert(key, o);
            if (before == m_open.constEnd() || before->file != o.file || before->at == o.at)
                return;
            const bool writes = number(info, "flags:", 8) & (O_WRONLY | O_RDWR);
            const auto bytes = qMax<qint64>(0, o.at - before->at); // back to the start is not a transfer
            if (bytes)
                l.files << FileUse{pid, QFile::decodeName(target), writes ? 0 : bytes, writes ? bytes : 0};
        });
    });
    m_open = now;
    l.udp = packets();
    return l;
}

// ---- UDP

static std::mutex countLock;
static QHash<int, Bytes> counted;

static QHash<int, Bytes> packets()
{
    const std::lock_guard g(countLock);
    return counted;
}
void Probe::countPackets()
{
    const int s = socket(AF_PACKET, SOCK_DGRAM | SOCK_CLOEXEC, htons(ETH_P_ALL));
    if (s < 0)
        return;
    // the kernel throws away what is not UDP, and all but the first 64 bytes of the rest
    sock_filter code[] = {
        BPF_STMT(BPF_LD | BPF_B | BPF_ABS, 0),      BPF_STMT(BPF_ALU | BPF_AND | BPF_K, 0xf0), BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, 0x40, 0, 2),
        BPF_STMT(BPF_LD | BPF_B | BPF_ABS, 9),      BPF_JUMP(BPF_JMP | BPF_JA, 2, 0, 0),       BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, 0x60, 0, 3),
        BPF_STMT(BPF_LD | BPF_B | BPF_ABS, 6),      BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, IPPROTO_UDP, 0, 1), BPF_STMT(BPF_RET | BPF_K, 64),
        BPF_STMT(BPF_RET | BPF_K, 0),
    };
    const sock_fprog program{sizeof code / sizeof *code, code};
    if (setsockopt(s, SOL_SOCKET, SO_ATTACH_FILTER, &program, sizeof program)) {
        close(s);
        return;
    }
    std::thread([s] {
        quint8 b[64];
        for (;;) {
            sockaddr_ll from = {};
            socklen_t size = sizeof from;
            const auto n = recvfrom(s, b, sizeof b, 0, reinterpret_cast<sockaddr *>(&from), &size);
            if (n < 0 && errno != EINTR)
                return;
            const bool six = n > 0 && b[0] >> 4 == 6;
            const int head = six ? 40 : (b[0] & 15) * 4;
            if (n < head + 8 || (!six && ((b[6] & 0x1f) || b[7]))) // the later parts of a packet that was cut have no ports
                continue;
            const qint64 bytes = six ? 40 + (b[4] << 8 | b[5]) : b[2] << 8 | b[3];
            const bool out = from.sll_pkttype == PACKET_OUTGOING;
            if (!out && from.sll_pkttype != PACKET_HOST)
                continue;
            const quint8 *port = b + head + (out ? 0 : 2);
            const std::lock_guard g(countLock);
            auto &c = counted[port[0] << 8 | port[1]];
            (out ? c.second : c.first) += bytes;
        }
    }).detach();
}

QList<Handle> Probe::handles(int pid)
{
    QList<Handle> l;
    each(QByteArray::number(pid).constData(), [&](const char *fd, const QByteArray &target) {
        const auto name = QFile::decodeName(target);
        if (target.startsWith("socket:"))
            l << Handle{pid, "Socket", name.mid(7)};
        else if (target.startsWith("pipe:"))
            l << Handle{pid, "Pipe", name.mid(5)};
        else if (target.startsWith("anon_inode:"))
            l << Handle{pid, "Event", name.mid(11)};
        else if (target.startsWith("/memfd:"))
            l << Handle{pid, "Section", name.mid(7)};
        else if (target.startsWith("/dev/"))
            l << Handle{pid, "Device", name};
        else {
            struct stat s;
            const bool folder = !stat(QByteArray("/proc/" + QByteArray::number(pid) + "/fd/" + fd).constData(), &s) && S_ISDIR(s.st_mode);
            l << Handle{pid, folder ? "Directory" : "File", name};
        }
    });
    return l;
}
QStringList Probe::modules(int pid)
{
    QStringList l;
    for (const auto &line : all("/proc/" + QByteArray::number(pid) + "/maps").split('\n')) {
        // "7f… r-xp 00000000 08:01 1234   /usr/lib64/libc.so.6": code, not data
        const int path = line.indexOf('/');
        if (path > 0 && line.mid(line.indexOf(' ') + 1, 4).contains('x'))
            l << QFile::decodeName(line.mid(path));
    }
    l.removeDuplicates();
    return l;
}
QList<Handle> Probe::search(const QString &words)
{
    QList<Handle> found;
    eachProcess([&](const char *pid) {
        for (const auto &h : handles(atoi(pid)))
            if (h.name.contains(words, Qt::CaseInsensitive))
                found << h;
        for (const auto &m : modules(atoi(pid)))
            if (m.contains(words, Qt::CaseInsensitive))
                found << Handle{atoi(pid), "Module", m};
    });
    return found;
}

QJsonObject toJson(const Snapshot &l)
{
    QJsonObject io, sockets;
    for (const auto &[pid, bytes] : l.io.asKeyValueRange())
        io[QString::number(pid)] = QJsonArray{bytes.first, bytes.second};
    for (const auto &[socket, pid] : l.sockets.asKeyValueRange())
        sockets[QString::number(socket)] = pid;
    QJsonArray files;
    for (const auto &f : l.files)
        files << QJsonArray{f.pid, f.path, f.read, f.written};
    QJsonObject udp;
    for (const auto &[port, bytes] : l.udp.asKeyValueRange())
        udp[QString::number(port)] = QJsonArray{bytes.first, bytes.second};
    return {{"io", io}, {"sockets", sockets}, {"files", files}, {"udp", udp}};
}
QJsonArray toJson(const QList<Handle> &l)
{
    QJsonArray a;
    for (const auto &h : l)
        a << QJsonArray{h.pid, h.type, h.name};
    return a;
}
