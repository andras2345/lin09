// SPDX-License-Identifier: GPL-2.0-or-later
#include "powersettings.h"
#include "system.h"
#include <KConfigGroup>
#include <KSharedConfig>

using namespace Lin09;

namespace PowerSettings
{
static const Bus login{"org.freedesktop.login1", "/org/freedesktop/login1"};
static bool can(const char *what)
{
    const auto a = login.ask("org.freedesktop.login1.Manager", what).toString();
    return a == "yes" || a == "challenge";
}
bool canSleep()
{
    static const bool yes = can("CanSuspend");
    return yes;
}
bool canHibernate()
{
    static const bool yes = can("CanHibernate");
    return yes;
}
bool hasLid()
{
    static const bool yes = Bus{"org.freedesktop.UPower", "/org/freedesktop/UPower"}.get("org.freedesktop.UPower", "LidIsPresent").toBool();
    return yes;
}
static bool virtualMachine()
{
    static const bool yes = !Bus{"org.freedesktop.systemd1", "/org/freedesktop/systemd1"}.get("org.freedesktop.systemd1.Manager", "Virtualization").toString().isEmpty();
    return yes;
}

static KSharedConfigPtr file()
{
    static const auto c = [] {
        auto c = KSharedConfig::openConfig("powerdevilrc");
        c->reparseConfiguration();
        return c;
    }();
    return c;
}
static const char *name(Supply s) { return s == Supply::Mains ? "AC" : s == Supply::Battery ? "Battery" : "LowBattery"; }
static KConfigGroup group(Supply s, const char *part) { return file()->group(name(s)).group(part); }

/// What the service does when nothing is set
static int usual(Supply s, What w)
{
    const auto by = [s](int mains, int battery, int low) { return s == Supply::Mains ? mains : s == Supply::Battery ? battery : low; };
    switch (w) {
    case What::Dim: return by(300, 120, 60);
    case What::TurnOff: return by(600, 300, 120);
    case What::Sleep: return virtualMachine() || !canSleep() ? 0 : by(900, 600, 300);
    case What::SleepAction: return Sleep;
    case What::Button: return Ask;
    case What::Lid: return virtualMachine() ? Nothing : canSleep() ? Sleep : ScreenOff;
    case What::Brightness: return by(-1, -1, 30);
    case What::LidWithMonitor: return 1;
    case What::SleepMode: return 1;
    case What::LowLevel: return 10;
    case What::CriticalLevel: return 5;
    case What::CriticalAction: return canHibernate() ? Hibernate : canSleep() ? Sleep : Nothing;
    }
    return 0;
}

int get(Supply s, What w)
{
    const auto screen = group(s, "Display"), sleep = group(s, "SuspendAndShutdown"), battery = file()->group("BatteryManagement");
    const int u = usual(s, w);
    const auto timed = [u](const KConfigGroup &g, const char *on, const char *time, int fallback) { return g.readEntry(on, u > 0) ? g.readEntry(time, u > 0 ? u : fallback) : 0; };
    switch (w) {
    case What::Dim: return timed(screen, "DimDisplayWhenIdle", "DimDisplayIdleTimeoutSec", 300);
    case What::TurnOff: return timed(screen, "TurnOffDisplayWhenIdle", "TurnOffDisplayIdleTimeoutSec", 600);
    case What::Sleep: return sleep.readEntry("AutoSuspendAction", u ? int(Sleep) : int(Nothing)) == Nothing ? 0 : sleep.readEntry("AutoSuspendIdleTimeoutSec", u ? u : 900);
    case What::SleepAction: return sleep.readEntry("AutoSuspendAction", u) ?: int(Sleep);
    case What::Button: return sleep.readEntry("PowerButtonAction", u);
    case What::Lid: return sleep.readEntry("LidAction", u);
    case What::Brightness: return screen.readEntry("UseProfileSpecificDisplayBrightness", u >= 0) ? screen.readEntry("DisplayBrightness", u >= 0 ? u : 70) : -1;
    case What::LidWithMonitor: return sleep.readEntry("InhibitLidActionWhenExternalMonitorPresent", true);
    case What::SleepMode: return sleep.readEntry("SleepMode", u);
    case What::LowLevel: return battery.readEntry("BatteryLowLevel", u);
    case What::CriticalLevel: return battery.readEntry("BatteryCriticalLevel", u);
    case What::CriticalAction: return battery.readEntry("BatteryCriticalAction", u);
    }
    return 0;
}

void set(Supply s, What w, int v)
{
    auto screen = group(s, "Display"), sleep = group(s, "SuspendAndShutdown"), battery = file()->group("BatteryManagement");
    const auto timed = [v](KConfigGroup &g, const char *on, const char *time) {
        g.writeEntry(on, v > 0);
        if (v > 0)
            g.writeEntry(time, v);
    };
    switch (w) {
    case What::Dim: return timed(screen, "DimDisplayWhenIdle", "DimDisplayIdleTimeoutSec");
    case What::TurnOff: return timed(screen, "TurnOffDisplayWhenIdle", "TurnOffDisplayIdleTimeoutSec");
    case What::Sleep:
        sleep.writeEntry("AutoSuspendAction", v ? get(s, What::SleepAction) : int(Nothing));
        if (v)
            sleep.writeEntry("AutoSuspendIdleTimeoutSec", v);
        return;
    case What::SleepAction:
        if (get(s, What::Sleep))
            sleep.writeEntry("AutoSuspendAction", v);
        return;
    case What::Button: return sleep.writeEntry("PowerButtonAction", v);
    case What::Lid: return sleep.writeEntry("LidAction", v);
    case What::Brightness:
        screen.writeEntry("UseProfileSpecificDisplayBrightness", v >= 0);
        if (v >= 0)
            screen.writeEntry("DisplayBrightness", v);
        return;
    case What::LidWithMonitor: return sleep.writeEntry("InhibitLidActionWhenExternalMonitorPresent", bool(v));
    case What::SleepMode: return sleep.writeEntry("SleepMode", v);
    case What::LowLevel: return battery.writeEntry("BatteryLowLevel", v);
    case What::CriticalLevel: return battery.writeEntry("BatteryCriticalLevel", v);
    case What::CriticalAction: return battery.writeEntry("BatteryCriticalAction", v);
    }
}

void restore(Supply s)
{
    for (const char *part : {"Display", "SuspendAndShutdown", "Performance"})
        group(s, part).deleteGroup();
}
QString plan(Supply s) { return group(s, "Performance").readEntry("PowerProfile", QString()); }
void setPlan(Supply s, const QString &plan)
{
    auto g = group(s, "Performance");
    if (plan.isEmpty())
        g.deleteEntry("PowerProfile");
    else
        g.writeEntry("PowerProfile", plan);
}

void apply()
{
    file()->syncNow();
    QDBusConnection::sessionBus().send(QDBusMessage::createMethodCall("org.kde.Solid.PowerManagement", "/org/kde/Solid/PowerManagement", "org.kde.Solid.PowerManagement", "refreshStatus"));
}

QList<QPair<int, QString>> actions(What w)
{
    QList<QPair<int, QString>> l{{Nothing, "Do nothing"}};
    if (canSleep())
        l << QPair<int, QString>{Sleep, "Sleep"};
    if (canHibernate())
        l << QPair<int, QString>{Hibernate, "Hibernate"};
    l << QPair<int, QString>{ShutDown, "Shut down"};
    if (w == What::CriticalAction)
        return l;
    if (w == What::Button)
        l << QPair<int, QString>{Ask, "Ask me what to do"};
    l << QPair<int, QString>{ScreenOff, "Turn off the display"} << QPair<int, QString>{Lock, "Lock the screen"};
    return l;
}
QList<int> times() { return {60, 120, 180, 300, 600, 900, 1200, 1500, 1800, 2700, 3600, 7200, 10800, 14400, 18000, 0}; }
QString timeText(int s)
{
    if (!s)
        return "Never";
    if (s < 60)
        return QString("%1 seconds").arg(s);
    if (s % 3600 == 0)
        return s == 3600 ? QStringLiteral("1 hour") : QString("%1 hours").arg(s / 3600);
    return s < 120 ? QStringLiteral("1 minute") : QString("%1 minutes").arg(s / 60);
}
}
