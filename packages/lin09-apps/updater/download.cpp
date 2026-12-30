// SPDX-License-Identifier: GPL-2.0-or-later
// PackageKit stops at the first package that it can't download, and does not say which one that was or why. But only packages
// whose download had begun come into question. So the updates with these packages get a second chance, each one alone, and those
// that fail again are left out. Then the rest is tried as a whole again. In the end PackageKit has exactly the rest ready.
#include "download.h"
#include "system.h"
#include <PackageKit/Daemon>
#include <PackageKit/Details>
#include <QDir>
#include <QElapsedTimer>
#include <QStorageInfo>
#include <QTimer>

using namespace Lin09;
using Async::Answer;
using Async::Task;
using PackageKit::Daemon;
using PackageKit::Transaction;

static const QString store = QStringLiteral("/var/cache/PackageKit"); ///< where PackageKit keeps the packages
static constexpr int mostFailures = 16; ///< after so many failed attempts only what is complete gets installed
static constexpr int mostWaiting = 900; ///< also after so many seconds in all in which nothing came
static constexpr int mostSilence = 420; ///< and after so many when there was nothing at all, from no source
static constexpr int longSilence = 60;  ///< an attempt without a single byte in so many seconds: the server does not answer
static constexpr int mostStrikes = 3;   ///< a source that failed so often and never gave anything is not asked again

const QString PackageDownload::notSelected = QStringLiteral(", which you did not select.");

static Answer<Transaction::Exit> ended(Transaction *t, QObject *owner)
{
    return {[t, owner](std::function<void(Transaction::Exit)> then) { QObject::connect(t, &Transaction::finished, owner, then, Qt::SingleShotConnection); }};
}
static QString sourceOf(const QString &id) { return Daemon::packageData(id); }

QStringList PackageDownload::ids() const
{
    QStringList l;
    for (const auto &p : parts)
        if (p.left.isEmpty())
            l << p.ids;
    return l;
}
int PackageDownload::partWith(const QString &id) const
{
    for (int i = 0; i < parts.size(); ++i)
        if (parts[i].ids.contains(id))
            return i;
    return -1;
}
bool PackageDownload::enough() const { return m_failures >= mostFailures || m_waited >= (m_giving.isEmpty() ? mostSilence : mostWaiting); }
/// Whether a source is not asked again
bool PackageDownload::isDead(const QString &source) const { return m_strikes.value(source) >= mostStrikes && !m_giving.contains(source); }

/// Whether a package is downloaded completely. Of an unfinished one a part can stay behind, to be continued later:
/// /var/cache/PackageKit/45/metadata/updates-6f655cd2c39e9765/packages/expat-2.7.3-1.fc45.x86_64.rpm
bool PackageDownload::isThere(const QString &id) const
{
    const auto file = "/packages/" + Daemon::packageName(id) + "-" + Daemon::packageVersion(id).section(':', -1) + "." + Daemon::packageArch(id) + ".rpm";
    for (const auto &release : QDir(store).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QDir sources(store + "/" + release + "/metadata");
        for (const auto &s : sources.entryList({sourceOf(id) + "-*"}, QDir::Dirs))
            if (const QFileInfo f(sources.filePath(s) + file); f.size() > 0 && f.size() == m_sizes.value(id, f.size()))
                return true;
    }
    return false;
}
/// The packages that an attempt began to download and that did not arrive. One of them is the reason of the failure.
QStringList PackageDownload::missing(const Try &t) const
{
    QStringList l;
    for (auto i = t.begun.cbegin(); i != t.begun.cend(); ++i)
        if (!isThere(i.key()))
            l << i.key();
    return l;
}
/// How many bytes of these packages are still to come, and how many there are in all
std::pair<qint64, qint64> PackageDownload::sum(const QStringList &ids) const
{
    qint64 open = 0, all = 0;
    for (const auto &id : ids)
        if (const auto size = m_sizes.value(id); size > 0)
            all += size, open += isThere(id) ? 0 : size;
    return {open, all};
}

void PackageDownload::cancel()
{
    m_cancelled = true;
    if (m_running)
        m_running->cancel();
    QTimer::singleShot(0, this, [this] { waited(false); });
}
/// Goes on after waiting for another program. @p again: it is worth another try
void PackageDownload::waited(bool again)
{
    if (const auto then = std::exchange(m_wait, {}))
        then(again);
}

Task<bool> PackageDownload::run()
{
    const Result r = co_await work();
    Q_EMIT finished(m_cancelled ? Cancelled : r);
    co_return true;
}

