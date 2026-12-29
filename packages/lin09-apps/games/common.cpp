// SPDX-License-Identifier: GPL-2.0-or-later
#include "common.h"
#include <QButtonGroup>
#include <QCloseEvent>
#include <QDir>
#include <QFile>
#include <QGridLayout>
#include <QGroupBox>
#include <QJsonDocument>
#include <QListWidget>
#include <QMenuBar>
#include <QPushButton>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTimer>
#include <QVBoxLayout>

using namespace Lin09;

namespace Games
{
Options &Options::now()
{
    static Options o = [] {
        Options x;
        const auto c = App::config("Options");
        x.animations = c.readEntry("Animations", x.animations), x.sounds = c.readEntry("Sounds", x.sounds), x.tips = c.readEntry("Tips", x.tips);
        x.resume = c.readEntry("ContinueSaved", x.resume), x.keep = c.readEntry("SaveOnExit", x.keep);
        return x;
    }();
    return o;
}
void Options::save() const
{
    auto c = App::config("Options");
    c.writeEntry("Animations", animations), c.writeEntry("Sounds", sounds), c.writeEntry("Tips", tips);
    c.writeEntry("ContinueSaved", resume), c.writeEntry("SaveOnExit", keep);
    c.syncNow();
}
void sound(const QString &event)
{
    if (Options::now().sounds)
        playSound(event);
}

Scores::Scores(const QString &group, bool lessIsBetter) : m_group("Statistics " + group), m_less(lessIsBetter)
{
    const auto c = App::config(m_group);
    played = c.readEntry("Played", 0), won = c.readEntry("Won", 0), streak = c.readEntry("Streak", 0);
    longestWins = c.readEntry("LongestWins", 0), longestLosses = c.readEntry("LongestLosses", 0);
    for (const auto &s : c.readEntry("Best", QStringList()))
        best << Best{s.section(' ', 0, 0).toInt(), QDate::fromString(s.section(' ', 1), Qt::ISODate)};
}
void Scores::add(bool win, int value)
{
    ++played;
    won += win;
    streak = win ? qMax(0, streak) + 1 : qMin(0, streak) - 1;
    longestWins = qMax(longestWins, streak), longestLosses = qMax(longestLosses, -streak);
    if (win) {
        auto at = std::find_if(best.begin(), best.end(), [&](const Best &b) { return m_less ? value < b.value : value > b.value; });
        best.insert(at, Best{value, QDate::currentDate()});
        best.resize(qMin<qsizetype>(best.size(), 5));
    }
    save();
}
void Scores::reset()
{
    played = won = streak = longestWins = longestLosses = 0;
    best.clear();
    save();
}
void Scores::save() const
{
    auto c = App::config(m_group);
    c.writeEntry("Played", played), c.writeEntry("Won", won), c.writeEntry("Streak", streak);
    c.writeEntry("LongestWins", longestWins), c.writeEntry("LongestLosses", longestLosses);
    QStringList l;
    for (const auto &b : best)
        l << QString("%1 %2").arg(b.value).arg(b.on.toString(Qt::ISODate));
    c.writeEntry("Best", l);
    c.syncNow();
}

static QString clock(int s) { return s < 3600 ? QString("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QChar('0')) : QString("%1:%2:%3").arg(s / 3600).arg(s / 60 % 60, 2, 10, QChar('0')).arg(s % 60, 2, 10, QChar('0')); }

void showStatistics(QWidget *window, const QList<Mode> &modes, int now)
{
    Dialog d(window, App::self()->info().name + " Statistics");
    auto *h = new QHBoxLayout;
    h->setSpacing(14);
    auto *list = new QListWidget;
    for (const auto &m : modes)
        list->addItem(m.name);
    list->setFixedWidth(130);
    list->setVisible(modes.size() > 1);
    h->addWidget(list);
    auto *bestBox = new QGroupBox;
    auto *bestText = new QLabel;
    bestText->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    bestText->setMinimumSize(170, 120);
    (new QVBoxLayout(bestBox))->addWidget(bestText);
    h->addWidget(bestBox);
    auto *text = new QLabel;
    text->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    text->setMinimumWidth(190);
    h->addWidget(text, 1);
    d.body()->addLayout(h);
    const auto show = [&](int i) {
        const auto &m = modes[i];
        const Scores s(m.group, m.byTime);
        bestBox->setTitle(m.byTime ? "Best times" : "High scores");
        QString rows;
        for (const auto &b : s.best)
            rows += QString("<tr><td align='right'>%1</td><td>&nbsp;&nbsp;&nbsp;%2</td></tr>").arg(m.byTime ? clock(b.value) : QLocale().toString(b.value), dateText(b.on));
        bestText->setText(rows.isEmpty() ? "No game won yet" : "<table cellspacing='3'>" + rows + "</table>");
        text->setText(QString("Games played: %1\nGames won: %2\nWin percentage: %3%\n\nLongest winning streak: %4\nLongest losing streak: %5\nCurrent streak: %6")
                          .arg(s.played).arg(s.won).arg(s.percent()).arg(s.longestWins).arg(s.longestLosses).arg(s.streak));
    };
    QObject::connect(list, &QListWidget::currentRowChanged, &d, show);
    list->setCurrentRow(qBound(0, now, int(modes.size()) - 1));
    d.addButton("Close", true), d.addButton("Reset");
    while (d.choose() == 1)
        if (ask(window, "Reset Statistics", "Do you want to set all statistics to zero?", "This can't be undone.", {"Reset", "Cancel"}, 1) == 0) {
            for (const auto &m : modes)
                Scores(m.group, m.byTime).reset();
            show(list->currentRow());
        }
}

Next showEnd(QWidget *window, bool won, const Mode &mode, const QString &text, const QList<QPair<QString, QString>> &facts)
{
    const Scores s(mode.group, mode.byTime);
    Dialog d(window, won ? "Game Won" : "Game Lost");
    d.setInstruction(won ? "Congratulations, you won the game!" : text.isEmpty() ? "Sorry, you lost this game. Better luck next time!" : text);
    auto *g = new QGridLayout;
    g->setHorizontalSpacing(24);
    int row = 0;
    const auto line = [&](const QString &name, const QString &value, int column) {
        auto *l = new QLabel(name + ": " + value);
        g->addWidget(l, row, column);
    };
    auto all = facts;
    if (!s.best.isEmpty())
        all << QPair<QString, QString>{mode.byTime ? "Best time" : "High score", mode.byTime ? clock(s.best[0].value) : QLocale().toString(s.best[0].value)};
    all << QPair<QString, QString>{"Date", dateText(QDate::currentDate())};
    for (const auto &[name, value] : all)
        line(name, value, 0), ++row;
    row = 0;
    line("Games played", QString::number(s.played), 1), ++row;
    line("Games won", QString::number(s.won), 1), ++row;
    line("Percentage", QString("%1%").arg(s.percent()), 1);
    g->setColumnMinimumWidth(0, 170), g->setColumnMinimumWidth(1, 150);
    d.body()->addLayout(g);
    d.addButton("Play again", true);
    if (!won)
        d.addButton("Restart this game");
    d.addButton("Exit");
    const int n = d.choose();
    return n == 0 || n < 0 ? Next::Again : n == 1 && !won ? Next::Restart : Next::Exit;
}

Leave askLeave(QWidget *window)
{
    Dialog d(window, "New Game");
    d.setInstruction("What do you want to do with the game in progress?");
    int choice = 2;
    const auto link = [&](const QString &title, const QString &text, int n) {
        auto *l = new CommandLink(title, text);
        QObject::connect(l, &QAbstractButton::clicked, &d, [&, n] { choice = n, d.accept(); });
        d.body()->addWidget(l);
    };
    link("Quit and start a new game", "This counts as a loss in your statistics.", 0);
    link("Restart this game", "This also counts as a loss in your statistics.", 1);
    link("Keep playing", {}, 2);
    d.choose();
    return Leave(choice);
}

GameWindow::GameWindow()
{
    auto *game = menuBar()->addMenu("&Game");
    game->addAction("&New Game", QKeySequence(Qt::Key_F2), this, [this] { wantNewGame(); });
    game->addSeparator();
    a_undo = game->addAction("&Undo", QKeySequence::Undo, this, [this] { undo(); });
    a_hint = game->addAction("&Hint", QKeySequence(Qt::Key_H), this, [this] { hint(); });
    game->addSeparator();
    game->addAction("&Statistics", QKeySequence(Qt::Key_F4), this, [this] { showStatistics(this, modes(), mode()); });
    game->addAction("&Options...", QKeySequence(Qt::Key_F5), this, [this] { showOptions(); });
    game->addAction("Change &Appearance...", QKeySequence(Qt::Key_F7), this, [this] { appearance(); });
    game->addSeparator();
    game->addAction("E&xit", this, [this] { close(); });
    auto *h = menuBar()->addMenu("&Help");
    h->addAction("View &Help", QKeySequence(Qt::Key_F1), this, [] { help(App::self()->info().id); });
    h->addSeparator();
    h->addAction("&About " + App::self()->info().name, this, [this] { about(this); });
    m_tip = new QLabel;
    auto *t = new QTimer(this);
    connect(t, &QTimer::timeout, this, [this] {
        if (m_running && isVisible() && !isMinimized())
            ++m_seconds, second();
    });
    t->start(1000);
}

QString GameWindow::timeText(int seconds) const { return clock(seconds); }
void GameWindow::setTip(const QString &text) { m_tip->setText(Options::now().tips ? text : QString()); }

void GameWindow::wantNewGame()
{
    if (!playing())
        return newGame();
    const bool ran = std::exchange(m_running, false);
    const auto l = askLeave(this);
    m_running = ran;
    if (l == Leave::Stay)
        return;
    lost();
    l == Leave::Quit ? newGame() : restart();
}

void GameWindow::record(bool won, int score)
{
    stopClock();
    const auto m = modes()[mode()];
    Scores(m.group, m.byTime).add(won, m.byTime ? m_seconds : score);
    sound(won ? "game-over-winner" : "game-over-loser");
}

void GameWindow::ended(bool won, const QString &text, const QList<QPair<QString, QString>> &facts)
{
    switch (showEnd(this, won, modes()[mode()], text, facts)) {
    case Next::Again: newGame(); break;
    case Next::Restart: restart(); break;
    case Next::Exit: close(); break;
    }
}

void GameWindow::showOptions()
{
    const bool ran = std::exchange(m_running, false);
    Dialog d(this, "Options");
    QList<std::function<void()>> apply;
    options(&d, &apply);
    auto &o = Options::now();
    for (const auto &[text, value] : {std::pair{"Display &animations", &o.animations}, std::pair{"Play &sounds", &o.sounds}, std::pair{"Show &tips", &o.tips}, std::pair{"Always &continue saved game", &o.resume}, std::pair{"Always sa&ve game on exit", &o.keep}}) {
        auto *b = new QCheckBox(text);
        b->setChecked(*value);
        d.body()->addWidget(b);
        apply << [b, value] { *value = b->isChecked(); };
    }
    d.addButton("OK", true), d.addButton("Cancel");
    const int n = d.choose();
    m_running = ran;
    if (n != 0)
        return;
    for (const auto &f : apply)
        f();
    o.save();
    if (!o.tips)
        m_tip->clear();
    optionsChanged();
}

QString GameWindow::file() const { return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/saved-game.json"; }

void GameWindow::begin()
{
    QFile f(file());
    if (!f.open(QIODevice::ReadOnly))
        return newGame();
    const auto o = QJsonDocument::fromJson(f.readAll()).object();
    f.close();
    f.remove();
    bool go = !o.isEmpty();
    if (go && !Options::now().resume) {
        Dialog d(this, "Saved Game Found");
        d.setInstruction("Do you want to continue your saved game?");
        auto *always = new QCheckBox("Always continue saved games");
        d.addFooter(always);
        d.addButton("Yes", true), d.addButton("No");
        go = d.choose() == 0;
        if (always->isChecked())
            Options::now().resume = true, Options::now().save();
    }
    if (!go || !load(o)) {
        if (!o.isEmpty())
            lost();
        newGame();
    }
}

void GameWindow::closeEvent(QCloseEvent *e)
{
    if (playing()) {
        bool keep = Options::now().keep;
        if (!keep) {
            const bool ran = std::exchange(m_running, false);
            Dialog d(this, "Exit Game");
            d.setInstruction("What do you want to do with the game in progress?");
            auto *always = new QCheckBox("Always save game on exit");
            d.addFooter(always);
            d.addButton("Save", true), d.addButton("Don't save"), d.addButton("Cancel");
            const int n = d.choose();
            if (n < 0 || n == 2) {
                m_running = ran;
                return e->ignore();
            }
            keep = n == 0;
            if (keep && always->isChecked())
                Options::now().keep = true, Options::now().save();
        }
        if (keep) {
            QDir().mkpath(QFileInfo(file()).path());
            QSaveFile f(file());
            if (!f.open(QIODevice::WriteOnly) || f.write(QJsonDocument(toSave()).toJson(QJsonDocument::Compact)) < 0 || !f.commit()) {
                error(this, "Save Game", "The game could not be saved", f.errorString());
                return e->ignore();
            }
        } else
            lost();
    }
    Window::closeEvent(e);
}
}
