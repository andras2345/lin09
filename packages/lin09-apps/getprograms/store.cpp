// SPDX-License-Identifier: GPL-2.0-or-later
#include "store.h"
#include "system.h"
#include <AppStreamQt/bundle.h>
#include <AppStreamQt/component-box.h>
#include <AppStreamQt/component.h>
#include <AppStreamQt/developer.h>
#include <AppStreamQt/icon.h>
#include <AppStreamQt/image.h>
#include <AppStreamQt/launchable.h>
#include <AppStreamQt/pool.h>
#include <AppStreamQt/provided.h>
#include <AppStreamQt/release-list.h>
#include <AppStreamQt/screenshot.h>
#include <AppStreamQt/spdx.h>
#include <PackageKit/Daemon>
#include <PackageKit/Details>
#include <PackageKit/Transaction>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMimeDatabase>
#include <QProcess>
#include <QRegularExpression>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <fnmatch.h>

using namespace Lin09;
using PackageKit::Daemon;
using PackageKit::Transaction;

static const char *const lists = "/var/lib/flatpak/appstream/flathub";

bool Program::installed() const
{
    return std::any_of(sources.begin(), sources.end(), [](const Source &s) { return s.installed; });
}

int Program::source() const
{
    for (int n = 0; n < sources.size(); ++n)
        if (sources[n].installed)
            return n;
    return 0;
}

Store *Store::self()
{
    static Store s;
    return &s;
}

Store::Store()
{
    packagesMayAsk();
    connect(qApp, &QCoreApplication::aboutToQuit, this, [] { Flathub::stop(); });
}

/// The lines that a program prints
static QSet<QString> lines(const QString &program, const QStringList &args)
{
    const auto l = output(program, args, 20000).split('\n', Qt::SkipEmptyParts);
    return QSet<QString>(l.begin(), l.end());
}

/// "org.kde.krita.desktop" and "org.kde.krita" are the same program
static QString key(QString id)
{
    if (id.endsWith(".desktop"))
        id.chop(8);
    return id.toLower();
}

/// Programs from sources that the user has added or turned on, and that have no catalog, such as Google's for Chrome.
/// What the packages say about themselves has to do then.
static void addWithoutCatalog(QList<Program> &all, QHash<QString, int> &known, const QSet<QString> &installed)
{
    static const QStringList own{"lin09", "fedora", "updates", "updates-testing", "fedora-cisco-openh264"};
    static const QRegularExpression notWord("[^a-z0-9]+"), menuEntry("/usr/share/applications/([^/\n]+)\\.desktop");
    static const QList<std::pair<QString, QString>> kinds{{"Internet", "Network"}, {"Games", "Game"}, {"Multimedia", "AudioVideo"}, {"Graphics", "Graphics"}, {"Productivity", "Office"}, {"Development", "Development"}};
    const QDir catalogs("/var/cache/swcatalog/xml");
    const auto sources = QJsonDocument::fromJson(output("dnf5", {"-q", "repo", "list", "--enabled", "--json"}, 20000).toUtf8()).array();
    for (const auto &x : sources) {
        const auto id = x.toObject()["id"].toString(), name = x.toObject()["name"].toString();
        if (own.contains(id) || !catalogs.entryList({id + ".xml*"}).isEmpty())
            continue;
        const QChar item(0x1e), part(0x1f);
        const auto packages = output("dnf5", {"-q", "repoquery", "--repo=" + id, "--latest-limit=1", "--arch=noarch," + QSysInfo::currentCpuArchitecture(), "--file=/usr/share/applications/*.desktop",
                                              "--qf", item + QStringList{"%{name}", "%{summary}", "%{version}", "%{license}", "%{url}", "%{vendor}", "%{group}", "%{description}", "%{files}"}.join(part)}, 60000);
        for (const auto &package : packages.split(item, Qt::SkipEmptyParts)) {
            const auto f = package.split(part);
            const auto entry = menuEntry.match(f.last());
            if (f.size() < 9 || !entry.hasMatch())
                continue;
            const Source s{Source::Package, f[0], f[2], installed.contains(f[0]), name};
            int at = known.value(key(s.name), -1);
            for (auto m = menuEntry.globalMatch(f.last()); m.hasNext() && at < 0;)
                at = known.value(key(m.next().captured(1)), -1);
            if (at >= 0) {
                auto &there = all[at].sources;
                if (std::none_of(there.begin(), there.end(), [&s](const Source &x) { return x.kind == s.kind && x.name == s.name; }))
                    there << s;
                continue;
            }
            Program p;
            p.id = p.launch = entry.captured(1);
            // "Google Chrome (beta)" is a name, "The web browser from Google" is none
            const auto words = f[0].toLower().split(notWord, Qt::SkipEmptyParts), summary = f[1].toLower().split(notWord, Qt::SkipEmptyParts);
            p.name = std::all_of(summary.begin(), summary.end(), [&](const QString &w) { return words.contains(w); }) ? f[1] : f[0].left(1).toUpper() + f[0].mid(1).replace('-', ' ');
            p.summary = f[1];
            p.maker = f[5];
            p.license = f[3];
            p.free = AppStream::SPDX::isFreeLicense(f[3]);
            p.web = f[4];
            p.description = "<p>" + f[7].trimmed().toHtmlEscaped().replace("\n\n", "</p><p>") + "</p>";
            p.categories = {"Utility"};
            for (const auto &[group, kind] : kinds)
                if (f[6].endsWith(group))
                    p.categories = {kind};
            p.words = words;
            p.sources << s;
            known.insert(key(p.id), all.size());
            known.insert(key(s.name), all.size());
            all << p;
        }
    }
}

