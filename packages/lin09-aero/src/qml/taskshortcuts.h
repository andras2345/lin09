// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QObject>
#include <qqmlregistration.h>

/// Win+1 to Win+0 for the buttons of the taskbar, Win+T to step through them. The names are those of Plasma's own taskbar.
class TaskShortcuts : public QObject
{
    Q_OBJECT
    QML_ELEMENT
public:
    explicit TaskShortcuts(QObject *parent = nullptr);
Q_SIGNALS:
    void activate(int index);
    void step();
};
