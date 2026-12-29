// SPDX-License-Identifier: GPL-2.0-or-later
// What "System Information" knows about this computer
#pragma once
#include <QStringList>
#include <functional>

using Rows = QList<QStringList>;
struct Page {
    QStringList columns;
    Rows rows;
};
struct Topic {
    QString id, name;
    int level;
    std::function<Page()> look; ///< can take seconds: call it in a thread. Without it the topic only holds others.
};
const QList<Topic> &topics();
