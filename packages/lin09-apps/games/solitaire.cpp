// SPDX-License-Identifier: GPL-2.0-or-later
// Solitaire, FreeCell and Spider Solitaire. The option --game chooses, for example --game freecell.
#include "common.h"
#include "system.h"
#include "look.h"
#include "table.h"
#include "widgets.h"
#include <QGridLayout>
#include <QJsonArray>
#include <QGroupBox>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QRandomGenerator>
#include <QSpinBox>
#include <QStatusBar>
#include <QVBoxLayout>

using namespace Lin09;

namespace Games
{
/// A row of small pictures, one of them chosen
class Choice : public QWidget
{
public:
    Choice(const QStringList &names, const QSize &tile, int now, std::function<void(QPainter *, const QRectF &, int)> paint) : m_names(names), m_tile(tile), m_now(now), m_paint(std::move(paint))
    {
        setFixedSize(names.size() * (tile.width() + 14) + 2, tile.height() + 34);
        setFocusPolicy(Qt::TabFocus);
        setMouseTracking(true);
    }
    int now() const { return m_now; }

protected:
    void paintEvent(QPaintEvent *) override
    {
        Look::dark = isDark(this);
        QPainter p(this);
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        for (int i = 0; i < m_names.size(); ++i) {
            const auto r = place(i);
            if (i == m_now || i == m_over)
                Look::row(&p, r.adjusted(1, 1, -1, -1), i == m_now, i == m_over, hasFocus() || i == m_now);
            m_paint(&p, QRectF(r.x() + 7, 7, m_tile.width(), m_tile.height()), i);
            p.setPen(palette().windowText().color());
            p.drawText(r.adjusted(0, 0, 0, -5), Qt::AlignHCenter | Qt::AlignBottom, m_names[i]);
        }
    }
    void mouseMoveEvent(QMouseEvent *e) override { over(at(e->position())); }
    void leaveEvent(QEvent *) override { over(-1); }
    void mousePressEvent(QMouseEvent *e) override
    {
        if (const int i = at(e->position()); i >= 0)
            m_now = i, update();
    }
    void keyPressEvent(QKeyEvent *e) override
    {
        if (e->key() != Qt::Key_Left && e->key() != Qt::Key_Right)
            return QWidget::keyPressEvent(e);
        m_now = qBound(0, m_now + (e->key() == Qt::Key_Left ? -1 : 1), int(m_names.size()) - 1);
        update();
    }

private:
    QRectF place(int i) const { return {i * (m_tile.width() + 14.), 0, m_tile.width() + 14., m_tile.height() + 34.}; }
    int at(const QPointF &p) const { return p.x() < 0 || p.x() >= m_names.size() * (m_tile.width() + 14) ? -1 : int(p.x()) / (m_tile.width() + 14); }
    void over(int i)
    {
        if (i != m_over)
            m_over = i, update();
    }
    QStringList m_names;
    QSize m_tile;
    int m_now, m_over = -1;
    std::function<void(QPainter *, const QRectF &, int)> m_paint;
};

class CardWindow : public GameWindow
{
public:
    explicit CardWindow(const QString &game) : m_game(game)
    {
        auto c = App::config();
        if (game == "freecell") {
            m_rules = std::make_unique<FreeCell>();
            m_table.freeCell = true;
            auto *menu = menuBar()->actions()[0]->menu();
            auto *pick = new QAction("Se&lect Game...", this);
            pick->setShortcut(Qt::Key_F3);
            connect(pick, &QAction::triggered, this, [this] { selectGame(); });
            menu->insertAction(menu->actions()[1], pick);
        } else if (game == "spider") {
            m_rules = std::make_unique<Spider>();
            m_suits = c.readEntry("Suits", 1);
            if (m_suits != 2 && m_suits != 4)
                m_suits = 1;
        } else {
            auto k = std::make_unique<Klondike>();
            m_klondike = k.get();
            m_klondike->three = m_three = c.readEntry("DrawThree", true);
            m_klondike->scoring = m_scoring = Klondike::Scoring(qBound(0, c.readEntry("Scoring", 0), 2));
            m_cumulative = c.readEntry("CumulativeVegas", false), m_bank = c.readEntry("Bank", 0);
            m_rules = std::move(k);
        }
        m_table.art.deck = c.readEntry("Deck", 0), m_table.art.back = c.readEntry("Back", 0);
        m_table.art.table = c.readEntry("Table", game == "spider" ? 1 : 0);
        m_table.setRules(m_rules.get());
        setCentralWidget(&m_table);
        for (auto *l : {&m_time, &m_moves, &m_score})
            l->setContentsMargins(6, 0, 10, 0);
        statusBar()->setSizeGripEnabled(false);
        statusBar()->addWidget(m_tip, 1);
        statusBar()->addPermanentWidget(&m_time);
        statusBar()->addPermanentWidget(&m_moves);
        statusBar()->addPermanentWidget(&m_score);
        connect(&m_table, &Table::changed, this, [this] { refresh(); });
        connect(&m_table, &Table::won, this, [this] {
            m_done = true;
            if (m_klondike && m_klondike->scoring == Klondike::Standard && m_seconds >= 30)
                m_bonus = 700000 / m_seconds, m_table.addScore(m_bonus);
            record(true, m_table.state().score);
            refresh();
            m_table.celebrate();
        });
        connect(&m_table, &Table::celebrated, this, [this] { finish(true, {}); });
        connect(&m_table, &Table::stuck, this, [this] { noMoves(); });
        connect(&m_table, &Table::said, this, [this](const QString &t) { message(this, App::self()->info().name, t); });
        setWindowTitle(App::self()->info().name);
        setStartSize({800, 640});
    }
    ~CardWindow() override { m_table.setParent(nullptr); }

protected:
    bool playing() const override { return m_table.state().moves > 0 && !m_done; }
    void newGame() override
    {
        QList<int> deck;
        if (m_game == "freecell") {
            if (!m_number)
                m_number = QRandomGenerator::global()->bounded(1, 1000001);
            deck = numbered(m_number);
        } else {
            for (int i = 0; i < m_rules->cards; ++i)
                deck << i;
            std::shuffle(deck.begin(), deck.end(), *QRandomGenerator::global());
        }
        m_suitsNow = m_suits;
        if (m_klondike)
            m_klondike->three = m_three, m_klondike->scoring = m_scoring;
        start(deck);
        tip();
    }
    void restart() override { start(m_deck); }
    void lost() override
    {
        keepBank();
        const auto m = modes()[mode()];
        Scores(m.group, m.byTime).add(false, 0);
    }
    QJsonObject toSave() const override
    {
        auto o = m_table.state().json();
        QJsonArray deck;
        for (const int id : m_deck)
            deck << id;
        o["deck"] = deck, o["seconds"] = m_seconds, o["number"] = m_number, o["game"] = m_game;
        if (m_klondike)
            o["three"] = m_klondike->three, o["scoring"] = m_klondike->scoring;
        return o;
    }
    bool load(const QJsonObject &o) override
    {
        State s;
        QList<int> deck;
        for (const auto &v : o["deck"].toArray())
            deck << v.toInt();
        if (o["game"].toString() != m_game || !State::read(o, &s) || s.piles.size() != m_rules->places.size() || deck.size() != m_rules->cards)
            return false;
        if (m_klondike)
            m_klondike->three = o["three"].toBool(true), m_klondike->scoring = Klondike::Scoring(qBound(0, o["scoring"].toInt(), 2));
        m_deck = deck, m_seconds = o["seconds"].toInt(), m_number = o["number"].toInt(), m_suitsNow = s.suits, m_done = false;
        m_table.restore(s);
        title();
        startClock();
        return true;
    }
    void options(Dialog *d, QList<std::function<void()>> *apply) override
    {
        const auto group = [d](const QString &name, const QStringList &texts, int now) {
            auto *g = new QGroupBox(name);
            auto *v = new QVBoxLayout(g);
            QList<QRadioButton *> l;
            for (const auto &t : texts) {
                l << new QRadioButton(t);
                v->addWidget(l.last());
            }
            l[now]->setChecked(true);
            return std::pair{g, l};
        };
        const auto chosen = [](const QList<QRadioButton *> &l) {
            for (int i = 0; i < l.size(); ++i)
                if (l[i]->isChecked())
                    return i;
            return 0;
        };
        if (m_klondike) {
            auto [draw, one] = group("Draw", {"Draw &one", "Draw t&hree"}, m_three);
            auto [scoring, kind] = group("Scoring", {"Stan&dard", "&Vegas", "&None"}, m_scoring);
            auto *h = new QHBoxLayout;
            h->addWidget(draw, 1, Qt::AlignTop), h->addWidget(scoring, 1);
            auto *sum = new QCheckBox("C&umulative Vegas score");
            sum->setChecked(m_cumulative);
            scoring->layout()->addWidget(sum);
            sum->setEnabled(kind[1]->isChecked());
            connect(kind[1], &QRadioButton::toggled, sum, &QWidget::setEnabled);
            d->body()->addLayout(h);
            *apply << [=, this, one = one, kind = kind] {
                m_three = chosen(one), m_scoring = Klondike::Scoring(chosen(kind)), m_cumulative = sum->isChecked();
                if (!m_cumulative)
                    m_bank = 0;
                auto c = App::config();
                c.writeEntry("DrawThree", m_three), c.writeEntry("Scoring", int(m_scoring)), c.writeEntry("CumulativeVegas", m_cumulative), c.writeEntry("Bank", m_bank);
            };
        } else if (m_game == "spider") {
            auto [g, l] = group("Difficulty", {"&Beginner: one suit", "I&ntermediate: two suits", "A&dvanced: four suits"}, m_suits / 2);
            d->body()->addWidget(g);
            *apply << [=, this, l = l] { m_suits = QList<int>{1, 2, 4}[chosen(l)], App::config().writeEntry("Suits", m_suits); };
        }
    }
    void optionsChanged() override
    {
        const bool differs = m_klondike ? m_klondike->three != m_three || m_klondike->scoring != m_scoring : m_game == "spider" && m_suitsNow != m_suits;
        if (!differs)
            return;
        if (!playing())
            return newGame();
        if (ask(this, "Options", "Do you want to start a new game now?", "The new settings apply from the next game. If you leave the current game, it counts as a loss.", {"New game", "Finish this game"}, 1) == 0)
            lost(), newGame();
    }
    void appearance() override
    {
        Dialog d(this, "Change Appearance");
        auto &art = m_table.art;
        const auto part = [&](const QString &title, Choice *c) {
            d.body()->addWidget(new Heading(title));
            d.body()->addWidget(c);
            return c;
        };
        const QSize tile(100, 88);
        const auto ground = [&art](QPainter *p, const QRectF &r, int table) {
            CardArt a;
            a.table = table;
            a.setSize({52, 72.8}, p->device()->devicePixelRatioF());
            p->drawPixmap(r, a.ground(QSize(400, 352)), {});
        };
        auto *decks = part("Select a card deck", new Choice(CardArt::decks, tile, art.deck, [&](QPainter *p, const QRectF &r, int i) {
            CardArt a;
            a.deck = i;
            a.setSize({58, 81}, p->device()->devicePixelRatioF());
            p->drawPixmap(r.topLeft() + QPointF(4, 3), a.face(Clubs, 6)), p->drawPixmap(r.topLeft() + QPointF(38, 5), a.face(Hearts, 11));
        }));
        auto *backs = part("Select a card back", new Choice(CardArt::backs, {72, 88}, art.back, [&](QPainter *p, const QRectF &r, int i) {
            CardArt a;
            a.back = i;
            a.setSize({58, 81}, p->device()->devicePixelRatioF());
            p->drawPixmap(r.topLeft() + QPointF(7, 4), a.reverse());
        }));
        auto *tables = part("Select a background", new Choice(CardArt::tables, {100, 66}, art.table, ground));
        d.addButton("OK", true), d.addButton("Cancel");
        if (d.choose() != 0)
            return;
        art.deck = decks->now(), art.back = backs->now(), art.table = tables->now();
        auto c = App::config();
        c.writeEntry("Deck", art.deck), c.writeEntry("Back", art.back), c.writeEntry("Table", art.table);
        art.forget();
        m_table.update();
    }
    void hint() override { m_table.showHint(); }
    void undo() override { m_table.undo(m_game == "spider"); }
    QList<Mode> modes() const override
    {
        if (m_klondike)
            return {{"Standard, one", "Standard1", false}, {"Standard, three", "Standard3", false}, {"Vegas, one", "Vegas1", false}, {"Vegas, three", "Vegas3", false}, {"No scoring, one", "None1", true}, {"No scoring, three", "None3", true}};
        if (m_game == "spider")
            return {{"Beginner", "1", false}, {"Intermediate", "2", false}, {"Advanced", "4", false}};
        return {{"FreeCell", "FreeCell", true}};
    }
    int mode() const override { return m_klondike ? m_klondike->scoring * 2 + m_klondike->three : m_game == "spider" ? m_suitsNow / 2 : 0; }
    void second() override
    {
        if (m_klondike && m_klondike->scoring == Klondike::Standard && m_seconds % 10 == 0)
            m_table.addScore(-2);
        refresh();
    }

private:
    void start(const QList<int> &deck)
    {
        stopClock();
        m_deck = deck, m_seconds = 0, m_bonus = 0, m_done = false;
        title();
        m_table.deal(deck, m_suitsNow, m_klondike && m_klondike->scoring == Klondike::Vegas && m_cumulative ? m_bank : 0);
        m_table.setFocus();
        refresh();
    }
    void refresh()
    {
        const auto &s = m_table.state();
        if (s.moves > 0 && !m_done)
            startClock();
        m_time.setText("Time: " + timeText(m_seconds));
        m_moves.setText(QString("Moves: %1").arg(s.moves));
        m_moves.setVisible(m_game == "spider");
        const bool vegas = m_klondike && m_klondike->scoring == Klondike::Vegas;
        m_score.setText((vegas ? s.score < 0 ? "Score: -$" : "Score: $" : "Score: ") + QString::number(vegas ? qAbs(s.score) : s.score));
        m_score.setVisible(m_game != "freecell" && !(m_klondike && m_klondike->scoring == Klondike::None));
        a_undo->setEnabled(m_table.canUndo());
        if (m_klondike && s.moves && s.piles[0].isEmpty() && s.piles[1].isEmpty()) {
            bool open = true;
            for (const auto &p : s.piles)
                for (const auto &c : p)
                    open = open && c.up;
            if (open)
                setTip("All cards are open. Right-click the table to send them home.");
        }
    }
    void title() { setWindowTitle(m_game == "freecell" ? QString("FreeCell Game #%1").arg(m_number) : App::self()->info().name); }
    void tip()
    {
        static const QStringList common{"Right-click the table to send every card home that fits.", "Double-click a card to send it home.", "Press H for a hint.", "Press Ctrl+Z to take back a move."};
        auto l = common;
        if (m_klondike)
            l << "Only a king can go to an empty column." << "Turn over the longest column first.";
        else if (m_game == "spider")
            l << "Build runs in one suit: only they can move together." << "Try to empty a column early.";
        else
            l << "Keep the free cells empty as long as you can." << "Look for the aces before the first move." << "An empty column is worth more than a free cell.";
        setTip("Tip: " + l[QRandomGenerator::global()->bounded(l.size())]);
    }
    void keepBank()
    {
        if (m_klondike && m_klondike->scoring == Klondike::Vegas && m_cumulative)
            m_bank = m_table.state().score, App::config().writeEntry("Bank", m_bank);
    }
    void finish(bool won, const QString &text)
    {
        m_table.setOver(true);
        keepBank();
        if (!std::exchange(m_done, true))
            record(won, m_table.state().score);
        QList<QPair<QString, QString>> facts{{"Time", timeText(m_seconds)}};
        if (m_score.isVisible())
            facts << QPair<QString, QString>{"Score", m_score.text().section(' ', 1)};
        if (won && m_bonus)
            facts << QPair<QString, QString>{"Bonus", QString::number(m_bonus)};
        if (m_game == "freecell" && !won)
            facts << QPair<QString, QString>{"Game", QString("#%1").arg(m_number)};
        m_number = won || m_game != "freecell" ? 0 : m_number;
        ended(won, text, facts);
    }
    void noMoves()
    {
        stopClock();
        Dialog d(this, "No More Moves");
        d.setInstruction("There are no more moves in this game");
        int choice = 1;
        const auto link = [&](const QString &title, const QString &text, int n) {
            auto *l = new CommandLink(title, text);
            connect(l, &QAbstractButton::clicked, &d, [&, n] { choice = n, d.accept(); });
            d.body()->addWidget(l);
        };
        link("End this game", "This counts as a loss in your statistics.", 0);
        link("Take back moves", "You can go on with Undo.", 1);
        d.choose();
        if (choice == 0)
            finish(false, {});
        else
            m_table.undo(m_game == "spider");
    }
    // FreeCell games have numbers, and every program deals the same cards for the same number
    static QList<int> numbered(int number)
    {
        QList<int> left;
        for (int i = 0; i < 52; ++i)
            left << i;
        QList<int> deck;
        quint32 seed = number;
        while (!left.isEmpty()) {
            seed = (seed * 214013u + 2531011u) & 0x7fffffffu;
            const int at = int((seed >> 16) % left.size());
            std::swap(left[at], left.last());
            const int card = left.takeLast(); // clubs, diamonds, hearts and spades of every rank
            static const int suits[] = {Clubs, Diamonds, Hearts, Spades};
            deck << suits[card % 4] * 13 + card / 4;
        }
        return deck;
    }
    void selectGame()
    {
        Dialog d(this, "Select Game");
        d.setInstruction("Which game do you want to play?");
        auto *l = new QLabel("Type a number from 1 to 1000000.");
        auto *n = new QSpinBox;
        n->setRange(1, 1000000);
        n->setValue(qMax(1, m_number));
        n->selectAll();
        d.body()->addWidget(l), d.body()->addWidget(n, 0, Qt::AlignLeft);
        d.addButton("OK", true), d.addButton("Cancel");
        if (d.choose() != 0)
            return;
        if (playing()) {
            if (ask(this, "Select Game", "Do you want to leave the game in progress?", "It counts as a loss in your statistics.", {"Leave", "Cancel"}, 1) != 0)
                return;
            lost();
        }
        m_number = n->value();
        newGame();
    }

