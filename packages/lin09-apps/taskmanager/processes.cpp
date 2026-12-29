// SPDX-License-Identifier: GPL-2.0-or-later
#include "actions.h"
#include "dialogs.h"
#include "pages.h"
#include "system.h"
#include <KIO/OpenFileManagerWindowJob>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QHeaderView>
#include <QMenu>
#include <QScrollArea>
#include <QTimer>
#include <QVBoxLayout>
#include <sched.h>
#include <sys/resource.h>
#include <unistd.h>

using namespace Lin09;

namespace
{
struct Column {
    const char *id;
    QString title, words; ///< in the head of the list, and in "Select Columns"
    int width;
    bool right, shown;
    std::function<Table::Cell(const Process &)> cell;
};
QString kilo(qint64 bytes) { return bytes < 0 ? QString() : QLocale().toString(bytes / 1024) + " K"; }
QString clockText(quint64 ticks)
{
    const quint64 s = quint64(ticks / Sampler::self()->ticksPerSecond);
    return QString("%1:%2:%3").arg(s / 3600, 2, 10, QChar('0')).arg(s / 60 % 60, 2, 10, QChar('0')).arg(s % 60, 2, 10, QChar('0'));
}
QString priority(int nice) { return nice <= -10 ? "High" : nice < 0 ? "Above Normal" : nice == 0 ? "Normal" : nice < 15 ? "Below Normal" : "Low"; }
const QList<Column> &columns()
{
    static const QList<Column> l{
        {"name", "Image Name", "Image Name", 128, false, true, [](const Process &p) { return Table::Cell{p.name, {}}; }},
        {"pid", "PID", "PID (Process Identifier)", 52, true, false, [](const Process &p) { return Table::Cell{QString::number(p.pid), p.pid}; }},
        {"user", "User Name", "User Name", 78, false, true, [](const Process &p) { return Table::Cell{p.user, {}}; }},
        {"cpu", "CPU", "CPU Usage", 38, true, true, [](const Process &p) { return Table::Cell{QString("%1").arg(qRound(p.cpu), 2, 10, QChar('0')), p.cpu}; }},
        {"time", "CPU Time", "CPU Time", 66, true, false, [](const Process &p) { return Table::Cell{clockText(p.ticks), p.ticks}; }},
        {"set", "Working Set", "Memory - Working Set", 84, true, false, [](const Process &p) { return Table::Cell{kilo(p.set), p.set}; }},
        {"peak", "Peak Working Set", "Memory - Peak Working Set", 104, true, false, [](const Process &p) { return Table::Cell{kilo(p.peak), p.peak}; }},
        {"memory", "Memory", "Memory - Private Working Set", 84, true, true, [](const Process &p) { return Table::Cell{kilo(p.memory), p.memory}; }},
        {"swap", "Swapped", "Memory - Swapped Out", 78, true, false, [](const Process &p) { return Table::Cell{kilo(p.swap), p.swap}; }},
        {"read", "I/O Read", "I/O Read Bytes", 84, true, false, [](const Process &p) { return Table::Cell{kilo(p.read), p.read}; }},
        {"written", "I/O Written", "I/O Write Bytes", 84, true, false, [](const Process &p) { return Table::Cell{kilo(p.written), p.written}; }},
        {"priority", "Base Priority", "Base Priority", 88, false, false, [](const Process &p) { return Table::Cell{p.system ? QString() : priority(p.nice), p.nice}; }},
        {"threads", "Threads", "Threads", 54, true, false, [](const Process &p) { return Table::Cell{QString::number(p.threads), p.threads}; }},
        {"start", "Started", "Start Time", 78, false, false, [](const Process &p) {
             const auto t = QDateTime::currentDateTime().addSecs(-(Sampler::self()->load.seconds - qint64(p.start / Sampler::self()->ticksPerSecond)));
             return Table::Cell{p.system ? QString() : QLocale().toString(t.time(), QLocale::ShortFormat), p.start};
         }},
        {"text", "Description", "Description", 118, false, true, [](const Process &p) { return Table::Cell{p.text.isEmpty() ? p.command.left(200) : p.text, {}}; }},
        {"path", "Image Path Name", "Image Path Name", 200, false, false, [](const Process &p) { return Table::Cell{p.exe, {}}; }},
        {"command", "Command Line", "Command Line", 260, false, false, [](const Process &p) { return Table::Cell{p.command.left(400), {}}; }},
    };
    return l;
}
bool shown(const Column &c) { return App::config("Columns").readEntry(c.id, c.shown); }
QStringList threadsOf(int pid) { return QDir(QString("/proc/%1/task").arg(pid)).entryList(QDir::Dirs | QDir::NoDotAndDotDot); }
}

