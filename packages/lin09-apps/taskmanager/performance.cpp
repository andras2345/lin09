// SPDX-License-Identifier: GPL-2.0-or-later
#include "app.h"
#include "pages.h"
#include <QGridLayout>
#include <QGroupBox>

using namespace Lin09;

static const QColor green(0, 255, 60), red(255, 40, 30);

static QGroupBox *box(const QString &title, QWidget *in = nullptr)
{
    auto *b = new QGroupBox(title);
    if (in) {
        auto *l = new QVBoxLayout(b);
        l->setContentsMargins(6, 4, 6, 6);
        l->addWidget(in);
    }
    return b;
}

PerformancePage::PerformancePage(QWidget *parent) : QWidget(parent), m_one(App::config("Performance").readEntry("OneGraph", false)), m_kernel(App::config("Performance").readEntry("KernelTimes", false))
{
    auto *g = new QGridLayout(this);
    g->setHorizontalSpacing(8), g->setVerticalSpacing(6);
    m_cpu = new Meter, m_memory = new Meter;
    m_history = new Graph({green});
    auto *many = new QWidget;
    m_graphs = new QGridLayout(many);
    m_graphs->setContentsMargins(0, 0, 0, 0);
    m_graphs->setSpacing(3);
    auto *c = box("CPU Usage", m_cpu), *m = box("Memory", m_memory);
    for (auto *b : {c, m})
        b->setFixedWidth(92);
    g->addWidget(c, 0, 0), g->addWidget(box("CPU Usage History", many), 0, 1);
    g->addWidget(m, 1, 0), g->addWidget(box("Physical Memory Usage History", m_history), 1, 1);
    g->setRowStretch(0, 3), g->setRowStretch(1, 3);
    g->setColumnStretch(1, 1);

    // the numbers below, in two columns
    auto *below = new QHBoxLayout;
    below->setSpacing(8);
    const auto numbers = [this](const QString &title, const QStringList &names) {
        auto *b = box(title);
        auto *f = new QGridLayout(b);
        f->setContentsMargins(8, 2, 8, 6);
        f->setVerticalSpacing(1);
        for (int i = 0; i < names.size(); ++i) {
            f->addWidget(new QLabel(names[i]), i, 0);
            auto *v = m_numbers[names[i]] = new QLabel;
            v->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
            f->addWidget(v, i, 1);
        }
        f->setRowStretch(int(names.size()), 1);
        return b;
    };
    auto *leftSide = new QVBoxLayout, *rightSide = new QVBoxLayout;
    leftSide->addWidget(numbers("Physical Memory (MB)", {"Total", "Cached", "Available", "Free"}));
    leftSide->addWidget(numbers("Kernel Memory (MB)", {"Can be freed", "Fixed"}));
    rightSide->addWidget(numbers("System", {"Handles", "Threads", "Processes", "Up Time", "Commit (GB)"}));
    rightSide->addStretch(1);
    auto *monitor = new QPushButton(icon("org.lin09.resourcemonitor", "utilities-system-monitor"), "Resource Monitor...");
    connect(monitor, &QPushButton::clicked, this, [] { run("lin09-resourcemonitor"); });
    rightSide->addWidget(monitor, 0, Qt::AlignRight);
    below->addLayout(leftSide, 1), below->addLayout(rightSide, 1);
    g->addLayout(below, 2, 0, 1, 2);
}

void PerformancePage::makeGraphs()
{
    qDeleteAll(m_cores);
    m_cores.clear();
    const int n = m_one ? 1 : qMax(1, int(Sampler::self()->load.cores.size()));
    const int rows = n > 32 ? 4 : n > 16 ? 3 : n > 8 ? 2 : 1, columns = (n + rows - 1) / rows;
    for (int i = 0; i < n; ++i) {
        auto *g = new Graph({green, red});
        g->show(1, m_kernel);
        g->setToolTip(m_one ? QString("All processors") : QString("CPU %1").arg(i));
        m_graphs->addWidget(g, i / columns, i % columns);
        m_cores << g;
    }
}
void PerformancePage::setOneGraph(bool one)
{
    m_one = one;
    App::config("Performance").writeEntry("OneGraph", one);
    makeGraphs();
}
void PerformancePage::setKernelTimes(bool on)
{
    m_kernel = on;
    App::config("Performance").writeEntry("KernelTimes", on);
    for (auto *g : m_cores)
        g->show(1, on);
}

void PerformancePage::refresh()
{
    const auto &l = Sampler::self()->load;
    if (m_cores.isEmpty() || (!m_one && m_cores.size() != qMax<qsizetype>(1, l.cores.size())))
        makeGraphs();
    if (m_one)
        m_cores[0]->add({l.cpu, l.kernel});
    else
        for (int i = 0; i < m_cores.size(); ++i)
            m_cores[i]->add({l.cores.value(i, l.cpu), l.coreKernel.value(i, l.kernel)});
    m_history->add({l.memory()});
    m_cpu->set(l.cpu, QString::number(qRound(l.cpu)) + " %", m_kernel ? l.kernel : 0);
    m_memory->set(l.memory(), sizeText(l.total - l.available));
    const auto mb = [](qint64 b) { return QString::number(b >> 20); };
    const auto put = [this](const QString &name, const QString &v) { m_numbers[name]->setText(v); };
    put("Total", mb(l.total)), put("Cached", mb(l.cached)), put("Available", mb(l.available)), put("Free", mb(l.free));
    put("Can be freed", mb(l.reclaimable)), put("Fixed", mb(l.fixed));
    put("Handles", QString::number(l.handles)), put("Threads", QString::number(l.threads)), put("Processes", QString::number(l.processes));
    put("Up Time", QString("%1:%2:%3:%4").arg(l.seconds / 86400).arg(l.seconds / 3600 % 24, 2, 10, QChar('0')).arg(l.seconds / 60 % 60, 2, 10, QChar('0')).arg(l.seconds % 60, 2, 10, QChar('0')));
    put("Commit (GB)", QString("%1 / %2").arg(l.committed / double(1 << 30), 0, 'f', 0).arg(l.limit / double(1 << 30), 0, 'f', 0));
}
