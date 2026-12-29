// SPDX-License-Identifier: GPL-2.0-or-later
#include "watch.h"
#include "system.h"
#include <QDateTime>
#include <QDir>

using namespace Lin09;

static constexpr int minute = 60;

void Minute::begin(qreal seconds)
{
    m_looks << QHash<QString, std::pair<qreal, qreal>>();
    m_seconds << seconds;
    m_passed += seconds;
    if (m_looks.size() <= minute)
        return;
    for (const auto &[key, bytes] : m_looks.first().asKeyValueRange()) {
        auto &s = m_sum[key];
        s.in -= bytes.first, s.out -= bytes.second;
        if (!--s.count)
            m_sum.remove(key);
    }
    m_passed -= m_seconds.takeFirst();
    m_looks.removeFirst();
}
void Minute::add(const QString &key, qreal in, qreal out)
{
    if (in <= 0 && out <= 0)
        return;
    auto &look = m_looks.last();
    if (!look.contains(key))
        ++m_sum[key].count;
    look[key].first += in, look[key].second += out;
    m_sum[key].in += in, m_sum[key].out += out;
}
std::pair<qreal, qreal> Minute::of(const QString &key) const
{
    const auto s = m_sum.value(key);
    const qreal passed = qMax(1.0, m_passed);
    return {qMax(0.0, s.in) / passed, qMax(0.0, s.out) / passed};
}

Watch::Watch(QObject *parent) : QObject(parent)
{
    connect(&m_timer, &QTimer::timeout, this, &Watch::tick);
    connect(&eyes, &Eyes::changed, this, [this] { m_io.clear(), m_udp.clear(), m_busy = false; });
}
void Watch::setRunning(bool on) { on ? m_timer.start(1000) : m_timer.stop(); }

void Watch::choose(const QStringList &pids)
{
    if (pids == chosen)
        return;
    chosen = pids;
    m_chosen.clear();
    for (const auto &p : pids)
        m_chosen << p.toInt();
    Q_EMIT filtered();
}
QString Watch::name(int pid)
{
    const auto p = Sampler::self()->processes.constFind(pid);
    return p == Sampler::self()->processes.constEnd() ? QString() : p->name;
}
QString Watch::filterText() const
{
    QStringList l;
    for (const auto &p : chosen)
        l << name(p.toInt());
    l.removeAll(QString());
    return chosen.isEmpty() ? QString() : "Filtered by " + l.join(", ");
}

void Watch::tick()
{
    auto *s = Sampler::self();
    s->sample();
    // the average use of the processor
    QHash<int, QList<qreal>> cpu;
    servicesCpu = chosenCpu = chosenFaults = 0;
    for (const auto &p : std::as_const(s->processes)) {
        auto l = m_cpu.value(p.pid);
        l << p.cpu;
        if (l.size() > minute)
            l.removeFirst();
        cpu[p.pid] = l;
        if (services.contains("s/" + p.unit))
            servicesCpu += p.cpu;
        if (m_chosen.contains(p.pid))
            chosenCpu += p.cpu, chosenFaults += p.newFaults;
    }
    m_cpu = cpu;
    newFaults = s->load.newFaults;
    // what has ended is no longer a filter
    auto left = chosen;
    left.removeIf([s](const QString &p) { return !s->processes.contains(p.toInt()); });
    choose(left);

    qreal now = 0, most = 0;
    for (const auto &c : QDir("/sys/devices/system/cpu").entryList({"cpu[0-9]*"})) {
        const QString dir = "/sys/devices/system/cpu/" + c + "/cpufreq/";
        now = qMax(now, firstLine(dir + "scaling_cur_freq").toDouble()), most = qMax(most, firstLine(dir + "cpuinfo_max_freq").toDouble());
    }
    frequency = most > 0 ? 100 * now / most : -1;

    drives = m_drives.look();
    read = written = 0;
    for (const auto &d : std::as_const(drives))
        read += d.read, written += d.written;
    in = out = busyNet = 0;
    for (const auto &a : std::as_const(s->adapters)) {
        in += a.inRate, out += a.outRate;
        if (a.speed > 0)
            busyNet = qMax(busyNet, 100 * qMax(a.inRate, a.outRate) / a.speed);
    }
    if (m_turn % 10 == 0) {
        volumes = ::volumes();
        gate.look();
    }
    if (m_turn++ % 5 == 0 && !std::exchange(m_loading, true))
        loadServices(this, [this](const QList<Service> &l) {
            m_loading = false;
            services.clear();
            QMap<QString, QString> texts;
            for (const auto &x : l) {
                texts[x.id] = x.text;
                if (!x.id.startsWith("app-")) // programs of the menu are no services, though systemd starts them so
                    services[x.key()] = x;
            }
            Sampler::self()->describe(texts);
        });
    if (m_busy) // the last look has not come back yet
        return Q_EMIT ticked();
    m_busy = true;
    eyes.look([this](const Snapshot &l) {
        m_busy = false;
        take(l);
        Q_EMIT ticked();
    });
}

