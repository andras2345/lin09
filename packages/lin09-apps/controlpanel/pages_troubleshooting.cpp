// SPDX-License-Identifier: GPL-2.0-or-later
// Troubleshooting: all troubleshooters, and what they have found before. The work itself is in lin09-troubleshoot.
#include "../troubleshoot/list.h"
#include "dialogs.h"
#include "pages.h"
#include "widgets.h"
#include <QAction>
#include <QFile>
#include <QHeaderView>
#include <QLocale>
#include <QMenu>
#include <QTreeWidget>
#include <QVBoxLayout>

using namespace Lin09;

namespace
{
constexpr char mainPage[] = "troubleshooting", allPage[] = "troubleshooting/1", historyPage[] = "troubleshooting/2";

QList<Task> links()
{
    return {{"View all", allPage}, {"View history", historyPage}, {"Get help from a friend", "remote"}};
}

/// A list with one line for each entry, as wide as the page
class Table : public QTreeWidget
{
public:
    explicit Table(const QStringList &columns)
    {
        setHeaderLabels(columns);
        setRootIsDecorated(false);
        setIndentation(0);
        setUniformRowHeights(true);
        setAllColumnsShowFocus(true);
        setIconSize({16, 16});
        setFrameShape(QFrame::NoFrame);
        setContextMenuPolicy(Qt::CustomContextMenu);
        setSortingEnabled(true);
        header()->setStretchLastSection(true);
    }
};

/// Title, text and then a list that fills the rest of the page
class ListPage : public PageView
{
public:
    ListPage(Panel *panel, const QString &title, const QString &text, Table *table) : PageView(panel), list(table)
    {
        left = links();
        tabs = false;
        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(0);
        auto *top = new QVBoxLayout;
        top->setContentsMargins(22, 14, 22, 12);
        top->setSpacing(6);
        top->addWidget(label(title, 1.32, blue()));
        top->addWidget(label(text));
        v->addLayout(top);
        v->addWidget(bar = new CommandBar);
        v->addWidget(list, 1);
        bar->hide();
    }
    Table *list;
    CommandBar *bar;
};
}

PageView *troubleshootingPage(Panel *panel, const QString &)
{
    auto *s = new Sheet(panel, "Troubleshoot computer problems", "Click on a task to automatically troubleshoot and fix common computer problems. To view more troubleshooters, click on a category or use the Search box.");
    s->left = links();
    s->tabs = false;
    s->gap(6);
    QStringList categories;
    for (const auto &t : troubleshooters())
        if (!categories.contains(t.category))
            categories << t.category;
    static const QHash<QString, QString> pictures{{"Programs", "lin09-cat-programs"}, {"Hardware and Sound", "lin09-cat-hardware"}, {"Network and Internet", "lin09-cat-network"}, {"Appearance and Personalization", "lin09-cat-appearance"}, {"System and Security", "lin09-cat-security"}};
    for (const auto &c : std::as_const(categories)) {
        QList<Task> tasks;
        for (const auto &t : troubleshooters())
            if (t.category == c)
                tasks << Task{t.task, "run:lin09-troubleshoot " + t.id};
        s->add(block(panel, pictures.value(c), 32, c, QString(allPage) + '?' + c, tasks, false));
        s->gap(9);
    }
    s->stretch();
    return s;
}

