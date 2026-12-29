// SPDX-License-Identifier: GPL-2.0-or-later
// Lin09's glass: the colour the user picked, and the painting that window frames, taskbar and apps share.
#pragma once
#include <QColor>
#include <QFont>
#include <QImage>
#include <QObject>
#include <QPainterPath>
#include <memory>

class QPainter;
#define LIN09GLASS_EXPORT __attribute__((visibility("default")))

namespace Lin09
{

/// The "Window Color" settings, shared by everything. Follows changes while the program runs.
class LIN09GLASS_EXPORT Glass : public QObject
{
    Q_OBJECT
public:
    static Glass *self();
    QColor color() const { return m_color; }     ///< the colour that was picked, without transparency
    int intensity() const { return m_intensity; } ///< 0 to 100
    bool transparent() const { return m_transparent; }
    bool shadows() const { return m_shadows; } ///< under windows
    QColor tint(bool active = true) const;       ///< the colour to lay over the blurred background
    void reload();
Q_SIGNALS:
    void changed();

private:
    Glass();
    ~Glass() override;
    class Private;
    std::unique_ptr<Private> d;
    QColor m_color;
    int m_intensity = 45;
    bool m_transparent = true;
    bool m_shadows = true;
};

/// Tint, light streaks and gloss for the area of @p shape. @p frame is the window or bar that the light belongs to.
LIN09GLASS_EXPORT void paintGlass(QPainter *p, const QPainterPath &shape, const QRectF &frame, bool active, qreal gloss = 60);

struct FrameOptions {
    bool active = true;
    bool maximized = false;
    qreal radius = 7;
    qreal pixel = 1;            ///< size of one screen pixel
    bool clientEdge = true;     ///< line around the contents
    qreal glassTop = 0;         ///< part of the contents at the top that is glass too, painted by the app itself
};
/// The whole window frame around @p client.
LIN09GLASS_EXPORT void paintFrame(QPainter *p, const QRectF &frame, const QRectF &client, const FrameOptions &o);

enum class CaptionButton { Minimize, Maximize, Restore, Close, Help };
struct CaptionButtonState {
    qreal hover = 0; ///< 0 to 1
    bool pressed = false;
    bool enabled = true;
    bool active = true; ///< of the window
    bool first = false; ///< at the left end of the group
    bool last = false;  ///< at the right end
};
LIN09GLASS_EXPORT void paintCaptionButton(QPainter *p, const QRectF &r, CaptionButton type, const CaptionButtonState &s);
LIN09GLASS_EXPORT void paintCaptionGlow(QPainter *p, const QRectF &r, CaptionButton type, qreal strength);

/// Text with the soft white light behind it that makes it readable on glass.
LIN09GLASS_EXPORT void paintGlowText(QPainter *p, const QRectF &r, const QString &text, int flags, const QColor &color, qreal glow, qreal scale);

/// Shadow around a window; @p margin is how far it reaches, @p radius belongs to the corners of the window.
LIN09GLASS_EXPORT QImage windowShadow(bool active, int margin, int corner, qreal radius);

/// The shadow around a window that a program paints on a surface of its own
LIN09GLASS_EXPORT void paintShadow(QPainter *p, const QRect &window, qreal radius);

/// One round navigation button (back, forward), as in the file manager and the media player.
LIN09GLASS_EXPORT void paintOrb(QPainter *p, const QRectF &r, bool enabled, qreal hover, bool pressed);
LIN09GLASS_EXPORT QPainterPath arrowPath(const QRectF &r, bool left);

}
