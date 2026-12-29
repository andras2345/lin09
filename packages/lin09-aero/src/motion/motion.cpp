// SPDX-License-Identifier: GPL-2.0-or-later
// The movements of windows, after Windows 7.
//
// - A window that opens comes nearer, straightens up from its lower edge and fades in: fast at first, with a soft end.
// - A window that closes keeps its size. Its upper edge falls back while it fades out, slowly at first.
// - A minimized window shrinks onto its button on the taskbar, turning a little, and fades from the start. Restoring takes
//   the same way back.
// - A window that is maximized, restored or snapped to an edge stretches from the old place to the new one. A window that is
//   being dragged never does: it stays right below the pointer.
// - "Show desktop" lets all windows fall back at once.
//
// The windows are sheets in a space with depth, so one edge gets shorter than the other when they lean. The glass of the frame
// stays blurred on the way.
//
// The numbers come from measuring a recording of Windows 7 picture by picture (docs/NOTES.md).
#include <QHash>
#include <QMatrix4x4>
#include <chrono>
#include <cmath>
#include <map>
#include <optional>

#include "core/renderviewport.h"
#include "cursor.h"
#include "cursorsource.h"
#include "effect/effect.h"
#include "effect/effecthandler.h"
#include "effect/effectwindow.h"
#include "effect/offscreeneffect.h"
#include "effect/timeline.h"
#include "options.h"
#include "scene/scene.h"
#include "scene/windowitem.h"
#include "window.h"

using namespace std::chrono_literals;

namespace KWin
{
class WindowMotion : public OffscreenEffect
{
    Q_OBJECT
public:
    WindowMotion()
    {
        connect(effects, &EffectsHandler::windowAdded, this, [this](EffectWindow *w) {
            watch(w);
            if (moves(w) && w->isVisible() && !grabbed(w, WindowAddedGrabRole))
                start(w, Open);
        });
        connect(effects, &EffectsHandler::windowClosed, this, [this](EffectWindow *w) {
            if (moves(w) && w->isVisible() && !w->skipsCloseAnimation() && !grabbed(w, WindowClosedGrabRole))
                start(w, Close);
            else
                stop(w);
        });
        connect(effects, &EffectsHandler::windowDeleted, this, [this](EffectWindow *w) {
            m_motions.erase(w);
            m_places.remove(w);
        });
        connect(effects, &EffectsHandler::windowDataChanged, this, [this](EffectWindow *w, int role) {
            const auto i = m_motions.find(w);
            if (i != m_motions.end() && ((role == WindowAddedGrabRole && i->second.kind == Open) || (role == WindowClosedGrabRole && i->second.kind == Close)) && grabbed(w, role))
                stop(w);
        });
        connect(effects, &EffectsHandler::showingDesktopChanged, this, &WindowMotion::showDesktop);
        const auto windows = effects->stackingOrder();
        for (auto *w : windows)
            watch(w);
    }
    ~WindowMotion() override { allowSnapping(true); }
    static bool supported() { return effects->isOpenGLCompositing() && effects->animationsSupported(); }
    bool isActive() const override { return !m_motions.empty(); }
    int requestedEffectChainPosition() const override { return 50; } // after the blur, so that it paints the glass first

