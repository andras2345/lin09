// SPDX-License-Identifier: GPL-2.0-or-later
#include "pages.h"
#include "actions.h"
#include "dialogs.h"
#include "system.h"
#include <KConfigGroup>
#include <KIO/OpenFileManagerWindowJob>
#include <QActionGroup>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QHeaderView>
#include <QHelpEvent>
#include <QMenu>
#include <QPainter>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSplitter>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QUrlQuery>
#include <QVBoxLayout>
#include <cmath>
#include <linux/ioprio.h>
#include <sys/syscall.h>
#include <unistd.h>

using namespace Lin09;

namespace
{
using Cell = Table::Cell;
using Row = Table::Row;

Cell number(qreal v, int digits = 0) { return {QLocale().toString(v, 'f', digits), v}; }
Cell kilo(qint64 bytes) { return {QLocale().toString(bytes / 1024), bytes}; }
Cell pidCell(int pid) { return {QString::number(pid), pid}; }
QString megabytes(qreal bytes) { return QLocale().toString(qRound64(bytes / 1048576)) + " MB"; }
QString bitsText(qreal bits) { return bits >= 1e9 ? QLocale().toString(bits / 1e9, 'f', 1) + " Gbps" : bits >= 1e6 ? QLocale().toString(bits / 1e6, 'f', 1) + " Mbps" : QLocale().toString(qRound64(bits / 1e3)) + " Kbps"; }
QString bytesText(qreal bytes) { return bytes >= 1048576 ? QLocale().toString(bytes / 1048576, 'f', 1) + " MB/sec" : QLocale().toString(qRound64(bytes / 1024)) + " KB/sec"; }

QString stateText(const Process &p) { return p.state == 'T' || p.state == 't' ? "Suspended" : p.state == 'D' ? "Waiting for a drive" : "Running"; }

/// How the drives treat a program: idle ones wait until nobody else wants something
QString diskPriority(int pid)
{
    const auto v = syscall(SYS_ioprio_get, IOPRIO_WHO_PROCESS, pid);
    switch (v < 0 ? -1 : IOPRIO_PRIO_CLASS(v)) {
    case IOPRIO_CLASS_IDLE:
        return "Background";
    case IOPRIO_CLASS_RT:
        return "Critical";
    case IOPRIO_CLASS_BE:
        return IOPRIO_PRIO_DATA(v) < 4 ? "High" : IOPRIO_PRIO_DATA(v) > 4 ? "Low" : "Normal";
    default:
        return "Normal";
    }
}

const QList<Table::Column> cpuColumns{{"Image", 165}, {"PID", 52, true}, {"Description", 150}, {"Status", 74}, {"Threads", 62, true}, {"CPU", 52, true}, {"Average CPU", 84, true}};
const QList<Table::Column> memoryColumns{{"Image", 165}, {"PID", 52, true}, {"Hard Faults/sec", 108, true}, {"Commit (KB)", 94, true}, {"Working Set (KB)", 120, true}, {"Shareable (KB)", 106, true}, {"Private (KB)", 92, true}};
const QList<Table::Column> fileColumns{{"Image", 140}, {"PID", 52, true}, {"File", 206}, {"Read (B/sec)", 92, true}, {"Write (B/sec)", 94, true}, {"Total (B/sec)", 92, true}, {"I/O Priority", 80}, {"Response Time (ms)", 134, true}};
const QList<Table::Column> addressColumns{{"Image", 150}, {"PID", 52, true}, {"Address", 200}, {"Send (B/sec)", 96, true}, {"Receive (B/sec)", 110, true}, {"Total (B/sec)", 94, true}};

QList<Row> cpuRows(const Watch *w)
{
    QList<Row> rows;
    for (const auto &p : std::as_const(Sampler::self()->processes))
        if (p.pid)
            rows << Row{QString::number(p.pid), {{p.name}, pidCell(p.pid), {p.text.isEmpty() ? p.command.left(200) : p.text}, {stateText(p)}, number(p.threads), number(std::round(p.cpu)), number(w->average(p.pid), 2)}};
    return rows;
}
QList<Row> memoryRows(const Watch *w, bool all)
{
    QList<Row> rows;
    for (const auto &p : std::as_const(Sampler::self()->processes))
        if (p.pid && (all || w->wanted(p.pid)))
            rows << Row{QString::number(p.pid), {{p.name}, pidCell(p.pid), number(p.newFaults), kilo(p.commit), kilo(p.set), kilo(p.shared), kilo(p.system ? p.memory : p.set - p.shared)}};
    return rows;
}
QList<Row> fileRows(const Watch *w)
{
    QHash<QString, qreal> waits; // by drive
    for (const auto &d : w->drives)
        waits[d.id] = d.response;
    const auto wait = [&](const QString &file) {
        const LogicalDisk *best = nullptr;
        for (const auto &v : w->volumes)
            if (file.startsWith(v.name) && (!best || v.name.size() > best->name.size()))
                best = &v;
        return best ? waits.value(best->drive) : 0;
    };
    QList<Row> rows;
    for (const auto &key : w->files.keys()) {
        const int pid = key.section('|', 0, 0).toInt();
        const auto name = Watch::name(pid);
        if (name.isEmpty() || !w->wanted(pid))
            continue;
        const auto file = key.section('|', 1);
        const auto [r, t] = w->files.of(key);
        rows << Row{key, {{name}, pidCell(pid), {file}, number(r), number(t), number(r + t), {diskPriority(pid)}, number(wait(file))}};
    }
    return rows;
}
QList<Row> addressRows(const Watch *w)
{
    QList<Row> rows;
    for (const auto &key : w->net.keys()) {
        const int pid = key.section('|', 0, 0).toInt();
        const auto name = Watch::name(pid);
        if (!key.contains('|') || name.isEmpty() || !w->wanted(pid))
            continue;
        const auto [in, out] = w->net.of(key);
        rows << Row{key, {{name}, pidCell(pid), {key.section('|', 1)}, number(out), number(in), number(in + out)}};
    }
    return rows;
}
/// Programs that did something in the last minute, and those that are checked
QList<Row> activeRows(const Watch *w, const Minute &m, bool sendFirst)
{
    auto pids = w->chosen;
    for (const auto &k : m.keys())
        if (!k.contains('|') && !pids.contains(k))
            pids << k;
    QList<Row> rows;
    for (const auto &k : std::as_const(pids)) {
        const auto name = Watch::name(k.toInt());
        const auto [in, out] = m.of(k);
        if (!name.isEmpty())
            rows << Row{k, {{name}, pidCell(k.toInt()), number(sendFirst ? out : in), number(sendFirst ? in : out), number(in + out)}};
    }
    return rows;
}

QString cpuNumber() { return QString("%1% CPU Usage").arg(qRound(Sampler::self()->load.cpu)); }
QString frequencyNumber(const Watch *w) { return w->frequency < 0 ? QString() : QString("%1% Maximum Frequency").arg(qRound(w->frequency)); }
QString diskNumber(const Watch *w) { return bytesText(w->read + w->written) + " Disk I/O"; }
qreal busiest(const Watch *w)
{
    qreal m = 0;
    for (const auto &d : w->drives)
        m = qMax(m, d.active);
    return m;
}
QString activeNumber(const Watch *w) { return QString("%1% Highest Active Time").arg(qRound(busiest(w))); }
QString netNumber(const Watch *w) { return bitsText(w->in + w->out) + " Network I/O"; }
QString useNumber(const Watch *w) { return QString("%1% Network Utilization").arg(qRound(w->busyNet)); }
QString faultNumber(const Watch *w) { return QString("%1 Hard Faults/sec").arg(w->newFaults); }
QString usedNumber() { return QString("%1% Used Physical Memory").arg(qRound(Sampler::self()->load.memory())); }

void sampleCpu(Chart *c, const Watch *w) { c->add(Sampler::self()->load.cpu, w->frequency, w->chosen.isEmpty() ? -1 : w->chosenCpu); }
void sampleDisk(Chart *c, const Watch *w)
{
    c->add(w->read + w->written, busiest(w), w->chosen.isEmpty() ? -1 : w->chosenIo);
    const auto s = Scale::bytes(c->highest());
    c->setTop(s.top, s.text, "0");
}
void sampleNet(Chart *c, const Watch *w)
{
    c->add(w->in + w->out, w->busyNet, w->chosen.isEmpty() ? -1 : w->chosenNet);
    const auto s = Scale::bits(c->highest());
    c->setTop(s.top, s.text, "0");
}
void sampleFaults(Chart *c, const Watch *w, bool used)
{
    c->add(w->newFaults, used ? Sampler::self()->load.memory() : -1, w->chosen.isEmpty() ? -1 : w->chosenFaults);
    const auto s = Scale::number(qMax(100.0, c->highest()), " Hard Faults/sec");
    c->setTop(s.top, s.text, "0");
}

/// Many short lines
class Lines : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &o, const QModelIndex &i) const override { return {QStyledItemDelegate::sizeHint(o, i).width(), o.fontMetrics.height() + 2}; }
};

