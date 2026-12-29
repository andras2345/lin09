// SPDX-License-Identifier: GPL-2.0-or-later
#include "journal.h"
#include "app.h"
#include <QRegularExpression>
#include <algorithm>
#include <numeric>
#include <pwd.h>
#include <systemd/sd-journal.h>
#include <unistd.h>

using namespace Lin09;

static constexpr int page = 10000; ///< events that are read at once
static constexpr int slice = 25;   ///< milliseconds of reading between two turns of the window

Level levelOf(int n)
{
    return n <= 2 ? Critical : n == 3 ? Error : n == 4 ? Warning : n < 7 ? Information : Verbose;
}

QString levelName(int n)
{
    static const QString names[] = {"Critical", "Error", "Warning", "Information", "Verbose"};
    return names[levelOf(n)];
}

QIcon levelIcon(int n)
{
    static const QIcon icons[] = {icon("dialog-error"), icon("lin09-event-error", "dialog-error"), icon("dialog-warning"), icon("dialog-information"), icon("lin09-event-verbose", "dialog-information")};
    return icons[levelOf(n)];
}

QString whenText(const QDateTime &t)
{
    static const auto format = QLocale().timeFormat(QLocale::LongFormat).remove(QRegularExpression("\\s*\\(?t+\\)?")); // without the time zone
    return dateText(t.date()) + ' ' + QLocale().toString(t.time(), format);
}

bool Filter::fits(const Event &e) const
{
    return (!levels || levels >> levelOf(e.level) & 1) && (!to.isValid() || e.when() <= to) && (source.isEmpty() || e.source.compare(source, Qt::CaseInsensitive) == 0) && (user.isEmpty() || e.user == user)
        && (words.isEmpty() || e.text.contains(words, Qt::CaseInsensitive) || e.source.contains(words, Qt::CaseInsensitive) || e.service.contains(words, Qt::CaseInsensitive));
}

Journal::Journal(const QString &file)
{
    const auto name = file.toLocal8Bit();
    const char *files[] = {name.constData(), nullptr};
    const int r = file.isEmpty() ? sd_journal_open(&m_j, SD_JOURNAL_LOCAL_ONLY) : sd_journal_open_files(&m_j, files, 0);
    if (r < 0) {
        m_j = nullptr;
        m_problem = QString::fromLocal8Bit(strerror(-r));
    } else {
        sd_journal_set_data_threshold(m_j, 32 << 10);
    }
}

Journal::~Journal()
{
    sd_journal_close(m_j);
}

QByteArray Journal::get(const char *field)
{
    const void *data;
    size_t size;
    if (sd_journal_get_data(m_j, field, &data, &size) < 0)
        return {};
    const auto skip = qstrlen(field) + 1;
    return QByteArray(static_cast<const char *>(data) + skip, size - skip);
}

void Journal::match(const Filter &f)
{
    sd_journal_flush_matches(m_j);
    const auto is = [this](const QByteArray &m) { sd_journal_add_match(m_j, m.constData(), m.size()); };
    // values of one field are alternatives by themselves; between fields it has to be said
    const auto either = [&](std::initializer_list<QByteArray> matches) {
        bool first = true;
        for (const auto &m : matches) {
            if (!first)
                sd_journal_add_disjunction(m_j);
            is(m);
            first = false;
        }
    };
    if (f.log == "application")
        is("_UID=" + QByteArray::number(getuid() ? getuid() : 1000));
    else if (f.log == "security")
        either({"SYSLOG_FACILITY=4", "SYSLOG_FACILITY=10", "_TRANSPORT=audit"});
    else if (f.log == "setup")
        for (const auto *m : {"SYSLOG_IDENTIFIER=PackageKit", "SYSLOG_IDENTIFIER=packagekitd", "SYSLOG_IDENTIFIER=dnf5", "SYSLOG_IDENTIFIER=dnf5daemon-server", "SYSLOG_IDENTIFIER=rpm", "SYSLOG_IDENTIFIER=flatpak", "SYSLOG_IDENTIFIER=lin09-setup-engine", "SYSLOG_IDENTIFIER=anaconda"})
            is(m);
    else if (f.log == "system")
        either({"_UID=0", "_TRANSPORT=kernel", "_SYSTEMD_SLICE=system.slice"});
    else if (f.log == "kernel")
        is("_TRANSPORT=kernel");
    else if (f.log != "all")
        either({"_SYSTEMD_UNIT=" + f.log.toUtf8(), "UNIT=" + f.log.toUtf8()});
    if (f.levels && !(f.levels & 1 << Information)) { // the few bad ones are found faster with the index of the journal
        sd_journal_add_conjunction(m_j);
        for (int n = 0; n < 8; ++n)
            if (f.levels >> levelOf(n) & 1)
                is("PRIORITY=" + QByteArray::number(n));
    }
    if (!f.source.isEmpty()) {
        sd_journal_add_conjunction(m_j);
        either({"SYSLOG_IDENTIFIER=" + f.source.toUtf8(), "_COMM=" + f.source.toUtf8()});
    }
}

