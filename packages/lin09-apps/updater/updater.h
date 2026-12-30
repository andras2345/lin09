// SPDX-License-Identifier: GPL-2.0-or-later
// Looks for updates and gets them: packages through PackageKit, apps through Flatpak, firmware through fwupd
#pragma once
#include <QDateTime>
#include <QElapsedTimer>
#include <QHash>
#include <QJsonArray>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <functional>

class QProcess;
class PackageDownload;
namespace PackageKit
{
class Transaction;
}

struct Update {
    enum Kind { Security, Fix, Feature, App, Firmware };
    Kind kind = Feature;
    QString key;          ///< the same for a newer version; hidden updates are remembered by it
    QString name, version, summary, text, icon;
    QDate date;
    QStringList packages; ///< "kcalc 26.12.0-1.fc45"
    QStringList ids;      ///< for PackageKit, Flatpak or fwupd
    QStringList links;
    qint64 size = 0;
    bool chosen = true, hidden = false;
    bool extra = false;   ///< new on this computer: it comes with another update that needs it
    QString left;         ///< why it was left out, as a sentence; empty when it was not
    bool failed() const;  ///< it was left out because of a download. Otherwise the user has not selected what needs it
    QString title() const; ///< "Security Update for Python (3.15.3)"
    QString group() const; ///< "Lin09 and Fedora"
    bool important() const;
    bool restart() const { return kind != App; }
    bool operator==(const Update &o) const { return key == o.key && version == o.version; }
};

namespace UpdateSettings
{
enum Mode { Automatic, Download, Ask, Never };
Mode mode();
void setMode(Mode m);
int days(); ///< between two checks
void setDays(int days);
bool flag(const QString &name); ///< "Recommended", "Apps", "Notices"
void setFlag(const QString &name, bool on);
}

class Updater : public QObject
{
    Q_OBJECT
public:
    enum State { Unknown, Checking, UpToDate, Available, Working, Restart, Failed };
    static Updater *self();

    State state() const { return m_state; }
    QList<Update> updates; ///< all that were found, also hidden ones
    QList<Update *> list(bool important, bool withHidden = false);
    int count(bool important) { return list(important).size(); }
    /// What was left out since the last search on the Internet, security updates first
    QList<Update *> leftOut();
    static QString leftOutTitle(const QList<Update *> &l); ///< "2 updates could not be downloaded"
    bool leftOutIsNew(); ///< true once for the same updates, so that nobody is told twice

    void check(bool lookOnline); ///< false: with what is known from the last time
    void install();              ///< the chosen ones
    void prepare();              ///< downloads them, but does not plan the installation
    void cancel();
    void restart();              ///< the computer, now
    void hide(const QString &key, bool on);
    bool prepared() const;       ///< downloaded already
    /// "Firmware updates" in "Turn Lin09 features on or off"
    static bool wantsFirmware();

    // what is going on
    QString phase;               ///< "Downloading updates..."
    QString note;                ///< why a search takes long
    int percent = -1;            ///< -1: not known
    qint64 total = 0;
    int number = 0;
    bool canCancel = false, downloading = false;
    QString error, errorText;    ///< after Failed
    bool failedChecking = false;
    QDateTime checked() const;
    QDateTime installed() const;

    static QJsonArray log();     ///< what was installed: title, kind, important, time, state (waiting, done, failed), packages
    /// The highest number of an update for Lin09, like "KB1001001", in addresses of articles or in changelogs
    static QString kbNumber(const QStringList &texts);
    /// What the installation at the last start has done. Tells it only once.
    void lastResult(std::function<void(bool ok, int number, const QString &error)> then);

Q_SIGNALS:
    void changed();  ///< the state or the list
    void progress();
    /// A key of a software source that is not known yet
    void newKey(const QString &source, const QString &owner, const QString &fingerprint, std::function<void(bool)> answer);

private:
    Updater();
    void set(State s);
    void fail(const QString &what, const QString &text, bool checking);
    void takeTurn(std::function<void()> then);
    void setWaits(bool on);
    void ask(std::function<PackageKit::Transaction *()> question, std::function<void(bool ok)> then, int times = 3);
    void findPackages();
    void nothingNew();
    void readPrepared(std::function<void()> then);
    void groupPackages(const QHash<QString, QString> &sources);
    void findApps();
    void findFirmware(bool lookOnline);
    void partDone();
    void work(bool plan);
    void counted(bool plan); ///< what is going to be installed
    void packagesNow(bool plan);
    void packagesReady(const QStringList &ids, bool plan);
    void planNow(bool plan);
    void appsNow();
    void firmwareNow();
    void finish();
    void remember();
    void saveLeft();
    void readLeft();
    bool isReady(const Update &u) const; ///< all of its packages are downloaded

    State m_state = Unknown;
    std::function<void()> m_turn; ///< what to do when the other program has finished its search
    int m_open = 0; ///< parts of the search that still run
    int m_round = 0; ///< the number of the search
    QElapsedTimer m_since; ///< how long the search takes
    bool m_others = false; ///< it waits for another program that changes packages
    int m_code = 0; ///< PackageKit's number of the last error
    bool m_cancelled = false, m_needRestart = false, m_planned = false;
    struct Found {
        QString id, summary, text;
        int info = 0;
        qint64 size = 0;
        QDate date;
        QStringList links;
    };
    QHash<QString, Found> m_found;
    QList<Update> m_packages, m_apps, m_firmware, m_done;
    QStringList m_ready; ///< packages that are downloaded already
    QString m_nothing;   ///< the error when no package could be downloaded, while apps still can be
    QPointer<PackageDownload> m_download;
    QPointer<QProcess> m_process;
};