Task<PackageDownload::Result> PackageDownload::work()
{
    for (bool last = false;;) {
        const auto left = std::count_if(parts.cbegin(), parts.cend(), [](const Part &p) { return !p.left.isEmpty(); });
        const Try all = co_await get(ids());
        if (all.ok()) {
            if (!co_await leaveUnneeded())
                co_return Done;
            if (ids().isEmpty())
                co_return Nothing;
            continue; // PackageKit gets exactly the others ready
        }
        if (last || !co_await onlyMissing(all, left == parts.size() - 1))
            co_return Failed;
        Q_EMIT searching(true);
        if (m_names.isEmpty())
            co_await readNames();
        const auto suspects = enough() ? QList<int>() : co_await holding(missing(all));
        if (suspects.isEmpty() && !enough())
            co_return Failed;
        m_tried.clear();
        for (const int i : suspects)
            if (!co_await tryAlone(i))
                co_return Failed;
        if (enough()) {
            co_await leaveIncomplete();
            last = true;
        }
        if (!co_await leaveNeeding())
            co_return Failed;
        if (ids().isEmpty())
            co_return Nothing;
        Q_EMIT searching(false);
    }
}

/// The second chance of an update. False when everything has to stop.
Task<bool> PackageDownload::tryAlone(int part)
{
    if (!parts[part].left.isEmpty() || m_tried.contains(part) || enough())
        co_return true;
    m_tried << part;
    if (std::any_of(m_strikes.keyBegin(), m_strikes.keyEnd(), [this](const QString &source) { return isDead(source); })) {
        auto lost = (co_await with(part)).value_or(QSet<QString>()).values();
        lost.removeIf([this](const QString &id) { return !isDead(sourceOf(id)) || isThere(id); });
        if (!lost.isEmpty()) {
            leave(part, lost);
            co_return true;
        }
    }
    const Try one = co_await get(parts[part].ids);
    if (one.ok())
        co_return true;
    if (!co_await onlyMissing(one, true))
        co_return false;
    auto gone = missing(one);
    // perhaps only another update that it needs is missing
    for (const auto &id : std::as_const(gone))
        if (const int other = partWith(id); other >= 0 && other != part && !co_await tryAlone(other))
            co_return false;
    gone.removeIf([this](const QString &id) { return isThere(id); });
    if (!gone.isEmpty())
        leave(part, gone);
    co_return true;
}

