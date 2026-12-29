// SPDX-License-Identifier: GPL-2.0-or-later
#include "eyes.h"
#include "dialogs.h"
#include "system.h"
#include <QDBusArgument>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QStorageInfo>
#include <QXmlStreamReader>
#include <linux/inet_diag.h>
#include <linux/netlink.h>
#include <linux/rtnetlink.h>
#include <linux/sock_diag.h>
#include <linux/tcp.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>

using namespace Lin09;

// ---------------------------------------------------------------- own programs, or all

Eyes::Eyes(QObject *parent) : QObject(parent) { }
void Eyes::openAll(QWidget *window)
{
    if (m_helper)
        return;
    auto *p = processOf(this);
    p->setProgram("pkexec");
    p->setArguments({"/usr/libexec/lin09-resource-probe"});
    connect(p, &QProcess::readyReadStandardOutput, this, [this, p] {
        while (p->canReadLine()) {
            const auto line = p->readLine();
            if (!m_helper) { // the first answer: the password was right
                m_helper = p;
                m_waiting.clear();
                Q_EMIT changed();
            } else if (!m_waiting.isEmpty())
                m_waiting.takeFirst()(line);
        }
    });
    connect(p, &QProcess::finished, this, [=, this](int code) {
        const bool was = m_helper == p;
        p->deleteLater();
        if (was) {
            m_helper = nullptr;
            m_waiting.clear();
            Q_EMIT changed();
        } else if (code != 126 && code != 127) // 126 and 127: no password was given
            error(window, "Resource Monitor", "The programs of other users can't be shown", QString::fromLocal8Bit(p->readAllStandardError()).toHtmlEscaped());
    });
    p->start();
    p->write("hello\n");
}
void Eyes::ask(const QString &line, std::function<void(const QByteArray &)> then)
{
    if (m_waiting.size() > 8)
        return; // it does not keep up
    m_waiting << std::move(then);
    m_helper->write(line.toUtf8() + '\n');
}
void Eyes::look(std::function<void(const Snapshot &)> then)
{
    if (!m_helper)
        return then(m_probe.look());
    ask("look", [then](const QByteArray &out) {
        const auto o = QJsonDocument::fromJson(out).object();
        Snapshot l;
        const auto io = o["io"].toObject(), sockets = o["sockets"].toObject();
        for (auto i = io.begin(); i != io.end(); ++i)
            l.io[i.key().toInt()] = {i.value()[0].toInteger(), i.value()[1].toInteger()};
        for (auto i = sockets.begin(); i != sockets.end(); ++i)
            l.sockets[i.key().toUInt()] = i.value().toInt();
        const auto udp = o["udp"].toObject();
        for (auto i = udp.begin(); i != udp.end(); ++i)
            l.udp[i.key().toInt()] = {i.value()[0].toInteger(), i.value()[1].toInteger()};
        for (const auto &f : o["files"].toArray())
            l.files << FileUse{f[0].toInt(), f[1].toString(), f[2].toInteger(), f[3].toInteger()};
        then(l);
    });
}
static QList<Handle> read(const QByteArray &out)
{
    QList<Handle> l;
    for (const auto &h : QJsonDocument::fromJson(out).array())
        l << Handle{h[0].toInt(), h[1].toString(), h[2].toString()};
    return l;
}
static QString words(const QString &verb, const QList<int> &pids)
{
    QStringList l{verb};
    for (const int p : pids)
        l << QString::number(p);
    return l.join(' ');
}
void Eyes::handles(const QList<int> &pids, std::function<void(const QList<Handle> &)> then)
{
    if (m_helper)
        return ask(words("handles", pids), [then](const QByteArray &out) { then(read(out)); });
    QList<Handle> l;
    for (const int p : pids)
        l += Probe::handles(p);
    then(l);
}
void Eyes::modules(const QList<int> &pids, std::function<void(const QList<Handle> &)> then)
{
    if (m_helper)
        return ask(words("modules", pids), [then](const QByteArray &out) { then(read(out)); });
    QList<Handle> l;
    for (const int p : pids)
        for (const auto &m : Probe::modules(p))
            l << Handle{p, "Module", m};
    then(l);
}
void Eyes::search(const QString &what, std::function<void(const QList<Handle> &)> then)
{
    if (m_helper)
        return ask("search " + QString(what).replace('\n', ' '), [then](const QByteArray &out) { then(read(out)); });
    then(Probe::search(what));
}

// ---------------------------------------------------------------- sockets: the kernel answers over netlink