/// Reads the catalogs. Takes a second or two, so it runs in a thread of its own.
static QList<Program> readCatalogs()
{
    AppStream::Pool pool;
    pool.setFlags(AppStream::Pool::Flags(AppStream::Pool::FlagLoadOsCatalog) | AppStream::Pool::FlagLoadFlatpak);
    pool.load();
    const auto packages = lines("rpm", {"-qa", "--qf", "%{NAME}\\n"}), apps = lines("flatpak", {"list", "--app", "--columns=application"});
    QList<Program> r;
    QHash<QString, int> known;
    const auto box = pool.components();
    for (const auto &c : box) {
        if (c.kind() != AppStream::Component::KindDesktopApp && c.kind() != AppStream::Component::KindWebApp)
            continue;
        if (c.packageNames().contains("nvidia-settings") && !packages.contains("nvidia-settings")) // it brings the driver with it, which has a page of its own
            continue;
        Source s;
        if (const auto b = c.bundle(AppStream::Bundle::KindFlatpak); !b.isEmpty() && b.id().startsWith("app/")) {
            s.kind = Source::Flatpak;
            s.name = b.id().section('/', 1, 1);
            s.installed = apps.contains(s.name);
        } else if (const auto n = c.packageNames(); !n.isEmpty()) {
            s.name = n.first();
            s.installed = packages.contains(s.name);
            if (c.origin() != "fedora")
                s.origin = c.origin();
        } else {
            continue;
        }
        if (const auto v = c.releasesPlain(); !v.isEmpty())
            s.version = v.entries().first().version();
        const auto host = c.url(AppStream::Component::UrlKindHomepage).host().remove("www.");
        const QStringList names{key(c.id()), key(s.name), c.name().toLower() + '@' + host};
        int at = -1;
        for (const auto &n : names)
            if (at < 0)
                at = known.value(n, -1);
        if (at >= 0) {
            auto &p = r[at];
            if (std::none_of(p.sources.begin(), p.sources.end(), [&](const Source &x) { return x.kind == s.kind; }))
                p.sources << s;
            if (p.pictures.isEmpty())
                for (const auto &x : c.screenshotsAll())
                    if (const auto i = x.image(752, 423, 1))
                        p.pictures << std::pair(i->url().toString(), i->url().toString());
            continue;
        }
        Program p;
        p.id = c.id();
        if (p.id.endsWith(".desktop"))
            p.id.chop(8);
        p.name = c.name();
        p.summary = c.summary();
        p.maker = c.developer().name();
        p.license = c.projectLicense();
        p.free = (s.kind == Source::Package && s.origin.isEmpty()) || c.isFloss(); // Fedora takes nothing else
        p.web = c.url(AppStream::Component::UrlKindHomepage).toString();
        p.description = c.description();
        p.categories = c.categories();
        p.words = c.searchTokens();
        p.types = c.provided(AppStream::Provided::KindMimetype).items();
        p.launch = c.launchable(AppStream::Launchable::KindDesktopId).entries().value(0);
        for (const auto &i : c.icons())
            if (i.kind() == AppStream::Icon::KindCached || i.kind() == AppStream::Icon::KindLocal) {
                if (p.icon.isEmpty() || i.width() > 64)
                    p.icon = i.url().toLocalFile();
            } else if (i.kind() == AppStream::Icon::KindStock && p.icon.isEmpty())
                p.icon = i.name();
        for (const auto &x : c.screenshotsAll()) {
            const auto small = x.image(224, 126, 1), large = x.image(1248, 702, 1);
            if (small && large)
                (x.isDefault() ? p.pictures.prepend({small->url().toString(), large->url().toString()}) : p.pictures.append({small->url().toString(), large->url().toString()}));
        }
        p.sources << s;
        for (const auto &n : names)
            known.insert(n, r.size());
        r << p;
    }
    addWithoutCatalog(r, known, packages);
    std::sort(r.begin(), r.end(), [](const Program &a, const Program &b) { return a.name.localeAwareCompare(b.name) < 0; });
    return r;
}

