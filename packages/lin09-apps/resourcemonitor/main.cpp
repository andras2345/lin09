// SPDX-License-Identifier: GPL-2.0-or-later
// Resource Monitor: which program uses the processor, the memory, the drives and the network
#include "dialogs.h"
#include "look.h"
#include "pages.h"
#include "window.h"
#include <KConfig>
#include <QFileDialog>
#include <QMenuBar>
#include <QPainter>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>

using namespace Lin09;

namespace
{
/// "You see only your own programs"
class InfoBar : public QWidget
{
public:
    InfoBar(const QString &text, const QString &link, const std::function<void()> &action, const std::function<void()> &closed)
    {
        auto *h = new QHBoxLayout(this);
        h->setContentsMargins(8, 3, 4, 4);
        auto *shield = new QLabel;
        shield->setPixmap(icon("lin09-shield", "security-high").pixmap(QSize(16, 16), devicePixelRatio()));
        h->addWidget(shield);
        auto *l = label(text, 1, {}, false);
        h->addWidget(l, 0, Qt::AlignVCenter);
        auto *go = new Link(link, nullptr, action);
        go->wrap = false;
        h->addWidget(go, 0, Qt::AlignVCenter);
        h->addStretch(1);
        auto *x = new SignButton(Sign::Close, "Close", false, this, 18);
        connect(x, &SignButton::tapped, this, closed);
        h->addWidget(x);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        Look::dark = isDark(this);
        QPainter p(this);
        p.fillRect(rect(), Look::c(0xffffe1));
        p.setPen(Look::c(0xc8c090));
        p.drawLine(0, height() - 1, width(), height() - 1);
    }
};

class MonitorWindow : public Window
{
public:
    MonitorWindow()
    {
        setWindowTitle("Resource Monitor");
        auto *w = new QWidget;
        setCentralWidget(w);
        auto *v = new QVBoxLayout(w);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(0);
        m_info = new InfoBar("You see the files and the network use of your own programs only.", "Show the programs of all users", [this] { m_watch.eyes.openAll(this); }, [this] {
            App::config().writeEntry("Info", false);
            showInfo();
        });
        v->addWidget(m_info);
        m_tabs = new QTabWidget;
        auto *frame = new QVBoxLayout;
        frame->setContentsMargins(5, 5, 5, 5);
        frame->addWidget(m_tabs);
        v->addLayout(frame, 1);
        m_pages = {overviewPage(&m_watch), cpuPage(&m_watch), memoryPage(&m_watch), diskPage(&m_watch), networkPage(&m_watch)};
        const QStringList names{"Overview", "CPU", "Memory", "Disk", "Network"};
        for (int i = 0; i < 5; ++i) {
            m_tabs->addTab(m_pages[i], names[i]);
            connect(m_pages[i], &Page::sizeWanted, this, [this](int size) {
                App::config().writeEntry("Charts", size);
                for (auto *p : m_pages)
                    p->setChartSize(size);
            });
            if (i != 1)
                connect(m_pages[i], &Page::goToService, this, [this](const QString &unit) {
                    m_tabs->setCurrentIndex(1);
                    Q_EMIT m_pages[1]->goToService(unit);
                });
        }
        connect(m_tabs, &QTabWidget::currentChanged, this, [this](int i) { m_pages[i]->fill(); });
        connect(&m_watch, &Watch::ticked, this, [this] {
            for (auto *p : m_pages)
                p->sample();
            if (!isMinimized())
                m_pages[m_tabs->currentIndex()]->fill();
        });
        connect(&m_watch.eyes, &Eyes::changed, this, [this] { showInfo(); });
        makeMenus();
        load(*App::config().config());
        showInfo();
        setFrame(true, true);
        setStartSize({1024, 740});
        m_watch.setRunning(true);
        // the first numbers need two looks
        QTimer::singleShot(0, &m_watch, [this] { m_watch.setRunning(true); });
    }

protected:
    void closeEvent(QCloseEvent *e) override
    {
        save(*App::config().config());
        Window::closeEvent(e);
    }

private:
    void showInfo()
    {
        m_info->setVisible(!m_watch.eyes.all() && App::config().readEntry("Info", true));
        if (a_all) {
            a_all->setChecked(m_watch.eyes.all());
            a_all->setEnabled(!m_watch.eyes.all());
        }
    }
    void save(KConfig &c) const
    {
        KConfigGroup g(&c, "General");
        g.writeEntry("Tab", m_tabs->currentIndex());
        for (int i = 0; i < m_pages.size(); ++i)
            m_pages[i]->save(KConfigGroup(&c, m_tabs->tabText(i)));
    }
    void load(const KConfig &c)
    {
        const KConfigGroup g(&c, "General");
        for (int i = 0; i < m_pages.size(); ++i) {
            m_pages[i]->load(KConfigGroup(&c, m_tabs->tabText(i)));
            m_pages[i]->setChartSize(g.readEntry("Charts", 0));
        }
        m_tabs->setCurrentIndex(qBound(0, g.readEntry("Tab", 0), 4));
    }