static void eachSocket(int family, int protocol, quint32 states, const std::function<void(const inet_diag_msg &, const tcp_info &)> &f)
{
    const int s = socket(AF_NETLINK, SOCK_DGRAM | SOCK_CLOEXEC, NETLINK_SOCK_DIAG);
    if (s < 0)
        return;
    struct {
        nlmsghdr head;
        inet_diag_req_v2 ask;
    } q = {};
    q.head.nlmsg_len = sizeof q, q.head.nlmsg_type = SOCK_DIAG_BY_FAMILY, q.head.nlmsg_flags = NLM_F_REQUEST | NLM_F_DUMP;
    q.ask.sdiag_family = quint8(family), q.ask.sdiag_protocol = quint8(protocol), q.ask.idiag_states = states;
    q.ask.idiag_ext = 1 << (INET_DIAG_INFO - 1);
    const timeval most{1, 0};
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &most, sizeof most);
    alignas(nlmsghdr) static char buffer[1 << 16];
    bool more = send(s, &q, sizeof q, 0) == sizeof q;
    while (more) {
        const auto got = recv(s, buffer, sizeof buffer, 0);
        if (got <= 0)
            break;
        unsigned left = unsigned(got);
        for (auto *h = reinterpret_cast<nlmsghdr *>(buffer); NLMSG_OK(h, left); h = NLMSG_NEXT(h, left)) {
            if (h->nlmsg_type == NLMSG_DONE || h->nlmsg_type == NLMSG_ERROR) {
                more = false;
                break;
            }
            const auto *m = static_cast<const inet_diag_msg *>(NLMSG_DATA(h));
            tcp_info info = {};
            int rest = int(h->nlmsg_len) - int(NLMSG_LENGTH(sizeof *m));
            for (auto *a = reinterpret_cast<const rtattr *>(m + 1); RTA_OK(a, rest); a = RTA_NEXT(a, rest))
                if (a->rta_type == INET_DIAG_INFO)
                    memcpy(&info, RTA_DATA(a), qMin<size_t>(sizeof info, RTA_PAYLOAD(a)));
            f(*m, info);
        }
    }
    close(s);
}
static QHostAddress address(int family, const __be32 *raw)
{
    if (family == AF_INET)
        return QHostAddress(ntohl(raw[0]));
    const QHostAddress a(reinterpret_cast<const quint8 *>(raw));
    bool mapped = false;
    const auto v4 = a.toIPv4Address(&mapped);
    return mapped && v4 && !a.isLoopback() ? QHostAddress(v4) : a;
}
static QString shown(const QHostAddress &a, int family)
{
    if (a.isLoopback())
        return family == AF_INET ? "IPv4 loopback" : "IPv6 loopback";
    if (a == QHostAddress::AnyIPv4 || a == QHostAddress::AnyIPv6)
        return family == AF_INET ? "IPv4 unspecified" : "IPv6 unspecified";
    return a.toString();
}

QList<Connection> connections()
{
    QList<Connection> l;
    for (const int family : {AF_INET, AF_INET6})
        eachSocket(family, IPPROTO_TCP, 1u << 1 /* established */, [&](const inet_diag_msg &m, const tcp_info &i) {
            const qreal sent = i.tcpi_segs_out;
            l << Connection{m.idiag_inode, shown(address(family, m.id.idiag_src), family), shown(address(family, m.id.idiag_dst), family), ntohs(m.id.idiag_sport), ntohs(m.id.idiag_dport),
                            i.tcpi_bytes_received, i.tcpi_bytes_acked, sent ? qMin(100.0, 100 * i.tcpi_total_retrans / sent) : 0, i.tcpi_rtt / 1000.0};
        });
    return l;
}
QList<Listener> listeners()
{
    QList<Listener> l;
    for (const int family : {AF_INET, AF_INET6})
        for (const int protocol : {IPPROTO_TCP, IPPROTO_UDP})
            // UDP has no real "listening": a socket without a partner is one that waits
            eachSocket(family, protocol, protocol == IPPROTO_TCP ? 1u << 10 : 1u << 7 | 1u << 1, [&](const inet_diag_msg &m, const tcp_info &) {
                const auto a = address(family, m.id.idiag_src);
                l << Listener{m.idiag_inode, shown(a, family), protocol == IPPROTO_TCP ? "TCP" : "UDP", ntohs(m.id.idiag_sport), a.isLoopback(),
                              protocol == IPPROTO_UDP && m.idiag_state == 1 ? shown(address(family, m.id.idiag_dst), family) : QString()};
            });
    return l;
}

// ---- the firewall

static const QString firewall = "org.fedoraproject.FirewallD1", zoneFace = firewall + ".zone";

