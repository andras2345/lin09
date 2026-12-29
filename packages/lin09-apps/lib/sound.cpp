// SPDX-License-Identifier: GPL-2.0-or-later
#include "app.h"
#include <KSharedConfig>
#include <canberra.h>

namespace Lin09
{
void playSound(const QString &event)
{
    static ca_context *c = [] {
        ca_context *x = nullptr;
        if (ca_context_create(&x) == CA_SUCCESS)
            ca_context_change_props(x, CA_PROP_APPLICATION_NAME, qPrintable(App::self()->info().name), CA_PROP_APPLICATION_ID, "org.lin09", nullptr);
        return x;
    }();
    if (!c)
        return;
    const auto k = KSharedConfig::openConfig("kdeglobals", KConfig::NoGlobals);
    k->reparseConfiguration();
    const auto g = k->group("Sounds");
    if (!g.readEntry("Enable", true))
        return;
    ca_proplist *p;
    if (ca_proplist_create(&p) != CA_SUCCESS)
        return;
    ca_proplist_sets(p, CA_PROP_EVENT_ID, event.toUtf8().constData());
    ca_proplist_sets(p, CA_PROP_CANBERRA_XDG_THEME_NAME, g.readEntry("Theme", "lin09").toUtf8().constData());
    ca_proplist_sets(p, CA_PROP_MEDIA_ROLE, "event");
    ca_proplist_sets(p, CA_PROP_CANBERRA_CACHE_CONTROL, "volatile");
    ca_context_play_full(c, 0, p, nullptr, nullptr);
    ca_proplist_destroy(p);
}
}