/// Lists that tell what they are for while they are empty
class ListView : public Table
{
public:
    ListView(const QList<Column> &columns, int sortBy, Qt::SortOrder order) : Table(columns, sortBy, order) { setItemDelegate(new Lines(this)); }
    QString words;

protected:
    void paintEvent(QPaintEvent *e) override
    {
        Table::paintEvent(e);
        if (words.isEmpty() || model()->rowCount())
            return;
        QPainter p(viewport());
        p.setPen(palette().color(QPalette::Disabled, QPalette::Text));
        p.drawText(viewport()->rect().adjusted(14, 10, -14, -4), Qt::AlignTop | Qt::AlignHCenter | Qt::TextWordWrap, words);
    }
};
}

// ---------------------------------------------------------------- what all pages have

Page::Page(Watch *watch, const QString &id) : m_watch(watch), m_sections(new Sections), m_charts(new Charts), m_id(id), m_split(new QSplitter), m_side(new QWidget), m_fold(new Fold(true))
{
    auto *h = new QHBoxLayout(this);
    h->setContentsMargins(4, 4, 4, 4);
    h->addWidget(m_split);
    m_split->setChildrenCollapsible(false);
    m_split->setHandleWidth(5);
    auto *left = new QScrollArea;
    left->setWidget(m_sections);
    left->setWidgetResizable(true);
    left->setFrameShape(QFrame::NoFrame);
    left->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    left->viewport()->setAutoFillBackground(false);
    m_sections->setAutoFillBackground(false);
    m_sections->setContentsMargins(0, 0, 3, 0);
    m_split->addWidget(left);

    // the head of the charts looks like that of a section
    class Bar : public QWidget
    {
    protected:
        void paintEvent(QPaintEvent *) override
        {
            QPainter p(this);
            paintBar(&p, QRect(1, 1, width() - 2, height() - 2));
            p.setPen(QColor(0x909090));
            p.drawRect(rect().adjusted(0, 0, -1, -1));
        }
    };
    auto *v = new QVBoxLayout(m_side);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);
    auto *bar = new Bar;
    bar->setFixedHeight(28);
    auto *b = new QHBoxLayout(bar);
    b->setContentsMargins(8, 2, 6, 2);
    m_fold->setToolTip("Hide or show the charts");
    b->addWidget(m_fold);
    b->addStretch(1);
    auto *views = new QToolButton;
    views->setText("Views");
    views->setPopupMode(QToolButton::InstantPopup);
    views->setToolButtonStyle(Qt::ToolButtonTextOnly);
    views->setMinimumWidth(80);
    auto *sizes = new QMenu(views);
    connect(sizes, &QMenu::aboutToShow, this, [this, sizes] {
        sizes->clear();
        auto *g = new QActionGroup(sizes);
        const QStringList names{"Large", "Medium", "Small"};
        for (int i = 0; i < 3; ++i) {
            auto *a = g->addAction(sizes->addAction(names[i], this, [this, i] { Q_EMIT sizeWanted(i); }));
            a->setCheckable(true);
            a->setChecked(App::config().readEntry("Charts", 0) == i);
        }
    });
    views->setMenu(sizes);
    b->addWidget(views);
    v->addWidget(bar);
    auto *area = new QScrollArea;
    area->setWidget(m_charts);
    area->setWidgetResizable(true);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    area->setBackgroundRole(QPalette::Base);
    m_charts->setAutoFillBackground(true);
    m_charts->setBackgroundRole(QPalette::Base);
    m_sideBody = area;
    v->addWidget(area, 1);
    v->addStretch(0);
    m_split->addWidget(m_side);
    m_split->setStretchFactor(0, 1), m_split->setStretchFactor(1, 0);
    m_split->setSizes({740, 248});
    m_firstSplit = m_split->saveState();
    connect(m_fold, &QAbstractButton::clicked, this, [this] { setSide(!m_fold->open); });
    connect(watch, &Watch::filtered, this, [this] { showFilters(); });
}
void Page::setSide(bool open)
{
    m_fold->open = open;
    m_fold->update();
    m_sideBody->setVisible(open);
    for (auto *w : m_side->findChildren<QToolButton *>())
        w->setVisible(open);
    static constexpr int thin = 35;
    if (!open && m_side->width() > thin)
        m_sideWidth = m_side->width();
    m_side->setMinimumWidth(open ? 130 : 0);
    m_side->setMaximumWidth(open ? 600 : thin);
    const int side = open ? m_sideWidth : thin;
    m_split->setSizes({m_split->width() - side, side}); // it would leave the freed space empty
}

