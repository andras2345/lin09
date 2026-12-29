// SPDX-License-Identifier: GPL-2.0-or-later
// Task Manager: programs, processes, services, load, network and users
#include "dialogs.h"
#include "pages.h"
#include "rundialog.h"
#include "services.h"
#include "widgets.h"
#include "window.h"
#include <KStatusNotifierItem>
#include <QActionGroup>
#include <QMenuBar>
#include <QPainter>
#include <QPointer>
#include <QStatusBar>
#include <QTabWidget>
#include <QVBoxLayout>

using namespace Lin09;

class TaskManagerWindow : public Window
{
public:
    TaskManagerWindow()
    {
        setAttribute(Qt::WA_DeleteOnClose);
        setWindowTitle("Task Manager");
        auto *w = new QWidget;
        setCentralWidget(w);
        auto *v = new QVBoxLayout(w);
        v->setContentsMargins(6, 6, 6, 2);
        m_tabs = new QTabWidget;
        v->addWidget(m_tabs);
        m_apps = new ApplicationsPage, m_processes = new ProcessesPage, m_services = new ServicesPage;
        m_performance = new PerformancePage, m_network = new NetworkPage, m_users = new UsersPage;
        m_tabs->addTab(m_apps, "Applications"), m_tabs->addTab(m_processes, "Processes"), m_tabs->addTab(m_services, "Services");
        m_tabs->addTab(m_performance, "Performance"), m_tabs->addTab(m_network, "Networking"), m_tabs->addTab(m_users, "Users");

        // the three numbers at the bottom
        statusBar()->setSizeGripEnabled(false);
        for (auto *&l : m_state) {
            l = new QLabel;
            l->setMinimumWidth(100);
            l->setContentsMargins(4, 0, 12, 0);
            statusBar()->addWidget(l);
        }
        makeMenus();
        connect(m_apps, &ApplicationsPage::goToProcess, this, [this](int pid) { m_tabs->setCurrentWidget(m_processes), m_processes->choose(pid); });
        connect(m_apps, &ApplicationsPage::switched, this, [this] {
            if (set("MinimizeOnUse"))
                showMinimized();
        });
        connect(m_apps, &ApplicationsPage::ownMinimized, this, [this] {
            if (set("HideWhenMinimized"))
                hide();
        });
        connect(m_processes, &ProcessesPage::goToService, this, [this](const QString &u) { m_tabs->setCurrentWidget(m_services), m_services->choose(u); });
        connect(m_services, &ServicesPage::goToProcess, this, [this](int pid) { m_tabs->setCurrentWidget(m_processes), m_processes->choose(pid); });
        connect(m_services, &ServicesPage::loaded, Sampler::self(), &Sampler::describe);
        connect(Sampler::self(), &Sampler::sampled, this, [this] { sampled(); });
        connect(m_tabs, &QTabWidget::currentChanged, this, [this](int i) {
            App::config().writeEntry("Tab", i);
            menusFor(i);
            refreshPage();
        });
        m_tabs->setCurrentIndex(qBound(0, App::config().readEntry("Tab", 0), 5));
        menusFor(m_tabs->currentIndex());

        m_tray = new KStatusNotifierItem("lin09-taskmanager", this);
        m_tray->setTitle("Task Manager");
        m_tray->setCategory(KStatusNotifierItem::SystemServices);
        m_tray->setStatus(KStatusNotifierItem::Active);
        m_tray->setStandardActionsEnabled(false);
        auto *t = new QMenu(this);
        auto *restore = t->addAction("Restore", this, [this] { bring(); });
        auto f = restore->font();
        f.setBold(true);
        restore->setFont(f);
        t->addSeparator();
        t->addAction("Close", this, [this] { close(); });
        t->addSeparator();
        t->addAction(a_top);
        m_tray->setContextMenu(t);
        connect(m_tray, &KStatusNotifierItem::activateRequested, this, [this] { bring(); });

        setFrame(true, true);
        setStartSize({520, 590});
        Sampler::self()->sample();
        Sampler::self()->setInterval(speed());
        QTimer::singleShot(400, Sampler::self(), &Sampler::sample); // the first numbers need two looks
        m_services->refresh();
        if (set("AlwaysOnTop"))
            m_apps->keepOwnAbove(true);
    }
    void performance() { m_tabs->setCurrentWidget(m_performance); }
    void bring()
    {
        if (windowState() & Qt::WindowMinimized || !isVisible())
            showNormal();
        raise();
        activateWindow();
    }

private:
    static bool set(const char *key) { return App::config().readEntry(key, QByteArray(key) == "MinimizeOnUse"); }
    static int speed() { return App::config().readEntry("Speed", 1000); }

