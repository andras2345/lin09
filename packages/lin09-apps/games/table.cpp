// SPDX-License-Identifier: GPL-2.0-or-later
#include "table.h"
#include "common.h"
#include <QMouseEvent>
#include <QPainter>
#include <QRandomGenerator>
#include <QTimer>
#include <cmath>

namespace Games
{
Table::Table(QWidget *parent) : QWidget(parent)
{
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_OpaquePaintEvent);
}

void Table::setRules(const Rules *r)
{
    m_rules = r;
    m_sprites = QList<Sprite>(r->cards);
    m_state.piles = QList<QList<Card>>(r->places.size());
    measure();
}

// ----- where the cards lie

void Table::measure()
{
    if (!m_rules || width() < 50)
        return;
    const int n = m_rules->columns;
    m_margin = qBound(8., width() * .028, 34.);
    const qreal byWidth = (width() - 2 * m_margin) / (n + (n - 1) * m_rules->gap);
    const qreal byHeight = height() * m_rules->height / 1.4;
    qreal w = qMax(24., qMin(byWidth, byHeight));
    w = qRound(w * devicePixelRatioF()) / devicePixelRatioF();
    m_card = {w, qRound(w * 1.4 * devicePixelRatioF()) / devicePixelRatioF()};
    m_step = w + qMin((width() - 2 * m_margin - n * w) / (n - 1), w * .62);
    m_left = (width() - (n - 1) * m_step - w) / 2;
}

QRectF Table::slot(int pile) const
{
    const auto &at = m_rules->places[pile];
    const qreal y = at.row < 0 ? height() - m_margin - m_card.height() : m_margin + at.row * (m_card.height() + m_margin * 1.4);
    return {{m_left + at.column * m_step, y}, m_card};
}

QPointF Table::spot(int pile, int index) const
{
    const auto r = slot(pile);
    const auto &cards = m_state.piles[pile];
    switch (m_rules->places[pile].kind) {
    case Kind::Stock:
        if (m_rules->cards > 52) // Spider: a small heap for every deal
            return r.topLeft() - QPointF(index / 10 * m_card.width() * .17, 0);
        return r.topLeft() - QPointF(0, qMin(index / 8, 3) * .7);
    case Kind::Waste:
        return r.topLeft() + QPointF(qBound(0, index - int(cards.size() - m_state.fan), 2) * m_card.width() * .215, 0);
    case Kind::Tableau: {
        const bool spider = m_rules->cards > 52;
        qreal y = 0;
        for (int i = 0; i < index && i < cards.size(); ++i)
            y += m_card.height() * (cards[i].up ? .245 : spider ? .07 : .12);
        return r.topLeft() + QPointF(0, y * m_squeeze.value(pile, 1));
    }
    default: return r.topLeft();
    }
}

QRectF Table::cardRect(int pile, int index) const
{
    const int n = m_state.piles[pile].size();
    return n == 0 ? slot(pile) : QRectF(spot(pile, index < 0 ? n - 1 : index), m_card);
}

Table::Hit Table::hit(const QPointF &p) const
{
    for (int pile = 0; pile < m_rules->places.size(); ++pile) {
        const auto &cards = m_state.piles[pile];
        for (int i = cards.size() - 1; i >= 0; --i)
            if (QRectF(spot(pile, i), m_card).contains(p))
                return {pile, i};
        if (slot(pile).contains(p))
            return {pile, -1};
    }
    return {};
}

