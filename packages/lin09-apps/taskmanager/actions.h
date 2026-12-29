// SPDX-License-Identifier: GPL-2.0-or-later
// What the user can do to a process. Other users' processes need the password of an administrator.
#pragma once
#include <QString>

class QWidget;

void endProcess(QWidget *w, const QString &title, int pid, bool tree); ///< asks first; @p tree also ends what it has started
void suspendProcess(QWidget *w, const QString &title, int pid, bool stop);