    void makeMenus()
    {
        auto *file = menuBar()->addMenu("&File");
        file->addAction("New Task (Run...)", this, [this] { runDialog(this, "Create New Task"); });
        file->addSeparator();
        file->addAction("E&xit Task Manager", this, [this] { close(); });
        auto *options = menuBar()->addMenu("&Options");
        const auto check = [&](QMenu *m, const QString &text, const char *key, const std::function<void(bool)> &then = {}) {
            auto *a = m->addAction(text);
            a->setCheckable(true);
            a->setChecked(set(key));
            connect(a, &QAction::toggled, this, [key, then](bool on) {
                App::config().writeEntry(key, on);
                if (then)
                    then(on);
            });
            return a;
        };
        a_top = check(options, "&Always On Top", "AlwaysOnTop", [this](bool on) { m_apps->keepOwnAbove(on); });
        check(options, "&Minimize On Use", "MinimizeOnUse");
        check(options, "&Hide When Minimized", "HideWhenMinimized");
        m_view = menuBar()->addMenu("&View");
        m_windows = menuBar()->addMenu("&Windows");
        m_windows->addAction("Tile &Horizontally", this, [] { ApplicationsPage::arrange("stacked"); });
        m_windows->addAction("Tile &Vertically", this, [] { ApplicationsPage::arrange("side"); });
        auto *min = m_windows->addAction("&Minimize", this, [this] { m_apps->minimize(); });
        auto *max = m_windows->addAction("Ma&ximize", this, [this] { m_apps->maximize(); });
        m_windows->addAction("&Cascade", this, [] { ApplicationsPage::arrange("cascade"); });
        auto *front = m_windows->addAction("&Bring To Front", this, [this] { m_apps->switchTo(false); });
        connect(m_windows, &QMenu::aboutToShow, this, [=, this] {
            for (auto *a : {min, max, front})
                a->setEnabled(m_apps->any());
        });
        auto *help = menuBar()->addMenu("&Help");
        auto *topics = help->addAction("Task Manager &Help Topics", this, [] { Lin09::help("taskmanager"); });
        topics->setShortcut(QKeySequence("F1"));
        help->addSeparator();
        help->addAction("&About Task Manager", this, [this] { about(this); });
        a_refresh = new QAction("&Refresh Now", this);
        a_refresh->setShortcut(QKeySequence("F5"));
        connect(a_refresh, &QAction::triggered, this, [this] {
            Sampler::self()->sample();
            m_services->refresh(), m_users->refresh();
        });
        addAction(a_refresh);
        for (int i = 0; i < 6; ++i) { // Ctrl+Tab and Ctrl+1 to Ctrl+6 change the tab
            auto *a = new QAction(this);
            a->setShortcut(QKeySequence(QString("Ctrl+%1").arg(i + 1)));
            connect(a, &QAction::triggered, this, [this, i] { m_tabs->setCurrentIndex(i); });
            addAction(a);
        }
    }

    /// Every tab has its own things in "View"
    void menusFor(int tab)
    {
        m_windows->menuAction()->setVisible(tab == 0);
        m_view->clear();
        m_view->addAction(a_refresh);
        auto *s = m_view->addMenu("&Update Speed");
        auto *g = new QActionGroup(s);
        for (const auto &[text, ms] : {std::pair("&High", 500), {"&Normal", 1000}, {"&Low", 4000}, {"&Paused", 0}}) {
            auto *a = g->addAction(s->addAction(text, this, [ms] {
                App::config().writeEntry("Speed", ms);
                Sampler::self()->setInterval(ms);
            }));
            a->setCheckable(true);
            a->setChecked(speed() == ms);
        }
        m_view->addSeparator();
        const auto choice = [this](QMenu *m, const QStringList &names, int now, const std::function<void(int)> &then) {
            auto *g = new QActionGroup(m);
            for (int i = 0; i < names.size(); ++i) {
                auto *a = g->addAction(m->addAction(names[i], this, [then, i] { then(i); }));
                a->setCheckable(true);
                a->setChecked(i == now);
            }
        };
        const auto check = [this](const QString &text, bool now, const std::function<void(bool)> &then) {
            auto *a = m_view->addAction(text);
            a->setCheckable(true);
            a->setChecked(now);
            connect(a, &QAction::toggled, this, then);
        };
        if (tab == 0)
            choice(m_view, {"Lar&ge Icons", "S&mall Icons", "&Details"}, m_apps->view(), [this](int i) {
                m_apps->setView(i);
                App::config().writeEntry("View", i);
            });
        else if (tab == 1)
            m_view->addAction("&Select Columns...", this, [this] { m_processes->selectColumns(); });
        else if (tab == 3) {
            choice(m_view->addMenu("&CPU History"), {"&One Graph, All CPUs", "One Graph &Per CPU"}, App::config("Performance").readEntry("OneGraph", false) ? 0 : 1, [this](int i) { m_performance->setOneGraph(!i); });
            check("Show &Kernel Times", App::config("Performance").readEntry("KernelTimes", false), [this](bool on) { m_performance->setKernelTimes(on); });
        } else if (tab == 4) {
            const char *names[] = {"Bytes &Total (Green)", "Bytes &Sent (Red)", "Bytes &Received (Yellow)"};
            for (int i = 0; i < 3; ++i)
                check(names[i], App::config("Networking").readEntry(QString("Line%1").arg(i), true), [this, i](bool on) { m_network->show(i, on); });
        } else
            m_view->removeAction(m_view->actions().last());
    }

