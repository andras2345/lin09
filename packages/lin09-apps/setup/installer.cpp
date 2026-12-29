// SPDX-License-Identifier: GPL-2.0-or-later
#include "installer.h"
#include "dialogs.h"
#include "system.h"
#include <QApplication>
#include <QFile>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace Setup
{
// Progress

QStringList ProgressPage::steps()
{
    return {"Preparing the drive", "Expanding Lin09 files", "Installing features", "Installing start files", "Completing installation"};
}

ProgressPage::ProgressPage()
    : Page("Installing Lin09...")
{
    canGoBack = false;
    body()->addWidget(label("That's all the information we need right now. Your computer will restart once when this is finished."));
    body()->addSpacing(14);
    auto *grid = new QGridLayout;
    grid->setHorizontalSpacing(4);
    grid->setVerticalSpacing(5);
    grid->setColumnMinimumWidth(0, 20);
    for (const QString &step : steps()) {
        auto *mark = new QLabel, *text = new QLabel(step);
        mark->setFixedSize(20, 18);
        grid->addWidget(mark, m_marks.size(), 0);
        grid->addWidget(text, m_texts.size(), 1);
        m_marks << mark;
        m_texts << text;
    }
    grid->setColumnStretch(1, 1);
    body()->addLayout(grid);
    body()->addStretch(1);
    auto *dots = new QTimer(this);
    dots->setInterval(500);
    connect(dots, &QTimer::timeout, this, [this] {
        m_dots = (m_dots + 1) % 4;
        update();
    });
    dots->start();
    update();
}

void ProgressPage::setStep(int step, double percent)
{
    if (step > m_step)
        m_percent = -1;
    m_step = qMax(step, m_step);
    m_percent = qMax(percent, m_percent);
    update();
}

void ProgressPage::update()
{
    if (!isVisible())
        return;
    const QPixmap done = icon("lin09-setup-done", "dialog-ok-apply").pixmap(QSize(16, 16), devicePixelRatio());
    for (int i = 0; i < m_texts.size(); i++) {
        const bool now = i == m_step;
        QString text = steps()[i];
        if (now)
            text += (m_percent >= 0 && m_percent < 100 ? QString(" (%1%)").arg(int(m_percent)) : QString()) + ' ' + QString(m_dots, '.');
        m_texts[i]->setText(text);
        QFont f = font();
        f.setBold(now);
        m_texts[i]->setFont(f);
        m_texts[i]->setForegroundRole(QPalette::Text);
        QPalette p = palette();
        p.setColor(QPalette::Text, palette().color(now ? QPalette::Active : QPalette::Disabled, QPalette::Text));
        m_texts[i]->setPalette(p);
        m_marks[i]->setPixmap(i < m_step ? done : QPixmap());
    }
}

// Restart

RestartPage::RestartPage()
    : Page("Lin09 needs to restart to continue")
    , m_text(label({}))
    , m_bar(new QProgressBar)
    , m_timer(new QTimer(this))
{
    canGoBack = false;
    body()->addWidget(label("Lin09 is installed. Take out the stick when the screen turns dark."));
    body()->addSpacing(20);
    body()->addWidget(m_text);
    m_bar->setRange(0, m_left);
    m_bar->setTextVisible(false);
    body()->addWidget(m_bar);
    body()->addStretch(1);
    QPushButton *now = addButton("&Restart now", true);
    now->setMinimumWidth(110);
    connect(this, &Page::next, this, &RestartPage::restart);
    m_timer->setInterval(100);
    connect(m_timer, &QTimer::timeout, this, [this] {
        m_left--;
        m_text->setText(QString("Restarting in %1 seconds").arg((m_left + 9) / 10));
        m_bar->setValue(m_bar->maximum() - m_left);
        if (m_left <= 0) {
            m_timer->stop();
            Q_EMIT restart();
        }
    });
}

void RestartPage::shown()
{
    m_timer->start();
    playSound("complete-download");
}

// Problem

static void showLog(QWidget *parent)
{
    Dialog d(parent, "Install Lin09");
    d.setInstruction("What the setup did");
    auto *text = new QPlainTextEdit;
    text->setReadOnly(true);
    text->setMinimumSize(620, 360);
    text->setLineWrapMode(QPlainTextEdit::NoWrap);
    for (const char *name : {"installer.log", "setup.log"}) {
        QFile file(QString("/run/lin09-setup/") + name);
        if (file.open(QFile::ReadOnly))
            text->appendPlainText(QString("--- %1 ---\n%2").arg(name, QString::fromUtf8(file.readAll().right(200000))));
    }
    d.body()->addWidget(text);
    d.addButton("Close", true);
    d.choose();
}

ProblemPage::ProblemPage()
    : Page("Lin09 could not be installed")
    , m_text(label({}))
{
    canGoBack = false;
    m_text->setTextFormat(Qt::PlainText);
    body()->addWidget(m_text);
    body()->addSpacing(16);
    auto *details = new Link("Show the &details", nullptr, [this] { showLog(this); });
    details->mnemonic = true;
    body()->addWidget(details, 0, Qt::AlignLeft);
    body()->addStretch(1);
    addButton("&Start again", true);
}

// Repair

RepairPage::RepairPage(Engine *engine)
    : Page("System Recovery Options")
    , m_engine(engine)
    , m_list(new QTreeWidget)
    , m_note(label({}))
    , m_startup(new Choice(icon("lin09-setup-repair", "configure"), "&Startup Repair", "Choose this if Lin09 does not start any more, or if the list of systems is missing at the start.", nullptr, 32))
{
    m_list->setHeaderLabels({"Operating System", "Partition Size", "Location"});
    m_list->setRootIsDecorated(false);
    m_list->setAllColumnsShowFocus(true);
    m_list->setFixedHeight(110);
    m_list->setColumnWidth(0, 260);
    m_list->setColumnWidth(1, 120);
    m_note->setTextFormat(Qt::PlainText);
    body()->addWidget(label("These systems are on the drives of this computer. Select the one that you want to repair."));
    body()->addWidget(m_list);
    body()->addWidget(m_startup);
    auto *desktop = new Choice(icon("user-desktop"), "&Open the desktop", "Starts Lin09 from the stick, so that you can copy your files to another drive.", nullptr, 32);
    body()->addWidget(desktop);
    auto *console = new Choice(icon("org.lin09.commandprompt", "utilities-terminal"), "&Command Prompt", "For people who know the commands.", nullptr, 32);
    body()->addWidget(console);
    body()->addWidget(m_note);
    body()->addStretch(1);
    hasFooter = false;
    connect(m_startup, &QAbstractButton::clicked, this, &RepairPage::repair);
    connect(desktop, &QAbstractButton::clicked, this, &RepairPage::tryOut);
    connect(console, &QAbstractButton::clicked, this, [] { run("lin09-commandprompt"); });
    connect(m_list, &QTreeWidget::itemSelectionChanged, this, [this] { m_startup->setEnabled(m_list->currentItem()); });
}

void RepairPage::setSystems(const QJsonArray &systems)
{
    m_systems = systems;
    m_list->clear();
    for (const QJsonValue &v : systems) {
        const QJsonObject o = v.toObject();
        const QString place = o["number"].isDouble() ? QString("Disk %1 Partition %2").arg(o["disk"].toInt()).arg(o["number"].toInt()) : QString("Disk %1").arg(o["disk"].toInt());
        auto *item = new QTreeWidgetItem(m_list, {o["name"].toString(), gigabytes(o["size"].toDouble()), place});
        if (o["id"].toString() == "lin09" && !m_list->currentItem())
            m_list->setCurrentItem(item);
    }
    m_startup->setEnabled(m_list->currentItem());
    m_note->setText(systems.isEmpty() ? QString("Setup found no system on the drives of this computer.") : QString());
}

void RepairPage::repair()
{
    const int i = m_list->indexOfTopLevelItem(m_list->currentItem());
    if (i < 0)
        return;
    setEnabled(false);
    m_engine->ask("repair", {{"system", m_systems[i]}}, [this](const QJsonObject &o) {
        setEnabled(true);
        m_note->clear();
        if (o["event"].toString() == "done")
            message(this, "Repair your computer", "Startup Repair is finished", "The start files and the list of systems are in place again. Restart the computer and take out the stick.");
        else
            error(this, "Repair your computer", "Startup Repair could not help", o["text"].toString());
    }, [this](const QJsonObject &o) { m_note->setText(o["text"].toString()); });
}

// The way through the pages

Installer::Installer(const QStringList &engine, bool atStart)
    : m_atStart(atStart)
    , m_engine(new Engine(engine, this))
    , m_stage(new Stage("Install Lin09"))
{
    m_stage->showFullScreen();
    m_blue = new Pane(Pane::Picture, "Install Lin09", {786, 582}, m_stage);
    m_white = new Pane(Pane::Pages, "Install Lin09", {816, 616}, m_stage);
    m_white->hide();
    m_blue->add(m_language = new LanguagePage(&m_plan));
    m_blue->add(m_start = new StartPage(!atStart));
    m_white->add(m_license = new LicensePage);
    m_white->add(m_type = new TypePage);
    m_white->add(m_size = new SizePage(&m_plan, m_engine));
    m_white->add(m_drives = new DrivesPage(&m_plan, m_engine));
    m_white->add(m_progress = new ProgressPage);
    m_white->add(m_restart = new RestartPage);
    m_white->add(m_problem = new ProblemPage);
    m_white->add(m_repair = new RepairPage(m_engine));

    connect(m_blue, &Pane::closed, this, &Installer::leave);
    connect(m_white, &Pane::closed, this, &Installer::leave);
    connect(m_stage, &Stage::consoleRequested, this, [] { run("lin09-commandprompt"); });

    connect(m_language, &LanguagePage::next, this, [this] {
        const auto [layout, variant] = splitKeyboard(m_plan.keyboard);
        m_engine->ask("keyboard", {{"layout", layout}, {"variant", variant}}, {});
        show(m_start);
    });
    connect(m_start, &StartPage::install, this, [this] {
        m_start->setBusy("Setup is starting...");
        scan([this](const QJsonObject &) {
            m_start->setBusy({});
            show(m_license, .29);
        });
    });
    connect(m_start, &StartPage::tryOut, this, &Installer::openDesktop);
    connect(m_start, &StartPage::repair, this, [this] {
        m_start->setBusy("Setup is looking for installed systems...");
        scan([this](const QJsonObject &) {
            m_start->setBusy({});
            show(m_repair);
        });
    });
    connect(m_repair, &RepairPage::tryOut, this, &Installer::openDesktop);
    for (Page *first : {static_cast<Page *>(m_license), static_cast<Page *>(m_repair)})
        connect(first, &Page::back, this, [this] { show(m_start); });

    connect(m_license, &Page::next, this, [this] { show(m_type, .33); });
    connect(m_type, &Page::back, this, [this] { show(m_license, .29); });
    connect(m_type, &TypePage::nextTo, this, [this] { show(m_size, .7); });
    connect(m_type, &TypePage::custom, this, [this] { show(m_drives, .7); });
    for (Page *place : {static_cast<Page *>(m_size), static_cast<Page *>(m_drives)})
        connect(place, &Page::back, this, [this] {
            // deleting a partition can have changed what is possible
            if (std::exchange(m_changed, false))
                scan([this](const QJsonObject &) { show(m_type, .33); });
            else
                show(m_type, .33);
        });
    connect(m_size, &Page::next, this, [this] {
        if (m_size->confirm())
            install();
    });
    connect(m_drives, &Page::next, this, [this] {
        if (m_drives->confirm())
            install();
    });
    connect(m_drives, &DrivesPage::refresh, this, [this] {
        m_changed = true;
        m_drives->setEnabled(false);
        scan([this](const QJsonObject &) { m_drives->setEnabled(true); });
    });
    connect(m_drives, &DrivesPage::special, this, &Installer::special);
    connect(m_problem, &Page::next, this, [this] { show(m_start); });
    connect(m_restart, &RestartPage::restart, this, [] { run("systemctl", {"reboot"}); });
}

void Installer::show()
{
    show(m_language);
}

void Installer::show(QWidget *page, qreal part)
{
    const bool blue = page == m_language || page == m_start;
    Pane *pane = blue ? m_blue : m_white;
    if (blue || page == m_repair)
        m_stage->setSteps({});
    else if (part > 0)
        m_stage->setSteps({"Collecting information", "Installing Lin09"});
    m_stage->setPane(pane);
    if (part > 0)
        m_stage->setProgress(0, part);
    pane->show(page);
}

void Installer::scan(const std::function<void(const QJsonObject &)> &then)
{
    m_engine->ask("scan", {}, [this, then](const QJsonObject &o) {
        if (o["event"].toString() != "done")
            error(m_stage, "Install Lin09", "Setup can't look at the drives", o["text"].toString());
        useScan(o);
        then(o);
    });
}

void Installer::useScan(const QJsonObject &scan)
{
    const QJsonObject nextTo = scan["next_to"].toObject();
    const QJsonArray drives = scan["drives"].toArray();
    m_type->setSystems(nextTo);
    m_size->setPlaces(nextTo, drives);
    m_drives->setDrives(drives);
    m_repair->setSystems(scan["systems"].toArray());
    m_plan.windows = false;
    for (const QJsonValue &v : scan["systems"].toArray())
        m_plan.windows |= v.toObject()["kind"].toString() == "windows";
}

void Installer::install()
{
    m_installing = true;
    m_white->closable = true;
    show(m_progress);
    m_stage->setProgress(1, 0);
    const QJsonObject plan{{"language", m_plan.language}, {"formats", m_plan.formats}, {"keyboard", m_plan.keyboard}, {"windows", m_plan.windows}, {"target", m_plan.target}};
    m_engine->ask("install", {{"plan", plan}}, [this](const QJsonObject &o) {
        m_installing = false;
        const QString event = o["event"].toString();
        if (event == "done") {
            m_stage->setProgress(1, 1);
            m_white->closable = false;
            show(m_restart);
            return;
        }
        m_problem->setText(event == "canceled" ? QString("The installation was stopped. The place that you chose for Lin09 can't be used yet: install Lin09 again, or delete the partitions on the page with the drives.")
                                               : o["text"].toString());
        show(m_problem);
    }, [this](const QJsonObject &o) {
        m_progress->setStep(o["step"].toInt(), o["percent"].toDouble(-1));
        m_stage->setProgress(1, o["whole"].toDouble() / 100);
    });
}

void Installer::special()
{
    m_stage->setPane(nullptr);
    auto *p = Lin09::processOf(this);
    const auto back = [this, p] {
        p->deleteLater();
        show(m_drives, .7);
        Q_EMIT m_drives->refresh();
    };
    connect(p, &QProcess::finished, this, back);
    connect(p, &QProcess::errorOccurred, this, [this, back](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            back();
            error(m_stage, "Install Lin09", "Fedora's installer can't be started");
        }
    });
    p->start("liveinst", QStringList());
}