ProcessesPage::ProcessesPage(QWidget *parent) : QWidget(parent)
{
    auto *v = new QVBoxLayout(this);
    QList<Table::Column> heads;
    for (const auto &c : columns())
        heads << Table::Column{c.title, c.width, c.right};
    m_table = new Table(heads, 0, Qt::AscendingOrder);
    showColumns();
    // a click on a column with numbers shows the largest first
    connect(m_table->header(), &QHeaderView::sortIndicatorChanged, this, [this, last = -1](int c, Qt::SortOrder) mutable {
        if (std::exchange(last, c) != c && columns()[c].right)
            m_table->sortByColumn(c, Qt::DescendingOrder);
    });
    v->addWidget(m_table, 1);
    auto *h = new QHBoxLayout;
    m_all = new QCheckBox("&Show processes from all users");
    m_all->setChecked(App::config("Processes").readEntry("All", false));
    connect(m_all, &QCheckBox::toggled, this, [this](bool on) {
        App::config("Processes").writeEntry("All", on);
        refresh();
    });
    h->addWidget(m_all), h->addStretch(1);
    m_end = new QPushButton("&End Process");
    m_end->setMinimumWidth(96);
    connect(m_end, &QPushButton::clicked, this, [this] { end(m_table->current().toInt(), false); });
    h->addWidget(m_end);
    v->addLayout(h);
    connect(m_table, &Table::menuWanted, this, &ProcessesPage::menu);
    const auto check = [this] { m_end->setEnabled(m_table->current().toInt() > 2); };
    connect(m_table, &Table::changed, this, check);
    check();
}

void ProcessesPage::showColumns()
{
    for (int i = 0; i < columns().size(); ++i)
        m_table->setColumnHidden(i, i && !shown(columns()[i]));
}
void ProcessesPage::refresh()
{
    static const int me = int(getuid());
    static const auto pic = icon("lin09-process", "application-x-executable");
    QList<Table::Row> rows;
    for (const auto &p : std::as_const(Sampler::self()->processes)) {
        if (!m_all->isChecked() && p.uid != me)
            continue;
        Table::Row r{QString::number(p.pid), {}, {}};
        for (int i = 0; i < columns().size(); ++i)
            r.cells << (m_table->isColumnHidden(i) ? Table::Cell{} : columns()[i].cell(p));
        rows << r;
    }
    m_table->sync(rows);
}
void ProcessesPage::choose(int pid)
{
    const auto p = Sampler::self()->processes.value(pid);
    if (p.uid != int(getuid()))
        m_all->setChecked(true);
    refresh();
    m_table->choose(QString::number(pid));
    m_table->setFocus();
}

void ProcessesPage::selectColumns()
{
    Dialog d(window(), "Select Process Page Columns");
    d.body()->addWidget(label("Select the columns that will appear on the Processes page of the Task Manager."));
    auto *w = new QWidget;
    auto *g = new QGridLayout(w);
    g->setContentsMargins(2, 6, 2, 2);
    QList<QCheckBox *> boxes;
    const int half = (int(columns().size()) + 1) / 2;
    for (int i = 0; i < columns().size(); ++i) {
        auto *b = new QCheckBox(columns()[i].words);
        b->setChecked(!i || shown(columns()[i]));
        b->setEnabled(i);
        g->addWidget(b, i % half, i / half);
        boxes << b;
    }
    d.body()->addWidget(w);
    d.addButton("OK", true), d.addButton("Cancel");
    if (d.choose() != 0)
        return;
    for (int i = 1; i < columns().size(); ++i)
        App::config("Columns").writeEntry(columns()[i].id, boxes[i]->isChecked());
    showColumns();
    refresh();
}

