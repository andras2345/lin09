// SPDX-License-Identifier: GPL-2.0-or-later
// What all games share: options, statistics, saved games and the windows at the end of a game
#pragma once
#include "dialogs.h"
#include "window.h"
#include <QCheckBox>
#include <QDate>
#include <QJsonObject>

namespace Games
{
struct Options {
    bool animations = true, sounds = true, tips = true;
    bool resume = false; ///< goes on with a saved game without a question
    bool keep = false;   ///< saves the game at the end without a question
    static Options &now();
    void save() const;
};
void sound(const QString &event); ///< if the options allow it

/// Statistics of one kind of game
class Scores
{
public:
    struct Best {
        int value;
        QDate on;
    };
    Scores(const QString &group, bool lessIsBetter);
    void add(bool won, int value);
    void reset();
    int percent() const { return played ? qRound(100. * won / played) : 0; }
    int played = 0, won = 0, longestWins = 0, longestLosses = 0;
    int streak = 0; ///< above 0: games won in a row, below 0: lost
    QList<Best> best;

private:
    void save() const;
    QString m_group;
    bool m_less;
};

struct Mode {
    QString name, group;
    bool byTime;
};
void showStatistics(QWidget *window, const QList<Mode> &modes, int now);

enum class Next { Again, Restart, Exit };
/// "Game Won" or "Game Lost"
Next showEnd(QWidget *window, bool won, const Mode &mode, const QString &text, const QList<QPair<QString, QString>> &facts);
enum class Leave { Quit, Restart, Stay };
Leave askLeave(QWidget *window); ///< a new game while another one is going on

/// The window of a game: menus, options, saving, the clock
class GameWindow : public Lin09::Window
{
    Q_OBJECT
public:
    GameWindow();
    void begin(); ///< continues the saved game or starts a new one

protected:
    virtual bool playing() const = 0; ///< a game that counts is going on
    virtual void newGame() = 0;
    virtual void restart() = 0;
    virtual void lost() = 0; ///< the user gave up: count it
    virtual QJsonObject toSave() const = 0;
    virtual bool load(const QJsonObject &o) = 0;
    virtual void options(Lin09::Dialog *d, QList<std::function<void()>> *apply) = 0; ///< adds the game's own options
    virtual void appearance() = 0;
    virtual void hint() = 0;
    virtual void undo() = 0;
    virtual QList<Mode> modes() const = 0;
    virtual int mode() const = 0;
    virtual void optionsChanged() {}

    void wantNewGame();
    void record(bool won, int score); ///< in the statistics, with a sound
    void ended(bool won, const QString &text, const QList<QPair<QString, QString>> &facts); ///< asks what to do next
    void showOptions();
    void startClock() { m_running = true; }
    void stopClock() { m_running = false; }
    void setTip(const QString &text);
    QString timeText(int seconds) const;
    virtual void second() {}
    int m_seconds = 0;
    QAction *a_undo, *a_hint;
    QLabel *m_tip;

    void closeEvent(QCloseEvent *e) override;

private:
    QString file() const;
    bool m_running = false;
};
}
