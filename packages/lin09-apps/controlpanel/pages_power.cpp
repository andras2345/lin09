// SPDX-License-Identifier: GPL-2.0-or-later
// "Power Options": the plans, the settings of a plan, and what the buttons and the lid do
#include "look.h"
#include "pages.h"
#include "powersettings.h"
#include "propertysheet.h"
#include "system.h"
#include <KConfigGroup>
#include <KSharedConfig>
#include <QComboBox>
#include <QPushButton>
#include <QRadioButton>
#include <QSlider>
#include <QVBoxLayout>

using namespace Lin09;
using namespace PowerSettings;

static QList<Task> links()
{
    QList<Task> l{{"Require a password on wakeup", "power/2"}, {"Choose what the power buttons do", "power/2"}};
    if (hasLid())
        l << Task{"Choose what closing the lid does", "power/2"};
    l << Task{"Choose when to turn off the display", "power/1"} << Task{"Change when the computer sleeps", "power/1"};
    return l;
}

struct Plan {
    const char *id, *name, *text;
};
static const Plan all[] = {{"balanced", "Balanced (recommended)", "Automatically balances performance with energy consumption."}, {"power-saver", "Power saver", "Saves energy by reducing the computer's performance where possible."}, {"performance", "High performance", "Favors performance, but may use more energy."}};

/// "Balanced"
static QString nameOfPlan()
{
    const auto now = powerPlan();
    for (const auto &p : all)
        if (now == p.id)
            return QString(p.name).section(" (", 0, 0);
    return "Balanced";
}

PageView *powerPage(Panel *panel, const QString &)
{
    auto *s = new Sheet(panel, "Select a power plan", "Power plans can help you maximize your computer's performance or conserve energy. Make a plan active by selecting it, or choose a plan and customize it by changing its power settings.");
    s->tabs = false;
    s->left = links();
    const auto b = Battery::now();
    if (b.there) {
        s->section("Battery");
        s->fact("Current status:", b.text());
    }
    s->section("Plans");
    const auto plans = powerPlans();
    const auto now = powerPlan();
    if (plans.isEmpty()) {
        s->text("Different power plans are not available on this computer.");
        s->link("Change plan settings", "power/1");
    }
    for (const auto &p : all) {
        if (!plans.contains(p.id))
            continue;
        auto *h = new QHBoxLayout;
        h->setContentsMargins(12, 3, 0, 3);
        auto *v = new QVBoxLayout;
        v->setSpacing(1);
        auto *r = new QRadioButton(p.name);
        r->setAutoExclusive(false);
        r->setObjectName("plan");
        QFont f = r->font();
        f.setBold(now == p.id);
        r->setFont(f);
        r->setChecked(now == p.id);
        auto *t = label(p.text);
        t->setIndent(20);
        v->addWidget(r, 0, Qt::AlignLeft);
        v->addWidget(t);
        h->addLayout(v, 1);
        auto *l = new Link("Change plan settings", nullptr, [panel] { panel->go("power/1"); });
        l->wrap = false;
        h->addWidget(l, 0, Qt::AlignTop);
        s->add(h);
        QObject::connect(r, &QRadioButton::clicked, s, [s, id = p.id, r] {
            const auto e = setPowerPlan(id);
            if (!e.isEmpty()) {
                r->setChecked(false);
                return error(s, "Power Options", "The plan could not be changed", e);
            }
            for (auto *o : s->findChildren<QRadioButton *>("plan")) {
                o->setChecked(o == r);
                QFont f = o->font();
                f.setBold(o == r);
                o->setFont(f);
            }
        });
    }
    if (const int value = brightness(); value >= 0) {
        s->section("Screen brightness");
        auto *h = new QHBoxLayout;
        h->setContentsMargins(12, 0, 0, 0);
        auto *slider = new QSlider(Qt::Horizontal);
        slider->setRange(2, 100);
        slider->setValue(value);
        slider->setMaximumWidth(320);
        QObject::connect(slider, &QSlider::valueChanged, s, [](int v) { setBrightness(v); });
        h->addWidget(slider);
        h->addStretch(1);
        s->add(h);
    }
    s->stretch();
    return s;
}