void Table::arrange(bool animate, qreal step)
{
    animate = animate && Options::now().animations;
    // long columns get closer
    m_squeeze.fill(1, m_rules->places.size());
    for (int pile = 0; pile < m_rules->places.size(); ++pile)
        if (m_rules->places[pile].kind == Kind::Tableau && m_state.piles[pile].size() > 1) {
            const qreal wide = spot(pile, m_state.piles[pile].size() - 1).y() - slot(pile).y();
            const qreal room = height() - m_margin - m_card.height() - slot(pile).y() - (m_rules->cards > 52 ? m_card.height() + m_margin * .7 : 0);
            if (wide > room && room > 0)
                m_squeeze[pile] = room / wide;
        }
    int order = 0;
    qreal wait = 0;
    for (int pile = 0; pile < m_rules->places.size(); ++pile)
        for (int i = 0; i < m_state.piles[pile].size(); ++i) {
            const auto &c = m_state.piles[pile][i];
            auto &s = m_sprites[c.id];
            const auto to = spot(pile, i);
            const bool turned = s.up != c.up;
            s.order = ++order;
            if (s.t < 1 ? s.to == to && !turned : s.at == to && !turned)
                continue;
            s.up = c.up;
            if (!animate) {
                s.at = s.to = to, s.t = 1, s.turn = 1, s.wait = 0;
                continue;
            }
            s.from = s.at, s.to = to, s.t = 0;
            s.length = qBound(.14, QLineF(s.from, to).length() / 2600 + .11, .30);
            s.wait = wait;
            wait += step;
            if (turned)
                s.turn = 0, s.length = qMax(s.length, .2);
        }
    run();
    update();
}

// ----- playing

void Table::deal(const QList<int> &deck, int suits, int score)
{
    m_party = false, m_over = false, m_flying.clear(), m_waiting.clear(), m_trail = {};
    m_before.clear(), m_hint = 0, m_drag = {}, m_dragging = false, m_key = m_picked = {};
    m_state.suits = suits, m_state.score = score;
    m_rules->deal(&m_state, deck);
    measure();
    // every card starts face down at the stock, or below the table
    const auto stock = m_rules->of(Kind::Stock);
    const QPointF start = stock.isEmpty() ? QPointF(width() / 2. - m_card.width() / 2, height() + 10) : slot(stock[0]).topLeft();
    for (auto &s : m_sprites)
        s = Sprite{.at = start, .from = start, .to = start};
    arrange(false);
    if (Options::now().animations) { // row by row, as a hand would deal
        const auto piles = m_rules->of(Kind::Tableau);
        int n = 0;
        for (int row = 0; row < 8; ++row)
            for (const int pile : piles)
                if (row < m_state.piles[pile].size()) {
                    auto &s = m_sprites[m_state.piles[pile][row].id];
                    s.from = s.at = start, s.t = 0, s.turn = s.up ? 0 : 1, s.length = .24, s.wait = n++ * (m_rules->cards > 52 ? .014 : .022);
                }
        run();
    }
    sound("game-card-deal");
    Q_EMIT changed();
}

void Table::restore(const State &s)
{
    m_before.clear(), m_over = false, m_party = false;
    m_state = s;
    measure();
    arrange(false);
    Q_EMIT changed();
}

void Table::change(const std::function<bool(State *)> &f, qreal step)
{
    State next = m_state;
    if (m_over || !f(&next))
        return;
    m_before << m_state;
    m_state = next;
    m_hint = 0, m_picked = {};
    arrange(true, step);
    m_check = true;
    Q_EMIT changed();
    if (!m_timer.isActive())
        afterwards();
}

void Table::apply(const Move &m)
{
    sound("game-card-place");
    change([&](State *s) {
        m_rules->move(s, m);
        if (freeCell) // cards that nobody needs any more go home
            for (bool more = true; more;) {
                more = false;
                for (int pile = 0; pile < m_rules->places.size(); ++pile) {
                    const auto h = m_rules->home(*s, pile);
                    if (h.to < 0)
                        continue;
                    const int id = s->piles[pile].last().id;
                    int low = 13;
                    for (const int i : m_rules->of(Kind::Foundation)) {
                        const auto &p = s->piles[i];
                        if (p.isEmpty() || s->red(p.last().id) != s->red(id))
                            low = qMin(low, int(p.size()));
                    }
                    int others = 0; // piles of the other colour that have begun
                    for (const int i : m_rules->of(Kind::Foundation))
                        others += !s->piles[i].isEmpty() && s->red(s->piles[i].last().id) != s->red(id);
                    if (s->rank(id) < 2 || (others == 2 && low >= s->rank(id)))
                        m_rules->move(s, h), more = true;
                }
            }
        return true;
    });
}

void Table::afterwards()
{
    if (!std::exchange(m_check, false) || m_over)
        return;
    if (m_rules->won(m_state)) {
        m_over = true;
        Q_EMIT won();
    } else if (m_rules->stuck(m_state))
        Q_EMIT stuck();
}

