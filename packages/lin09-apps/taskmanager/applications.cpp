// SPDX-License-Identifier: GPL-2.0-or-later
#include "dialogs.h"
#include "pages.h"
#include "rundialog.h"
#include "system.h"
#include <QListView>
#include <QMenu>
#include <QStackedLayout>
#include <QTimer>
#include <QVBoxLayout>
#include <signal.h>
#include <taskmanager/abstracttasksmodel.h>
#include <taskmanager/tasksmodel.h>
#include <unistd.h>

using namespace Lin09;
using TM = TaskManager::AbstractTasksModel;

static QString keyOf(const QModelIndex &i) { return i.data(TM::WinIdList).toList().value(0).toString(); }

ApplicationsPage::ApplicationsPage(QWidget *parent) : QWidget(parent), m_tasks(new TaskManager::TasksModel(this)), m_later(new QTimer(this))
{
    m_tasks->setGroupMode(TaskManager::TasksModel::GroupDisabled);
    m_tasks->setSortMode(TaskManager::TasksModel::SortDisabled);
    auto *v = new QVBoxLayout(this);
    m_table = new Table({{"Task", 300}, {"Status", 80}}, 0, Qt::AscendingOrder);
    m_table->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_icons = new QListView;
    m_icons->setModel(m_table->model());
    m_icons->setSelectionModel(m_table->selectionModel());
    m_icons->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_icons->setMovement(QListView::Static);
    m_icons->setResizeMode(QListView::Adjust);
    m_icons->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_icons, &QListView::doubleClicked, this, [this] { switchTo(); });
    m_stack = new QStackedLayout;
    m_stack->addWidget(m_table), m_stack->addWidget(m_icons);
    v->addLayout(m_stack, 1);
    auto *h = new QHBoxLayout;
    h->addStretch(1);
    const auto button = [&](const QString &text, const std::function<void()> &f) {
        auto *b = new QPushButton(text);
        b->setMinimumWidth(88);
        connect(b, &QPushButton::clicked, this, f);
        h->addWidget(b);
        return b;
    };
    m_end = button("&End Task", [this] { endTask(); });
    m_switch = button("&Switch To", [this] { switchTo(); });
    button("&New Task...", [this] { runDialog(window(), "Create New Task"); });
    v->addLayout(h);
    const auto menu = [this](const QPoint &at) {
        QMenu m;
        const auto l = chosen();
        m.addAction("Switch To", this, [this] { switchTo(); });
        m.addAction("Bring To Front", this, [this] { switchTo(false); });
        m.addSeparator();
        m.addAction("Tile Horizontally", this, [] { arrange("stacked"); });
        m.addAction("Tile Vertically", this, [] { arrange("side"); });
        m.addAction("Minimize", this, [this] { minimize(); });
        m.addAction("Maximize", this, [this] { maximize(); });
        m.addAction("Cascade", this, [] { arrange("cascade"); });
        m.addSeparator();
        m.addAction("End Task", this, [this] { endTask(); });
        const int pid = l.isEmpty() ? 0 : l[0].data(TM::AppPid).toInt();
        m.addAction("Go To Process", this, [this, pid] { Q_EMIT goToProcess(pid); })->setEnabled(pid > 0);
        m.exec(at);
    };
    connect(m_table, &Table::menuWanted, this, menu);
    connect(m_icons, &QWidget::customContextMenuRequested, this, [this, menu](const QPoint &p) {
        if (m_icons->indexAt(p).isValid())
            menu(m_icons->viewport()->mapToGlobal(p));
    });
    connect(m_table, &Table::opened, this, [this] { switchTo(); });
    const auto check = [this] { m_end->setEnabled(any()), m_switch->setEnabled(any()); };
    connect(m_table, &Table::changed, this, check);
    check();
    m_later->setSingleShot(true), m_later->setInterval(40);
    connect(m_later, &QTimer::timeout, this, &ApplicationsPage::refresh);
    const auto later = [this] { m_later->start(); };
    connect(m_tasks, &QAbstractItemModel::rowsInserted, this, later);
    connect(m_tasks, &QAbstractItemModel::rowsRemoved, this, later);
    connect(m_tasks, &QAbstractItemModel::modelReset, this, later);
    connect(m_tasks, &QAbstractItemModel::dataChanged, this, later);
    refresh();
}