/// Downloads packages and everything that they need. PackageKit then installs these when it is told to.
Task<PackageDownload::Try> PackageDownload::get(QStringList ids)
{
    struct Key {
        Transaction::SigType type;
        QString id, package, source, owner, print;
    };
    for (int silent = 0, tries = 0;;) {
        Try r;
        r.exit = Transaction::ExitCancelled;
        if (m_cancelled)
            co_return r;
        QList<Key> keys;
        QStringList licenses;
        QElapsedTimer clock;
        clock.start();
        auto *t = Daemon::updatePackages(ids, Transaction::TransactionFlagOnlyTrusted | Transaction::TransactionFlagOnlyDownload);
        m_running = t;
        const auto rest = sum(this->ids());
        const auto now = sum(ids).first;
        const auto tell = [this, t, rest, now] {
            const qint64 come = t->percentage() > 100 ? 0 : now * t->percentage() / 100;
            Q_EMIT progress(rest.second ? int((rest.second - rest.first + come) * 100 / rest.second) : -1, t->allowCancel());
        };
        connect(t, &Transaction::percentageChanged, this, tell);
        connect(t, &Transaction::allowCancelChanged, this, tell);
        connect(t, &Transaction::package, this, [&r](Transaction::Info info, const QString &id) {
            if (info == Transaction::InfoDownloading && !r.begun.contains(id))
                r.begun.insert(id, 0);
        });
        connect(t, &Transaction::itemProgress, this, [&r](const QString &id, Transaction::Status s, uint percent) {
            if (s == Transaction::StatusDownload)
                r.begun.insert(id, int(qMin(percent, 100u))), r.came |= percent > 0;
        });
        connect(t, &Transaction::speedChanged, this, [&r, t] { r.came |= t->speed() > 0; });
        connect(t, &Transaction::errorCode, this, [&r](Transaction::Error e, const QString &text) { r.code = e, r.text = text; });
        connect(t, &Transaction::repoSignatureRequired, this, [&keys](const QString &package, const QString &source, const QString &, const QString &owner, const QString &id, const QString &print, const QString &, Transaction::SigType type) { keys << Key{type, id, package, source, owner, print}; });
        connect(t, &Transaction::eulaRequired, this, [&licenses](const QString &id) { licenses << id; });
        r.exit = co_await ended(t, this);
        disconnect(t, nullptr, this, nullptr);
        r.open = qint64(t->downloadSizeRemaining());
        r.seconds = clock.elapsed() / 1000;
        co_await readSizes(r.begun.keys());
        for (auto i = r.begun.cbegin(); i != r.begun.cend(); ++i)
            if (!m_giving.contains(sourceOf(i.key())) && isThere(i.key()))
                m_giving << sourceOf(i.key());
        m_cancelled |= r.exit == Transaction::ExitCancelled;
        if (m_cancelled)
            continue;
        if (!r.ok() && noAnswer(r.text) && ++silent < 3) { // it is busy with the work of another program
            co_await Answer<QString>{[this](std::function<void(QString)> then) { startPackageKit(this, then); }};
            continue;
        }
        // PackageKit doesn't wait for another program that is changing packages, and sees no packages after it. Then it even says that all is well.
        const bool less = r.ok() && std::any_of(ids.cbegin(), ids.cend(), [this](const QString &id) { return !isThere(id); });
        if ((less || (!r.ok() && (othersWork(r.text) || r.code == Transaction::ErrorPackageNotFound))) && ++tries < 100) {
            const bool again = co_await Answer<bool>{[this, &r](std::function<void(bool)> then) {
                m_wait = then;
                wakePackageKit(this, r.text, [this](bool again) { waited(again); }, [this] { Q_EMIT waiting(true); });
            }};
            Q_EMIT waiting(false);
            if (again || m_cancelled)
                continue;
        }
        if (!licenses.isEmpty()) { // the words are shown by the package's own program later
            co_await ended(Daemon::acceptEula(licenses.first()), this);
            continue;
        }
        if (keys.isEmpty())
            co_return r;
        const auto k = keys.first();
        const bool yes = co_await Answer<bool>{[this, &k](std::function<void(bool)> then) {
            Q_EMIT newKey(k.source, k.owner, k.print, [this, then](bool trust) { QTimer::singleShot(0, this, [then, trust] { then(trust); }); });
        }};
        if (yes && co_await ended(Daemon::installSignature(k.type, k.id, k.package), this) == Transaction::ExitSuccess)
            continue;
        r.exit = Transaction::ExitFailed, r.code = Transaction::ErrorMissingGpgSignature, r.text = yes ? QStringLiteral("The key could not be saved.") : "The key of " + k.source + " was not accepted.";
        co_return r;
    }
}

/// All packages that would be installed together with these. Changes nothing.
Task<PackageDownload::Packages> PackageDownload::look(QStringList ids)
{
    QSet<QString> all;
    if (ids.isEmpty())
        co_return all;
    if (m_cancelled)
        co_return std::nullopt;
    auto *t = Daemon::updatePackages(ids, Transaction::TransactionFlagOnlyTrusted | Transaction::TransactionFlagSimulate);
    m_running = t;
    connect(t, &Transaction::package, this, [&all](Transaction::Info info, const QString &id) {
        if (info == Transaction::InfoInstalling || info == Transaction::InfoUpdating || info == Transaction::InfoReinstalling || info == Transaction::InfoDowngrading)
            all << id;
    });
    const auto exit = co_await ended(t, this);
    disconnect(t, nullptr, this, nullptr);
    if (exit != Transaction::ExitSuccess)
        co_return std::nullopt;
    co_return all;
}

/// All packages that would be installed with this update alone. Nothing for one that is new on this computer: PackageKit only
/// updates what is there, and such a package comes with the update that needs it.
Task<PackageDownload::Packages> PackageDownload::with(int part)
{
    if (!m_with.contains(part)) {
        const auto all = co_await look(parts[part].ids);
        if (!all)
            co_return all;
        m_with.insert(part, *all);
    }
    co_return m_with.value(part);
}