void Store::load()
{
    if (m_loading)
        return;
    m_loading = true;
    auto list = std::make_shared<QList<Program>>();
    auto *t = QThread::create([list] { *list = readCatalogs(); });
    connect(t, &QThread::finished, this, [this, t, list] {
        t->deleteLater();
        m_loading = false;
        m_all = *list;
        m_flathub = std::any_of(m_all.begin(), m_all.end(), [](const Program &p) { return std::any_of(p.sources.begin(), p.sources.end(), [](const Source &s) { return s.kind == Source::Flatpak; }); });
        Q_EMIT loaded();
        Q_EMIT changed();
        if (!m_fetched)
            fetchFlathub();
    });
    t->start();
}

/// The list of Flathub's apps is some 10 MB. It is fetched once a day at most, and only when this program runs.
void Store::fetchFlathub()
{
    m_fetched = true;
    const QFileInfo last(QString(lists) + "/x86_64/.timestamp");
    if (findProgram("flatpak").isEmpty() || (last.exists() && last.lastModified().daysTo(QDateTime::currentDateTime()) < 1))
        return;
    runLater(this, "flatpak", {"update", "--appstream", "--noninteractive", "flathub"}, [this](int code, const QString &) {
        if (code == 0)
            load();
    });
}

const Program *Store::find(const QString &id) const
{
    const auto k = key(id);
    for (const auto &p : m_all)
        if (key(p.id) == k || key(p.launch) == k || std::any_of(p.sources.begin(), p.sources.end(), [&](const Source &s) { return key(s.name) == k; }))
            return &p;
    return nullptr;
}

QList<const Program *> Store::opening(const QString &type) const
{
    QStringList types = QMimeDatabase().mimeTypeForName(type).aliases();
    types << type;
    QList<const Program *> r;
    for (const auto &p : m_all)
        if (std::any_of(p.types.begin(), p.types.end(), [&](const QString &t) { return types.contains(t); }))
            r << &p;
    return r;
}