void ProcessesPage::menu(const QPoint &at)
{
    const auto p = Sampler::self()->processes.value(m_table->current().isEmpty() ? -1 : m_table->current().toInt());
    const bool real = p.pid > 2;
    QMenu m;
    m.addAction("Open File Location", this, [p] { KIO::highlightInFileManager({QUrl::fromLocalFile(p.exe)}); })->setEnabled(!p.exe.isEmpty());
    m.addSeparator();
    m.addAction("End Process", this, [this, p] { end(p.pid, false); })->setEnabled(real);
    m.addAction("End Process Tree", this, [this, p] { end(p.pid, true); })->setEnabled(real);
    m.addSeparator();
    auto *s = m.addMenu("Set Priority");
    s->setEnabled(real);
    for (const auto &[text, nice] : {std::pair("High", -10), {"Above Normal", -5}, {"Normal", 0}, {"Below Normal", 10}, {"Low", 19}}) {
        auto *a = s->addAction(text, this, [this, p, nice] { setPriority(p.pid, nice); });
        a->setCheckable(true);
        a->setChecked(priority(p.nice) == text);
    }
    m.addAction("Set Affinity...", this, [this, p] { setAffinity(p.pid); })->setEnabled(real);
    m.addSeparator();
    m.addAction("Properties", this, [p] { run("lin09-explorer", {"--do", "properties", p.exe}); })->setEnabled(!p.exe.isEmpty());
    m.addAction("Go to Service", this, [this, p] { Q_EMIT goToService(p.unit); })->setEnabled(p.unit.endsWith(".service") && !p.unit.startsWith("user@"));
    m.exec(at);
}

void ProcessesPage::end(int pid, bool tree) { endProcess(this, "Task Manager", pid, tree); }

void ProcessesPage::setPriority(int pid, int nice)
{
    if (nice < Sampler::self()->processes.value(pid).nice || Sampler::self()->processes.value(pid).uid != int(getuid())) {
        runLater(this, "pkexec", QStringList{"renice", "-n", QString::number(nice), "-p"} + threadsOf(pid), [this](int code, const QString &out) {
            if (code && code != 126 && code != 127)
                error(window(), "Task Manager", "The priority could not be changed", out.toHtmlEscaped());
        });
        return;
    }
    for (const auto &t : threadsOf(pid))
        setpriority(PRIO_PROCESS, id_t(t.toInt()), nice);
}

void ProcessesPage::setAffinity(int pid)
{
    const int n = int(Sampler::self()->load.cores.size());
    cpu_set_t set;
    CPU_ZERO(&set);
    if (sched_getaffinity(pid, sizeof set, &set))
        return error(window(), "Task Manager", "This process does not tell which processors it uses", {});
    Dialog d(window(), "Processor Affinity");
    d.body()->addWidget(label("Which processors are allowed to run \"" + Sampler::self()->processes.value(pid).name.toHtmlEscaped() + "\"?"));
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    v->setContentsMargins(6, 4, 6, 4);
    auto *every = new QCheckBox("<All Processors>");
    v->addWidget(every);
    QList<QCheckBox *> boxes;
    for (int i = 0; i < n; ++i) {
        boxes << new QCheckBox(QString("CPU %1").arg(i));
        boxes[i]->setChecked(CPU_ISSET(i, &set));
        v->addWidget(boxes[i]);
    }
    v->addStretch(1);
    auto *area = new QScrollArea;
    area->setWidget(w), area->setWidgetResizable(true);
    area->setMinimumHeight(170);
    d.body()->addWidget(area);
    auto *ok = d.addButton("OK", true);
    d.addButton("Cancel");
    const auto check = [&] {
        const auto on = std::count_if(boxes.cbegin(), boxes.cend(), [](auto *b) { return b->isChecked(); });
        QSignalBlocker b(every);
        every->setChecked(on == n);
        ok->setEnabled(on);
    };
    for (auto *b : boxes)
        QObject::connect(b, &QCheckBox::toggled, &d, check);
    QObject::connect(every, &QCheckBox::toggled, &d, [&](bool on) {
        for (auto *b : boxes)
            b->setChecked(on);
    });
    check();
    if (d.choose() != 0)
        return;
    CPU_ZERO(&set);
    QStringList list;
    for (int i = 0; i < n; ++i)
        if (boxes[i]->isChecked())
            CPU_SET(i, &set), list << QString::number(i);
    bool refused = false;
    for (const auto &t : threadsOf(pid))
        refused = sched_setaffinity(t.toInt(), sizeof set, &set) || refused;
    if (refused)
        runLater(this, "pkexec", {"taskset", "-a", "-c", "-p", list.join(','), QString::number(pid)});
}
