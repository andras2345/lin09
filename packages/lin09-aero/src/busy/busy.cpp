// SPDX-License-Identifier: GPL-2.0-or-later
// While a program starts, the ring of the pointer "progress" turns beside the pointer.
// Follows KWin's Startup Feedback effect by Martin Gräßlin and David Redondo.
#include <KConfigGroup>
#include <KConfigWatcher>
#include <KSharedConfig>
#include <QHash>
#include <QTimer>

#include "cursor.h"
#include "cursorsource.h"
#include "effect/effect.h"
#include "effect/effecthandler.h"
#include "scene/cursoritem.h"
#include "scene/imageitem.h"
#include "scene/workspacescene.h"
#include "utils/cursortheme.h"

using namespace Qt::StringLiterals;

namespace KWin
{
class BusyPointer : public Effect
{
    Q_OBJECT
public:
    BusyPointer()
        : m_settings(KConfigWatcher::create(KSharedConfig::openConfig(u"klaunchrc"_s, KConfig::NoGlobals)))
    {
        connect(effects, &EffectsHandler::startupAdded, this, &BusyPointer::begin);
        connect(effects, &EffectsHandler::startupRemoved, this, &BusyPointer::end);
        connect(m_settings.data(), &KConfigWatcher::configChanged, this, &BusyPointer::read);
        connect(&m_step, &QTimer::timeout, this, [this] { show((m_frame + 1) % m_ring.size()); });
        read();
    }
    bool isActive() const override
    {
        return false; // nothing to paint here: the scene draws the ring together with the pointer
    }

private:
    void read()
    {
        const auto config = m_settings->config();
        m_on = config->group(u"FeedbackStyle"_s).readEntry("BusyCursor", true);
        m_longest = std::chrono::seconds(config->group(u"BusyCursorSettings"_s).readEntry("Timeout", 5));
    }

    void begin(const QString &id)
    {
        if (!m_on || effects->isCursorHidden())
            return;
        // a program that never shows a window
        QTimer::singleShot(m_longest, this, [this, id] { end(id); });
        m_starting.insert(id);
        if (m_item || !load())
            return;
        m_item = std::make_unique<ImageItem>(effects->scene()->cursorItem());
        show(0);
        m_step.start(m_ring.first().delay());
    }
    void end(const QString &id)
    {
        m_starting.remove(id);
        if (m_starting.isEmpty()) {
            m_step.stop();
            m_item.reset();
        }
    }

    /// The pictures of the ring in the size of the pointer.
    bool load()
    {
        const auto pointer = Cursors::self()->mouse();
        const auto screen = effects->screenAt(effects->cursorPos().toPoint());
        if (!pointer || !screen)
            return false;
        for (const auto &theme : {pointer->themeName(), u"lin09-aero"_s}) {
            m_ring = CursorTheme(theme, pointer->themeSize(), screen->scale()).shape("lin09-ring"_ba);
            if (!m_ring.isEmpty())
                return true;
        }
        return false;
    }
    void show(int frame)
    {
        m_frame = frame;
        const auto &picture = m_ring[frame];
        const auto image = picture.data();
        m_item->setImage(image);
        m_item->setSize(QSizeF(image.size()) / image.devicePixelRatio());
        m_item->setPosition(-picture.hotspot());
        // the pointer of the program below may have a ring of its own
        const auto shape = qobject_cast<ShapeCursorSource *>(Cursors::self()->mouse()->source());
        static const QSet<QByteArray> busy{"wait"_ba, "progress"_ba, "watch"_ba, "left_ptr_watch"_ba, "half-busy"_ba};
        m_item->setVisible(!shape || !busy.contains(shape->shape()));
    }

    KConfigWatcher::Ptr m_settings;
    bool m_on = true;
    std::chrono::seconds m_longest{5};
    QSet<QString> m_starting;
    QList<CursorSprite> m_ring;
    int m_frame = 0;
    QTimer m_step;
    std::unique_ptr<ImageItem> m_item;
};

KWIN_EFFECT_FACTORY(BusyPointer, "busy.json")
}

#include "busy.moc"