void Table::undo(bool costs)
{
    if (!canUndo())
        return;
    auto s = m_before.takeLast();
    if (costs)
        s.moves = m_state.moves + 1, --s.score;
    m_state = s;
    m_hint = 0, m_picked = {};
    sound("game-card");
    arrange(true);
    Q_EMIT changed();
}

void Table::sendHome()
{
    bool any = false;
    change([&](State *s) {
        for (bool more = true; more;) {
            more = false;
            for (int pile = 0; pile < m_rules->places.size(); ++pile)
                if (const auto h = m_rules->home(*s, pile); h.to >= 0)
                    m_rules->move(s, h), more = any = true;
        }
        return any;
    }, .05);
    if (any)
        sound("game-card-place");
}

void Table::showHint()
{
    if (m_over)
        return;
    const auto l = m_rules->hints(m_state);
    m_glows.clear(), m_glowTime = 0;
    const auto stock = m_rules->of(Kind::Stock);
    if (!l.isEmpty() && m_hint < l.size()) {
        const auto &m = l[m_hint++];
        const auto first = cardRect(m.from, m.index), last = cardRect(m.from, -1);
        m_glows << QPair<qreal, QRectF>{0, first.united(last)} << QPair<qreal, QRectF>{.7, cardRect(m.to, -1)};
    } else if (!stock.isEmpty() && (!m_state.piles[stock[0]].isEmpty() || (m_state.piles.size() > 1 && m_rules->cards == 52 && !m_state.piles[1].isEmpty() && !m_rules->stockEnded(m_state)))) {
        m_glows << QPair<qreal, QRectF>{0, cardRect(stock[0], -1)};
        m_hint = 0;
    } else if (l.isEmpty())
        Q_EMIT stuck();
    else {
        m_hint = 0;
        return showHint();
    }
    run();
}

// ----- movement

void Table::run()
{
    if (!m_timer.isActive()) {
        m_clock.start();
        m_timer.start(16, Qt::PreciseTimer, this);
    }
}

void Table::timerEvent(QTimerEvent *e)
{
    if (e->timerId() == m_settle.timerId()) {
        m_settle.stop();
        art.setSize(m_card, devicePixelRatioF());
        update();
    } else if (e->timerId() == m_timer.timerId())
        tick();
}

void Table::tick()
{
    const qreal dt = qMin(.05, m_clock.restart() / 1000.);
    bool more = false;
    for (auto &s : m_sprites) {
        if (s.t >= 1)
            continue;
        if (s.wait > 0) {
            s.wait -= dt, more = true;
            continue;
        }
        s.t = qMin(1., s.t + dt / s.length);
        const qreal k = 1 - std::pow(1 - s.t, 3);
        s.at = s.from + (s.to - s.from) * k;
        if (s.turn < 1)
            s.turn = s.t;
        if (s.t >= 1)
            s.at = s.to, s.turn = 1;
        more = more || s.t < 1;
    }
    if (!m_glows.isEmpty()) {
        m_glowTime += dt, more = true;
        if (m_glowTime > m_glows.last().first + .9)
            m_glows.clear();
    }
    if (m_party) {
        more = true;
        launch();
        const qreal h = height() - m_card.height();
        QPainter p(&m_trail);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        for (int part = 0; part < 2; ++part) // two steps per picture leave a dense trail
            for (auto &f : m_flying) {
                f.speed.ry() += 1500 * dt / 2;
                f.at += f.speed * dt / 2;
                if (f.at.y() > h)
                    f.at.setY(h), f.speed.setY(-f.speed.y() * .80);
                p.drawPixmap(f.at, art.face(m_state.suit(f.id), State::rank(f.id)));
            }
        m_flying.removeIf([&](const Flying &f) { return f.at.x() < -m_card.width() || f.at.x() > width(); });
        if (m_flying.isEmpty() && m_waiting.isEmpty()) {
            m_party = false;
            QTimer::singleShot(300, this, &Table::celebrated);
        }
    }
    update();
    if (!more) {
        m_timer.stop();
        afterwards();
    }
}

