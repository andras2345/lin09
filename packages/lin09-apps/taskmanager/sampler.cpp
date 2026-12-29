// SPDX-License-Identifier: GPL-2.0-or-later
#include "sampler.h"
#include "system.h"
#include <KService>
#include <KShell>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <pwd.h>
#include <unistd.h>

using namespace Lin09;

static QByteArray all(const QString &file)
{
    QFile f(file);
    return f.open(QIODevice::ReadOnly | QIODevice::Unbuffered) ? f.readAll() : QByteArray();
}
static qint64 field(const QByteArray &text, const char *name) ///< a number after "name:"
{
    const int i = text.startsWith(name) ? 0 : text.indexOf(QByteArray("\n") + name) + 1;
    if (i <= 0 && !text.startsWith(name))
        return 0;
    int k = i + int(qstrlen(name)) + 1;
    while (k < text.size() && (text[k] == ' ' || text[k] == '\t'))
        ++k;
    qint64 v = 0;
    while (k < text.size() && text[k] >= '0' && text[k] <= '9')
        v = v * 10 + text[k++] - '0';
    return v;
}
static QString userName(int uid)
{
    static QHash<int, QString> names;
    auto &n = names[uid];
    if (n.isEmpty()) {
        const auto *p = getpwuid(uid);
        n = p ? QString::fromLocal8Bit(p->pw_name) : QString::number(uid);
    }
    return n;
}

Sampler *Sampler::self()
{
    static auto *s = new Sampler;
    return s;
}
Sampler::Sampler() : QObject(qApp), ticksPerSecond(sysconf(_SC_CLK_TCK))
{
    connect(&m_timer, &QTimer::timeout, this, &Sampler::sample);
}
void Sampler::setInterval(int ms)
{
    ms > 0 ? m_timer.start(ms) : m_timer.stop();
}

void Sampler::sample()
{
    readLoad();
    readProcesses();
    readAdapters();
    m_when = QDateTime::currentMSecsSinceEpoch();
    Q_EMIT sampled();
}

void Sampler::readLoad()
{
    // processors
    int n = -1;
    load.cores.clear(), load.coreKernel.clear();
    for (const auto &line : all("/proc/stat").split('\n')) {
        if (!line.startsWith("cpu"))
            break;
        const auto f = line.simplified().split(' ');
        quint64 v[8] = {};
        for (int i = 0; i < 8 && i + 1 < f.size(); ++i)
            v[i] = f[i + 1].toULongLong();
        const Core now{v[0] + v[1] + v[2] + v[5] + v[6] + v[7], v[2] + v[5] + v[6], v[0] + v[1] + v[2] + v[3] + v[4] + v[5] + v[6] + v[7]};
        if (m_cores.size() <= n + 1)
            m_cores << now;
        const auto before = std::exchange(m_cores[n + 1], now);
        const qreal passed = qMax<qreal>(1, now.all - before.all);
        const qreal busy = qBound(0.0, 100 * (qreal(now.busy) - before.busy) / passed, 100.0), kernel = qBound(0.0, 100 * (qreal(now.kernel) - before.kernel) / passed, 100.0);
        if (n < 0)
            load.cpu = busy, load.kernel = kernel, m_passed = now.all - before.all;
        else
            load.cores << busy, load.coreKernel << kernel;
        ++n;
    }
    // memory
    const auto m = all("/proc/meminfo");
    load.total = field(m, "MemTotal") * 1024, load.free = field(m, "MemFree") * 1024, load.available = field(m, "MemAvailable") * 1024;
    load.cached = (field(m, "Cached") + field(m, "Buffers")) * 1024;
    load.committed = field(m, "Committed_AS") * 1024, load.limit = (field(m, "MemTotal") + field(m, "SwapTotal")) * 1024;
    load.reclaimable = field(m, "SReclaimable") * 1024, load.fixed = (field(m, "SUnreclaim") + field(m, "KernelStack") + field(m, "PageTables")) * 1024;
    load.modified = (field(m, "Dirty") + field(m, "Writeback")) * 1024, load.shmem = field(m, "Shmem") * 1024;
    const auto pages = all("/proc/vmstat");
    const qint64 faults = pages.mid(pages.indexOf("\npgmajfault ") + 12, 24).split('\n')[0].toLongLong();
    load.newFaults = m_faults < 0 ? 0 : int(faults - m_faults);
    m_faults = faults;
    load.handles = all("/proc/sys/fs/file-nr").split('\t').value(0).toLongLong();
    load.seconds = qint64(all("/proc/uptime").split(' ').value(0).toDouble());
}

