// SPDX-License-Identifier: GPL-2.0-or-later
// Downloads the packages of updates. What can't be had is left out, the rest can be installed.
#pragma once
#include "task.h"
#include <PackageKit/Transaction>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QStringList>
#include <optional>

class PackageDownload : public QObject
{
    Q_OBJECT
public:
    struct Part { ///< one update: it is installed as a whole or not at all
        QString name;
        QStringList ids;
        bool extra = false; ///< new on this computer: it is only installed together with an update that needs it
        QString left = {};  ///< why it was left out, as a sentence; empty when it was not
    };
    enum Result { Done, Cancelled, Failed, Nothing }; ///< Nothing: every update was left out
    static const QString notSelected;                 ///< the end of the reason when nothing is wrong with an update

    /// @p others: the updates that are not wanted. @p sizes in bytes, of the packages for which that is known
    PackageDownload(const QList<Part> &parts, const QList<Part> &others, const QHash<QString, qint64> &sizes, QObject *parent) : QObject(parent), parts(parts), m_others(others), m_sizes(sizes) {}
    void start() { m_work = run(); }
    void cancel();

    QList<Part> parts;
    QStringList ids() const; ///< all packages of the updates that were not left out. After Done, PackageKit has exactly these ready
    QString error;           ///< after Failed and Nothing
    int code = 0;            ///< PackageKit's number of it

Q_SIGNALS:
    void progress(int percent, bool canCancel); ///< of everything that is not left out; -1: not known
    void searching(bool on);                    ///< for the updates that can't be downloaded
    void waiting(bool on);                      ///< for another program that is changing packages
    void newKey(const QString &source, const QString &owner, const QString &fingerprint, std::function<void(bool)> answer);
    void finished(PackageDownload::Result result);

private:
    struct Try { ///< how one attempt went
        PackageKit::Transaction::Exit exit = PackageKit::Transaction::ExitFailed;
        int code = 0;
        QString text;
        QHash<QString, int> begun; ///< the packages whose download had begun, and how much of each came, in percent
        bool came = false;         ///< at least one byte
        qint64 open = 0;           ///< bytes that did not come
        qint64 seconds = 0;
        bool ok() const { return exit == PackageKit::Transaction::ExitSuccess; }
    };
    using Packages = std::optional<QSet<QString>>; ///< without a value when PackageKit could not tell
    Async::Task<bool> run();
    Async::Task<Result> work();
    Async::Task<bool> tryAlone(int part);
    Async::Task<Try> get(QStringList ids);
    Async::Task<Packages> look(QStringList ids);
    Async::Task<Packages> with(int part);
    Async::Task<bool> onlyMissing(Try t, bool alone);
    Async::Task<bool> isWrong(QString id);
    Async::Task<QList<int>> bringing(QSet<QString> ids, bool left);
    Async::Task<QList<int>> holding(QStringList gone);
    Async::Task<bool> leaveNeeding();
    Async::Task<bool> leaveIncomplete();
    Async::Task<bool> leaveUnneeded();
    Async::Task<bool> readSizes(QStringList ids);
    Async::Task<bool> readNames();
    void leave(int part, const QStringList &gone);
    void waited(bool again);
    QString notFrom(const QString &id) const;
    QString needs(int part) const;
    QString belongsTo(int part) const;
    int partWith(const QString &id) const;
    bool isThere(const QString &id) const;
    QStringList missing(const Try &t) const;
    std::pair<qint64, qint64> sum(const QStringList &ids) const;
    bool enough() const;
    bool isDead(const QString &source) const;

    Async::Task<bool> m_work;
    QPointer<PackageKit::Transaction> m_running;
    std::function<void(bool)> m_wait; ///< goes on after waiting for another program
    bool m_cancelled = false;
    QList<Part> m_others;
    QHash<QString, qint64> m_sizes;
    QHash<QString, QString> m_names; ///< of the sources, in words
    QSet<QString> m_giving;          ///< sources from which something came
    QHash<QString, int> m_strikes;   ///< sources from which nothing came so far, although it was tried
    QHash<int, QSet<QString>> m_with; ///< what each update alone would install, as far as it was looked up
    QSet<int> m_tried;               ///< updates that had their second chance in this round
    int m_failures = 0;
    qint64 m_waited = 0; ///< seconds without an answer
};
