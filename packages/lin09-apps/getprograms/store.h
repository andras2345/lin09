// SPDX-License-Identifier: GPL-2.0-or-later
// Programs that can be installed: packages of Fedora, and apps of Flathub
#pragma once
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <functional>
namespace PackageKit
{
class Transaction;
}

struct Source {
    enum Kind { Package, Flatpak } kind = Package;
    QString name; ///< of the package, or the id of the app
    QString version;
    bool installed = false;
    QString origin = {}; ///< whose package it is: empty for Fedora's
    QString text() const { return kind == Flatpak ? "Flathub" : origin.isEmpty() ? "Fedora" : origin.startsWith("rpmfusion") ? "RPM Fusion" : origin == "google-chrome" ? "Google" : origin; }
};

struct Program {
    QString id, name, summary, maker, license, web, description, launch;
    QString icon;                       ///< a file, or a name
    QStringList categories, words;      ///< of the catalog; more words to find it with
    QStringList types;                  ///< kinds of files that it opens
    QList<std::pair<QString, QString>> pictures; ///< small, large
    QList<Source> sources;
    bool free = true;
    bool installed() const;
    int source() const; ///< the installed one, or else the first
};

/// A piece of work that is going on or waits for its turn
struct Work {
    QString id, name;
    Source source;
    bool remove = false;
    int percent = -1; ///< -1 for unknown
    QString text = "Waiting...";
};

class Store : public QObject
{
    Q_OBJECT
public:
    static Store *self();
    void load();
    bool loading() const { return m_loading; }
    bool flathub() const { return m_flathub; } ///< its list is there
    const QList<Program> &all() const { return m_all; }
    const Program *find(const QString &id) const; ///< also by the name of a package or a desktop file
    QList<const Program *> search(const QString &words) const;
    QList<const Program *> category(const QString &name) const;
    QList<const Program *> opening(const QString &type) const; ///< this kind of file
    void size(const Source &s, QObject *context, std::function<void(qint64 download, qint64 installed)> then);

    void add(const Program &p, int source, bool remove);
    const Work *work(const QString &id) const;
    const QList<Work> &works() const { return m_works; }
    void cancel(const QString &id);

Q_SIGNALS:
    void loaded();
    void changed(); ///< the work, or what is installed
    void failed(const QString &name, bool remove, const QString &why);
    void finished(const QString &id, bool remove);

private:
    Store();
    void next();
    void end(bool good, const QString &why);
    void package(const Source &s, bool remove);
    void fetchFlathub();
    QList<Program> m_all;
    QList<Work> m_works;
    QPointer<PackageKit::Transaction> m_transaction;
    QPointer<QObject> m_wait; ///< for another program that is changing packages
    int m_tries = 0;
    bool m_loading = false, m_flathub = false, m_fetched = false, m_running = false, m_stopped = false;
};

/// Flatpak's own library. Everything here waits, so it runs in threads of its own.
namespace Flathub
{
using Progress = std::function<void(int percent, const QString &text)>;
/// @p what is the id of an app, or the path of a .flatpakref file. Empty, or what went wrong.
QString install(const QString &what, const Progress &progress);
QString remove(const QString &app, const Progress &progress);
void stop(); ///< the running one
std::pair<qint64, qint64> size(const QString &app);
}