void Table::launch()
{
    m_nextLaunch -= .016;
    if (m_waiting.isEmpty() || (m_nextLaunch > 0 && !m_flying.isEmpty()))
        return;
    m_nextLaunch = .34;
    const int id = m_waiting.takeFirst();
    auto *r = QRandomGenerator::global();
    const qreal side = r->bounded(3) ? -1 : 1;
    m_flying << Flying{id, m_sprites[id].to, {side * (110 + r->bounded(330)), -r->bounded(320.)}};
    for (auto &p : m_state.piles)
        p.removeIf([&](const Card &c) { return c.id == id; });
}

void Table::celebrate()
{
    if (!Options::now().animations) {
        QTimer::singleShot(200, this, &Table::celebrated);
        return;
    }
    m_party = true, m_nextLaunch = 0;
    m_trail = QPixmap(size() * devicePixelRatioF());
    m_trail.setDevicePixelRatio(devicePixelRatioF());
    m_trail.fill(Qt::transparent);
    const auto home = m_rules->of(Kind::Foundation);
    for (int i = 0; i < 13; ++i)
        for (const int pile : home)
            if (const auto &p = m_state.piles[pile]; i < p.size())
                m_waiting << p[p.size() - 1 - i].id;
    if (m_waiting.size() > 52) // the second deck would take too long
        m_waiting.resize(52);
    run();
}

// ----- pointer and keys

void Table::mousePressEvent(QMouseEvent *e)
{
    m_keys = false, m_picked = {};
    if (m_party) {
        m_waiting.clear(), m_flying.clear();
        return;
    }
    if (m_over)
        return;
    if (e->button() == Qt::RightButton) {
        if (!m_dragging)
            sendHome();
        return;
    }
    if (e->button() != Qt::LeftButton)
        return;
    const auto h = hit(e->position());
    if (h.pile < 0)
        return;
    if (m_rules->places[h.pile].kind == Kind::Stock) {
        QString why;
        change([&](State *s) {
            const bool ok = m_rules->stock(s, &why);
            if (ok)
                sound("game-card");
            return ok;
        }, m_rules->cards > 52 ? .03 : .04);
        if (!why.isEmpty())
            Q_EMIT said(why);
        return;
    }
    if (h.index >= 0 && m_rules->canLift(m_state, h.pile, h.index)) {
        m_drag = h;
        m_press = m_pointer = e->position();
        m_grab = m_press - spot(h.pile, h.index);
    }
}

void Table::mouseMoveEvent(QMouseEvent *e)
{
    m_pointer = e->position();
    if (m_drag.pile < 0) {
        auto h = m_over ? Hit{} : hit(m_pointer);
        if (h.pile >= 0 && m_rules->places[h.pile].kind != Kind::Stock && (h.index < 0 || !m_rules->canLift(m_state, h.pile, h.index)))
            h = {};
        if (h != m_over_card)
            m_over_card = h, update();
        return;
    }
    if (!m_dragging && (m_pointer - m_press).manhattanLength() > 4) {
        m_dragging = true, m_over_card = {};
        sound("game-card");
    }
    if (!m_dragging)
        return;
    const auto &cards = m_state.piles[m_drag.pile];
    const QPointF first = m_pointer - m_grab;
    for (int i = m_drag.index; i < cards.size(); ++i) {
        auto &s = m_sprites[cards[i].id];
        s.at = first + QPointF(0, (i - m_drag.index) * m_card.height() * .245), s.t = 1, s.turn = 1;
    }
    // the pile that the card covers most
    m_target = -1;
    qreal best = 0;
    for (int to = 0; to < m_rules->places.size(); ++to) {
        if (to == m_drag.pile || m_rules->places[to].kind == Kind::Stock || !m_rules->canDrop(m_state, {m_drag.pile, m_drag.index, to}))
            continue;
        const auto r = cardRect(to, -1).adjusted(-6, -6, 6, 6) & QRectF(first, m_card);
        if (const qreal a = r.width() * r.height(); r.isValid() && a > best)
            best = a, m_target = to;
    }
    update();
}