/// The table of a page: a column for the battery and one for the mains, or only one
namespace
{
class Table
{
public:
    Table(Sheet *s, QPushButton *save) : m_sheet(s), m_save(save), m_battery(Battery::now().there)
    {
        m_grid = new QGridLayout;
        m_grid->setContentsMargins(4, 6, 0, 4);
        m_grid->setHorizontalSpacing(14);
        m_grid->setVerticalSpacing(14);
        m_grid->setColumnStretch(4, 1);
        if (m_battery) {
            int column = 2;
            for (const auto &[pic, text] : {std::pair{"battery-full", "On battery"}, {"battery-full-charging", "Plugged in"}}) {
                auto *w = new QWidget;
                auto *h = new QHBoxLayout(w);
                h->setContentsMargins(0, 0, 0, 0);
                auto *i = new QLabel;
                i->setPixmap(icon(pic, "battery").pixmap(QSize(24, 24), s->devicePixelRatio()));
                h->addWidget(i), h->addWidget(label(text, 1, {}, false)), h->addStretch(1);
                m_grid->addWidget(w, 0, column++);
            }
        }
        s->add(m_grid);
    }
    QList<Supply> supplies() const { return m_battery ? QList{Supply::Battery, Supply::Mains} : QList{Supply::Mains}; }
    void row(const QString &pic, const QString &name, What what, const QList<QPair<int, QString>> &choices)
    {
        const int n = m_grid->rowCount();
        title(n, pic, name);
        int column = 2;
        for (const auto s : supplies()) {
            auto *b = new QComboBox;
            b->setMinimumWidth(150);
            b->setAccessibleName(name + (m_battery ? s == Supply::Mains ? " Plugged in" : " On battery" : ""));
            for (const auto &[value, text] : choices)
                b->addItem(text, value);
            const int now = get(s, what);
            if (b->findData(now) < 0)
                b->insertItem(0, what == What::Dim || what == What::TurnOff || what == What::Sleep ? timeText(now) : QStringLiteral("Something else"), now);
            b->setCurrentIndex(b->findData(now));
            m_grid->addWidget(b, n, column++, Qt::AlignLeft);
            QObject::connect(b, &QComboBox::activated, m_sheet, [this] { m_save->setEnabled(true); });
            m_all << Entry{s, what, [b] { return b->currentData().toInt(); }};
        }
    }
    void brightnessRow(const QString &pic, const QString &name)
    {
        const int n = m_grid->rowCount();
        title(n, pic, name);
        int column = 2;
        for (const auto s : supplies()) {
            auto *b = new QSlider(Qt::Horizontal);
            b->setRange(2, 100);
            b->setFixedWidth(150);
            const int now = get(s, What::Brightness);
            b->setValue(now < 0 ? brightness() : now);
            b->setProperty("touched", now >= 0);
            m_grid->addWidget(b, n, column++, Qt::AlignLeft);
            QObject::connect(b, &QSlider::valueChanged, m_sheet, [this, b] { b->setProperty("touched", true), m_save->setEnabled(true); });
            m_all << Entry{s, What::Brightness, [b] { return b->property("touched").toBool() ? b->value() : -1; }};
        }
    }
    void save() const
    {
        for (const auto &e : m_all) {
            const int v = e.value();
            if (v == get(e.supply, e.what))
                continue;
            set(e.supply, e.what, v);
            if (e.supply == Supply::Battery && e.what != What::Brightness && e.what != What::Dim && e.what != What::TurnOff && e.what != What::Sleep) // buttons do the same when the battery is low
                set(Supply::Low, e.what, v);
        }
        apply();
    }

private:
    struct Entry {
        Supply supply;
        What what;
        std::function<int()> value;
    };
    void title(int row, const QString &pic, const QString &name)
    {
        auto *i = new QLabel;
        i->setPixmap(icon(pic, "lin09-power").pixmap(QSize(24, 24), m_sheet->devicePixelRatio()));
        m_grid->addWidget(i, row, 0);
        m_grid->addWidget(label(name, 1, {}, false), row, 1);
    }
    Sheet *m_sheet;
    QPushButton *m_save;
    bool m_battery;
    QGridLayout *m_grid;
    QList<Entry> m_all;
};
}

static QList<QPair<int, QString>> timeChoices()
{
    QList<QPair<int, QString>> l;
    for (const int t : times())
        l << QPair<int, QString>{t, timeText(t)};
    return l;
}

std::pair<QPushButton *, QPushButton *> saveAndCancel(Sheet *s)
{
    auto *foot = static_cast<QHBoxLayout *>(s->foot()->layout());
    foot->addStretch(1);
    auto *save = new QPushButton("Save changes"), *cancel = new QPushButton("Cancel");
    save->setEnabled(false);
    foot->addWidget(save), foot->addWidget(cancel);
    return {save, cancel};
}