/// Whether an attempt failed because a package could not be downloaded. Anything else stops the updates: no network,
/// a full drive, or a package that is not what the list of packages says. PackageKit reports the same error for all of these.
Task<bool> PackageDownload::onlyMissing(Try t, bool alone)
{
    static const QList<int> kinds{Transaction::ErrorTransactionError, Transaction::ErrorPackageDownloadFailed, Transaction::ErrorNoMoreMirrorsToTry, Transaction::ErrorCannotFetchSources, Transaction::ErrorRepoNotAvailable};
    error = t.text, code = t.code;
    const auto gone = missing(t);
    if (t.exit != Transaction::ExitFailed || !kinds.contains(t.code) || gone.isEmpty() || Daemon::global()->networkState() == Daemon::NetworkOffline)
        co_return false;

    // what had come of the unfinished ones may be deleted again, then it needs its place once more
    qint64 needed = t.open;
    for (const auto &id : gone)
        needed += m_sizes.value(id) * t.begun[id] / 100;
    if (const QStorageInfo drive(store); drive.isValid() && drive.bytesFree() < needed) {
        error = QString("There is not enough space for the updates. The system drive has only %1 left.").arg(sizeText(drive.bytesFree())), code = Transaction::ErrorNoSpaceOnDevice;
        co_return false;
    }

    const bool silent = t.seconds >= longSilence && !t.came;
    if (silent) {
        m_waited += t.seconds;
        const Bus network{"org.freedesktop.NetworkManager", "/org/freedesktop/NetworkManager"};
        if (const auto state = network.get(network.service, "Connectivity").toUInt(); m_giving.isEmpty() && state >= 1 && state <= 3)
            co_return false; // there is a network, but no way to the Internet
    }

    for (const auto &id : gone)
        if (t.begun[id] >= 100 && co_await isWrong(id)) {
            error = QString("The contents of the package %1 are wrong. To keep your computer safe, no updates were installed.").arg(Daemon::packageName(id));
            co_return false;
        }

    ++m_failures;
    QSet<QString> sources;
    for (const auto &id : gone)
        sources << sourceOf(id);
    if (alone && sources.size() == 1)
        m_strikes[*sources.cbegin()] += silent ? mostStrikes : 1;
    co_return true;
}

/// Whether a package comes completely and is still refused, because its checksum is another one.
/// The page with an error that a server sends instead of a package ends before that.
Task<bool> PackageDownload::isWrong(QString id)
{
    bool whole = false;
    auto *t = Daemon::downloadPackages({id}, false); // into a folder of its own
    m_running = t;
    connect(t, &Transaction::itemProgress, this, [&whole](const QString &, Transaction::Status, uint percent) { whole = percent == 100; });
    const auto exit = co_await ended(t, this);
    disconnect(t, nullptr, this, nullptr);
    co_return exit == Transaction::ExitFailed && whole && t->downloadSizeRemaining() == 0;
}

/// All updates that would install one of these packages, of those that were left out or of the others
Task<QList<int>> PackageDownload::bringing(QSet<QString> ids, bool left)
{
    QList<int> l;
    for (int i = 0; i < parts.size(); ++i)
        if (parts[i].left.isEmpty() != left)
            if (const auto all = co_await with(i); all && all->intersects(ids))
                l << i;
    co_return l;
}

/// The updates that failed because of these packages: usually the one that a package belongs to. But something new comes with
/// another update, even if it stands in the list itself.
Task<QList<int>> PackageDownload::holding(QStringList gone)
{
    QSet<int> l;
    for (const auto &id : gone) {
        const int own = partWith(id);
        const bool open = own >= 0 && parts[own].left.isEmpty();
        const auto all = open ? co_await with(own) : std::nullopt;
        if (all && all->contains(id)) {
            l << own;
            continue;
        }
        const auto others = co_await bringing({id}, false);
        l.unite({others.cbegin(), others.cend()});
        if (others.isEmpty() && open)
            l << own;
    }
    auto sorted = l.values();
    std::sort(sorted.begin(), sorted.end());
    co_return sorted;
}

QString PackageDownload::notFrom(const QString &id) const { return QString("could not be downloaded from \"%1\".").arg(m_names.value(sourceOf(id), sourceOf(id))); }
QString PackageDownload::needs(int part) const { return QString("It needs \"%1\", which could not be downloaded.").arg(parts[part].name); }
QString PackageDownload::belongsTo(int part) const { return QString("It belongs to \"%1\", which could not be downloaded.").arg(parts[part].name); }

