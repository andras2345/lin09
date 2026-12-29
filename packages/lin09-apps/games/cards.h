// SPDX-License-Identifier: GPL-2.0-or-later
// Pictures of playing cards and of the table under them
#pragma once
#include <QHash>
#include <QPainterPath>
#include <QPixmap>
#include <functional>

namespace Games
{
enum Suit { Spades, Hearts, Clubs, Diamonds };

class CardArt
{
public:
    static const QStringList decks, backs, tables;
    int deck = 0, back = 0, table = 0;

    void setSize(const QSizeF &card, qreal scale); ///< of the screen
    void forget() { m_faces.clear(), m_back = {}, m_ground = {}; }
    const QPixmap &face(int suit, int rank); ///< rank 0 is the ace
    const QPixmap &reverse();
    const QPixmap &shadow();
    const QPixmap &ground(const QSize &size);
    static constexpr qreal Shade = 6; ///< the shadow reaches this far around the card
    QSizeF size() const { return m_size; }
    static void paintPip(QPainter *p, int suit, const QRectF &r, bool fourColors = false, bool dark = false);

private:
    QPixmap make(const std::function<void(QPainter *)> &paint) const; ///< paints on a card of 100 x 140
    void paintFace(QPainter *p, int suit, int rank) const;
    void paintBack(QPainter *p) const;
    QSizeF m_size;
    qreal m_scale = 1;
    QHash<int, QPixmap> m_faces;
    QPixmap m_back, m_shadow, m_ground;
};
}