void Sampler::readProcesses()
{
    static const qint64 page = sysconf(_SC_PAGESIZE);
    QMap<int, Process> next;
    // the kernel's own work is one line, as in Windows; and the time without any work is one, too
    Process kernel, idle;
    kernel.pid = 2, kernel.name = "System", kernel.user = "SYSTEM", kernel.text = "Linux Kernel & System", kernel.system = true;
    idle.pid = 0, idle.name = "System Idle Process", idle.user = "SYSTEM", idle.text = "Percentage of time the processor is idle", idle.system = true, idle.threads = int(load.cores.size());
    load.threads = 0;
    for (const auto &d : QDir("/proc").entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Unsorted)) {
        const int pid = d.toInt();
        if (pid <= 0)
            continue;
        const QString dir = "/proc/" + d;
        const auto stat = all(dir + "/stat");
        const int close = stat.lastIndexOf(')');
        if (close < 0)
            continue;
        const auto f = stat.mid(close + 2).split(' ');
        if (f.size() < 22 || f[0] == "Z")
            continue;
        const int parent = f[1].toInt();
        const quint64 ticks = f[11].toULongLong() + f[12].toULongLong(), start = f[19].toULongLong();
        const int threads = f[17].toInt();
        load.threads += threads;
        if (pid == 2 || parent == 2) {
            kernel.ticks += ticks, kernel.threads += threads;
            continue;
        }
        Process p = processes.value(pid);
        const bool known = p.pid == pid && p.start == start;
        if (!known) {
            p = {};
            p.pid = pid, p.start = start;
            p.name = QString::fromLocal8Bit(stat.mid(stat.indexOf('(') + 1, close - stat.indexOf('(') - 1));
            identify(&p);
        }
        p.parent = parent, p.threads = threads, p.nice = f[16].toInt();
        p.cpu = known && m_passed ? qBound(0.0, 100.0 * (ticks - qMin(ticks, p.ticks)) / m_passed, 100.0) : 0;
        p.ticks = ticks;
        p.state = f[0].isEmpty() ? 'S' : f[0][0];
        const quint64 faults = f[9].toULongLong();
        p.newFaults = known ? int(faults - qMin(faults, p.faults)) : 0;
        p.faults = faults;
        const auto s = all(dir + "/status");
        p.uid = int(field(s, "Uid"));
        p.user = userName(p.uid);
        p.set = f[21].toLongLong() * page;
        p.memory = (field(s, "RssAnon") + field(s, "RssShmem")) * 1024;
        p.commit = field(s, "VmData") * 1024, p.shared = (field(s, "RssFile") + field(s, "RssShmem")) * 1024;
        p.peak = field(s, "VmHWM") * 1024, p.swap = field(s, "VmSwap") * 1024;
        if (const auto io = all(dir + "/io"); !io.isEmpty())
            p.read = field(io, "read_bytes"), p.written = field(io, "write_bytes");
        next.insert(pid, p);
    }
    const auto before = processes.value(2);
    kernel.cpu = m_passed && before.pid ? qBound(0.0, 100.0 * (kernel.ticks - qMin(kernel.ticks, before.ticks)) / m_passed, 100.0) : 0;
    kernel.memory = kernel.set = load.fixed;
    idle.cpu = 100 - load.cpu;
    next.insert(2, kernel), next.insert(0, idle);
    processes = next;
    load.processes = int(next.size()) - 1;
}