    QString m_game;
    Table m_table;
    std::unique_ptr<Rules> m_rules;
    Klondike *m_klondike = nullptr;
    QList<int> m_deck;
    QLabel m_time, m_moves, m_score;
    int m_number = 0, m_suits = 1, m_suitsNow = 1, m_bonus = 0, m_bank = 0;
    bool m_done = false, m_three = true, m_cumulative = false;
    Klondike::Scoring m_scoring = Klondike::Standard;
};
}

int main(int argc, char **argv)
{
    QString game = "solitaire";
    for (int i = 1; i + 1 < argc; ++i)
        if (!qstrcmp(argv[i], "--game"))
            game = QString::fromLocal8Bit(argv[i + 1]);
    const AppInfo info = game == "freecell" ? AppInfo{"freecell", "FreeCell", "Build the four suits from the ace to the king, with four free cells.", true}
                         : game == "spider" ? AppInfo{"spidersolitaire", "Spider Solitaire", "Build eight runs from the king to the ace.", true}
                                            : AppInfo{"solitaire", "Solitaire", "Build the four suits from the ace to the king.", true};
    App app(argc, argv, info);
    auto *w = new Games::CardWindow(game == "freecell" || game == "spider" ? game : "solitaire");
    QObject::connect(&app, &App::started, w, [w] { w->showNormal(), w->raise(), w->activateWindow(); });
    w->show();
    QMetaObject::invokeMethod(w, &Games::GameWindow::begin, Qt::QueuedConnection);
    return app.exec();
}