Section *Page::list(const QString &id, const QString &title, const QList<Table::Column> &columns, int sortBy, Qt::SortOrder order, int height, bool open, Marks marks, const QString &empty)
{
    auto *t = new ListView(columns, sortBy, order);
    t->words = empty;
    t->setFrameShape(QFrame::NoFrame);
    t->setAlternatingRowColors(false);
    t->setColumnMenu();
    // a click on a column with numbers shows the largest first
    connect(t->header(), &QHeaderView::sortIndicatorChanged, t, [t, columns, last = sortBy](int c, Qt::SortOrder) mutable {
        if (std::exchange(last, c) != c && columns[c].right && columns[c].title != "PID")
            t->sortByColumn(c, Qt::DescendingOrder);
    });
    auto *s = m_sections->add(id, title, t, height, open);
    connect(s, &Section::folded, this, [this](bool on) {
        if (on)
            QTimer::singleShot(0, this, [this] { fill(); });
    });
    if (marks == Boxes) {
        t->setCheckable();
        connect(t, &Table::checksChanged, this, [this, t] {
            m_watch->choose(t->checked());
            fill();
        });
        connect(m_watch, &Watch::filtered, t, [this, t] { t->setChecked(m_watch->chosen); });
    } else
        m_filtered << s;
    if (columns.value(1).title == "PID")
        connect(t, &Table::menuWanted, this, [this, t](const QPoint &at) { processMenu(t->current().section('|', 0, 0).toInt(), at); });
    m_tables[id] = t;
    m_first[id] = t->header()->saveState();
    return s;
}
Table *Page::table(const Section *s) { return static_cast<Table *>(s->content()); }
void Page::showFilters()
{
    for (auto *s : std::as_const(m_filtered))
        s->setFilter(m_watch->filterText());
    if (isVisible())
        fill();
}