PageView *troubleshootersPage(Panel *panel, const QString &category)
{
    auto *table = new Table({"Name", "Description", "Category", "Publisher"});
    auto *p = new ListPage(panel, category.isEmpty() ? QStringLiteral("Troubleshoot computer problems") : "Troubleshoot problems - " + category, "Double-click a troubleshooter to start it. It looks for problems and repairs them.", table);
    for (const auto &t : troubleshooters()) {
        if (!category.isEmpty() && t.category != category)
            continue;
        auto *i = new QTreeWidgetItem(table, {t.name, t.text, t.category, "Lin09"});
        i->setIcon(0, icon(t.icon, "lin09-troubleshoot"));
        i->setToolTip(1, t.text);
        i->setData(0, Qt::UserRole, t.id);
    }
    table->sortByColumn(0, Qt::AscendingOrder);
    table->header()->resizeSection(0, 190);
    table->header()->resizeSection(1, 360);
    table->header()->resizeSection(2, 190);
    const auto start = [](QTreeWidgetItem *i) { run("lin09-troubleshoot", {i->data(0, Qt::UserRole).toString()}); };
    QObject::connect(table, &QTreeWidget::itemActivated, p, start);
    QObject::connect(table, &QWidget::customContextMenuRequested, p, [=](const QPoint &at) {
        if (auto *i = table->itemAt(at)) {
            QMenu m;
            auto *open = m.addAction("Open", p, [=] { start(i); });
            m.setDefaultAction(open);
            m.exec(table->viewport()->mapToGlobal(at));
        }
    });
    return p;
}

PageView *troubleshootingHistoryPage(Panel *panel, const QString &)
{
    auto *table = new Table({"Name", "Result", "Date Run"});
    auto *p = new ListPage(panel, "Troubleshooting history", "What the troubleshooters have found on this computer. Double-click an entry to see its report.", table);
    p->bar->show();
    auto *clear = new QAction("Clear History", p), *view = new QAction("View Details", p), *remove = new QAction("Delete", p);
    for (auto *a : {clear, view, remove})
        p->bar->add(a);
    p->bar->addStretch();
    p->bar->addHelp("problems");
    const auto update = [=] {
        view->setVisible(!table->selectedItems().isEmpty());
        remove->setVisible(!table->selectedItems().isEmpty());
        clear->setEnabled(table->topLevelItemCount());
    };
    const auto fill = [=] {
        table->clear();
        for (const auto &f : Report::files()) {
            const auto r = Report::load(f);
            const auto *t = troubleshooter(r.id);
            if (!t)
                continue;
            const int fixed = r.count(Finding::Fixed), open = r.count(Finding::NotFixed) + r.count(Finding::Detected);
            QStringList l;
            if (fixed)
                l << QStringLiteral("%1 fixed").arg(fixed);
            if (open)
                l << QStringLiteral("%1 not fixed").arg(open);
            auto *i = new QTreeWidgetItem(table, {t->name, l.isEmpty() ? QStringLiteral("No problems found") : l.join(", "), QLocale().toString(r.when, QLocale::ShortFormat)});
            i->setIcon(0, icon(t->icon, "lin09-troubleshoot"));
            i->setIcon(1, icon(stateIcon(open ? Finding::Detected : Finding::Fixed)));
            i->setData(0, Qt::UserRole, f);
        }
        update();
    };
    table->setSortingEnabled(false); // the newest first
    table->header()->resizeSection(0, 220);
    table->header()->resizeSection(1, 220);
    const auto show = [=] {
        for (auto *i : table->selectedItems())
            run("lin09-troubleshoot", {"--report", i->data(0, Qt::UserRole).toString()});
    };
    const auto erase = [=] {
        for (auto *i : table->selectedItems())
            QFile::remove(i->data(0, Qt::UserRole).toString());
        fill();
    };
    QObject::connect(clear, &QAction::triggered, p, [=] {
        if (ask(p->window(), "Troubleshooting", "Do you want to clear the troubleshooting history?", "The reports are deleted. What the troubleshooters have repaired stays as it is.", {"Clear", "Cancel"}, 0) == 0) {
            Report::clear();
            fill();
        }
    });
    QObject::connect(view, &QAction::triggered, p, show);
    QObject::connect(remove, &QAction::triggered, p, erase);
    QObject::connect(table, &QTreeWidget::itemActivated, p, show);
    QObject::connect(table, &QTreeWidget::itemSelectionChanged, p, update);
    QObject::connect(table, &QWidget::customContextMenuRequested, p, [=](const QPoint &at) {
        if (!table->itemAt(at))
            return;
        QMenu m;
        m.setDefaultAction(m.addAction("View Details", p, show));
        m.addAction("Delete", p, erase);
        m.exec(table->viewport()->mapToGlobal(at));
    });
    fill();
    return p;
}