    void prePaintScreen(ScreenPrePaintData &data) override
    {
        data.mask |= PAINT_SCREEN_WITH_TRANSFORMED_WINDOWS;
        effects->prePaintScreen(data);
    }
    void prePaintWindow(RenderView *view, EffectWindow *w, WindowPrePaintData &data) override
    {
        if (const auto i = m_motions.find(w); i != m_motions.end()) {
            i->second.time.advance(view);
            data.setTransformed();
        }
        effects->prePaintWindow(view, w, data);
    }
    bool paintWindow(const RenderTarget &target, const RenderViewport &viewport, EffectWindow *w, int mask, const Region &region, WindowPaintData &data) override
    {
        if (const auto i = m_motions.find(w); i != m_motions.end()) {
            // the blur knows only upright rectangles, so it gets the one that fits best
            const Pose p = pose(w, i->second);
            data *= QVector2D(p.fit.width() / w->width(), p.fit.height() / w->height());
            data += p.fit.topLeft();
            data.multiplyOpacity(p.opacity);
        }
        // KWin clips a window that is painted without limits as if it had its full size, and cuts parts of a smaller one off
        const Region screen(viewport.deviceRect());
        return effects->paintWindow(target, viewport, w, mask, region == Region::infinite() ? screen : region, data);
    }
    void postPaintScreen() override
    {
        for (auto i = m_motions.begin(); i != m_motions.end();) {
            auto *w = i->first;
            ++i; // stop() removes it
            if (const auto m = m_motions.find(w); m->second.time.done())
                stop(w);
        }
        effects->addRepaintFull();
        effects->postPaintScreen();
    }

protected:
    /// Bends the picture of the window into its place in the space
    void apply(EffectWindow *w, int, WindowPaintData &, WindowQuadList &quads) override
    {
        const auto i = m_motions.find(w);
        if (i == m_motions.end())
            return;
        const Pose p = pose(w, i->second);
        const qreal sx = p.fit.width() / w->width(), sy = p.fit.height() / w->height();
        quads = quads.makeRegularGrid(8, 16);
        for (auto &quad : quads)
            for (int c = 0; c < 4; ++c) {
                const QPointF to = p.map({quad[c].x(), quad[c].y()});
                // the scene still applies the rectangle from paintWindow()
                quad[c].setX((to.x() - p.fit.x()) / sx);
                quad[c].setY((to.y() - p.fit.y()) / sy);
            }
    }

private:
    enum Kind { Open, Close, Minimize, Hide, Resize };
    struct Motion {
        Kind kind;
        TimeLine time;
        bool arrives = false; ///< it began as a window that comes, not as one that goes
        RectF from; ///< for Resize: where the window was
        EffectWindowDeletedRef closed;
        EffectWindowVisibleRef visible;
        ItemEffect item;
    };
    /// Where a window is at one moment. Points are relative to its upper left corner.
    ///
    /// The window is a sheet of the size 1 x 1, seen from the distance 1. So it looks the same whatever its size is.
    struct Pose {
        QSizeF size;                       ///< of the window
        QRectF flat;                       ///< where it would be without the turn
        QPointF hold;                      ///< the point of the sheet that it turns around, from 0,0 to 1,1
        qreal lean = 0, yaw = 0, roll = 0; ///< degrees; with a lean above 0 the upper edge goes back
        qreal opacity = 1;
        QRectF fit; ///< the upright rectangle nearest to it
        QPointF map(const QPointF &p) const
        {
            const auto turn = [](qreal &a, qreal &b, qreal degrees) {
                const qreal s = std::sin(degrees * M_PI / 180), c = std::cos(degrees * M_PI / 180);
                const qreal was = a;
                a = was * c - b * s;
                b = was * s + b * c;
            };
            qreal x = p.x() / size.width() - hold.x(), y = p.y() / size.height() - hold.y(), z = 0;
            turn(x, y, roll);
            turn(y, z, lean);
            turn(z, x, yaw);
            const qreal near = 1 / (1 - z);
            const QPointF middle(size.width() / 2, size.height() / 2);
            const QPointF at((x + hold.x()) * flat.width(), (y + hold.y()) * flat.height());
            return flat.topLeft() + middle + (at - middle) * near;
        }
    };
    /// A minimized window ends as a small picture on the inner edge of its button
    static QRectF onButton(EffectWindow *w)
    {
        const QRectF frame = w->frameGeometry(), screen = w->screen()->geometryF();
        QRectF button = w->iconGeometry();
        if (button.isEmpty()) // it has none, so it leaves at the lower edge
            button = QRectF(frame.center().x() - 60, screen.bottom() - 40, 120, 40);
        const qreal width = std::min(button.width() * .6, frame.width() * .6);
        QRectF end(0, 0, width, width * frame.height() / frame.width());
        const qreal below = screen.bottom() - button.bottom(), above = button.top() - screen.top();
        const qreal left = button.left() - screen.left(), right = screen.right() - button.right();
        const qreal nearest = std::min({below, above, left, right});
        end.moveCenter(button.center());
        if (nearest == below)
            end.moveBottomLeft({button.left() + width * .3, button.top()});
        else if (nearest == above)
            end.moveTopLeft({button.left() + width * .3, button.bottom()});
        else if (nearest == left)
            end.moveLeft(button.right());
        else
            end.moveRight(button.left());
        return end.translated(-frame.topLeft());
    }

