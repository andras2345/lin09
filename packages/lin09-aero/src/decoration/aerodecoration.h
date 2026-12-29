// SPDX-License-Identifier: GPL-2.0-or-later
// Lin09's window frame: glass borders, the three caption buttons, glowing title.
#pragma once
#include "glass.h"
#include <KDecoration3/Decoration>
#include <KDecoration3/DecorationButton>
#include <QElapsedTimer>
#include <QVariantAnimation>

namespace Lin09
{

/// What an app of Lin09 tells the frame about itself, see lin09-apps/lib/window.cpp.
/// It arrives as the object path of the window's menu: /org/lin09/window/<id>/g<height>/t<0|1>/i<0|1>/c/b<0|1>/q<letters>
struct WindowHints {
    qreal glassTop = 0;   ///< height of the glass that the app paints itself at the top
    bool title = true;    ///< the title is shown in the frame
    bool icon = true;
    QString quick;        ///< buttons in the title bar: s save, u undo, r redo; capital letters are enabled
    bool closeOnly = false; ///< small windows: no Minimize and Maximize
    enum { NoBack, BackOff, BackOn } back = NoBack; ///< the round button of a wizard, left of the title
    bool operator==(const WindowHints &) const = default;
};

class Decoration : public KDecoration3::Decoration
{
    Q_OBJECT
public:
    explicit Decoration(QObject *parent = nullptr, const QVariantList &args = {});
    ~Decoration() override;
    bool init() override;
    void paint(QPainter *painter, const QRectF &repaintArea) override;

    qreal titleHeight() const;
    QRectF titleStrip() const { return QRectF(0, 0, size().width(), titleHeight()); } ///< all that is seen of the title bar
    qreal buttonTop() const;
    bool maximized() const;
    qreal pixel() const;
    const WindowHints &hints() const { return m_hints; }

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void hoverMoveEvent(QHoverEvent *event) override;
    void hoverLeaveEvent(QHoverEvent *event) override;

private:
    void updateBorders();
    void updateLayout();
    void updateShadow();
    void readHints();
    void createButtons();
    bool closeOnly() const; ///< a small window: neither Minimize nor Maximize
    static constexpr int BackButton = 100; ///< stands for the round button in quickAt()
    int quickAt(const QPointF &pos) const;
    QRectF quickRect(int i) const;
    QRectF backRect() const;

    QList<KDecoration3::DecorationButton *> m_buttons;
    KDecoration3::DecorationButton *m_menu = nullptr;
    QMetaObject::Connection m_modalLink;
    WindowHints m_hints;
    int m_quickHover = -1, m_quickPressed = -1;
    QElapsedTimer m_pressed;
    qreal m_active = 1; ///< 0 to 1, fades when the window gets or loses the focus
    QVariantAnimation *m_fade;
};

class Button : public KDecoration3::DecorationButton
{
    Q_OBJECT
public:
    Button(KDecoration3::DecorationButtonType type, Decoration *decoration, QObject *parent);
    void paint(QPainter *painter, const QRectF &repaintArea) override;
    QRectF visual() const; ///< the part that is painted, the area for the pointer is larger
    CaptionButton look() const;
    bool first = false, last = false;
    qreal hover = 0;

private:
    QVariantAnimation *m_fade;
};

}
