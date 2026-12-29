// SPDX-License-Identifier: GPL-2.0-or-later
// The table of the card games: draws, moves and turns the cards
#pragma once
#include "cards.h"
#include "rules.h"
#include <QBasicTimer>
#include <QElapsedTimer>
#include <QWidget>

namespace Games
{
class Table : public QWidget
{
    Q_OBJECT
public:
    explicit Table(QWidget *parent = nullptr);
    CardArt art;
    void setRules(const Rules *r);
    void deal(const QList<int> &deck, int suits, int score);
    void restore(const State &s);
    const State &state() const { return m_state; }
    void addScore(int points) { m_state.score = qMax(0, m_state.score + points); }
    bool canUndo() const { return !m_before.isEmpty() && !m_over; }
    void undo(bool costs);
    void showHint();
    void sendHome();       ///< every card that fits
    void celebrate();      ///< the cards jump off the table; ends with celebrated()
    void setOver(bool on) { m_over = on; }
    bool freeCell = false; ///< a double click may also use a cell, and cards go home on their own
    QSize sizeHint() const override { return {780, 560}; }
    QSize minimumSizeHint() const override { return {420, 300}; }

Q_SIGNALS:
    void changed();
    void won();
    void stuck();
    void celebrated();
    void said(const QString &text);

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *) override;
    void keyPressEvent(QKeyEvent *e) override;
    void focusOutEvent(QFocusEvent *) override;
    void timerEvent(QTimerEvent *e) override;

private:
    struct Sprite {
        QPointF at, from, to;
        qreal t = 1, wait = 0, length = .2, turn = 1; ///< turn goes from 0 to 1 while the card turns over
        bool up = false;
        int order = 0;
    };
    struct Hit {
        int pile = -1, index = -1;
        bool operator==(const Hit &) const = default;
    };
    struct Flying {
        int id;
        QPointF at, speed;
    };
    void measure();
    QRectF slot(int pile) const;
    QPointF spot(int pile, int index) const;
    QRectF cardRect(int pile, int index) const; ///< the last card or the empty place with index -1
    Hit hit(const QPointF &p) const;
    void arrange(bool animate, qreal step = 0); ///< sends every card to its place, one every step seconds
    void apply(const Move &m);
    void change(const std::function<bool(State *)> &f, qreal step = 0); ///< one step for Undo
    void afterwards();
    void letGo(bool drop);
    void paintCard(QPainter *p, const Sprite &s, int id, bool lifted = false);
    void shade(QPainter *p, const QRectF &r);
    void glow(QPainter *p, const QRectF &r, qreal strength = 1) const;
    void tick();
    void launch();
    void run();

    const Rules *m_rules = nullptr;
    State m_state;
    QList<State> m_before;
    QList<Sprite> m_sprites;
    QSizeF m_card;
    qreal m_left = 0, m_step = 0, m_margin = 12;
    QList<qreal> m_squeeze;
    Hit m_over_card, m_key{-1, -1}, m_picked;
    bool m_keys = false, m_over = false, m_check = false;
    // dragging
    Hit m_drag;
    QPointF m_press, m_grab, m_pointer;
    bool m_dragging = false;
    int m_target = -1;
    // hints
    QList<QPair<qreal, QRectF>> m_glows;
    qreal m_glowTime = 0;
    int m_hint = 0;
    // the end
    QList<Flying> m_flying;
    QList<int> m_waiting;
    QPixmap m_trail;
    qreal m_nextLaunch = 0;
    bool m_party = false;
    QBasicTimer m_timer, m_settle;
    QElapsedTimer m_clock;
};
}