    static Pose pose(EffectWindow *w, const Motion &m)
    {
        const auto between = [](qreal a, qreal b, qreal t) { return a + (b - a) * t; };
        const qreal t = m.time.value(); // 0: as usual, 1: gone
        Pose p;
        p.size = QSizeF(w->width(), w->height());
        p.flat = QRectF({}, p.size);
        const auto open = [&] {
            const QSizeF size = p.size * (1 - .092 * t);
            p.flat = QRectF({(p.size.width() - size.width()) / 2, (p.size.height() - size.height()) / 2 - p.size.height() * .015 * t}, size);
            p.hold = {.5, .5};
            p.lean = -3.1 * t;
            p.opacity = 1 - std::pow(t, 1.3);
        };
        const auto close = [&] {
            p.hold = {0, 1};
            p.lean = 5 * t;
            p.yaw = 2.4 * t;
            p.opacity = 1 - t;
        };
        switch (m.kind) {
        case Open:
            open();
            break;
        case Close:
            close();
            break;
        case Hide:
            m.arrives ? open() : close();
            break;
        case Minimize: {
            const QRectF end = onButton(w);
            p.flat = QRectF(end.x() * t, end.y() * t, between(p.size.width(), end.width(), t), between(p.size.height(), end.height(), t));
            p.hold = {0, 1};
            p.lean = 5 * t;
            p.yaw = 8 * t;
            p.roll = -4 * t;
            p.opacity = .85 * (1 - t);
            break;
        }
        case Resize: {
            const QRectF from = QRectF(m.from).translated(-w->pos());
            p.fit = QRectF(from.x() * t, from.y() * t, between(p.size.width(), from.width(), t), between(p.size.height(), from.height(), t));
            return p;
        }
        }
        const QPointF a = p.map({0, 0}), b = p.map({p.size.width(), 0}), c = p.map({0, p.size.height()}), d = p.map({p.size.width(), p.size.height()});
        const qreal left = (a.x() + c.x()) / 2, right = (b.x() + d.x()) / 2;
        const qreal top = (a.y() + b.y()) / 2, bottom = (c.y() + d.y()) / 2;
        p.fit = QRectF(left, top, std::max(1., right - left), std::max(1., bottom - top));
        return p;
    }

    struct Course {
        std::chrono::milliseconds duration;
        QEasingCurve curve; ///< from the time (1: at the start of a movement that arrives) to the way that is left
    };
    static Course course(Kind kind, bool arrives)
    {
        const auto own = [](QEasingCurve::EasingFunction f) {
            QEasingCurve curve;
            curve.setCustomType(f);
            return curve;
        };
        if (kind == Resize)
            return {250ms, QEasingCurve::InCubic};
        if (kind == Minimize)
            return {250ms, arrives ? own([](qreal t) { return std::sqrt(std::clamp(t, 0., 1.)); }) : QEasingCurve(QEasingCurve::Linear)};
        if (arrives) // it halves the rest again and again
            return {300ms, own([](qreal t) { return std::expm1(1.5 * std::clamp(t, 0., 1.)) / std::expm1(1.5); })};
        return {150ms, QEasingCurve::InQuad};
    }

    void start(EffectWindow *w, Kind kind, bool back = false, const RectF &from = {})
    {
        if (effects->activeFullScreenEffect() || w->width() < 1 || w->height() < 1)
            return stop(w);
        auto i = m_motions.find(w);
        // on the way it only turns round
        if (i != m_motions.end() && i->second.kind == kind && kind != Resize && i->second.time.running()) {
            const auto direction = back ? TimeLine::Backward : TimeLine::Forward;
            if (i->second.time.direction() != direction)
                i->second.time.toggleDirection();
            return;
        }
        stop(w);
        Motion &m = m_motions[w];
        m.kind = kind;
        m.from = from;
        m.item = ItemEffect(w->windowItem());
        if (kind == Close)
            m.closed = EffectWindowDeletedRef(w);
        if (kind == Minimize || kind == Hide)
            m.visible = EffectWindowVisibleRef(w, kind == Minimize ? EffectWindow::PAINT_DISABLED_BY_MINIMIZE : EffectWindow::PAINT_DISABLED);
        m.arrives = back || kind == Open;
        const Course c = course(kind, m.arrives);
        m.time.setDuration(animationTime(c.duration));
        m.time.setDirection(m.arrives || kind == Resize ? TimeLine::Backward : TimeLine::Forward);
        m.time.setEasingCurve(c.curve);
        w->setData(WindowForceBlurRole, QVariant(true));
        if (kind != Resize)
            redirect(w);
        effects->addRepaintFull();
    }
    void stop(EffectWindow *w)
    {
        const auto i = m_motions.find(w);
        if (i == m_motions.end())
            return;
        const bool bent = i->second.kind != Resize;
        const Motion last = std::move(i->second); // the window may go together with the last reference to it
        m_motions.erase(i);
        if (bent)
            unredirect(w);
        w->setData(WindowForceBlurRole, QVariant());
        effects->addRepaintFull();
    }