void Installer::openDesktop()
{
    if (m_atStart && !m_plan.language.isEmpty())
        useLanguage(m_plan.language, m_plan.formats);
    Q_EMIT finished(0);
}

void Installer::leave()
{
    if (m_installing) {
        if (ask(m_white, "Install Lin09", "Are you sure you want to stop the installation?", "Lin09 is not complete yet. If you stop now, it can't start from the drive.", {"Stop the installation", "Continue installing"}, 1, icon("dialog-warning")) == 0
            && m_installing)
            m_engine->cancel();
        return;
    }
    const bool blue = m_blue->isVisible(), repairing = !blue && m_white->page() == m_repair;
    if (!blue && !repairing) {
        if (ask(m_white, "Install Lin09", "Are you sure you want to cancel the installation?", {}, {"Yes", "No"}, 1) == 0)
            show(m_start);
        return;
    }
    if (!m_atStart) {
        Q_EMIT finished(0);
        return;
    }
    Dialog d(blue ? m_blue : m_white, "Install Lin09");
    d.setInstruction("What do you want to do?");
    const QList<QPair<QString, QString>> ways{{"Try Lin09 without installing", "Opens the desktop from the stick. Nothing on your drives is changed."},
                                              {"Restart the computer", "Take out the stick when the screen turns dark."},
                                              {"Shut down the computer", {}}};
    for (int i = 0; i < ways.size(); i++) {
        auto *link = new CommandLink(ways[i].first, ways[i].second);
        QObject::connect(link, &QAbstractButton::clicked, &d, [&d, i] { d.done(100 + i); });
        d.body()->addWidget(link);
    }
    d.addButton("Cancel", true);
    d.choose();
    switch (d.result()) {
    case 100: openDesktop(); break;
    case 101: run("systemctl", {"reboot"}); break;
    case 102: run("systemctl", {"poweroff"}); break;
    }
}
}
