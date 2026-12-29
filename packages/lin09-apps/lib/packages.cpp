// SPDX-License-Identifier: GPL-2.0-or-later
// Installing and removing packages. PackageKit does the work and asks for the password.
#include "system.h"
#include <PackageKit/Daemon>
#include <PackageKit/Transaction>
#include <memory>

using PackageKit::Daemon;
using PackageKit::Transaction;

namespace Lin09
{
namespace
{
/// Takes some packages in or out, and then deletes itself
class Change : public QObject
{
public:
    using Progress = std::function<void(qreal, const QString &)>;
    using Then = std::function<void(const QString &)>;

    Change(QObject *context, bool install, const QStringList &names, const Progress &progress, const Then &then) : QObject(context), m_install(install), m_names(names), m_progress(progress), m_then(then)
    {
        tell(0, install ? "Looking for the newest version" : "Looking for what belongs to it");
        startPackageKit(this, [this](const QString &wrong) {
            if (!wrong.isEmpty())
                return end(wrong);
            packagesMayAsk();
            find(true);
        });
    }

private:
    using Found = std::function<void(const QMap<QString, QString> &ids, const QString &why)>;

    /// The bar never goes back
    void tell(qreal value, const QString &what)
    {
        m_value = qMax(m_value, value);
        m_what = what;
        m_progress(m_value, m_what);
    }
    void end(const QString &error)
    {
        const auto then = m_then;
        deleteLater();
        then(error);
    }
    /// Calls @p then once PackageKit has finished and tidied up. The next step must not begin inside its own signal.
    void after(Transaction *t, std::function<void(int error, const QString &why)> then)
    {
        auto code = std::make_shared<int>(-1);
        auto why = std::make_shared<QString>();
        connect(t, &Transaction::errorCode, this, [code, why](Transaction::Error e, const QString &d) { *code = e, *why = d; });
        connect(t, &Transaction::finished, this, [this, code, why, then](Transaction::Exit e) {
            if (e != Transaction::ExitSuccess && *code < 0)
                *code = e == Transaction::ExitCancelled ? Transaction::ErrorTransactionCancelled : Transaction::ErrorUnknown;
            QMetaObject::invokeMethod(this, [code, why, then] { then(*code, *why); }, Qt::QueuedConnection);
        });
    }
    /// PackageKit's own names for packages
    void resolve(const QStringList &names, Transaction::Filters filters, const Found &then)
    {
        auto *t = Daemon::resolve(names, filters);
        auto ids = std::make_shared<QMap<QString, QString>>();
        connect(t, &Transaction::package, this, [ids, names](Transaction::Info, const QString &id, const QString &) {
            if (const auto name = Daemon::packageName(id); names.contains(name))
                ids->insert(name, id);
        });
        after(t, [ids, then](int, const QString &why) { then(*ids, why); });
    }
    /// @p mayLoad: a new system has no lists of packages yet. It says so only by finding nothing.
    void find(bool mayLoad)
    {
        resolve(m_names, Transaction::FilterInstalled, [this, mayLoad](const auto &there, const QString &) {
            if (!m_install)
                return there.isEmpty() ? end({}) : change(there.values(), false);
            QStringList wanted;
            for (const auto &n : m_names)
                if (!there.contains(n))
                    wanted << n;
            if (wanted.isEmpty())
                return end({});
            resolve(wanted, Transaction::FilterNotInstalled | Transaction::FilterNewest | Transaction::FilterArch, [this, mayLoad, wanted](const auto &ids, const QString &why) {
                if (ids.size() == wanted.size())
                    return change(ids.values(), mayLoad);
                if (mayLoad)
                    return load(false);
                for (const auto &n : wanted)
                    if (!ids.contains(n))
                        return end(why.isEmpty() ? "Fedora does not offer the package \"" + n + "\" at the moment. Check the internet connection and try again." : why);
            });
        });
    }
    void load(bool again)
    {
        tell(0, "Downloading the list of programs");
        after(Daemon::refreshCache(again), [this](int error, const QString &why) { error < 0 ? find(false) : end(why.isEmpty() ? QStringLiteral("The list of programs could not be downloaded.") : why); });
    }
    void change(const QStringList &ids, bool mayLoad)
    {
        auto *t = m_install ? Daemon::installPackages(ids) : Daemon::removePackages(ids, true, true);
        connect(t, &Transaction::statusChanged, this, [this, t] {
            switch (t->status()) {
            case Transaction::StatusWaitingForAuth:
                return tell(0, "Waiting for the password");
            case Transaction::StatusWaitingForLock:
                return tell(0, "Waiting for another program to finish");
            case Transaction::StatusDownload:
                return tell(0, "Downloading");
            case Transaction::StatusTestCommit:
            case Transaction::StatusCommit:
            case Transaction::StatusInstall:
            case Transaction::StatusRemove:
                m_works = true;
                return tell(0, m_install ? "Installing" : "Removing");
            default:
                return;
            }
        });
        // PackageKit counts to 100 once for the download, which takes most of the time, and once for the work. 101 means that it does not know.
        connect(t, &Transaction::percentageChanged, this, [this, t] {
            if (const qreal part = t->percentage() / 100.; part <= 1)
                tell(!m_install ? part : m_works ? .6 + .4 * part : .6 * part, m_what);
        });
        after(t, [this, mayLoad](int error, const QString &why) {
            if (error < 0)
                return end({});
            if (error == Transaction::ErrorNotAuthorized || error == Transaction::ErrorTransactionCancelled)
                return end(cancelled);
            if (mayLoad && (error == Transaction::ErrorPackageDownloadFailed || error == Transaction::ErrorPackageNotFound)) // the lists are older than what the servers have now
                return load(true);
            end(why.isEmpty() ? QStringLiteral("The package manager ended with the error %1.").arg(error) : why);
        });
    }

    const bool m_install;
    const QStringList m_names;
    const Progress m_progress;
    const Then m_then;
    qreal m_value = 0;
    QString m_what;
    bool m_works = false; ///< the download is over
};
}

void packagesMayAsk() { Daemon::setHints(QStringList{"interactive=true", "locale=" + qEnvironmentVariable("LANG", "en_US.UTF-8")}); }
bool noPassword(const QString &error)
{
    for (const auto *text : {"not authorized", "failed to obtain authentication", "not allowed for user"})
        if (error.contains(QLatin1String(text), Qt::CaseInsensitive))
            return true;
    return false;
}
void installPackages(QObject *context, const QStringList &names, std::function<void(qreal, const QString &)> progress, std::function<void(const QString &)> then) { new Change(context, true, names, progress, then); }
void removePackages(QObject *context, const QStringList &names, std::function<void(qreal, const QString &)> progress, std::function<void(const QString &)> then) { new Change(context, false, names, progress, then); }
}
