// SPDX-License-Identifier: GPL-2.0-or-later
// The rules of Solitaire, FreeCell and Spider Solitaire
#pragma once
#include <QJsonObject>
#include <QList>
#include <QString>
#include <memory>

namespace Games
{
struct Card {
    int id; ///< 0 to 51, with a second deck to 103
    bool up;
    bool operator==(const Card &) const = default;
};

struct State {
    QList<QList<Card>> piles;
    int suits = 4;  ///< Spider can be played with fewer
    int score = 0, moves = 0;
    int passes = 0; ///< through the stock
    int fan = 0;    ///< cards of the waste pile that lie side by side
    int suit(int id) const { return id / 13 % suits; }
    static int rank(int id) { return id % 13; }
    bool red(int id) const { return suit(id) & 1; }
    QJsonObject json() const;
    static bool read(const QJsonObject &o, State *s);
};

enum class Kind { Stock, Waste, Foundation, Tableau, Cell };

struct Place {
    Kind kind;
    qreal column, row; ///< in cards; a negative row counts from the bottom of the table
};
struct Move {
    int from, index, to;
};

class Rules
{
public:
    virtual ~Rules() = default;
    QList<Place> places;
    int columns = 7, cards = 52;
    qreal gap = .32;    ///< between the columns, in widths of a card
    qreal height = .235; ///< of a card, at most, in heights of the table

    virtual void deal(State *s, QList<int> deck) const = 0;
    virtual bool canLift(const State &s, int pile, int index) const = 0;
    virtual bool canDrop(const State &s, const Move &m) const = 0;
    virtual void move(State *s, const Move &m) const = 0;
    virtual bool stock(State *, QString *) const { return false; } ///< a click on the stock
    virtual bool stockEnded(const State &) const { return false; }
    virtual bool won(const State &s) const;
    virtual QList<Move> hints(const State &s) const = 0; ///< moves that lead somewhere, the best one first
    virtual bool stuck(const State &s) const = 0;
    Move home(const State &s, int pile) const; ///< where a double click puts the top card; to is -1 if there is no place

    QList<int> of(Kind k) const;

protected:
    void take(State *s, const Move &m) const;
    bool fitsHome(const State &s, int id, int pile) const;
    QList<Move> all(const State &s, bool withHome = true) const;
};

struct Klondike : Rules {
    enum Scoring { Standard, Vegas, None };
    bool three = true;
    Scoring scoring = Standard;
    Klondike();
    void deal(State *s, QList<int> deck) const override;
    bool canLift(const State &s, int pile, int index) const override;
    bool canDrop(const State &s, const Move &m) const override;
    void move(State *s, const Move &m) const override;
    bool stock(State *s, QString *why) const override;
    bool stockEnded(const State &s) const override;
    QList<Move> hints(const State &s) const override;
    bool stuck(const State &s) const override;

private:
    QList<int> reachable(const State &s) const; ///< cards of stock and waste that can come to the top
    bool usable(const State &s, int id) const;
};

struct FreeCell : Rules {
    FreeCell();
    void deal(State *s, QList<int> deck) const override;
    bool canLift(const State &s, int pile, int index) const override;
    bool canDrop(const State &s, const Move &m) const override;
    void move(State *s, const Move &m) const override;
    QList<Move> hints(const State &s) const override;
    bool stuck(const State &s) const override;

private:
    int most(const State &s, int to) const; ///< cards that can move at once
};

struct Spider : Rules {
    Spider();
    void deal(State *s, QList<int> deck) const override;
    bool canLift(const State &s, int pile, int index) const override;
    bool canDrop(const State &s, const Move &m) const override;
    void move(State *s, const Move &m) const override;
    bool stock(State *s, QString *why) const override;
    bool won(const State &s) const override;
    QList<Move> hints(const State &s) const override;
    bool stuck(const State &s) const override;

private:
    void collect(State *s, int pile) const;
};
}