PageView *powerPlanPage(Panel *panel, const QString &)
{
    auto *s = new Sheet(panel, "Change settings for the plan: " + nameOfPlan(), "Choose the sleep and display settings that you want your computer to use.");
    s->pane = false;
    s->body()->setContentsMargins(60, 22, 60, 14);
    const auto [save, cancel] = saveAndCancel(s);
    s->gap(10);
    const auto t = std::make_shared<Table>(s, save);
    t->row("lin09-dim", "Dim the display:", What::Dim, timeChoices());
    t->row("video-display", "Turn off the display:", What::TurnOff, timeChoices());
    if (canSleep())
        t->row("system-suspend", "Put the computer to sleep:", What::Sleep, timeChoices());
    if (brightness() >= 0)
        t->brightnessRow("lin09-brightness", "Adjust plan brightness:");
    s->gap(16);
    s->action("Change advanced power settings", [] { run("lin09-properties", {"power"}); });
    s->gap(4);
    s->action("Restore default settings for this plan", [=] {
        if (ask(s, "Power Options", "Do you want to restore the default settings?", "Lin09 then uses the settings for the display, sleep, the buttons and the lid that it came with.", {"&Restore", "Cancel"}) != 0)
            return;
        for (const auto x : {Supply::Mains, Supply::Battery, Supply::Low})
            restore(x);
        apply();
        panel->reload();
    });
    s->stretch();
    QObject::connect(save, &QPushButton::clicked, s, [=] { t->save(), panel->go("power"); });
    QObject::connect(cancel, &QPushButton::clicked, s, [panel] { panel->go("power"); });
    return s;
}

PageView *powerButtonsPage(Panel *panel, const QString &)
{
    auto *s = new Sheet(panel, hasLid() ? "Define power buttons and turn on password protection" : "Define the power button and turn on password protection", "Choose the power settings that you want for your computer. The changes you make to the settings on this page apply to all of your power plans.");
    s->pane = false;
    s->body()->setContentsMargins(60, 22, 60, 14);
    const auto [save, cancel] = saveAndCancel(s);
    s->section(hasLid() ? "Power button and lid settings" : "Power button settings");
    const auto t = std::make_shared<Table>(s, save);
    t->row("system-shutdown", "When I press the power button:", What::Button, actions(What::Button));
    if (hasLid())
        t->row("computer-laptop", "When I close the lid:", What::Lid, actions(What::Lid));
    s->section("Password protection on wakeup");
    KSharedConfig::openConfig("kscreenlockerrc")->reparseConfiguration();
    const bool locks = KSharedConfig::openConfig("kscreenlockerrc")->group("Daemon").readEntry("LockOnResume", true);
    auto *v = new QVBoxLayout;
    v->setContentsMargins(12, 2, 0, 4);
    v->setSpacing(3);
    auto *yes = PropertySheet::radio(v, "Require a password (recommended)", locks);
    auto *why = label("When your computer wakes from sleep, no one can access your data without entering the correct password to unlock the computer.");
    why->setIndent(20);
    v->addWidget(why);
    auto *own = new Link("Create or change your user account password", nullptr, [panel] { panel->go("users/4"); });
    auto *in = new QHBoxLayout;
    in->setContentsMargins(20, 0, 0, 6);
    in->addWidget(own), in->addStretch(1);
    v->addLayout(in);
    auto *no = PropertySheet::radio(v, "Don't require a password", !locks);
    why = label("When your computer wakes from sleep, anyone can access your data because the computer isn't locked.");
    why->setIndent(20);
    v->addWidget(why);
    s->add(v);
    s->stretch();
    for (auto *r : {yes, no})
        QObject::connect(r, &QRadioButton::clicked, s, [save = save] { save->setEnabled(true); });
    QObject::connect(save, &QPushButton::clicked, s, [=] {
        t->save();
        auto g = KSharedConfig::openConfig("kscreenlockerrc")->group("Daemon");
        g.writeEntry("LockOnResume", yes->isChecked(), KConfig::Notify);
        g.config()->syncNow();
        QDBusConnection::sessionBus().send(QDBusMessage::createMethodCall("org.kde.screensaver", "/ScreenSaver", "org.kde.screensaver", "configure"));
        panel->go("power");
    });
    QObject::connect(cancel, &QPushButton::clicked, s, [panel] { panel->go("power"); });
    return s;
}