void Page::processMenu(int pid, const QPoint &at)
{
    const auto p = Sampler::self()->processes.value(pid);
    const bool real = p.pid > 2, stopped = p.state == 'T';
    const bool self = pid == qApp->applicationPid() || p.parent == qApp->applicationPid(); // could not be resumed from here
    QMenu m;
    m.addAction("End Process", this, [this, pid] { endProcess(this, "Resource Monitor", pid, false); })->setEnabled(real);
    m.addAction("End Process Tree", this, [this, pid] { endProcess(this, "Resource Monitor", pid, true); })->setEnabled(real);
    m.addSeparator();
    m.addAction("Suspend Process", this, [this, p] {
        if (ask(window(), "Resource Monitor", "Do you want to suspend '" + p.name.toHtmlEscaped() + "'?", "It stops where it is and does not answer until you choose Resume Process. If you suspend a part of the desktop or of the system, your computer may no longer react.", {"Suspend process", "Cancel"}, 1, icon("dialog-warning")) == 0)
            suspendProcess(this, "Resource Monitor", p.pid, true);
    })->setEnabled(real && !stopped && !self);
    m.addAction("Resume Process", this, [this, pid] { suspendProcess(this, "Resource Monitor", pid, false); })->setEnabled(real && stopped);
    m.addSeparator();
    m.addAction("Go to Service", this, [this, p] { Q_EMIT goToService(p.unit); })->setEnabled(m_watch->services.contains("s/" + p.unit) || m_watch->services.contains("u/" + p.unit));
    m.addAction("Open File Location", this, [p] { KIO::highlightInFileManager({QUrl::fromLocalFile(p.exe)}); })->setEnabled(!p.exe.isEmpty());
    m.addAction("Search Online", this, [p] {
        QUrl u("https://duckduckgo.com/");
        u.setQuery(QUrlQuery{{"q", p.name + " linux process"}});
        QDesktopServices::openUrl(u);
    })->setEnabled(real);
    m.exec(at);
}

void Page::save(KConfigGroup g) const
{
    m_sections->save(g);
    g.writeEntry("Charts", m_fold->open);
    g.writeEntry("Split", m_split->saveState().toBase64());
    for (const auto &[id, t] : m_tables.asKeyValueRange())
        g.writeEntry(id + "Columns", t->header()->saveState().toBase64());
}
void Page::load(const KConfigGroup &g)
{
    m_sections->load(g);
    setSide(g.readEntry("Charts", true));
    const auto split = QByteArray::fromBase64(g.readEntry("Split", QByteArray()));
    m_split->restoreState(split.isEmpty() ? m_firstSplit : split);
    for (const auto &[id, t] : m_tables.asKeyValueRange()) {
        const auto columns = QByteArray::fromBase64(g.readEntry(id + "Columns", QByteArray()));
        t->header()->restoreState(columns.isEmpty() ? m_first[id] : columns);
    }
}

// ---------------------------------------------------------------- Overview

