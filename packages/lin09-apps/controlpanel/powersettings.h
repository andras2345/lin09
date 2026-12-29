// SPDX-License-Identifier: GPL-2.0-or-later
// The settings of a power plan, as KDE's power service keeps them: one set for the mains, one for the battery
#pragma once
#include <QList>
#include <QString>

namespace PowerSettings
{
enum class Supply { Mains, Battery, Low }; ///< Low: the battery is nearly empty
enum class What {
    Dim, TurnOff, Sleep,  ///< after so many seconds, 0 for never
    Button, Lid,          ///< an Action
    SleepAction,          ///< what "Sleep" does: Action::Sleep, Hibernate or ShutDown
    Brightness,           ///< percent, -1 when it stays as it is
    LidWithMonitor,       ///< 1: the lid does nothing while another monitor is connected
    SleepMode,            ///< 1 in memory, 2 also on the drive, 3 in memory first and later on the drive
    LowLevel, CriticalLevel, CriticalAction, ///< of the battery; the same for all supplies
};
enum Action { Nothing = 0, Sleep = 1, Hibernate = 2, ShutDown = 8, Ask = 16, Lock = 32, ScreenOff = 64 };

int get(Supply s, What w);
void set(Supply s, What w, int value);
void restore(Supply s);         ///< the settings that Lin09 comes with
QString plan(Supply s);         ///< the power plan that is used with this supply; empty: the one that was chosen
void setPlan(Supply s, const QString &plan);
void apply();                   ///< tells the service

bool canSleep();
bool canHibernate();
bool hasLid();
QList<QPair<int, QString>> actions(What w); ///< what can be chosen for a button, the lid or an empty battery
QList<int> times();             ///< seconds that are offered
QString timeText(int seconds);
}
