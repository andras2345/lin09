// SPDX-License-Identifier: GPL-2.0-or-later
// AutoPlay: the kinds of media and devices, and what can be done with them. The Explorer shows the window,
// the Control Panel has the page with the settings.
#pragma once
#include <QList>
#include <QString>

namespace AutoPlay
{
struct Kind {
    QString id;      ///< its name in the settings
    QString name;    ///< "Audio CD"
    QString these;   ///< "audio CDs"
    QString verb;    ///< "Play audio CD"
    QString icon;
    QString type;    ///< the "x-content" type that programs name when they can open such media
    bool device = false;
};
const QList<Kind> &kinds();
Kind kind(const QString &id);

struct Action {
    QString id;      ///< "none", "explorer", "photoviewer", "mediaplayer", the name of a program's desktop file, or "solid:FILE/ACTION"
    QString title;   ///< "Play audio CD"
    QString program; ///< "Media Player"
    QString icon;
    QString command = {}; ///< only for "solid:"; %f stands for the folder, %d for the device
};
Action action(const QString &id, const QString &kind); ///< without an id when the program is gone
QList<Action> actions(const QString &kind);            ///< what programs offer; the Explorer opens every kind and is not in this list

bool on();                             ///< for all media and devices
void turn(bool on);
QString chosen(const QString &kind);   ///< the id of an action; empty means: ask
void choose(const QString &kind, const QString &action);
}
