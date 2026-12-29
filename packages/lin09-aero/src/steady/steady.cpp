// SPDX-License-Identifier: GPL-2.0-or-later
// Window frames of glass that do not flicker.
//
// The blur effect takes the picture below a window from the screen that is just being painted. But KWin does not paint what the
// solid part of a window covers, so there it takes whatever an earlier picture has left: mostly the window's own white or black
// inside, which then shines into the frame. During an animation everything is painted, and the frame gets its right colour. So
// the frames of all windows changed when a message popped up, and once more when its animation was over.
//
// This effect tells KWin to paint also below the solid part of a window, as long as the blur of its frame is made anew. All
// other pictures, such as those of a film that plays in the window, still leave out what can't be seen.
#include <QHash>

#include "core/outputlayer.h"
#include "effect/effect.h"
#include "effect/effecthandler.h"
#include "effect/effectwindow.h"
#include "scene/scene.h"
#include "scene/windowitem.h"

namespace KWin
{
class SteadyGlass : public Effect
{
    Q_OBJECT
public:
    SteadyGlass()
    {
        connect(effects, &EffectsHandler::windowDeleted, this, [this](EffectWindow *w) { m_left.remove(w); });
        connect(effects, &EffectsHandler::viewRemoved, this, [this](RenderView *view) {
            for (auto &left : m_left)
                left.remove(view);
        });
    }
    bool isActive() const override { return true; }
    bool blocksDirectScanout() const override { return false; }

    void prePaintScreen(ScreenPrePaintData &data) override
    {
        effects->prePaintScreen(data);
        m_all = data.mask & (PAINT_SCREEN_TRANSFORMED | PAINT_SCREEN_WITH_TRANSFORMED_WINDOWS);
        m_changed = data.paint;
        if (const auto *layer = data.view->layer(); layer && !m_all)
            for (const Rect &r : layer->deviceRepaints().rects())
                m_changed |= data.view->mapFromDeviceCoordinates(RectF(r)).roundedOut();
    }

    /// Comes for all windows, from the lowest to the topmost
    void prePaintWindow(RenderView *view, EffectWindow *w, WindowPrePaintData &data) override
    {
        effects->prePaintWindow(view, w, data);
        const Rect rect = w->expandedGeometry().roundedOut();
        if (w->hasDecoration() && w->decorationHasAlpha()) {
            int &left = m_left[w][view];
            if (m_all || m_changed.intersects(rect)) {
                left = Pictures;
                m_changed |= rect;
            }
            if (left > 0) {
                --left;
                data.setTranslucent();
            }
        }
        if (!m_all && changes(w->windowItem(), view))
            m_changed |= rect;
    }

private:
    static bool changes(Item *item, RenderView *view)
    {
        if (item->hasRepaints(view))
            return true;
        const auto parts = item->childItems();
        return std::ranges::any_of(parts, [view](Item *part) { return changes(part, view); });
    }

    /// The screen is painted into several pictures in turn, and each of them catches up on what the others already show. KWin
    /// remembers the changes of ten pictures.
    static constexpr int Pictures = 10;
    QHash<EffectWindow *, QHash<RenderView *, int>> m_left; ///< pictures for which a window still counts as see-through
    Region m_changed; ///< what is painted anew below the window that comes next
    bool m_all = false;
};

KWIN_EFFECT_FACTORY(SteadyGlass, "steady.json")
}

#include "steady.moc"