void ApplicationsPage::setView(int view)
{
    m_view = view;
    m_stack->setCurrentIndex(view == 2 ? 0 : 1);
    m_icons->setViewMode(view ? QListView::ListMode : QListView::IconMode);
    m_icons->setMovement(QListView::Static);
    m_icons->setFlow(QListView::LeftToRight);
    m_icons->setWrapping(true);
    m_icons->setIconSize(view ? QSize(16, 16) : QSize(32, 32));
    m_icons->setGridSize(view ? QSize(180, 22) : QSize(90, 74));
    m_icons->setWordWrap(!view);
}

void ApplicationsPage::refresh()
{
    QList<Table::Row> rows;
    bool own = false;
    for (int i = 0; i < m_tasks->rowCount(); ++i) {
        const auto x = m_tasks->index(i, 0);
        if (!x.data(TM::IsWindow).toBool())
            continue;
        if (x.data(TM::AppPid).toInt() == getpid()) { // this program itself is not in the list
            own = own || x.data(TM::IsMinimized).toBool();
            continue;
        }
        auto title = x.data(Qt::DisplayRole).toString();
        const bool stuck = title.endsWith("(Not Responding)"); // the window manager writes it there
        if (stuck)
            title.chop(17);
        rows << Table::Row{keyOf(x), {{title.isEmpty() ? x.data(TM::AppName).toString() : title}, {stuck ? "Not Responding" : "Running"}}, x.data(Qt::DecorationRole).value<QIcon>()};
    }
    m_table->sync(rows);
    if (own && !m_ownMinimized)
        Q_EMIT ownMinimized();
    m_ownMinimized = own;
    m_end->setEnabled(any()), m_switch->setEnabled(any());
}

bool ApplicationsPage::any() const { return !m_table->selected().isEmpty(); }
QModelIndex ApplicationsPage::source(const QString &key) const
{
    for (int i = 0; i < m_tasks->rowCount(); ++i)
        if (const auto x = m_tasks->index(i, 0); keyOf(x) == key)
            return x;
    return {};
}
QList<QModelIndex> ApplicationsPage::chosen() const
{
    QList<QModelIndex> l;
    for (const auto &k : m_table->selected())
        if (const auto x = source(k); x.isValid())
            l << x;
    return l;
}
void ApplicationsPage::switchTo(bool leave)
{
    for (const auto &x : chosen()) {
        if (x.data(TM::IsMinimized).toBool())
            m_tasks->requestToggleMinimized(x);
        m_tasks->requestActivate(x);
    }
    if (leave)
        Q_EMIT switched();
}
void ApplicationsPage::minimize()
{
    for (const auto &x : chosen())
        if (!x.data(TM::IsMinimized).toBool())
            m_tasks->requestToggleMinimized(x);
}
void ApplicationsPage::maximize()
{
    for (const auto &x : chosen())
        if (!x.data(TM::IsMaximized).toBool())
            m_tasks->requestToggleMaximized(x);
}
void ApplicationsPage::arrange(const QString &how)
{
    Bus{"org.kde.kglobalaccel", "/component/kwin", true}.call("org.kde.kglobalaccel.Component", "invokeShortcut", {"lin09-" + how}, 1000);
}
void ApplicationsPage::keepOwnAbove(bool on)
{
    // the window appears in the list a moment after it was shown
    QTimer::singleShot(400, this, [this, on] {
        for (int i = 0; i < m_tasks->rowCount(); ++i)
            if (const auto x = m_tasks->index(i, 0); x.data(TM::AppPid).toInt() == getpid() && x.data(TM::IsKeepAbove).toBool() != on)
                m_tasks->requestToggleKeepAbove(x);
    });
}

void ApplicationsPage::endTask()
{
    for (const auto &x : chosen()) {
        const auto key = keyOf(x), name = m_table->model()->index(m_table->currentIndex().row(), 0).data().toString();
        const int pid = x.data(TM::AppPid).toInt();
        const bool stuck = x.data(Qt::DisplayRole).toString().endsWith("(Not Responding)");
        if (!stuck)
            m_tasks->requestClose(x);
        // a program that asks something, or hangs, can be ended the hard way
        QTimer::singleShot(stuck ? 0 : 5000, this, [this, key, name, pid] {
            if (!source(key).isValid() || pid <= 0)
                return;
            if (ask(window(), "End Program - " + name, "This program can't be ended right now, because it waits for a response from you", "To return to the program and look at it, click Cancel.<br><br>If you end the program now, you lose any unsaved data.", {"End Now", "Cancel"}, 1, icon("dialog-warning")) != 0)
                return;
            ::kill(pid, SIGTERM);
            QTimer::singleShot(1500, this, [this, key, pid] {
                if (source(key).isValid())
                    ::kill(pid, SIGKILL);
            });
        });
    }
}