void Journal::start(const Filter &f)
{
    if (!m_j)
        return;
    match(f);
    m_since = f.last ? QDateTime::currentMSecsSinceEpoch() * 1000 - f.last * 1000000 : f.from.isValid() ? f.from.toMSecsSinceEpoch() * 1000 : 0;
    if (f.to.isValid())
        sd_journal_seek_realtime_usec(m_j, f.to.toMSecsSinceEpoch() * 1000);
    else
        sd_journal_seek_tail(m_j);
}

bool Journal::older(const std::function<bool(const Event &)> &take, int ms)
{
    static QHash<QByteArray, QString> people;
    static const QRegularExpression colors("\\x1b\\[[0-9;]*[A-Za-z]");
    QElapsedTimer t;
    t.start();
    while (m_j && t.elapsed() < ms) {
        if (sd_journal_previous(m_j) <= 0)
            return false;
        uint64_t when = 0;
        sd_journal_get_realtime_usec(m_j, &when);
        if (m_since && qint64(when) < m_since)
            return false;
        Event e;
        e.time = when;
        const auto level = get("PRIORITY");
        e.level = level.isEmpty() ? 6 : level.toInt();
        e.text = QString::fromUtf8(get("MESSAGE")).remove(colors).trimmed();
        e.source = QString::fromUtf8(get("SYSLOG_IDENTIFIER"));
        if (e.source.isEmpty())
            e.source = QString::fromUtf8(get("_COMM"));
        e.service = QString::fromUtf8(get("UNIT"));
        for (const auto *f : {"USER_UNIT", "_SYSTEMD_USER_UNIT", "_SYSTEMD_UNIT"})
            if (e.service.isEmpty())
                e.service = QString::fromUtf8(get(f));
        e.pid = get("_PID").toLongLong();
        const auto uid = get("_UID");
        auto &who = people[uid];
        if (who.isNull()) {
            const auto *p = uid.isEmpty() ? nullptr : getpwuid(uid.toUInt());
            who = uid.isEmpty() ? QString("") : p ? QString::fromLocal8Bit(p->pw_name) : QString::fromLatin1(uid);
        }
        e.user = who;
        char *cursor = nullptr;
        if (sd_journal_get_cursor(m_j, &cursor) >= 0)
            e.place = cursor;
        free(cursor);
        if (!take(e))
            return true;
    }
    return m_j;
}

bool Journal::find(const Event &e)
{
    if (!m_j)
        return false;
    sd_journal_flush_matches(m_j);
    return sd_journal_seek_cursor(m_j, e.place.constData()) >= 0 && sd_journal_next(m_j) > 0 && sd_journal_test_cursor(m_j, e.place.constData()) > 0;
}

QList<std::pair<QString, QString>> Journal::fields(const Event &e)
{
    QList<std::pair<QString, QString>> r;
    if (!find(e))
        return r;
    const void *data;
    size_t size;
    SD_JOURNAL_FOREACH_DATA(m_j, data, size) {
        const auto all = QString::fromUtf8(static_cast<const char *>(data), size);
        r << std::pair(all.section('=', 0, 0), all.section('=', 1));
    }
    std::sort(r.begin(), r.end(), [](const auto &a, const auto &b) { return a.first.startsWith('_') != b.first.startsWith('_') ? b.first.startsWith('_') : a.first < b.first; });
    return r;
}

QString Journal::explanation(const Event &e)
{
    char *text = nullptr;
    QString r;
    if (find(e) && sd_journal_get_catalog(m_j, &text) >= 0)
        for (const auto &line : QString::fromUtf8(text).split('\n'))
            if (r.size() || !(line.isEmpty() || QRegularExpression("^[A-Z][A-Za-z-]+: ").match(line).hasMatch())) // the head: Subject, Defined-By, Support
                r += line + '\n';
    free(text);
    return r.trimmed();
}

QStringList Journal::services()
{
    QStringList r;
    const void *data;
    size_t size;
    if (!m_j || sd_journal_query_unique(m_j, "_SYSTEMD_UNIT") < 0)
        return r;
    SD_JOURNAL_FOREACH_UNIQUE(m_j, data, size) {
        const auto name = QString::fromUtf8(static_cast<const char *>(data), size).section('=', 1);
        if (name.endsWith(".service"))
            r << name;
    }
    r.sort(Qt::CaseInsensitive);
    return r;
}