namespace
{
class Overview : public Page
{
public:
    explicit Overview(Watch *w) : Page(w, "Overview")
    {
        m_cpu = list("Cpu", "CPU", cpuColumns, 6, Qt::DescendingOrder, 260, true, Boxes);
        m_disk = list("Disk", "Disk", fileColumns, 5, Qt::DescendingOrder, 170, false);
        m_net = list("Network", "Network", addressColumns, 5, Qt::DescendingOrder, 170, false);
        m_memory = list("Memory", "Memory", memoryColumns, 6, Qt::DescendingOrder, 200, false);
        m_charts4[0] = m_charts->add("CPU"), m_charts4[1] = m_charts->add("Disk"), m_charts4[2] = m_charts->add("Network"), m_charts4[3] = m_charts->add("Memory");
    }
    void sample() override
    {
        sampleCpu(m_charts4[0], m_watch), sampleDisk(m_charts4[1], m_watch), sampleNet(m_charts4[2], m_watch), sampleFaults(m_charts4[3], m_watch, true);
    }
    void fill() override
    {
        m_cpu->setNumbers(cpuNumber(), frequencyNumber(m_watch));
        m_disk->setNumbers(diskNumber(m_watch), activeNumber(m_watch));
        m_net->setNumbers(netNumber(m_watch), useNumber(m_watch));
        m_memory->setNumbers(faultNumber(m_watch), usedNumber());
        if (m_cpu->isOpen())
            table(m_cpu)->sync(cpuRows(m_watch));
        if (m_disk->isOpen())
            table(m_disk)->sync(fileRows(m_watch));
        if (m_net->isOpen())
            table(m_net)->sync(addressRows(m_watch));
        if (m_memory->isOpen())
            table(m_memory)->sync(memoryRows(m_watch, false));
    }

private:
    Section *m_cpu, *m_disk, *m_net, *m_memory;
    Chart *m_charts4[4];
};

// ---------------------------------------------------------------- CPU

class CpuPage : public Page
{
public:
    explicit CpuPage(Watch *w) : Page(w, "CPU")
    {
        m_processes = list("Processes", "Processes", cpuColumns, 6, Qt::DescendingOrder, 230, true, Boxes);
        m_services = list("Services", "Services", {{"Name", 165}, {"PID", 52, true}, {"Description", 190}, {"Status", 66}, {"Group", 88}, {"CPU", 46, true}, {"Average CPU", 84, true}}, 6, Qt::DescendingOrder, 140);
        m_handles = list("Handles", "Associated Handles", {{"Image", 165}, {"PID", 52, true}, {"Type", 70}, {"Handle Name", 380}}, 0, Qt::AscendingOrder, 130, false, Plain, "Select the check box of a program above to see which files and other things it has open.");
        m_modules = list("Modules", "Associated Modules", {{"Image", 165}, {"PID", 52, true}, {"Module Name", 150}, {"Version", 76}, {"Full Path", 280}}, 0, Qt::AscendingOrder, 160, false, Plain, "Select the check box of a program above to see its libraries.");
        auto *t = table(m_services);
        t->disconnect(this); // services have their own menu
        connect(t, &Table::menuWanted, this, [this, t](const QPoint &at) { serviceMenu(m_watch->services.value(t->current()), at); });
        m_search = new SearchBox("Search Handles");
        m_search->setFixedWidth(170);
        m_handles->addTool(m_search);
        connect(m_search, &QLineEdit::textChanged, &m_later, [this] { m_later.start(500); });
        connect(m_search, &QLineEdit::returnPressed, this, [this] { m_later.start(0); });
        m_later.setSingleShot(true);
        connect(&m_later, &QTimer::timeout, this, [this] { fillHandles(); });
        connect(m_watch, &Watch::filtered, this, [this] {
            m_turn = 0;
            if (isVisible())
                fillHandles(), fillModules();
        });
        m_total = m_charts->add("CPU - Total"), m_serviceChart = m_charts->add("Service CPU Usage");
    }
    void sample() override
    {
        sampleCpu(m_total, m_watch);
        m_serviceChart->add(m_watch->servicesCpu);
        const auto &cores = Sampler::self()->load.cores;
        while (m_cores.size() < cores.size())
            m_cores << m_charts->add(QString("CPU %1").arg(m_cores.size()));
        for (int i = 0; i < cores.size(); ++i)
            m_cores[i]->add(cores[i]);
    }
    void fill() override
    {
        m_processes->setNumbers(cpuNumber(), frequencyNumber(m_watch));
        m_services->setNumbers(QString("%1% CPU Usage").arg(qRound(m_watch->servicesCpu)));
        if (m_processes->isOpen())
            table(m_processes)->sync(cpuRows(m_watch));
        if (m_services->isOpen()) {
            QList<Row> rows;
            for (const auto &s : std::as_const(m_watch->services)) {
                qreal average = 0;
                const auto cpu = m_watch->cpuOf(s, &average);
                if (m_watch->chosen.isEmpty() || (s.pid && m_watch->wanted(s.pid)))
                    rows << Row{s.key(), {{s.name()}, {s.pid ? QString::number(s.pid) : QString(), s.pid}, {s.text}, {s.status()}, {s.own ? "Your session" : s.group}, number(std::round(cpu)), number(average, 2)}};
            }
            table(m_services)->sync(rows);
        }
        if (m_turn++ % 4 == 0)
            fillHandles(), fillModules();
    }
    void showService(const QString &unit)
    {
        m_services->setOpen(true);
        fill();
        table(m_services)->choose((m_watch->services.contains("s/" + unit) ? "s/" : "u/") + unit);
        table(m_services)->setFocus();
    }

private:
    QList<int> pids() const
    {
        QList<int> l;
        for (const auto &p : m_watch->chosen)
            l << p.toInt();
        return l;
    }
    void fillHandles()
    {
        const auto words = m_search->text().trimmed();
        m_handles->setFilter(words.isEmpty() ? m_watch->filterText() : "Search results for \"" + words + '"');
        if (!m_handles->isOpen())
            return;
        const auto show = [this, words](const QList<Handle> &l) {
            if (words != m_search->text().trimmed())
                return;
            QList<Row> rows;
            QHash<QString, int> same; // a program can have a thing open more than once
            for (const auto &h : l) {
                const auto key = QString::number(h.pid) + '|' + h.type + '|' + h.name;
                rows << Row{key + '|' + QString::number(same[key]++), {{Watch::name(h.pid)}, pidCell(h.pid), {h.type}, {h.name}}};
            }
            table(m_handles)->sync(rows);
        };
        if (!words.isEmpty())
            m_watch->eyes.search(words, show);
        else if (m_watch->chosen.isEmpty())
            show({});
        else
            m_watch->eyes.handles(pids(), show);
    }
    void fillModules()
    {
        if (!m_modules->isOpen())
            return;
        const auto show = [this](const QList<Handle> &l) {
            QList<Row> rows;
            for (const auto &h : l) {
                // the number behind ".so" is the version
                static const QRegularExpression version("\\.so\\.([0-9][0-9.]*)$");
                rows << Row{QString::number(h.pid) + '|' + h.name, {{Watch::name(h.pid)}, pidCell(h.pid), {h.name.section('/', -1)}, {version.match(h.name).captured(1)}, {h.name}}};
            }
            table(m_modules)->sync(rows);
        };
        if (m_watch->chosen.isEmpty())
            show({});
        else
            m_watch->eyes.modules(pids(), show);
    }
    void serviceMenu(const Service &s, const QPoint &at)
    {
        QMenu m;
        const bool on = s.active == "active" || s.active == "activating";
        const auto act = [this, s](const QString &verb) {
            Units::act(this, s.id, verb, s.own, [this, s, verb](const QString &why) {
                if (!why.isEmpty() && why != cancelled)
                    QTimer::singleShot(0, this, [=, this] { error(window(), "Resource Monitor", QString("Lin09 could not %1 the service %2").arg(verb.toLower(), s.name()), why.toHtmlEscaped()); });
            });
        };
        m.addAction("Start Service", this, [act] { act("Start"); })->setEnabled(!on && s.startup != "masked");
        m.addAction("Stop Service", this, [act] { act("Stop"); })->setEnabled(on);
        m.addAction("Restart Service", this, [act] { act("Restart"); })->setEnabled(on);
        m.addSeparator();
        m.addAction("Services...", this, [] { run("lin09-taskmanager", {"--services"}); });
        m.addAction("Search Online", this, [s] {
            QUrl u("https://duckduckgo.com/");
            u.setQuery(QUrlQuery{{"q", s.name() + " linux service"}});
            QDesktopServices::openUrl(u);
        });
        m.exec(at);
    }
    Section *m_processes, *m_services, *m_handles, *m_modules;
    Chart *m_total, *m_serviceChart;
    QList<Chart *> m_cores;
    SearchBox *m_search;
    QTimer m_later;
    int m_turn = 0;
};

// ---------------------------------------------------------------- Memory

/// The whole memory as one long bar
class MemoryBar : public QWidget
{
public:
    explicit MemoryBar(QWidget *parent = nullptr) : QWidget(parent)
    {
        setMouseTracking(true);
        // the kernel knows all pieces of memory; what it can't use belongs to the hardware
        bool ok = false;
        const auto block = firstLine("/sys/devices/system/memory/block_size_bytes").toLongLong(&ok, 16);
        const auto pieces = QDir("/sys/devices/system/memory").entryList({"memory[0-9]*"}, QDir::Dirs | QDir::System).size();
        m_installed = ok ? block * pieces : 0;
    }
    void refresh()
    {
        const auto &l = Sampler::self()->load;
        const qint64 standby = qMax<qint64>(0, l.available - l.free - l.modified);
        m_parts = {{"Hardware Reserved", "Memory that is reserved for the hardware, for example for the graphics.", QColor(0x8c8c8c), qMax<qint64>(0, m_installed - l.total)},
                   {"In Use", "Memory that programs, drivers and Linux itself use.", QColor(0x57a639), l.total - l.free - standby - l.modified},
                   {"Modified", "Memory whose contents must go to a drive before it can be used for something else.", QColor(0xe8862a), l.modified},
                   {"Standby", "Memory with data that may be needed again. Programs get it at once when they need it.", QColor(0x2a5caa), standby},
                   {"Free", "Memory with nothing in it.", QColor(0x7fc6ec), l.free}};
        m_facts = {{"Available", megabytes(l.available)}, {"Cached", megabytes(standby + l.modified)}, {"Total", megabytes(l.total)}, {"Installed", megabytes(qMax(m_installed, l.total))}};
        update();
    }

protected:
    struct Part {
        QString name, text;
        QColor color;
        qint64 bytes;
    };
    QRect bar() const { return {14, 14, width() - 28, 46}; }
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), palette().base());
        qreal all = 0;
        for (const auto &x : std::as_const(m_parts))
            all += x.bytes;
        if (all <= 0)
            return;
        const auto r = bar();
        m_places.clear();
        qreal x = r.left();
        const qreal w = (width() - 28) / 5.;
        const int line = fontMetrics().height();
        const auto text = palette().color(QPalette::Text);
        for (int i = 0; i < m_parts.size(); ++i) {
            const auto &q = m_parts[i];
            const QRectF piece(x, r.top(), r.width() * q.bytes / all, r.height());
            x = piece.right();
            QLinearGradient g(piece.topLeft(), piece.bottomLeft());
            g.setColorAt(0, q.color.lighter(150)), g.setColorAt(.48, q.color.lighter(115)), g.setColorAt(.5, q.color), g.setColorAt(1, q.color.lighter(122));
            p.fillRect(piece, g);
            // name and size below
            const QRect name(int(14 + w * i), r.bottom() + 12, int(w), line * 2 + 4);
            p.fillRect(QRect(name.left(), name.top() + 2, 10, 10), q.color);
            p.setPen(QColor(0x404040));
            p.drawRect(QRect(name.left(), name.top() + 2, 10, 10));
            p.setPen(text);
            p.drawText(QRect(name.left() + 15, name.top(), name.width() - 17, line), Qt::AlignLeft, fontMetrics().elidedText(q.name, Qt::ElideRight, name.width() - 17));
            p.drawText(QRect(name.left() + 15, name.top() + line, name.width() - 17, line), Qt::AlignLeft, megabytes(q.bytes));
            m_places << std::pair(piece.toRect() | QRect(), name);
        }
        p.setPen(QColor(0x707070));
        p.drawRect(r.adjusted(0, 0, -1, -1));
        p.setPen(text);
        int y = r.bottom() + 26 + line * 2;
        const int middle = width() / 2;
        for (const auto &[name, value] : std::as_const(m_facts)) {
            p.drawText(QRect(middle - 90, y, 80, line), Qt::AlignLeft, name);
            p.drawText(QRect(middle - 10, y, 90, line), Qt::AlignRight, value);
            y += line + 1;
        }
    }
    bool event(QEvent *e) override
    {
        if (e->type() == QEvent::ToolTip) {
            const auto at = static_cast<QHelpEvent *>(e)->pos();
            QString tip;
            for (int i = 0; i < m_places.size(); ++i)
                if (m_places[i].first.contains(at) || m_places[i].second.contains(at))
                    tip = m_parts[i].name + ": " + megabytes(m_parts[i].bytes) + "\n" + m_parts[i].text;
            setToolTip(tip);
        }
        return QWidget::event(e);
    }

