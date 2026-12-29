// SPDX-License-Identifier: GPL-2.0-or-later
#include "rules.h"
#include <QJsonArray>
#include <algorithm>

namespace Games
{
QJsonObject State::json() const
{
    QJsonArray all;
    for (const auto &p : piles) {
        QJsonArray a;
        for (const auto &c : p)
            a << c.id * 2 + c.up;
        all << a;
    }
    return {{"piles", all}, {"suits", suits}, {"score", score}, {"moves", moves}, {"passes", passes}, {"fan", fan}};
}
bool State::read(const QJsonObject &o, State *s)
{
    State n;
    QList<int> seen;
    for (const auto &p : o["piles"].toArray()) {
        QList<Card> l;
        for (const auto &c : p.toArray())
            l << Card{c.toInt() / 2, bool(c.toInt() & 1)}, seen << c.toInt() / 2;
        n.piles << l;
    }
    std::sort(seen.begin(), seen.end());
    for (int i = 0; i < seen.size(); ++i)
        if (seen[i] != i)
            return false;
    n.suits = o["suits"].toInt(4), n.score = o["score"].toInt(), n.moves = o["moves"].toInt(), n.passes = o["passes"].toInt(), n.fan = o["fan"].toInt();
    if ((n.suits != 1 && n.suits != 2 && n.suits != 4) || (seen.size() != 52 && seen.size() != 104))
        return false;
    *s = n;
    return true;
}

QList<int> Rules::of(Kind k) const
{
    QList<int> l;
    for (int i = 0; i < places.size(); ++i)
        if (places[i].kind == k)
            l << i;
    return l;
}
bool Rules::won(const State &s) const
{
    int n = 0;
    for (const int i : of(Kind::Foundation))
        n += s.piles[i].size();
    return n == cards;
}
void Rules::take(State *s, const Move &m) const
{
    auto &a = s->piles[m.from];
    s->piles[m.to] += a.mid(m.index);
    a.resize(m.index);
    ++s->moves;
}
bool Rules::fitsHome(const State &s, int id, int pile) const
{
    const auto &p = s.piles[pile];
    return p.isEmpty() ? s.rank(id) == 0 : s.suit(p.last().id) == s.suit(id) && s.rank(p.last().id) + 1 == s.rank(id);
}
Move Rules::home(const State &s, int pile) const
{
    const auto &p = s.piles[pile];
    Move m{pile, int(p.size()) - 1, -1};
    if (!p.isEmpty() && places[pile].kind != Kind::Foundation && canLift(s, pile, m.index))
        for (const int to : of(Kind::Foundation))
            if (m.to = to; canDrop(s, m))
                return m;
    m.to = -1;
    return m;
}
QList<Move> Rules::all(const State &s, bool withHome) const
{
    QList<Move> l;
    for (int from = 0; from < places.size(); ++from) {
        if (places[from].kind == Kind::Stock || places[from].kind == Kind::Foundation)
            continue;
        for (int i = s.piles[from].size() - 1; i >= 0 && canLift(s, from, i); --i) {
            bool empty = false; // one empty place is as good as another
            for (int to = 0; to < places.size(); ++to) {
                const auto k = places[to].kind;
                if (to == from || k == Kind::Stock || k == Kind::Waste || (k == Kind::Foundation && !withHome) || !canDrop(s, {from, i, to}))
                    continue;
                if (s.piles[to].isEmpty() && k == Kind::Tableau && std::exchange(empty, true))
                    continue;
                l << Move{from, i, to};
            }
        }
    }
    return l;
}

// ----- Solitaire

Klondike::Klondike()
{
    places = {{Kind::Stock, 0, 0}, {Kind::Waste, 1, 0}};
    for (int i = 0; i < 4; ++i)
        places << Place{Kind::Foundation, 3. + i, 0};
    for (int i = 0; i < 7; ++i)
        places << Place{Kind::Tableau, qreal(i), 1};
}
void Klondike::deal(State *s, QList<int> deck) const
{
    const int score = scoring == Vegas ? s->score - 52 : 0; // the caller keeps the sum of the games before
    *s = {};
    s->score = score;
    s->piles.resize(places.size());
    for (int i = 0; i < 7; ++i)
        for (int j = i; j < 7; ++j)
            s->piles[6 + j] << Card{deck.takeLast(), i == j};
    for (const int id : deck)
        s->piles[0] << Card{id, false};
}
bool Klondike::canLift(const State &s, int pile, int index) const
{
    const auto &p = s.piles[pile];
    if (index < 0 || index >= p.size() || !p[index].up || places[pile].kind == Kind::Stock)
        return false;
    return places[pile].kind == Kind::Tableau || index == p.size() - 1;
}
bool Klondike::canDrop(const State &s, const Move &m) const
{
    const auto &a = s.piles[m.from], &b = s.piles[m.to];
    const int id = a[m.index].id;
    if (m.from == m.to)
        return false;
    if (places[m.to].kind == Kind::Foundation)
        return m.index == a.size() - 1 && fitsHome(s, id, m.to);
    if (places[m.to].kind != Kind::Tableau)
        return false;
    return b.isEmpty() ? s.rank(id) == 12 : b.last().up && s.rank(b.last().id) == s.rank(id) + 1 && s.red(b.last().id) != s.red(id);
}
void Klondike::move(State *s, const Move &m) const
{
    const auto a = places[m.from].kind, b = places[m.to].kind;
    take(s, m);
    int score = 0;
    if (scoring == Standard)
        score = b == Kind::Foundation && a != Kind::Foundation ? 10 : a == Kind::Waste ? 5 : a == Kind::Foundation && b == Kind::Tableau ? -15 : 0;
    else if (scoring == Vegas)
        score = (b == Kind::Foundation) * 5 - (a == Kind::Foundation) * 5;
    if (a == Kind::Waste)
        s->fan = qMin(qMax(1, s->fan - 1), int(s->piles[m.from].size()));
    auto &left = s->piles[m.from];
    if (a == Kind::Tableau && !left.isEmpty() && !left.last().up)
        left.last().up = true, score += scoring == Standard ? 5 : 0;
    s->score += score;
    if (scoring == Standard)
        s->score = qMax(0, s->score);
}
bool Klondike::stockEnded(const State &s) const { return scoring == Vegas && s.piles[0].isEmpty() && s.passes + 1 >= (three ? 3 : 1); }
bool Klondike::stock(State *s, QString *) const
{
    auto &stock = s->piles[0], &waste = s->piles[1];
    if (!stock.isEmpty()) {
        s->fan = qMin<int>(three ? 3 : 1, stock.size());
        for (int i = 0; i < s->fan; ++i)
            waste << Card{stock.takeLast().id, true};
        ++s->moves;
        return true;
    }
    if (waste.isEmpty() || stockEnded(*s))
        return false;
    ++s->passes, ++s->moves;
    if (scoring == Standard && (three ? s->passes > 3 : true))
        s->score = qMax(0, s->score - (three ? 20 : 100));
    while (!waste.isEmpty())
        stock << Card{waste.takeLast().id, false};
    s->fan = 0;
    return true;
}
QList<int> Klondike::reachable(const State &s) const
{
    // the cards in the order in which they are dealt
    QList<int> l;
    const auto &stock = s.piles[0], &waste = s.piles[1];
    const int step = three ? 3 : 1;
    if (!waste.isEmpty())
        l << waste.last().id;
    for (int i = step; i < stock.size() + step; i += step)
        l << stock[qMax(0, int(stock.size()) - i)].id;
    if (!(scoring == Vegas && s.passes + 1 >= (three ? 3 : 1))) {
        QList<int> again;
        for (const auto &c : waste)
            again << c.id;
        for (int i = stock.size() - 1; i >= 0; --i)
            again << stock[i].id;
        for (int i = step - 1; i < again.size() + step - 1; i += step)
            l << again[qMin<int>(i, again.size() - 1)];
    }
    return l;
}
bool Klondike::usable(const State &s, int id) const
{
    State t = s;
    t.piles[1] = {Card{id, true}};
    for (int to = 2; to < places.size(); ++to)
        if (canDrop(t, {1, 0, to}))
            return true;
    return false;
}
QList<Move> Klondike::hints(const State &s) const
{
    QList<Move> first, second, third, fourth;
    for (const auto &m : all(s)) {
        const auto &p = s.piles[m.from];
        const bool table = places[m.from].kind == Kind::Tableau, uncovers = table && m.index > 0 && !p[m.index - 1].up;
        if (places[m.to].kind == Kind::Foundation)
            (s.rank(p[m.index].id) < 2 || uncovers ? first : third) << m;
        else if (uncovers)
            second << m;
        else if (!table)
            third << m;
        else if (m.index == 0 && !s.piles[m.to].isEmpty()) { // an empty column is worth something when a king waits for it
            bool king = !s.piles[1].isEmpty() && s.rank(s.piles[1].last().id) == 12;
            for (int i = 6; i < 13; ++i)
                for (int j = 1; j < s.piles[i].size(); ++j)
                    king = king || (s.piles[i][j].up && s.rank(s.piles[i][j].id) == 12 && !s.piles[i][j - 1].up);
            (king ? second : fourth) << m;
        } else if (m.index > 0 && !s.piles[m.to].isEmpty()) { // the card below may go home
            const auto &below = p[m.index - 1];
            for (int i = 2; i < 6; ++i)
                if (below.up && fitsHome(s, below.id, i))
                    third << m;
        }
    }
    std::sort(second.begin(), second.end(), [&](const Move &a, const Move &b) { return a.index > b.index; }); // the most covered cards first
    return first + second + third + fourth;
}
bool Klondike::stuck(const State &s) const
{
    if (!hints(s).isEmpty())
        return false;
    for (const int id : reachable(s))
        if (usable(s, id))
            return false;
    return true;
}

// ----- FreeCell

FreeCell::FreeCell()
{
    columns = 8, gap = .18;
    for (int i = 0; i < 4; ++i)
        places << Place{Kind::Cell, i - .08, 0};
    for (int i = 0; i < 4; ++i)
        places << Place{Kind::Foundation, i + 4.08, 0};
    for (int i = 0; i < 8; ++i)
        places << Place{Kind::Tableau, qreal(i), 1};
}
void FreeCell::deal(State *s, QList<int> deck) const
{
    *s = {};
    s->piles.resize(places.size());
    for (int i = 0; i < 52; ++i)
        s->piles[8 + i % 8] << Card{deck[i], true};
}
int FreeCell::most(const State &s, int to) const
{
    int cells = 0, columns = 0;
    for (int i = 0; i < 4; ++i)
        cells += s.piles[i].isEmpty();
    for (int i = 8; i < 16; ++i)
        columns += s.piles[i].isEmpty() && i != to;
    return (cells + 1) << columns;
}
bool FreeCell::canLift(const State &s, int pile, int index) const
{
    const auto &p = s.piles[pile];
    if (index < 0 || index >= p.size() || places[pile].kind == Kind::Foundation)
        return false;
    for (int i = index; i + 1 < p.size(); ++i)
        if (s.rank(p[i].id) != s.rank(p[i + 1].id) + 1 || s.red(p[i].id) == s.red(p[i + 1].id))
            return false;
    return p.size() - index <= most(s, -1);
}
bool FreeCell::canDrop(const State &s, const Move &m) const
{
    const auto &a = s.piles[m.from], &b = s.piles[m.to];
    const int id = a[m.index].id, n = a.size() - m.index;
    if (m.from == m.to)
        return false;
    switch (places[m.to].kind) {
    case Kind::Cell: return n == 1 && b.isEmpty();
    case Kind::Foundation: return n == 1 && fitsHome(s, id, m.to);
    default: return n <= most(s, m.to) && (b.isEmpty() || (s.rank(b.last().id) == s.rank(id) + 1 && s.red(b.last().id) != s.red(id)));
    }
}
void FreeCell::move(State *s, const Move &m) const { take(s, m); }
QList<Move> FreeCell::hints(const State &s) const
{
    // Looks a few moves ahead: what brings the next cards home?
    const auto worth = [this](const State &t) {
        qreal v = 0;
        int next[4] = {0, 0, 0, 0};
        for (int i = 4; i < 8; ++i)
            if (!t.piles[i].isEmpty())
                v += 12 * t.piles[i].size(), next[t.suit(t.piles[i].last().id)] = t.piles[i].size();
        for (int i = 0; i < 4; ++i)
            v += t.piles[i].isEmpty() * 5;
        for (int i = 8; i < 16; ++i) {
            const auto &p = t.piles[i];
            v += p.isEmpty() * 9;
            for (int j = 0; j < p.size(); ++j) {
                if (t.rank(p[j].id) == next[t.suit(p[j].id)])
                    v -= 3 * (p.size() - 1 - j);
                if (j)
                    v += (t.rank(p[j - 1].id) == t.rank(p[j].id) + 1 && t.red(p[j - 1].id) != t.red(p[j].id)) * 2;
            }
        }
        return v;
    };
    QList<std::pair<qreal, Move>> l;
    for (const auto &m : all(s)) {
        const bool whole = m.index == 0 && s.piles[m.to].isEmpty() && places[m.from].kind == Kind::Tableau && places[m.to].kind == Kind::Tableau;
        if (whole || (places[m.from].kind == Kind::Cell && places[m.to].kind == Kind::Cell))
            continue;
        State t = s;
        move(&t, m);
        qreal best = worth(t) + .5;
        for (const auto &n : all(t)) {
            State u = t;
            move(&u, n);
            best = qMax(best, worth(u));
        }
        l << std::pair{best, m};
    }
    std::stable_sort(l.begin(), l.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
    QList<Move> r;
    for (const auto &x : l)
        r << x.second;
    return r;
}
bool FreeCell::stuck(const State &s) const { return all(s).isEmpty(); }

// ----- Spider Solitaire

Spider::Spider()
{
    columns = 10, gap = .12, cards = 104, height = .2;
    places = {{Kind::Stock, 9, -1}};
    for (int i = 0; i < 8; ++i)
        places << Place{Kind::Foundation, i * .28, -1};
    for (int i = 0; i < 10; ++i)
        places << Place{Kind::Tableau, qreal(i), 0};
}
void Spider::deal(State *s, QList<int> deck) const
{
    const int suits = s->suits;
    *s = {};
    s->suits = suits, s->score = 500;
    s->piles.resize(places.size());
    for (int i = 0; i < 54; ++i)
        s->piles[9 + i % 10] << Card{deck.takeLast(), i >= 44};
    for (const int id : deck)
        s->piles[0] << Card{id, false};
}
bool Spider::canLift(const State &s, int pile, int index) const
{
    const auto &p = s.piles[pile];
    if (places[pile].kind != Kind::Tableau || index < 0 || index >= p.size() || !p[index].up)
        return false;
    for (int i = index; i + 1 < p.size(); ++i)
        if (s.rank(p[i].id) != s.rank(p[i + 1].id) + 1 || s.suit(p[i].id) != s.suit(p[i + 1].id))
            return false;
    return true;
}
bool Spider::canDrop(const State &s, const Move &m) const
{
    if (m.from == m.to || places[m.to].kind != Kind::Tableau)
        return false;
    const auto &b = s.piles[m.to];
    return b.isEmpty() || s.rank(b.last().id) == s.rank(s.piles[m.from][m.index].id) + 1;
}
void Spider::collect(State *s, int pile) const
{
    auto &p = s->piles[pile];
    if (p.size() < 13 || s->rank(p.last().id) != 0 || !canLift(*s, pile, p.size() - 13))
        return;
    for (const int i : of(Kind::Foundation))
        if (s->piles[i].isEmpty()) {
            s->piles[i] = p.mid(p.size() - 13);
            break;
        }
    p.resize(p.size() - 13);
    s->score += 100;
    if (!p.isEmpty())
        p.last().up = true;
}
void Spider::move(State *s, const Move &m) const
{
    take(s, m);
    --s->score;
    if (auto &left = s->piles[m.from]; !left.isEmpty())
        left.last().up = true;
    collect(s, m.to);
}
bool Spider::stock(State *s, QString *why) const
{
    if (s->piles[0].isEmpty())
        return false;
    for (int i = 9; i < 19; ++i)
        if (s->piles[i].isEmpty()) {
            *why = "Every column needs at least one card before you can deal new ones.";
            return false;
        }
    for (int i = 9; i < 19; ++i)
        s->piles[i] << Card{s->piles[0].takeLast().id, true};
    ++s->moves, --s->score;
    for (int i = 9; i < 19; ++i)
        collect(s, i);
    return true;
}
bool Spider::won(const State &s) const { return Rules::won(s); }
QList<Move> Spider::hints(const State &s) const
{
    QList<std::pair<int, Move>> l;
    for (const auto &m : all(s, false)) {
        const auto &p = s.piles[m.from], &q = s.piles[m.to];
        const int id = p[m.index].id;
        const bool same = !q.isEmpty() && s.suit(q.last().id) == s.suit(id);
        const bool parts = m.index > 0 && p[m.index - 1].up && s.rank(p[m.index - 1].id) == s.rank(id) + 1; // fits already where it lies
        const bool partsSame = parts && s.suit(p[m.index - 1].id) == s.suit(id);
        if (partsSame || (parts && !same) || (q.isEmpty() && m.index == 0))
            continue;
        const bool uncovers = m.index > 0 && !p[m.index - 1].up;
        l << std::pair{same * 8 + uncovers * 5 + (m.index == 0) * 4 - q.isEmpty() * 6 + int(p.size() - m.index), m};
    }
    std::stable_sort(l.begin(), l.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
    QList<Move> r;
    for (const auto &x : l)
        r << x.second;
    return r;
}
bool Spider::stuck(const State &s) const { return s.piles[0].isEmpty() && all(s, false).isEmpty(); }
}
