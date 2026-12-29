// SPDX-License-Identifier: GPL-2.0-or-later
// Which program wants to change the computer, and who made it
#pragma once
#include <QHash>
#include <QIcon>
#include <QStringList>

struct Program {
    QString name;      ///< "Disk Cleanup"
    QIcon icon;
    QString publisher; ///< "Lin09", "Fedora Project"; empty when nobody vouches for the file
    QString origin;    ///< "Hard drive on this computer"
    QStringList command;
    bool own() const { return publisher == "Lin09"; }
};

/// @p details are those that polkit sends along with a question
Program programOf(const QString &action, const QHash<QString, QString> &details, const QString &iconName);