void Watch::take(const Snapshot &l)
{
    const qint64 when = QDateTime::currentMSecsSinceEpoch();
    const qreal passed = m_when ? qMax(.05, (when - m_when) / 1000.0) : 1;
    m_when = when;
    io.begin(passed), files.begin(passed), net.begin(passed);
    chosenIo = chosenNet = 0;
    for (const auto &[pid, bytes] : l.io.asKeyValueRange()) {
        const auto before = m_io.value(pid, bytes);
        const qreal r = bytes.first - before.first, w = bytes.second - before.second;
        io.add(QString::number(pid), r, w);
        if (m_chosen.contains(pid))
            chosenIo += (r + w) / passed;
    }
    m_io = l.io;
    for (const auto &f : l.files)
        files.add(QString::number(f.pid) + '|' + f.path, f.read, f.written);

    owner = l.sockets;
    tcp = connections(), listeners = ::listeners();
    QHash<quint32, std::pair<quint64, quint64>> now;
    const auto use = [&](int pid, const QString &address, qreal in, qreal out) {
        if (!pid)
            return;
        net.add(QString::number(pid) + '|' + address, in, out);
        net.add(QString::number(pid), in, out);
        if (m_chosen.contains(pid))
            chosenNet += (in + out) * 8 / passed;
    };
    for (const auto &c : std::as_const(tcp)) {
        now[c.socket] = {c.in, c.out};
        // a connection that was not there before has done all of it in this second
        const auto before = m_tcp.value(c.socket, m_tcp.isEmpty() ? std::pair(c.in, c.out) : std::pair<quint64, quint64>());
        use(owner.value(c.socket), c.remote, qreal(c.in) - before.first, qreal(c.out) - before.second);
    }
    m_tcp = now;
    QSet<int> done;
    for (const auto &u : std::as_const(listeners))
        if (u.protocol == "UDP" && l.udp.contains(u.port) && !done.contains(u.port)) {
            done << u.port;
            const auto bytes = l.udp[u.port], before = m_udp.value(u.port, bytes);
            use(owner.value(u.socket), u.partner.isEmpty() ? "UDP port " + QString::number(u.port) : u.partner, bytes.first - before.first, bytes.second - before.second);
        }
    m_udp = l.udp;
    // a connected UDP socket is no open door
    listeners.removeIf([](const Listener &x) { return !x.partner.isEmpty(); });
}

qreal Watch::average(int pid) const
{
    const auto l = m_cpu.value(pid);
    return l.isEmpty() ? 0 : std::accumulate(l.cbegin(), l.cend(), 0.0) / qreal(l.size());
}
qreal Watch::cpuOf(const Service &s, qreal *all) const
{
    qreal cpu = 0;
    *all = 0;
    for (const auto &p : std::as_const(Sampler::self()->processes))
        if (p.unit == s.id)
            cpu += p.cpu, *all += average(p.pid);
    return cpu;
}
