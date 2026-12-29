// SPDX-License-Identifier: GPL-2.0-or-later
// Reads the journal of the system, the newest event first
#pragma once
#include <QAbstractTableModel>
#include <QDateTime>
#include <QElapsedTimer>
#include <QTimer>
#include <functional>
#include <memory>
struct sd_journal;

struct Event {
    qint64 time = 0; ///< microseconds since 1970
    int level = 6;   ///< as the journal counts: 0 emergency to 7 debugging
    qint64 pid = 0;
    QString source, text, service, user;
    QByteArray place; ///< to find it again in the journal
    QDateTime when() const { return QDateTime::fromMSecsSinceEpoch(time / 1000); }
};

/// The kinds of events in Windows' order, from the numbers of the journal
enum Level { Critical, Error, Warning, Information, Verbose };
Level levelOf(int number);
QString levelName(int number);
QIcon levelIcon(int number);
QString whenText(const QDateTime &t); ///< "12/28/2026 9:44:40 PM"

/// What a log or a custom view shows
struct Filter {
    QString name, about; ///< of a custom view
    QString log = "all"; ///< "application", "security", "setup", "system", "kernel", "all", or a service such as "cups.service"
    int levels = 0;      ///< one bit for each Level; 0 for all of them
    qint64 last = 0;     ///< only the last seconds; 0 for any time
    QDateTime from, to;
    QString source, user, words;
    bool plain() const { return !levels && !last && !from.isValid() && !to.isValid() && source.isEmpty() && user.isEmpty() && words.isEmpty(); }
    bool fits(const Event &e) const;
};

class Journal
{
public:
    /// The journal of this computer, or a saved one
    explicit Journal(const QString &file = {});
    ~Journal();
    bool there() const { return m_j; }
    QString problem() const { return m_problem; }
    void start(const Filter &f); ///< at the newest event
    /// Reads backwards until @p enough says so. False when there is nothing older.
    bool older(const std::function<bool(const Event &)> &take, int ms);
    QList<std::pair<QString, QString>> fields(const Event &e);
    QString explanation(const Event &e); ///< what the maker of the program says about this kind of event
    QStringList services();
    qint64 oldest(), newest();
    int fd();       ///< something to wait for new events with
    bool hasNews(); ///< call it when there is something to read

private:
    QByteArray get(const char *field);
    bool find(const Event &e);
    void match(const Filter &f);
    sd_journal *m_j = nullptr;
    qint64 m_since = 0;
    QString m_problem;
};

class Events : public QAbstractTableModel
{
    Q_OBJECT
public:
    enum Column { LevelColumn, Time, Source, Process, Service, Columns };
    explicit Events(QObject *parent = nullptr);
    void show(std::shared_ptr<Journal> journal, const Filter &f);
    const Filter &filter() const { return m_filter; }
    const Event &at(int row) const { return m_rows[row]; }
    bool reading() const { return m_timer.isActive(); }
    bool all() const { return m_all; } ///< no older ones are left in the journal
    int rowCount(const QModelIndex &p = {}) const override { return p.isValid() ? 0 : m_rows.size(); }
    int columnCount(const QModelIndex & = {}) const override { return Columns; }
    QVariant data(const QModelIndex &i, int role) const override;
    QVariant headerData(int s, Qt::Orientation o, int role) const override;
    bool canFetchMore(const QModelIndex &) const override { return !m_all && !reading(); }
    void fetchMore(const QModelIndex &) override;
    void sort(int column, Qt::SortOrder order) override;

Q_SIGNALS:
    void progress();

private:
    void read();
    std::shared_ptr<Journal> m_journal;
    Filter m_filter;
    QList<Event> m_rows;
    QTimer m_timer;
    int m_goal = 0, m_column = Time;
    Qt::SortOrder m_order = Qt::DescendingOrder;
    bool m_all = true;
};