void Table::letGo(bool drop)
{
    const auto d = std::exchange(m_drag, {});
    const bool dragged = std::exchange(m_dragging, false);
    const int to = std::exchange(m_target, -1);
    if (!dragged)
        return;
    // the cards slide from where they are now
    for (int i = d.index; i < m_state.piles[d.pile].size(); ++i) {
        auto &s = m_sprites[m_state.piles[d.pile][i].id];
        s.to = {-1, -1};
    }
    if (drop && to >= 0)
        apply({d.pile, d.index, to});
    else {
        sound("game-card-place");
        arrange(true);
    }
}
void Table::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton)
        letGo(true);
}
void Table::mouseDoubleClickEvent(QMouseEvent *e)
{
    const auto h = m_over || e->button() != Qt::LeftButton ? Hit{} : hit(e->position());
    if (h.pile < 0)
        return;
    if (m_rules->places[h.pile].kind == Kind::Stock || h.index != m_state.piles[h.pile].size() - 1)
        return mousePressEvent(e);
    auto m = m_rules->home(m_state, h.pile);
    if (m.to < 0 && freeCell && m_rules->places[h.pile].kind == Kind::Tableau && h.index >= 0)
        for (const int cell : m_rules->of(Kind::Cell))
            if (m_state.piles[cell].isEmpty()) {
                m.to = cell;
                break;
            }
    if (m.to >= 0)
        apply(m);
}
void Table::leaveEvent(QEvent *)
{
    if (m_over_card.pile >= 0)
        m_over_card = {}, update();
}
void Table::focusOutEvent(QFocusEvent *) { m_keys = false, letGo(false), update(); }

void Table::keyPressEvent(QKeyEvent *e)
{
    if (m_party) {
        m_waiting.clear(), m_flying.clear();
        return;
    }
    const int key = e->key(), n = m_rules->places.size();
    const auto top = [this](int pile) { return int(m_state.piles[pile].size()) - 1; };
    const bool arrow = key == Qt::Key_Left || key == Qt::Key_Right || key == Qt::Key_Up || key == Qt::Key_Down;
    if (m_over || (!arrow && key != Qt::Key_Return && key != Qt::Key_Enter && key != Qt::Key_Space && key != Qt::Key_Escape))
        return QWidget::keyPressEvent(e);
    if (key == Qt::Key_Escape) {
        m_picked = {}, letGo(false), update();
        return;
    }
    if (!m_keys || m_key.pile < 0) { // the first key only shows where we are
        m_keys = true;
        if (m_key.pile < 0)
            m_key = {m_rules->of(Kind::Tableau)[0], 0};
        m_key.index = top(m_key.pile);
        if (arrow)
            return update();
    }
    const auto &here = m_rules->places[m_key.pile];
    const auto nearest = [&](bool other, int side) { // in the same row, or in the other one
        int best = -1;
        qreal far = 1e9;
        for (int i = 0; i < n; ++i) {
            const auto &p = m_rules->places[i];
            if (i == m_key.pile || (p.row == here.row) == other || (side && (p.column - here.column) * side <= 0))
                continue;
            if (const qreal d = std::abs(p.column - here.column); d < far)
                far = d, best = i;
        }
        return best;
    };
    int to = -1;
    if (key == Qt::Key_Left || key == Qt::Key_Right)
        to = nearest(false, key == Qt::Key_Left ? -1 : 1);
    else if (key == Qt::Key_Up) {
        if (m_picked.pile < 0 && m_key.index > 0 && here.kind == Kind::Tableau && m_rules->canLift(m_state, m_key.pile, m_key.index - 1))
            --m_key.index;
        else
            to = nearest(true, 0);
    } else if (key == Qt::Key_Down) {
        if (m_key.index < top(m_key.pile))
            ++m_key.index;
        else
            to = nearest(true, 0);
    } else if (here.kind == Kind::Stock) {
        QString why;
        change([&](State *s) { return m_rules->stock(s, &why); }, .03);
        sound("game-card");
        if (!why.isEmpty())
            Q_EMIT said(why);
    } else if (m_picked.pile < 0) {
        if (m_key.index >= 0 && m_rules->canLift(m_state, m_key.pile, m_key.index))
            m_picked = m_key, sound("game-card");
    } else {
        const Move m{m_picked.pile, m_picked.index, m_key.pile};
        m_picked = {};
        if (m_rules->canDrop(m_state, m))
            apply(m), m_key.index = top(m_key.pile);
    }
    if (to >= 0)
        m_key = {to, top(to)};
    update();
}

