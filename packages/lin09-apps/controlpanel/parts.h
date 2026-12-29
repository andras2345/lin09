// SPDX-License-Identifier: GPL-2.0-or-later
// The devices of this computer, for the Device Manager and the pages "Hardware"
#pragma once
#include <QList>
#include <QPair>
#include <QString>

struct Part {
    QString group, name, maker, driver, place, id;
    bool noDriver = false;
    QList<QPair<QString, QString>> more;
};
const QList<QPair<QString, QString>> &groups(); ///< names and icons, in the order of the Device Manager
QList<Part> parts();