private:
    qint64 m_installed = 0;
    QList<Part> m_parts;
    QList<std::pair<QRect, QRect>> m_places;
    QList<std::pair<QString, QString>> m_facts;
};

class MemoryPage : public Page
{
public:
    explicit MemoryPage(Watch *w) : Page(w, "Memory")
    {
        m_processes = list("Processes", "Processes", memoryColumns, 6, Qt::DescendingOrder, 300, true, Boxes);
        m_bar = new MemoryBar;
        m_physical = m_sections->add("Physical", "Physical Memory", m_bar, 196);
        m_used = m_charts->add("Used Physical Memory"), m_commit = m_charts->add("Commit Charge"), m_faults = m_charts->add("Hard Faults/sec");
    }
    void sample() override
    {
        const auto &l = Sampler::self()->load;
        qreal chosen = 0, asked = 0;
        for (const auto &p : std::as_const(m_watch->chosen)) {
            const auto x = Sampler::self()->processes.value(p.toInt());
            chosen += x.set, asked += x.commit;
        }
        const bool some = !m_watch->chosen.isEmpty();
        m_used->add(l.memory(), -1, some && l.total ? 100 * chosen / l.total : -1);
        m_commit->add(l.limit ? 100.0 * l.committed / l.limit : 0, -1, some && l.limit ? 100 * asked / l.limit : -1);
        sampleFaults(m_faults, m_watch, false);
        const auto s = Scale::number(qMax(100.0, m_faults->highest()));
        m_faults->setTop(s.top, s.text, "0");
    }
    void fill() override
    {
        const auto &l = Sampler::self()->load;
        m_processes->setNumbers(faultNumber(m_watch), usedNumber());
        m_physical->setNumbers(megabytes(l.total - l.available) + " In Use", megabytes(l.available) + " Available");
        if (m_processes->isOpen())
            table(m_processes)->sync(memoryRows(m_watch, true));
        m_bar->refresh();
    }

private:
    Section *m_processes, *m_physical;
    MemoryBar *m_bar;
    Chart *m_used, *m_commit, *m_faults;
};