    void makeMenus()
    {
        const QString files = "Resource Monitor settings (*.resmoncfg)";
        auto *file = menuBar()->addMenu("&File");
        file->addAction("&Load Settings...", this, [this, files] {
            const auto name = QFileDialog::getOpenFileName(this, "Load Settings", QDir::homePath(), files);
            if (name.isEmpty())
                return;
            const KConfig c(name, KConfig::SimpleConfig);
            if (!c.hasGroup("Overview"))
                return error(this, "Resource Monitor", "These are no settings of the Resource Monitor", name.toHtmlEscaped());
            App::config().writeEntry("Charts", KConfigGroup(&c, "General").readEntry("Charts", 0));
            load(c);
        });
        file->addAction("&Save Settings As...", this, [this, files] {
            auto name = QFileDialog::getSaveFileName(this, "Save Settings As", QDir::homePath() + "/Resource Monitor.resmoncfg", files);
            if (name.isEmpty())
                return;
            KConfig c(name, KConfig::SimpleConfig);
            KConfigGroup(&c, "General").writeEntry("Charts", App::config().readEntry("Charts", 0));
            save(c);
            if (!c.syncNow())
                error(this, "Resource Monitor", "The settings could not be saved", name.toHtmlEscaped());
        });
        file->addAction("&Restore Default Settings", this, [this] {
            App::config().writeEntry("Charts", 0);
            App::config().writeEntry("Info", true);
            load(KConfig(QString(), KConfig::SimpleConfig));
            showInfo();
        });
        file->addSeparator();
        file->addAction("E&xit", this, [this] { close(); });
        auto *monitor = menuBar()->addMenu("&Monitor");
        auto *start = monitor->addAction("&Start Monitoring"), *stop = monitor->addAction("S&top Monitoring");
        const auto run = [this, start, stop](bool on) {
            m_watch.setRunning(on);
            start->setEnabled(!on), stop->setEnabled(on);
        };
        connect(start, &QAction::triggered, this, [run] { run(true); });
        connect(stop, &QAction::triggered, this, [run] { run(false); });
        run(true);
        monitor->addSeparator();
        a_all = monitor->addAction(icon("lin09-shield", "security-high"), "Show the Programs of &All Users", this, [this] {
            a_all->setChecked(false); // until the password was right
            m_watch.eyes.openAll(this);
        });
        a_all->setCheckable(true);
        auto *help = menuBar()->addMenu("&Help");
        auto *topics = help->addAction("Resource Monitor &Help Topics", this, [] { Lin09::help("resourcemonitor"); });
        topics->setShortcut(QKeySequence("F1"));
        help->addSeparator();
        help->addAction("&About Resource Monitor", this, [this] { about(this); });
    }

    Watch m_watch;
    QTabWidget *m_tabs;
    QList<Page *> m_pages;
    InfoBar *m_info;
    QAction *a_all = nullptr;
};
}

int main(int argc, char **argv)
{
    App app(argc, argv, {"resourcemonitor", "Resource Monitor", "Shows which programs use the processor, the memory, the drives and the network.", true});
    auto *w = new MonitorWindow;
    QObject::connect(&app, &App::started, w, [w] {
        w->showNormal();
        w->raise();
        w->activateWindow();
    });
    w->show();
    return app.exec();
}