    void watch(EffectWindow *w)
    {
        if (!w->window())
            return;
        connect(w, &EffectWindow::minimizedChanged, this, [this](EffectWindow *w) {
            const bool out = w->isMinimized();
            if (!grabbed(w, out ? WindowMinimizedGrabRole : WindowUnminimizedGrabRole))
                start(w, Minimize, !out);
        });
        remember(w);
        connect(w, &EffectWindow::windowFrameGeometryChanged, this, &WindowMotion::place);
        connect(w, &EffectWindow::windowMaximizedStateChanged, this, &WindowMotion::place);
        connect(w->window(), &Window::tileChanged, this, [this, w] { place(w); });
        connect(w, &EffectWindow::windowStartUserMovedResized, this, [this](EffectWindow *w) {
            if (const auto i = m_motions.find(w); i != m_motions.end() && i->second.kind == Resize)
                stop(w);
            if (w->isUserMove()) // after KWin has made it a closed hand
                QMetaObject::invokeMethod(w, [w] { keepArrow(w); }, Qt::QueuedConnection);
            // a small window without the button "Maximize" doesn't snap to the edges of the screen
            allowSnapping(w->window()->tag() != QLatin1String("lin09-small") && !w->isModal());
        });
        connect(w, &EffectWindow::windowFinishUserMovedResized, this, [this] { allowSnapping(true); });
    }
    /// For the window that is being dragged. KWin has only a setting for all windows.
    void allowSnapping(bool allow)
    {
        if (allow == !m_snapping)
            return;
        if (!allow)
            m_snapping = {options->electricBorderTiling(), options->electricBorderMaximize()};
        options->setElectricBorderTiling(allow && m_snapping->first);
        options->setElectricBorderMaximize(allow && m_snapping->second);
        if (allow)
            m_snapping.reset();
    }
    /// The pointer stays an arrow while it drags a window
    static void keepArrow(EffectWindow *w)
    {
        const auto *pointer = Cursors::self()->mouse();
        if (auto *shape = qobject_cast<ShapeCursorSource *>(pointer ? pointer->source() : nullptr); shape && w->isUserMove())
            shape->setShape("default");
    }

    // ---- maximized, restored, snapped
    struct Place {
        int maximized = 0;
        const Tile *tile = nullptr;
        RectF now, before;                             ///< the place, and the one before it
        std::chrono::steady_clock::time_point changed; ///< when it got from one to the other
        bool due = false;                              ///< the state has changed, the size not yet
    };
    void remember(EffectWindow *w) { m_places[w] = Place{int(w->window()->maximizeMode()), w->window()->tile(), w->frameGeometry(), w->frameGeometry(), {}, false}; }
    void place(EffectWindow *w)
    {
        if (w->isDeleted() || !m_places.contains(w))
            return;
        Place &p = m_places[w];
        const auto *window = w->window();
        const auto time = std::chrono::steady_clock::now();
        if (const RectF now = w->frameGeometry(); now != p.now) {
            p.before = p.now;
            p.now = now;
            p.changed = time;
        }
        if (p.maximized != int(window->maximizeMode()) || p.tile != window->tile()) {
            p.maximized = int(window->maximizeMode());
            p.tile = window->tile();
            p.due = true;
        }
        // Size and state change one shortly after the other, in either order. A program that is not ready yet keeps its size for a while.
        if (!p.due || time - p.changed > 50ms)
            return;
        p.due = false;
        if (w->isUserMove() || w->isUserResize() || window->isFullScreen() || !w->isVisible() || p.before.isEmpty() || p.now.isEmpty())
            return;
        if (const auto i = m_motions.find(w); i != m_motions.end() && i->second.kind != Resize)
            return;
        start(w, Resize, false, p.before);
    }

    // ---- the desktop
    void showDesktop(bool shown)
    {
        const auto windows = effects->stackingOrder();
        for (auto *w : windows)
            if (!w->isMinimized() && !w->isDeleted() && w->isOnCurrentDesktop() && w->isOnCurrentActivity() && moves(w) && !w->isDesktop() && !w->isDock() && (!shown || w->window()->isHiddenByShowDesktop()))
                start(w, Hide, !shown);
    }

    // ---- which windows
    bool grabbed(EffectWindow *w, int role) const
    {
        const auto *owner = w->data(role).value<void *>();
        return owner && owner != this;
    }
    static bool moves(EffectWindow *w)
    {
        static const QStringList still{"ksmserver ksmserver", "ksmserver-logout-greeter ksmserver-logout-greeter", "ksplashqml ksplashqml", "spectacle org.kde.spectacle"};
        const auto kind = w->windowClass();
        if (still.contains(kind) || w->isDesktop() || w->isDock() || w->isLockScreen() || w->isOutline())
            return false;
        if (w->hasDecoration())
            return true;
        // the taskbar and its windows move by themselves
        if (kind.startsWith("plasmashell ") || w->isPopupWindow() || (w->isX11Client() && !w->isManaged()))
            return false;
        return w->isNormalWindow() || w->isDialog() || w->isNotification() || w->isCriticalNotification();
    }

    std::map<EffectWindow *, Motion> m_motions;
    QHash<EffectWindow *, Place> m_places;
    std::optional<std::pair<bool, bool>> m_snapping; ///< the user's settings, to the sides and to the top, while they are off
};

KWIN_EFFECT_FACTORY_SUPPORTED(WindowMotion, "motion.json", return WindowMotion::supported();)
}

#include "motion.moc"
