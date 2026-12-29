// SPDX-License-Identifier: GPL-2.0-or-later
// The gadgets of this computer: those that came with Lin09, and those that the user installed
#pragma once
#include <QDateTime>
#include <QIcon>
#include <QList>
#include <QString>
#include <functional>

class QWidget;

struct Gadget {
    QString id, name, text, version, publisher, site, words;
    QIcon picture;
    bool own = false;       ///< came with Lin09
    bool removable = false; ///< the user installed it
    QDateTime since;
};

namespace Gadgets
{
QList<Gadget> all();                 ///< in the order of their names
void add(const QString &id, std::function<void(bool done)> then); ///< puts it on the desktop
void uninstall(QWidget *window, const Gadget &g, std::function<void()> then);
void restore();                      ///< Lin09's own ones that were taken out are there again

/// What a downloaded file says about itself; an empty id when it is not a gadget
Gadget inside(const QString &file);
void install(QWidget *window, const QString &file, std::function<void(const QString &id)> then); ///< asks before
}