QList<const Program *> Store::search(const QString &text) const
{
    const auto words = text.toLower().split(' ', Qt::SkipEmptyParts);
    QList<std::pair<int, const Program *>> found;
    for (const auto &p : m_all) {
        const auto name = p.name.toLower(), summary = p.summary.toLower();
        const auto technical = [&p](const QString &w) { return key(p.id).contains(w) || std::any_of(p.sources.begin(), p.sources.end(), [&w](const Source &s) { return key(s.name).contains(w); }); };
        int points = 0;
        for (const auto &w : words) {
            const int n = name == w ? 100 : name.startsWith(w) ? 60 : name.contains(' ' + w) ? 45 : name.contains(w) ? 30 : technical(w) ? 20 : summary.contains(w) ? 15 : std::any_of(p.words.begin(), p.words.end(), [&](const QString &x) { return x.startsWith(w); }) ? 8 : 0;
            if (!n) {
                points = 0;
                break;
            }
            points += n;
        }
        if (points)
            found << std::pair(-points, &p);
    }
    std::stable_sort(found.begin(), found.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    QList<const Program *> r;
    for (const auto &f : found)
        r << f.second;
    return r;
}

QList<const Program *> Store::category(const QString &name) const
{
    static const QHash<QString, QStringList> kinds{{"Games", {"Game"}},       {"Internet", {"Network"}},        {"Music and Video", {"AudioVideo", "Audio", "Video"}}, {"Pictures", {"Graphics"}},
                                                   {"Office", {"Office"}},    {"Education", {"Education", "Science"}}, {"Programming", {"Development"}},               {"Tools", {"Utility", "System", "Settings"}}};
    const auto wanted = kinds.value(name);
    QList<const Program *> r;
    for (const auto &p : m_all)
        if (std::any_of(wanted.begin(), wanted.end(), [&](const QString &k) { return p.categories.contains(k); }))
            r << &p;
    return r;
}

/// Calls @p then once the package manager has finished and tidied up
static void after(Transaction *t, QObject *context, std::function<void(bool good, const QString &why)> then)
{
    auto why = std::make_shared<QString>();
    QObject::connect(t, &Transaction::errorCode, context, [why](Transaction::Error, const QString &d) { *why = d; });
    QObject::connect(t, &Transaction::finished, context, [context, why, then](Transaction::Exit e) {
        QMetaObject::invokeMethod(context, [e, why, then] { then(e == Transaction::ExitSuccess, *why); }, Qt::QueuedConnection);
    });
}

/// Finds the package manager's own name for a package. A new system has no lists of packages yet. It says so only by
/// finding nothing, so then the lists are downloaded, and @p loads is called before that.
static void resolve(const QString &name, bool installed, QObject *context, std::function<void(const QString &id, const QString &why)> then, std::function<void()> loads = {})
{
    static bool loaded = false;
    auto *t = Daemon::resolve(name, installed ? Transaction::Filters(Transaction::FilterInstalled) : Transaction::FilterNotInstalled | Transaction::FilterNewest | Transaction::FilterArch);
    auto id = std::make_shared<QString>();
    QObject::connect(t, &Transaction::package, context, [id, name](Transaction::Info, const QString &i, const QString &) {
        if (Daemon::packageName(i) == name)
            *id = i;
    });
    after(t, context, [=](bool, const QString &why) {
        if (!id->isEmpty() || installed || loaded)
            return then(*id, why);
        if (loads)
            loads();
        after(Daemon::refreshCache(false), context, [=](bool good, const QString &problem) {
            if (!good)
                return then({}, problem);
            loaded = true;
            resolve(name, installed, context, then);
        });
    });
}

void Store::size(const Source &s, QObject *context, std::function<void(qint64, qint64)> then)
{
    if (s.kind == Source::Flatpak) {
        auto r = std::make_shared<std::pair<qint64, qint64>>();
        auto *t = QThread::create([r, app = s.name] { *r = Flathub::size(app); });
        connect(t, &QThread::finished, t, &QObject::deleteLater);
        connect(t, &QThread::finished, context, [r, then] { then(r->first, r->second); });
        return t->start();
    }
    const QPointer<QObject> still(context);
    resolve(s.name, s.installed, this, [this, still, then](const QString &id, const QString &) {
        if (!still)
            return;
        if (id.isEmpty())
            return then(0, 0);
        connect(Daemon::getDetails(id), &Transaction::details, still, [then](const PackageKit::Details &v) { then(0, v.size()); });
    });
}

const Work *Store::work(const QString &id) const
{
    for (const auto &w : m_works)
        if (w.id == id)
            return &w;
    return nullptr;
}

void Store::add(const Program &p, int source, bool remove)
{
    if (work(p.id))
        return;
    m_works << Work{p.id, p.name, p.sources.value(source), remove};
    Q_EMIT changed();
    next();
}

void Store::cancel(const QString &id)
{
    if (!m_works.isEmpty() && m_works.first().id == id && m_running) {
        m_stopped = true;
        m_works.first().text = "Stopping...";
        if (m_works.first().source.kind == Source::Flatpak)
            Flathub::stop();
        else if (m_wait)
            return delete m_wait, end(false, {});
        else if (m_transaction)
            m_transaction->cancel();
    } else {
        m_works.removeIf([&](const Work &w) { return w.id == id; });
    }
    Q_EMIT changed();
}

void Store::next()
{
    if (m_running || m_works.isEmpty())
        return;
    m_running = true;
    m_stopped = false;
    m_tries = 0;
    auto &w = m_works.first();
    w.text = w.remove ? "Removing..." : "Getting ready...";
    Q_EMIT changed();
    if (w.source.kind == Source::Package)
        return package(w.source, w.remove);
    auto why = std::make_shared<QString>();
    auto *t = QThread::create([this, why, app = w.source.name, remove = w.remove] {
        const auto tell = [this](int percent, const QString &text) {
            QMetaObject::invokeMethod(this, [this, percent, text] {
                if (m_works.isEmpty() || m_stopped)
                    return;
                m_works.first().percent = percent;
                m_works.first().text = text;
                Q_EMIT changed();
            });
        };
        *why = remove ? Flathub::remove(app, tell) : Flathub::install(app, tell);
        if (remove && why->isEmpty()) // what only this app needed can be larger than the app
            QProcess::execute("flatpak", {"uninstall", "--unused", "-y", "--noninteractive"});
    });
    connect(t, &QThread::finished, t, &QObject::deleteLater);
    connect(t, &QThread::finished, this, [this, why] { end(why->isEmpty(), *why); });
    t->start();
}

void Store::package(const Source &s, bool remove)
{
    const auto failed = [this, s, remove](const QString &why) { // perhaps only because another program is changing packages
        m_wait = new QObject(this);
        wakePackageKit(m_wait, why, [=, this](bool again) {
            m_wait->deleteLater();
            m_wait = nullptr;
            again && ++m_tries < 100 ? package(s, remove) : end(false, why);
        }, [this] {
            m_works.first().text = "Waiting for another program to finish...";
            m_works.first().percent = -1;
            Q_EMIT changed();
        });
    };
    resolve(s.name, remove, this, [this, remove, s, failed](const QString &id, const QString &why) {
        if (m_stopped)
            return end(false, {});
        if (id.isEmpty())
            return failed(!why.isEmpty() ? why : remove ? QString("The package is not installed any more.") : s.text() + " does not offer the package at the moment. Check the internet connection and try again.");
        auto *t = remove ? Daemon::removePackages({id}, true, true) : Daemon::installPackages({id});
        m_transaction = t;
        const auto tell = [this, t] {
            if (m_works.isEmpty() || m_stopped)
                return;
            auto &w = m_works.first();
            w.percent = t->percentage() > 100 ? -1 : int(t->percentage());
            switch (t->status()) {
            case Transaction::StatusDownload:
                w.text = "Downloading...";
                break;
            case Transaction::StatusInstall:
            case Transaction::StatusCommit:
            case Transaction::StatusTestCommit:
                w.text = w.remove ? "Removing..." : "Installing...";
                break;
            case Transaction::StatusRemove:
                w.text = "Removing...";
                break;
            case Transaction::StatusRunHook:
            case Transaction::StatusCleanup:
            case Transaction::StatusFinished:
                w.text = "Finishing...";
                break;
            case Transaction::StatusWaitingForAuth:
                w.text = "Waiting for the password...";
                break;
            case Transaction::StatusWaitingForLock:
            case Transaction::StatusWait:
                w.text = "Waiting for another program to finish...";
                break;
            default:
                w.text = "Getting ready...";
            }
            Q_EMIT changed();
        };
        connect(t, &Transaction::percentageChanged, this, tell);
        connect(t, &Transaction::statusChanged, this, tell);
        after(t, this, [this, failed](bool good, const QString &why) { good || m_stopped || noPassword(why) ? end(good, why) : failed(why); });
    }, [this] {
        if (m_works.isEmpty() || m_stopped)
            return;
        m_works.first().text = "Downloading the list of programs...";
        Q_EMIT changed();
    });
}

void Store::end(bool good, const QString &why)
{
    const auto w = m_works.takeFirst();
    m_running = false;
    if (good)
        for (auto &p : m_all)
            for (auto &s : p.sources)
                if (s.kind == w.source.kind && s.name == w.source.name)
                    s.installed = !w.remove;
    Q_EMIT changed();
    if (good)
        Q_EMIT finished(w.id, w.remove);
    else if (!m_stopped && !noPassword(why))
        Q_EMIT failed(w.name, w.remove, why);
    next();
}