// ----- drawing

void Table::resizeEvent(QResizeEvent *)
{
    measure();
    if (m_rules) {
        arrange(false);
        m_settle.start(m_card == art.size() ? 0 : 120, this);
    }
}

/// The soft shadow of a card, or of a column as high as @p r
void Table::shade(QPainter *p, const QRectF &r)
{
    const auto &x = art.shadow();
    const qreal d = CardArt::Shade, k = x.devicePixelRatio(), part = d + 10;
    const auto to = r.adjusted(-d + .5, -d + 1, d + .5, d + 1);
    const QSizeF all(x.width(), x.height());
    const auto slice = [&](qreal y, qreal h, qreal from, qreal of) { p->drawPixmap(QRectF(to.x(), to.y() + y, to.width(), h), x, QRectF(0, from * k, all.width(), of * k)); };
    slice(0, part, 0, part);
    slice(part, to.height() - 2 * part, part, all.height() / k - 2 * part);
    slice(to.height() - part, part, all.height() / k - part, part);
}

void Table::paintCard(QPainter *p, const Sprite &s, int id, bool lifted)
{
    const qreal k = std::abs(std::cos(M_PI * s.turn));
    const bool up = s.turn > .5 ? s.up : !s.up;
    const auto &x = up ? art.face(m_state.suit(id), State::rank(id)) : art.reverse();
    const QRectF r(s.at + (lifted ? QPointF(-2, -3) : QPointF()), m_card);
    if (lifted) {
        p->setOpacity(.8);
        p->drawPixmap(r.adjusted(-CardArt::Shade - 2, -CardArt::Shade, CardArt::Shade + 6, CardArt::Shade + 9), art.shadow(), QRectF(art.shadow().rect()));
        p->setOpacity(1);
    }
    if (k > .999)
        return m_card == art.size() ? p->drawPixmap(r.topLeft(), x) : p->drawPixmap(r, x, QRectF(x.rect()));
    const qreal w = qMax(1., r.width() * k);
    p->drawPixmap(QRectF(r.center().x() - w / 2, r.y(), w, r.height()), x, QRectF(x.rect()));
}

void Table::glow(QPainter *p, const QRectF &r, qreal strength) const
{
    p->save();
    p->setBrush(Qt::NoBrush);
    for (int i = 6; i > 0; --i) {
        p->setPen(QPen(QColor(150, 225, 255, qRound(34 * strength)), i * 2));
        p->drawRoundedRect(r, 5, 5);
    }
    p->setPen(QPen(QColor(235, 250, 255, qRound(240 * strength)), 1.8));
    p->drawRoundedRect(r, 5, 5);
    p->restore();
}