qint64 Journal::oldest()
{
    uint64_t from = 0, to = 0;
    return m_j && sd_journal_get_cutoff_realtime_usec(m_j, &from, &to) > 0 ? from : 0;
}

qint64 Journal::newest()
{
    uint64_t from = 0, to = 0;
    return m_j && sd_journal_get_cutoff_realtime_usec(m_j, &from, &to) > 0 ? to : 0;
}

int Journal::fd()
{
    return m_j ? sd_journal_get_fd(m_j) : -1;
}

bool Journal::hasNews()
{
    return m_j && sd_journal_process(m_j) > SD_JOURNAL_NOP;
}

Events::Events(QObject *parent)
    : QAbstractTableModel(parent)
{
    m_timer.setInterval(0);
    connect(&m_timer, &QTimer::timeout, this, &Events::read);
}

void Events::show(std::shared_ptr<Journal> journal, const Filter &f)
{
    beginResetModel();
    m_journal = std::move(journal);
    m_filter = f;
    m_rows.clear();
    m_goal = page;
    m_all = !m_journal || !m_journal->there();
    endResetModel();
    if (!m_all) {
        m_journal->start(f);
        m_timer.start();
    }
    Q_EMIT progress();
}

void Events::fetchMore(const QModelIndex &)
{
    m_goal = m_rows.size() + page;
    m_timer.start();
    Q_EMIT progress();
}

void Events::read()
{
    QList<Event> more;
    const int room = m_goal - m_rows.size();
    m_all = !m_journal->older([&](const Event &e) {
        if (m_filter.fits(e))
            more << e;
        return more.size() < room;
    }, slice);
    if (!more.isEmpty()) {
        beginInsertRows({}, m_rows.size(), m_rows.size() + more.size() - 1);
        m_rows += more;
        endInsertRows();
    }
    if (m_all || m_rows.size() >= m_goal) {
        m_timer.stop();
        if (m_column != Time || m_order != Qt::DescendingOrder)
            sort(m_column, m_order);
    }
    Q_EMIT progress();
}

QVariant Events::data(const QModelIndex &i, int role) const
{
    const auto &e = m_rows[i.row()];
    if (role == Qt::DecorationRole && i.column() == LevelColumn)
        return levelIcon(e.level);
    if (role == Qt::ToolTipRole)
        return e.text.isEmpty() ? QVariant() : e.text.left(400);
    if (role != Qt::DisplayRole)
        return {};
    switch (i.column()) {
    case LevelColumn:
        return levelName(e.level);
    case Time:
        return whenText(e.when());
    case Source:
        return e.source;
    case Process:
        return e.pid ? QVariant(e.pid) : QVariant();
    case Service:
        return e.service.isEmpty() ? QString("None") : e.service;
    }
    return {};
}

QVariant Events::headerData(int s, Qt::Orientation o, int role) const
{
    static const QString names[] = {"Level", "Date and Time", "Source", "Process ID", "Task Category"};
    return o == Qt::Horizontal && role == Qt::DisplayRole ? QVariant(names[s]) : QVariant();
}

void Events::sort(int column, Qt::SortOrder order)
{
    m_column = column;
    m_order = order;
    if (reading()) // done when the last one is there
        return;
    Q_EMIT layoutAboutToBeChanged();
    const auto before = persistentIndexList();
    QList<int> order_(m_rows.size());
    std::iota(order_.begin(), order_.end(), 0);
    const auto less = [&](const Event &a, const Event &b) {
        switch (column) {
        case LevelColumn:
            return a.level < b.level;
        case Source:
            return a.source.compare(b.source, Qt::CaseInsensitive) < 0;
        case Process:
            return a.pid < b.pid;
        case Service:
            return a.service.compare(b.service, Qt::CaseInsensitive) < 0;
        default:
            return a.time < b.time;
        }
    };
    std::stable_sort(order_.begin(), order_.end(), [&](int a, int b) { return order == Qt::AscendingOrder ? less(m_rows[a], m_rows[b]) : less(m_rows[b], m_rows[a]); });
    QList<Event> rows;
    QList<int> now(order_.size());
    rows.reserve(order_.size());
    for (int n = 0; n < order_.size(); ++n) {
        rows << m_rows[order_[n]];
        now[order_[n]] = n;
    }
    m_rows = rows;
    QModelIndexList after;
    for (const auto &i : before)
        after << index(now[i.row()], i.column());
    changePersistentIndexList(before, after);
    Q_EMIT layoutChanged();
}