void Gate::addService(const QString &name, int depth)
{
    QFile f("/etc/firewalld/services/" + name + ".xml");
    if (!f.exists())
        f.setFileName("/usr/lib/firewalld/services/" + name + ".xml");
    if (depth > 4 || !f.open(QFile::ReadOnly))
        return;
    for (QXmlStreamReader x(&f); !x.atEnd(); x.readNext()) {
        if (!x.isStartElement())
            continue;
        const auto a = x.attributes();
        if (const auto port = a.value("port").toString(); x.name() == u"port" && !port.isEmpty())
            m_open << Range{port.section('-', 0, 0).toInt(), port.section('-', -1).toInt(), a.value("protocol").toString()};
        else if (x.name() == u"include")
            addService(a.value("service").toString(), depth + 1);
    }
}
void Gate::look()
{
    const Bus fw{firewall, "/org/fedoraproject/FirewallD1"};
    m_open.clear();
    m_all = !fw.there();
    if (m_all)
        return;
    const auto get = [&](const QString &face, const QString &method, const QVariantList &args = {}) { return fw.ask(face, method, args, 3000); };
    QStringList zones;
    if (const auto active = get(zoneFace, "getActiveZones"); active.canConvert<QDBusArgument>())
        zones = qdbus_cast<QMap<QString, QMap<QString, QStringList>>>(active.value<QDBusArgument>()).keys();
    if (zones.isEmpty())
        zones << get(firewall, "getDefaultZone").toString();
    for (const auto &zone : std::as_const(zones)) {
        // the Control Panel turns the firewall off and closes it with rules that come before all others
        if (zone == "trusted" || get(zoneFace, "queryRichRule", {zone, R"(rule priority="-32767" accept)"}).toBool())
            m_all = true;
        if (get(zoneFace, "queryRichRule", {zone, R"(rule priority="-32767" drop)"}).toBool())
            continue;
        if (const auto ports = get(zoneFace, "getPorts", {zone}); ports.canConvert<QDBusArgument>())
            for (const auto &p : qdbus_cast<QList<QStringList>>(ports.value<QDBusArgument>()))
                m_open << Range{p.value(0).section('-', 0, 0).toInt(), p.value(0).section('-', -1).toInt(), p.value(1)};
        for (const auto &service : get(zoneFace, "getServices", {zone}).toStringList())
            addService(service, 0);
    }
}
bool Gate::open(int port, const QString &protocol) const
{
    return m_all || std::any_of(m_open.cbegin(), m_open.cend(), [&](const Range &r) { return port >= r.from && port <= r.to && !r.protocol.compare(protocol, Qt::CaseInsensitive); });
}

// ---------------------------------------------------------------- drives

QString driveOf(const QString &device)
{
    static QHash<QString, QString> known;
    auto &k = known[device];
    if (!k.isEmpty())
        return k;
    auto name = QFileInfo(QFileInfo(device).canonicalFilePath()).fileName();
    for (int n = 0; n < 6; ++n) { // a partition lies in the folder of its drive; "slaves" are what an encrypted volume lies on
        const QString dir = "/sys/class/block/" + name;
        if (const auto under = QDir(dir + "/slaves").entryList(QDir::AllEntries | QDir::NoDotAndDotDot); !under.isEmpty())
            name = under[0];
        else if (QFileInfo::exists(dir + "/partition"))
            name = QFileInfo(QFileInfo(dir).canonicalFilePath()).dir().dirName();
        else
            break;
    }
    return k = name;
}
QList<LogicalDisk> volumes()
{
    QList<LogicalDisk> l;
    QStringList seen;
    for (const auto &v : QStorageInfo::mountedVolumes()) {
        const auto device = QString::fromLocal8Bit(v.device());
        if (!device.startsWith("/dev/") || seen.contains(device) || v.bytesTotal() <= 0 || v.fileSystemType() == "squashfs")
            continue;
        seen << device;
        l << LogicalDisk{v.rootPath(), driveOf(device), v.bytesAvailable(), v.bytesTotal()};
    }
    return l;
}
QList<Drive> Drives::look()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch(), passed = m_when ? qMax<qint64>(1, now - m_when) : 0;
    m_when = now;
    QList<Drive> l;
    QFile f("/proc/diskstats");
    if (!f.open(QFile::ReadOnly))
        return l;
    for (const auto &line : f.readAll().split('\n')) {
        const auto w = line.simplified().split(' ');
        const auto id = QString::fromLatin1(w.value(2));
        static const QRegularExpression real("^(sd|hd|vd|xvd|nvme|mmcblk)");
        if (w.size() < 14 || !real.match(id).hasMatch() || QFileInfo::exists("/sys/class/block/" + id + "/partition"))
            continue;
        QList<quint64> v;
        for (int i = 3; i < 14; ++i)
            v << w[i].toULongLong();
        const auto old = m_before.value(id, v);
        const auto more = [&](int i) { return qreal(v[i] - qMin(v[i], old[i])); };
        Drive d{id};
        if (passed) {
            d.read = more(2) * 512000 / passed, d.written = more(6) * 512000 / passed;
            d.active = qMin(100.0, 100 * more(9) / passed), d.queue = more(10) / passed;
            const qreal done = more(0) + more(4);
            d.response = done ? (more(3) + more(7)) / done : 0;
        }
        m_before[id] = v;
        l << d;
    }
    return l;
}
