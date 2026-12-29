// SPDX-License-Identifier: GPL-2.0-or-later
// The small windows of the player
#pragma once
#include "library.h"
#include <QJsonObject>

class QWidget;

bool editTracks(QWidget *parent, const QList<Track> &l);                          ///< names, numbers and cover
bool editRules(QWidget *parent, QString *name, QJsonObject *rules);               ///< an automatic playlist
bool showOptions(QWidget *parent, const std::function<void(const QString &)> &manage); ///< true when something was changed