// ---------------------------------------------------------------- Disk

class DiskPage : public Page
{
public:
    explicit DiskPage(Watch *w) : Page(w, "Disk")
    {
        m_processes = list("Processes", "Processes with Disk Activity", {{"Image", 240}, {"PID", 60, true}, {"Read (B/sec)", 110, true}, {"Write (B/sec)", 110, true}, {"Total (B/sec)", 110, true}}, 4, Qt::DescendingOrder, 150, true, Boxes, "No program has used a drive in the last minute.");
        m_files = list("Files", "Disk Activity", fileColumns, 5, Qt::DescendingOrder, 190, true, Plain, "No file has been read or written in the last minute.");
        m_storage = list("Storage", "Storage", {{"Logical Disk", 130}, {"Physical Disk", 130}, {"Active Time (%)", 110, true}, {"Available Space (MB)", 148, true}, {"Total Space (MB)", 120, true}, {"Disk Queue Length", 128, true}}, 0, Qt::AscendingOrder, 120);
        m_chart = m_charts->add("Disk");
    }
    void sample() override
    {
        sampleDisk(m_chart, m_watch);
        for (int i = 0; i < m_watch->drives.size(); ++i) {
            const auto &d = m_watch->drives[i];
            auto *&c = m_queues[d.id];
            if (!c)
                c = m_charts->add(QString("Disk %1 Queue Length").arg(i));
            c->setToolTip(d.id);
            c->add(d.queue);
            const auto s = Scale::number(c->highest());
            c->setTop(s.top, s.text, "0");
        }
    }
    void fill() override
    {
        m_processes->setNumbers(diskNumber(m_watch), activeNumber(m_watch));
        m_files->setNumbers(diskNumber(m_watch), activeNumber(m_watch));
        qint64 free = 0, total = 0;
        QList<Row> rows;
        for (const auto &v : std::as_const(m_watch->volumes)) {
            free += v.free, total += v.total;
            Drive drive;
            int number = -1;
            for (int i = 0; i < m_watch->drives.size(); ++i)
                if (m_watch->drives[i].id == v.drive)
                    drive = m_watch->drives[i], number = i;
            rows << Row{v.name, {{v.name}, {number < 0 ? v.drive : QString("Disk %1 (%2)").arg(number).arg(v.drive)}, ::number(drive.active, 2), {QLocale().toString(v.free / 1048576), v.free}, {QLocale().toString(v.total / 1048576), v.total}, ::number(drive.queue, 2)}};
        }
        m_storage->setNumbers(sizeText(free) + " Free", total ? QString("%1% Used").arg(qRound(100.0 * (total - free) / total)) : QString());
        if (m_processes->isOpen())
            table(m_processes)->sync(activeRows(m_watch, m_watch->io, false));
        if (m_files->isOpen())
            table(m_files)->sync(fileRows(m_watch));
        if (m_storage->isOpen())
            table(m_storage)->sync(rows);
        m_storage->setFilter({}); // the drives are the same for all programs
    }

private:
    Section *m_processes, *m_files, *m_storage;
    Chart *m_chart;
    QMap<QString, Chart *> m_queues;
};

// ---------------------------------------------------------------- Network

