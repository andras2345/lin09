// SPDX-License-Identifier: GPL-2.0-or-later
// "Power Options": the tree with all settings of the power plans
#include "../controlpanel/powersettings.h"
#include "sheets.h"
#include "system.h"
#include <QComboBox>
#include <QHeaderView>
#include <QPushButton>
#include <QTreeWidget>

using namespace Lin09;
using namespace PowerSettings;

QDialog *powerOptions()
{
    auto *d = new PropertySheet(nullptr, "Power Options", icon("lin09-power"));
    auto *v = d->page("Advanced settings");
    v->addWidget(label("Choose settings that reflect how you want your computer to manage power."));
    auto *tree = new QTreeWidget;
    tree->setHeaderHidden(true);
    tree->setColumnCount(1);
    tree->setIndentation(18);
    tree->setMinimumHeight(290);
    v->addWidget(tree, 1);
    const bool battery = Battery::now().there;
    struct Entry {
        std::function<bool()> save; ///< true when something was different
    };
    const auto all = std::make_shared<QList<Entry>>();

    const auto top = [=](const QString &name) { return new QTreeWidgetItem(tree, {name}); };
    // "Plugged in: [15 minutes]"
    const auto leaf = [=](QTreeWidgetItem *in, const QString &name, const QList<QPair<QVariant, QString>> &choices, const QVariant &now, std::function<void(const QVariant &)> save) {
        auto *i = new QTreeWidgetItem(in);
        auto *w = new QWidget;
        auto *h = new QHBoxLayout(w);
        h->setContentsMargins(2, 1, 2, 1);
        h->setSpacing(6);
        auto *b = new QComboBox;
        for (const auto &[value, text] : choices)
            b->addItem(text, value);
        if (b->findData(now) < 0)
            b->insertItem(0, now.typeId() == QMetaType::Int && choices.first().second.contains("minute") ? timeText(now.toInt()) : now.toString(), now);
        b->setCurrentIndex(b->findData(now));
        h->addWidget(PropertySheet::caption(name + ":", b)), h->addWidget(b), h->addStretch(1);
        tree->setItemWidget(i, 0, w);
        i->setSizeHint(0, w->sizeHint());
        *all << Entry{[=] {
            if (b->currentData() == now)
                return false;
            save(b->currentData());
            return true;
        }};
        return b;
    };
    const auto both = [=](QTreeWidgetItem *in, const QString &name, What what, const QList<QPair<int, QString>> &choices) {
        auto *i = new QTreeWidgetItem(in, {name});
        QList<QPair<QVariant, QString>> l;
        for (const auto &[value, text] : choices)
            l << QPair<QVariant, QString>{value, text};
        if (battery)
            leaf(i, "On battery", l, get(Supply::Battery, what), [what](const QVariant &x) { set(Supply::Battery, what, x.toInt()); });
        leaf(i, battery ? "Plugged in" : "Setting", l, get(Supply::Mains, what), [what](const QVariant &x) { set(Supply::Mains, what, x.toInt()); });
        if (battery && what != What::Button && what != What::Lid && what != What::SleepMode)
            leaf(i, "Battery nearly empty", l, get(Supply::Low, what), [what](const QVariant &x) { set(Supply::Low, what, x.toInt()); });
        return i;
    };
    const auto one = [=](QTreeWidgetItem *in, const QString &name, What what, const QList<QPair<int, QString>> &choices) {
        auto *i = new QTreeWidgetItem(in, {name});
        QList<QPair<QVariant, QString>> l;
        for (const auto &[value, text] : choices)
            l << QPair<QVariant, QString>{value, text};
        leaf(i, "Setting", l, get(Supply::Mains, what), [what](const QVariant &x) { set(Supply::Mains, what, x.toInt()); });
    };
    QList<QPair<int, QString>> minutes;
    for (const int t : times())
        minutes << QPair<int, QString>{t, timeText(t)};

    const auto plans = powerPlans();
    if (!plans.isEmpty()) {
        auto *t = top("Power plan");
        auto *i = new QTreeWidgetItem(t, {"Use this plan"});
        QList<QPair<QVariant, QString>> l{{QString(), "The one that is selected"}};
        for (const auto &[id, name] : {std::pair{"power-saver", "Power saver"}, {"balanced", "Balanced"}, {"performance", "High performance"}})
            if (plans.contains(id))
                l << QPair<QVariant, QString>{QString(id), name};
        if (battery) {
            leaf(i, "On battery", l, plan(Supply::Battery), [](const QVariant &x) { setPlan(Supply::Battery, x.toString()); });
            leaf(i, "Battery nearly empty", l, plan(Supply::Low), [](const QVariant &x) { setPlan(Supply::Low, x.toString()); });
        }
        leaf(i, battery ? "Plugged in" : "Setting", l, plan(Supply::Mains), [](const QVariant &x) { setPlan(Supply::Mains, x.toString()); });
    }
    if (canSleep()) {
        auto *t = top("Sleep");
        both(t, "Sleep after", What::Sleep, minutes);
        QList<QPair<int, QString>> how{{Sleep, "Sleep"}};
        if (canHibernate())
            how << QPair<int, QString>{Hibernate, "Hibernate"};
        how << QPair<int, QString>{ShutDown, "Shut down"};
        both(t, "What the computer does then", What::SleepAction, how);
        QList<QPair<int, QString>> modes{{1, "Off"}};
        if (canHibernate())
            modes << QPair<int, QString>{2, "On"} << QPair<int, QString>{3, "Sleep first, hibernate later"};
        if (modes.size() > 1)
            both(t, "Allow hybrid sleep", What::SleepMode, modes);
    }
    auto *buttons = top(hasLid() ? "Power buttons and lid" : "Power buttons");
    both(buttons, "Power button action", What::Button, actions(What::Button));
    if (hasLid()) {
        both(buttons, "Lid close action", What::Lid, actions(What::Lid));
        both(buttons, "While another display is connected", What::LidWithMonitor, {{1, "Closing the lid does nothing"}, {0, "Closing the lid works as always"}});
    }
    auto *screen = top("Display");
    both(screen, "Dim display after", What::Dim, minutes);
    both(screen, "Turn off display after", What::TurnOff, minutes);
    if (brightness() >= 0) {
        QList<QPair<int, QString>> l{{-1, "As it was"}};
        for (int p = 10; p <= 100; p += 10)
            l << QPair<int, QString>{p, QString("%1%").arg(p)};
        both(screen, "Display brightness", What::Brightness, l);
    }
    if (battery) {
        auto *t = top("Battery");
        QList<QPair<int, QString>> low, critical;
        for (int p = 5; p <= 40; p += 5)
            low << QPair<int, QString>{p, QString("%1%").arg(p)};
        for (int p = 1; p <= 15; ++p)
            critical << QPair<int, QString>{p, QString("%1%").arg(p)};
        one(t, "Low battery level", What::LowLevel, low);
        one(t, "Critical battery level", What::CriticalLevel, critical);
        one(t, "Critical battery action", What::CriticalAction, actions(What::CriticalAction));
    }
    tree->topLevelItem(0)->setExpanded(true);
    PropertySheet::row(v, {nullptr, PropertySheet::button("&Restore plan defaults", [=] {
        if (ask(d, "Power Options", "Do you want to restore the default settings?", {}, {"&Yes", "&No"}, 1) != 0)
            return;
        for (const auto s : {Supply::Mains, Supply::Battery, Supply::Low})
            restore(s);
        apply();
        showWindow({"power"}, true);
    })});
    d->whenSaved([=] {
        bool any = false;
        for (const auto &e : *all)
            any |= e.save();
        if (any)
            apply();
        return true;
    });
    d->resize(430, 480);
    return d;
}