/// The name people know, and what the program is for
void Sampler::identify(Process *p) const
{
    const QString dir = "/proc/" + QString::number(p->pid);
    p->exe = QFile::symLinkTarget(dir + "/exe").remove(" (deleted)");
    const auto args = all(dir + "/cmdline").split('\0');
    p->command = QString::fromLocal8Bit(args.join(' ')).trimmed();
    const auto first = QString::fromLocal8Bit(args.value(0)).section(' ', 0, 0).section(':', 0, 0);
    const auto file = QFileInfo(p->exe.isEmpty() ? first : p->exe).fileName();
    static const QRegularExpression runsScripts("^(python|perl|bash|sh|dash|node|gjs|ruby|java|electron)[0-9.]*$");
    if (!file.isEmpty() && !runsScripts.match(file).hasMatch())
        p->name = file;
    if (p->command.isEmpty())
        p->command = p->exe.isEmpty() ? p->name : p->exe;

    // the unit of systemd tells which program of the menu it belongs to
    p->unit = QString::fromUtf8(all(dir + "/cgroup")).trimmed().section('/', -1);
    if (!p->unit.endsWith(".service") && !p->unit.endsWith(".scope"))
        p->unit.clear();
    static const auto programs = [] {
        struct Entry { QString name; int fits = -1; };
        QHash<QString, Entry> h;
        for (const auto &s : KService::allServices()) {
            if (!s->isApplication() || s->exec().isEmpty())
                continue;
            const auto words = KShell::splitArgs(s->exec());
            // several entries can start one program: best is the one of the program itself, without options of its own
            const bool plain = std::none_of(words.cbegin() + qMin<qsizetype>(1, words.size()), words.cend(), [](const QString &w) { return !w.startsWith('%'); });
            const int fits = 2 * plain + !s->noDisplay();
            if (auto &e = h[QFileInfo(words.value(0)).fileName()]; fits > e.fits)
                e = {s->name(), fits};
        }
        return h;
    }();
    static const QRegularExpression app("^app-(?:flatpak-)?(.+?)(?:-[0-9]+\\.scope|@.*\\.service|\\.service)$");
    p->text = programs.value(p->name).name;
    if (const auto m = app.match(p->unit); p->text.isEmpty() && m.hasMatch()) {
        const auto s = KService::serviceByDesktopName(m.captured(1).replace("\\x2d", "-"));
        if (s)
            p->text = s->name();
    }
    if (p->text.isEmpty())
        p->text = m_units.value(p->unit);
}

void Sampler::describe(const QMap<QString, QString> &units)
{
    m_units = units;
    for (auto &p : processes)
        if (p.text.isEmpty())
            p.text = m_units.value(p.unit);
}

// ---------------------------------------------------------------- networks

void Sampler::readAdapters()
{
    static const Bus manager{"org.freedesktop.NetworkManager", "/org/freedesktop/NetworkManager"};
    const qint64 passed = m_when ? qMax<qint64>(1, QDateTime::currentMSecsSinceEpoch() - m_when) : 0;
    const auto before = adapters;
    adapters.clear();
    for (const auto &id : QDir("/sys/class/net").entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString dir = "/sys/class/net/" + id;
        const bool real = QFileInfo::exists(dir + "/device");
        if (id == "lo" || id.startsWith("veth"))
            continue;
        Adapter a;
        for (const auto &b : before)
            if (b.id == id)
                a = b;
        const bool known = !a.id.isEmpty();
        a.id = id;
        a.wireless = QFileInfo::exists(dir + "/wireless") || QFileInfo::exists(dir + "/phy80211");
        const bool up = firstLine(dir + "/operstate") != "down";
        if (!real && !up)
            continue; // bridges and tunnels only while they are used
        a.name = a.wireless ? "Wireless Network Connection" : real ? "Local Area Connection" : id.startsWith("tun") || id.startsWith("wg") ? "VPN Connection" : "Virtual Connection";
        a.state = up ? "Connected" : "Disconnected";
        const qint64 in = firstLine(dir + "/statistics/rx_bytes").toLongLong(), out = firstLine(dir + "/statistics/tx_bytes").toLongLong();
        a.inRate = known && passed ? qMax<qint64>(0, in - a.in) * 8000.0 / passed : 0;
        a.outRate = known && passed ? qMax<qint64>(0, out - a.out) * 8000.0 / passed : 0;
        a.in = in, a.out = out;
        const qreal megabits = firstLine(dir + "/speed").toDouble();
        if (megabits > 0)
            a.speed = megabits * 1e6;
        adapters << a;
    }
    // more than one of a kind gets a number
    for (int i = 0; i < adapters.size(); ++i) {
        int n = 1;
        for (int k = 0; k < i; ++k)
            if (adapters[k].name.startsWith(adapters[i].name.section(" (", 0, 0)))
                ++n;
        if (n > 1)
            adapters[i].name += QString(" %1").arg(n);
    }
    // the speed of Wi-Fi is known by the NetworkManager only; it changes slowly
    static int turn = 0;
    if (turn++ % 10 == 0)
        for (auto &a : adapters)
            if (a.wireless)
                manager.later(this, "org.freedesktop.NetworkManager", "GetDeviceByIpIface", {a.id}, [this, id = a.id](const QDBusMessage &r) {
                    if (r.type() != QDBusMessage::ReplyMessage)
                        return;
                    const Bus d{manager.service, r.arguments().value(0).value<QDBusObjectPath>().path()};
                    const qreal bits = d.get("org.freedesktop.NetworkManager.Device.Wireless", "Bitrate").toDouble() * 1000;
                    for (auto &a : adapters)
                        if (a.id == id && bits > 0)
                            a.speed = bits;
                });
}
