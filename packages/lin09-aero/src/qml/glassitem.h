// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "glass.h"
#include <QPointer>
#include <QQuickPaintedItem>
#include <qqmlregistration.h>

/// The "Window Color" for QML
class GlassSettings : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QColor color READ color NOTIFY changed)
    Q_PROPERTY(QColor tint READ tint NOTIFY changed)
    Q_PROPERTY(int intensity READ intensity NOTIFY changed)
    Q_PROPERTY(bool transparent READ transparent NOTIFY changed)
public:
    explicit GlassSettings(QObject *parent = nullptr);
    QColor color() const { return Lin09::Glass::self()->color(); }
    QColor tint() const { return Lin09::Glass::self()->tint(true); }
    int intensity() const { return Lin09::Glass::self()->intensity(); }
    bool transparent() const { return Lin09::Glass::self()->transparent(); }
Q_SIGNALS:
    void changed();
};

/// A sheet of glass. With blur, the window behind it is blurred in the same shape.
class Glass : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(qreal radius MEMBER m_radius WRITE setRadius NOTIFY looksChanged)
    Q_PROPERTY(bool squareTop MEMBER m_squareTop NOTIFY looksChanged)
    Q_PROPERTY(bool squareBottom MEMBER m_squareBottom NOTIFY looksChanged)
    Q_PROPERTY(bool active MEMBER m_active NOTIFY looksChanged)
    Q_PROPERTY(bool outline MEMBER m_outline NOTIFY looksChanged)
    Q_PROPERTY(bool blur MEMBER m_blur NOTIFY looksChanged)
    Q_PROPERTY(QString kind MEMBER m_kind NOTIFY looksChanged) ///< window, taskbar, menu
    Q_PROPERTY(QRectF hole MEMBER m_hole NOTIFY looksChanged)  ///< an opaque part (contents), only gets a line around it
public:
    explicit Glass(QQuickItem *parent = nullptr);
    ~Glass() override;
    void paint(QPainter *p) override;
    void setRadius(qreal r);
    QPainterPath shape(const QRectF &r, qreal radius) const;
    bool blur() const { return m_blur && isVisible() && Lin09::Glass::self()->transparent(); }
    qreal radius() const { return m_radius; }
Q_SIGNALS:
    void looksChanged();

protected:
    void itemChange(ItemChange change, const ItemChangeData &data) override;

private:
    qreal m_radius = 7;
    bool m_squareTop = false, m_squareBottom = false, m_active = true, m_outline = true, m_blur = false;
    QString m_kind = QStringLiteral("window");
    QRectF m_hole;
    QPointer<QObject> m_blurrer;
};

/// Text with the soft light behind it
class GlowText : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString text MEMBER m_text NOTIFY looksChanged)
    Q_PROPERTY(QFont font MEMBER m_font NOTIFY looksChanged)
    Q_PROPERTY(QColor color MEMBER m_color NOTIFY looksChanged)
    Q_PROPERTY(qreal glow MEMBER m_glow NOTIFY looksChanged)
    Q_PROPERTY(bool centered MEMBER m_centered NOTIFY looksChanged)
public:
    explicit GlowText(QQuickItem *parent = nullptr);
    void paint(QPainter *p) override;
Q_SIGNALS:
    void looksChanged();

private:
    void measure();
    QString m_text;
    QFont m_font;
    QColor m_color = Qt::black;
    qreal m_glow = 1;
    bool m_centered = false;
};

/// The caption buttons, for thumbnails and gadgets
class CaptionButtonItem : public QQuickPaintedItem
{
    Q_OBJECT
    QML_NAMED_ELEMENT(CaptionButton)
    Q_PROPERTY(QString type MEMBER m_type NOTIFY looksChanged) ///< close, minimize, maximize
    Q_PROPERTY(qreal hover MEMBER m_hover NOTIFY looksChanged)
    Q_PROPERTY(bool pressed MEMBER m_pressed NOTIFY looksChanged)
public:
    explicit CaptionButtonItem(QQuickItem *parent = nullptr);
    void paint(QPainter *p) override;
Q_SIGNALS:
    void looksChanged();

private:
    QString m_type = QStringLiteral("close");
    qreal m_hover = 0;
    bool m_pressed = false;
};