void PackageDownload::leave(int part, const QStringList &gone)
{
    auto &p = parts[part];
    for (const auto &id : gone)
        if (const int i = partWith(id); i >= 0 && i != part && !parts[i].left.isEmpty())
            p.left = needs(i);
    for (const auto &id : gone)
        if (p.left.isEmpty() && p.ids.contains(id))
            p.left = "It " + notFrom(id);
    if (p.left.isEmpty())
        p.left = "It needs the package " + Daemon::packageName(gone.first()) + ", which " + notFrom(gone.first());
    // with a source that gives nothing, all of its other updates
    for (auto &q : parts)
        for (const auto &id : std::as_const(q.ids))
            if (q.left.isEmpty() && isDead(sourceOf(id)) && !isThere(id))
                q.left = "It " + notFrom(id);
}

/// Leaves out what needs a package of an update that was left out, because no update is installed in part. Also what is new on
/// this computer and only comes with such an update: PackageKit would pass over it. False when that can't be told.
Task<bool> PackageDownload::leaveNeeding()
{
    for (;;) {
        QSet<QString> gone;
        for (const auto &p : std::as_const(parts))
            if (!p.left.isEmpty())
                gone.unite({p.ids.cbegin(), p.ids.cend()});
        const auto all = co_await look(ids());
        if (!all)
            co_return true; // the next attempt tells what is wrong
        const bool mixed = all->intersects(gone);
        bool found = false;
        for (int i = 0; i < parts.size(); ++i) {
            if (!parts[i].left.isEmpty())
                continue;
            if (mixed)
                if (const auto common = (co_await with(i)).value_or(QSet<QString>()).intersect(gone); !common.isEmpty())
                    parts[i].left = needs(partWith(*common.cbegin()));
            if (const QSet<QString> own{parts[i].ids.cbegin(), parts[i].ids.cend()}; parts[i].left.isEmpty() && !all->intersects(own))
                if (const auto from = co_await bringing(own, true); !from.isEmpty())
                    parts[i].left = belongsTo(from.first());
            found |= !parts[i].left.isEmpty();
        }
        if (!found)
            co_return !mixed;
    }
}

/// Leaves out what is new on this computer and that none of the wanted updates needs. PackageKit passes over it without a word,
/// so it must not count as installed. False when there is no such update.
Task<bool> PackageDownload::leaveUnneeded()
{
    if (std::none_of(parts.cbegin(), parts.cend(), [](const Part &p) { return p.extra && p.left.isEmpty(); }))
        co_return false;
    const auto all = co_await look(ids());
    bool found = false;
    for (int i = 0; all && i < parts.size(); ++i) {
        const QSet<QString> own{parts[i].ids.cbegin(), parts[i].ids.cend()};
        if (!parts[i].extra || !parts[i].left.isEmpty() || all->intersects(own))
            continue;
        QString what = "It is only installed together with another update";
        for (const auto &o : std::as_const(m_others))
            if (const auto with = co_await look(o.ids); with && with->intersects(own)) {
                what = QString("It belongs to \"%1\"").arg(o.name);
                break;
            }
        parts[i].left = what + notSelected;
        error = QString("\"%1\" was left out. %2").arg(parts[i].name, parts[i].left);
        found = true;
    }
    co_return found;
}

/// Leaves out everything that is not completely there
Task<bool> PackageDownload::leaveIncomplete()
{
    const auto there = [this](const QString &id) { return isThere(id); };
    for (int i = 0; i < parts.size(); ++i) {
        if (!parts[i].left.isEmpty())
            continue;
        bool whole = std::all_of(parts[i].ids.cbegin(), parts[i].ids.cend(), there);
        if (whole) {
            const auto all = co_await with(i);
            if (all)
                co_await readSizes(all->values());
            whole = all && std::all_of(all->cbegin(), all->cend(), there);
        }
        if (!whole)
            parts[i].left = "It was not downloaded, because too many other downloads had failed.";
    }
    co_return true;
}

/// The sizes of packages that are not known yet
Task<bool> PackageDownload::readSizes(QStringList ids)
{
    ids.removeIf([this](const QString &id) { return m_sizes.contains(id); });
    if (ids.isEmpty())
        co_return true;
    auto *t = Daemon::getDetails(ids);
    connect(t, &Transaction::details, this, [this](const PackageKit::Details &d) { m_sizes.insert(d.packageId(), d.value("download-size", d.value("size")).toLongLong()); });
    co_return co_await ended(t, this) == Transaction::ExitSuccess;
}

Task<bool> PackageDownload::readNames()
{
    auto *t = Daemon::getRepoList();
    connect(t, &Transaction::repoDetail, this, [this](const QString &id, const QString &name) { m_names[id] = QString(name).remove(" - " + QSysInfo::currentCpuArchitecture()); });
    co_return co_await ended(t, this) == Transaction::ExitSuccess;
}
