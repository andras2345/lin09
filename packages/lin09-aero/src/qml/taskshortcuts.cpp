// SPDX-License-Identifier: GPL-2.0-or-later
#include "taskshortcuts.h"
#include <KGlobalAccel>
#include <QAction>
using namespace Qt::StringLiterals;

TaskShortcuts::TaskShortcuts(QObject *parent)
    : QObject(parent)
{
    for (int i = 0; i < 10; i++) {
        auto a = new QAction(this);
        a->setObjectName(u"activate task manager entry %1"_s.arg(i + 1));
        a->setText(u"Activate Task Manager Entry %1"_s.arg(i + 1));
        a->setProperty("componentName", u"plasmashell"_s);
        a->setProperty("componentDisplayName", u"plasmashell"_s);
        KGlobalAccel::setGlobalShortcut(a, QKeySequence(Qt::META | Qt::Key(Qt::Key_0 + (i + 1) % 10)));
        connect(a, &QAction::triggered, this, [this, i] { Q_EMIT activate(i); });
    }
    auto a = new QAction(this);
    a->setObjectName(u"cycle task manager buttons"_s);
    a->setText(u"Step Through Taskbar Buttons"_s);
    a->setProperty("componentName", u"plasmashell"_s);
    KGlobalAccel::setGlobalShortcut(a, QKeySequence(Qt::META | Qt::Key_T));
    connect(a, &QAction::triggered, this, &TaskShortcuts::step);
}

#include "moc_taskshortcuts.cpp"