    void refreshPage()
    {
        if (m_tabs->currentWidget() == m_processes)
            m_processes->refresh();
        else if (m_tabs->currentWidget() == m_services)
            m_services->refresh();
        else if (m_tabs->currentWidget() == m_users)
            m_users->refresh();
    }

    void sampled()
    {
        const auto &l = Sampler::self()->load;
        m_state[0]->setText(QString("Processes: %1").arg(l.processes));
        m_state[1]->setText(QString("CPU Usage: %1%").arg(qRound(l.cpu)));
        m_state[2]->setText(QString("Physical Memory: %1%").arg(qRound(l.memory())));
        m_performance->refresh(), m_network->refresh();
        if (isVisible() && m_tabs->currentWidget() == m_processes)
            m_processes->refresh();
        if (isVisible() && ++m_turn % 5 == 0 && m_tabs->currentIndex() != 1)
            refreshPage();
        // a small meter near the clock
        const int step = qRound(l.cpu / 100 * 12);
        if (step == m_step)
            return m_tray->setToolTip("org.lin09.taskmanager", "Task Manager", QString("CPU Usage: %1%").arg(qRound(l.cpu)));
        m_step = step;
        QPixmap pic(32, 32);
        pic.fill(Qt::transparent);
        QPainter p(&pic);
        p.fillRect(4, 1, 24, 30, QColor(0xc8d2dc)), p.fillRect(6, 3, 20, 26, Qt::black);
        for (int i = 0; i < 12; ++i)
            p.fillRect(8, 26 - i * 2, 16, 1, i < step ? QColor(0, 255, 60) : QColor(0, 80, 24));
        p.end();
        m_tray->setIconByPixmap(QIcon(pic));
        m_tray->setToolTip("org.lin09.taskmanager", "Task Manager", QString("CPU Usage: %1%").arg(qRound(l.cpu)));
    }

    QTabWidget *m_tabs;
    ApplicationsPage *m_apps;
    ProcessesPage *m_processes;
    ServicesPage *m_services;
    PerformancePage *m_performance;
    NetworkPage *m_network;
    UsersPage *m_users;
    QLabel *m_state[3];
    QMenu *m_view, *m_windows;
    QAction *a_top, *a_refresh;
    KStatusNotifierItem *m_tray;
    int m_step = -1, m_turn = 0;
};

int main(int argc, char **argv)
{
    App app(argc, argv, {"taskmanager", "Task Manager", "Shows what runs on your computer, and ends what no longer answers.", true});
    QPointer<TaskManagerWindow> tasks;
    QPointer<ServicesWindow> services;
    const auto open = [&](const QStringList &args) {
        if (args.contains("--services")) {
            if (!services) {
                services = new ServicesWindow;
                services->setAttribute(Qt::WA_DeleteOnClose);
            }
            services->show();
            services->activateWindow();
            return;
        }
        if (!tasks)
            tasks = new TaskManagerWindow;
        if (args.contains("--performance")) // the CPU Meter gadget asks for it
            tasks->performance();
        tasks->show();
        tasks->bring();
    };
    QObject::connect(&app, &App::started, &app, [&](const QStringList &args, const QString &) { open(args); });
    open(app.arguments().mid(1));
    return app.exec();
}