class NetworkPage : public Page
{
public:
    explicit NetworkPage(Watch *w) : Page(w, "Network")
    {
        m_processes = list("Processes", "Processes with Network Activity", {{"Image", 240}, {"PID", 60, true}, {"Send (B/sec)", 110, true}, {"Receive (B/sec)", 110, true}, {"Total (B/sec)", 110, true}}, 4, Qt::DescendingOrder, 120, true, Boxes, "No program has used a network in the last minute.");
        m_activity = list("Activity", "Network Activity", addressColumns, 5, Qt::DescendingOrder, 130, true, Plain, "Nothing has been sent or received in the last minute.");
        m_tcp = list("Tcp", "TCP Connections", {{"Image", 118}, {"PID", 52, true}, {"Local Address", 112}, {"Local Port", 76, true}, {"Remote Address", 118}, {"Remote Port", 90, true}, {"Packet Loss (%)", 112, true}, {"Latency (ms)", 94, true}}, 7, Qt::DescendingOrder, 150);
        m_ports = list("Ports", "Listening Ports", {{"Image", 140}, {"PID", 52, true}, {"Address", 140}, {"Port", 60, true}, {"Protocol", 66}, {"Firewall Status", 190}}, 3, Qt::AscendingOrder, 160, false);
        m_total = m_charts->add("Network"), m_count = m_charts->add("TCP Connections");
    }
    void sample() override
    {
        sampleNet(m_total, m_watch);
        int chosen = 0;
        for (const auto &c : std::as_const(m_watch->tcp))
            chosen += m_watch->owner.contains(c.socket) && m_watch->wanted(m_watch->owner[c.socket]);
        m_count->add(qreal(m_watch->tcp.size()), -1, m_watch->chosen.isEmpty() ? -1 : chosen);
        const auto s = Scale::number(qMax(10.0, m_count->highest()));
        m_count->setTop(s.top, s.text, "0");
        for (const auto &a : std::as_const(Sampler::self()->adapters)) {
            auto *&c = m_adapters[a.id];
            if (!c)
                c = m_charts->add(a.name);
            c->setTitle(a.name);
            c->setToolTip(a.id);
            // without a known speed there are no percents
            if (a.speed > 0)
                c->add(100 * qMax(a.inRate, a.outRate) / a.speed);
            else {
                c->add(a.inRate + a.outRate);
                const auto s = Scale::bits(c->highest());
                c->setTop(s.top, s.text, "0");
            }
        }
    }
    void fill() override
    {
        m_processes->setNumbers(netNumber(m_watch), useNumber(m_watch));
        m_activity->setNumbers(netNumber(m_watch), useNumber(m_watch));
        if (m_processes->isOpen())
            table(m_processes)->sync(activeRows(m_watch, m_watch->net, true));
        if (m_activity->isOpen())
            table(m_activity)->sync(addressRows(m_watch));
        if (m_tcp->isOpen()) {
            QList<Row> rows;
            for (const auto &c : std::as_const(m_watch->tcp))
                if (const int pid = m_watch->owner.value(c.socket); m_watch->chosen.isEmpty() || (pid && m_watch->wanted(pid)))
                    rows << Row{QString::number(pid) + '|' + QString::number(c.socket) + '|' + QString::number(c.localPort) + '|' + QString::number(c.remotePort),
                                {{pid ? Watch::name(pid) : "-"}, {pid ? QString::number(pid) : "-", pid}, {c.local}, number(c.localPort), {c.remote}, number(c.remotePort), number(c.loss), number(c.wait)}};
            table(m_tcp)->sync(plainPorts(rows, {3, 5}));
        }
        if (m_ports->isOpen()) {
            QList<Row> rows;
            QStringList seen;
            for (const auto &p : std::as_const(m_watch->listeners)) {
                const int pid = m_watch->owner.value(p.socket);
                const auto key = QString("%1|%2|%3|%4").arg(pid).arg(p.address, p.protocol).arg(p.port);
                if (seen.contains(key) || !(m_watch->chosen.isEmpty() || (pid && m_watch->wanted(pid))))
                    continue;
                seen << key;
                rows << Row{key, {{pid ? Watch::name(pid) : "-"}, {pid ? QString::number(pid) : "-", pid}, {p.address}, number(p.port), {p.protocol}, {p.inside ? "Only this computer" : m_watch->gate.open(p.port, p.protocol) ? "Allowed" : "Not allowed"}}};
            }
            table(m_ports)->sync(plainPorts(rows, {3}));
        }
    }

private:
    /// Port 5353, not 5,353
    static QList<Row> plainPorts(QList<Row> rows, const QList<int> &columns)
    {
        for (auto &r : rows)
            for (const int c : columns)
                r.cells[c].text = QString::number(r.cells[c].sort.toInt());
        return rows;
    }
    Section *m_processes, *m_activity, *m_tcp, *m_ports;
    Chart *m_total, *m_count;
    QMap<QString, Chart *> m_adapters;
};
}

Page *overviewPage(Watch *w) { return new Overview(w); }
Page *cpuPage(Watch *w)
{
    auto *p = new CpuPage(w);
    QObject::connect(p, &Page::goToService, p, [p](const QString &unit) { p->showService(unit); });
    return p;
}
Page *memoryPage(Watch *w) { return new MemoryPage(w); }
Page *diskPage(Watch *w) { return new DiskPage(w); }
Page *networkPage(Watch *w) { return new NetworkPage(w); }