void Table::paintEvent(QPaintEvent *)
{
    if (!m_rules)
        return;
    if (art.size().isEmpty())
        art.setSize(m_card, devicePixelRatioF());
    QPainter p(this);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    p.drawPixmap(0, 0, art.ground(size()));
    // empty places
    for (int pile = 0; pile < m_rules->places.size(); ++pile) {
        const auto kind = m_rules->places[pile].kind;
        const auto r = slot(pile).adjusted(1, 1, -1, -1);
        if (kind == Kind::Waste || (kind == Kind::Foundation && m_rules->cards > 52))
            continue;
        p.setPen(QPen(QColor(255, 255, 255, kind == Kind::Tableau ? 26 : 62), 1.5));
        p.setBrush(QColor(0, 0, 0, kind == Kind::Tableau ? 14 : 30));
        p.drawRoundedRect(r, 5, 5);
        if (kind == Kind::Foundation) {
            p.setPen(QColor(255, 255, 255, 44));
            QFont f = font();
            f.setPixelSize(qMax(8, qRound(r.height() * .3)));
            p.setFont(f);
            p.drawText(r, Qt::AlignCenter, "A");
        } else if (kind == Kind::Stock && m_rules->cards == 52) { // turn the waste over, or not any more
            const qreal d = r.width() * .24;
            const bool ended = m_rules->stockEnded(m_state);
            p.setPen(QPen(ended ? QColor(255, 120, 110, 170) : QColor(255, 255, 255, 120), r.width() * .055, Qt::SolidLine, Qt::RoundCap));
            p.setBrush(Qt::NoBrush);
            if (ended)
                p.drawLine(r.center() - QPointF(d, d), r.center() + QPointF(d, d)), p.drawLine(r.center() - QPointF(d, -d), r.center() + QPointF(d, -d));
            else
                p.drawEllipse(r.center(), d, d);
        }
    }
    if (m_party) {
        for (const int pile : m_rules->of(Kind::Foundation))
            if (const auto &c = m_state.piles[pile]; !c.isEmpty())
                paintCard(&p, m_sprites[c.last().id], c.last().id);
        p.drawPixmap(0, 0, m_trail);
        return;
    }
    // the cards that lie still
    QList<std::pair<int, int>> moving; // order, id
    for (int pile = 0; pile < m_rules->places.size(); ++pile) {
        const auto &cards = m_state.piles[pile];
        const auto kind = m_rules->places[pile].kind;
        QPointF last(-1, -1);
        for (int i = 0; i < cards.size(); ++i) {
            const auto &s = m_sprites[cards[i].id];
            if (m_dragging && pile == m_drag.pile && i >= m_drag.index)
                break;
            if (s.t < 1) {
                moving << std::pair{s.order, cards[i].id};
                continue;
            }
            bool covered = false; // by a card that lies still
            if (kind != Kind::Tableau)
                for (int j = i + 1; j < cards.size() && !covered; ++j)
                    covered = m_sprites[cards[j].id].t >= 1 && m_sprites[cards[j].id].at == s.at && !(m_dragging && pile == m_drag.pile && j >= m_drag.index);
            if (covered)
                continue;
            if (kind == Kind::Tableau) { // one shadow for the whole column, it would get too dark otherwise
                if (last.y() < 0) {
                    qreal bottom = s.at.y();
                    for (int j = i; j < cards.size(); ++j)
                        if (m_sprites[cards[j].id].t >= 1 && !(m_dragging && pile == m_drag.pile && j >= m_drag.index))
                            bottom = m_sprites[cards[j].id].at.y();
                    shade(&p, QRectF(s.at, QPointF(s.at.x() + m_card.width(), bottom + m_card.height())));
                }
            } else if (s.at != last)
                shade(&p, QRectF(s.at, m_card));
            last = s.at;
            paintCard(&p, s, cards[i].id);
        }
    }
    const auto run = [&](const Hit &h) { return cardRect(h.pile, h.index).united(cardRect(h.pile, -1)); };
    if (m_over_card.pile >= 0 && !m_timer.isActive() && (m_over_card.index >= 0 || m_state.piles[m_over_card.pile].isEmpty())) {
        p.setPen(QPen(QColor(150, 220, 255, 150), 2));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(run(m_over_card).adjusted(1, 1, -1, -1), 5, 5);
    }
    if (m_picked.pile >= 0)
        glow(&p, run(m_picked));
    if (m_keys && m_key.pile >= 0 && hasFocus()) {
        p.setPen(QPen(QColor(255, 230, 120), 2.4));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(run({m_key.pile, qMin(m_key.index, int(m_state.piles[m_key.pile].size()) - 1)}).adjusted(-2, -2, 2, 2), 6, 6);
    }
    for (const auto &[from, r] : std::as_const(m_glows))
        if (const qreal t = m_glowTime - from; t > 0 && t < .9)
            glow(&p, r, std::sin(M_PI * t / .9));
    std::sort(moving.begin(), moving.end());
    for (const auto &[order, id] : moving)
        paintCard(&p, m_sprites[id], id);
    if (m_dragging) {
        if (m_target >= 0)
            glow(&p, cardRect(m_target, -1), .9);
        const auto &cards = m_state.piles[m_drag.pile];
        for (int i = m_drag.index; i < cards.size(); ++i)
            paintCard(&p, m_sprites[cards[i].id], cards[i].id, true);
    }
}
}
