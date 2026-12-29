// SPDX-License-Identifier: GPL-2.0-or-later
#include "screens.h"
#include <KConfigGroup>
#include <KScreen/ConfigMonitor>
#include <KScreen/GetConfigOperation>
#include <KScreen/SetConfigOperation>
#include <KSharedConfig>
#include <QTimer>

using namespace KScreen;

static KConfigGroup settings() { return KSharedConfig::openConfig("lin09-mobilitycenterrc")->group("Screens"); } // the panel and the window share it

Screens::Screens(QObject *parent) : QObject(parent)
{
    auto *get = new GetConfigOperation;
    if (!get->exec())
        return;
    m_config = get->config();
    ConfigMonitor::instance()->addConfig(m_config);
    connect(ConfigMonitor::instance(), &ConfigMonitor::configurationChanged, this, &Screens::changed);
}

QList<OutputPtr> Screens::connected() const
{
    QList<OutputPtr> l;
    if (m_config)
        for (const auto &o : m_config->outputs())
            if (o->isConnected())
                l << o;
    return l;
}

OutputPtr Screens::computer() const
{
    const auto all = connected();
    for (const auto &o : all)
        if (o->type() == Output::Panel)
            return o;
    // Without a built-in screen it is the main one, also while "Projector only" has switched it off
    const auto main = settings().readEntry("Computer");
    for (const auto &o : all)
        if (o->name() == main && !o->isEnabled())
            return o;
    for (const auto &o : all)
        if (o->isEnabled() && o->priority() == 1)
            return o;
    return all.value(0);
}

Layout Screens::layout() const
{
    const auto own = computer();
    if (!own)
        return Layout::ComputerOnly;
    bool other = false, same = false;
    for (const auto &o : connected())
        if (o != own && o->isEnabled())
            other = true, same = same || o->replicationSource() == own->id() || own->replicationSource() == o->id();
    return !own->isEnabled() ? Layout::ProjectorOnly : !other ? Layout::ComputerOnly : same ? Layout::Duplicate : Layout::Extend;
}

QString Screens::apply(const ConfigPtr &c)
{
    if (!Config::canBeApplied(c))
        return "The screens can't be used like this.";
    auto *set = new SetConfigOperation(c);
    return set->exec() ? QString() : set->errorString();
}

QString Screens::set(Layout l)
{
    const auto own = computer();
    if (!own)
        return "No screen was found.";
    auto saved = settings();
    saved.writeEntry("Computer", own->name()), saved.syncNow();
    const auto c = m_config->clone();
    int x = 0;
    uint priority = 1;
    const auto place = [&](const OutputPtr &o, bool on, int source) {
        o->setEnabled(on);
        o->setReplicationSource(source);
        if (!on)
            return o->setPriority(0);
        if (o->currentModeId().isEmpty() || !o->mode(o->currentModeId()))
            o->setCurrentModeId(o->preferredModeId());
        o->setPriority(priority++);
        o->setPos(source ? QPoint(0, 0) : QPoint(x, 0));
        if (!source)
            x += c->logicalSizeForOutputInt(*o).width();
    };
    place(c->output(own->id()), l != Layout::ProjectorOnly, 0);
    for (const auto &o : c->outputs())
        if (o->isConnected() && o->id() != own->id())
            place(o, l != Layout::ComputerOnly, l == Layout::Duplicate ? own->id() : 0);
    return apply(c);
}

QString Screens::rotate()
{
    const auto own = computer();
    if (!own)
        return "No screen was found.";
    const auto c = m_config->clone();
    const auto o = c->output(own->id());
    const auto now = o->rotation();
    o->setRotation(now == Output::None ? Output::Left : now == Output::Left ? Output::Inverted : now == Output::Inverted ? Output::Right : Output::None);
    int x = c->logicalSizeForOutputInt(*o).width(); // the others move along
    for (const auto &other : c->outputs())
        if (other != o && other->isEnabled() && other->isConnected() && other->pos().x() > 0) {
            other->setPos({x, other->pos().y()});
            x += c->logicalSizeForOutputInt(*other).width();
        }
    return apply(c);
}
