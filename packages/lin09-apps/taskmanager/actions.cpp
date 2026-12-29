// SPDX-License-Identifier: GPL-2.0-or-later
#include "actions.h"
#include "dialogs.h"
#include "sampler.h"
#include "system.h"
#include <QTimer>
#include <signal.h>
#include <unistd.h>

using namespace Lin09;

void endProcess(QWidget *w, const QString &title, int pid, bool tree)
{
    auto &all = Sampler::self()->processes;
    if (pid <= 2 || !all.contains(pid))
        return;
    const auto p = all[pid];
    if (ask(w->window(), title, QString(tree ? "Do you want to end the process tree of '%1'?" : "Do you want to end '%1'?").arg(p.name.toHtmlEscaped()),
            tree ? "If open programs or system processes belong to this process tree, they will close and you will lose any unsaved data. If you end a system process, the system might become unstable." : "If an open program belongs to this process, it will close and you will lose any unsaved data. If you end a system process, the system might become unstable.",
            {tree ? "End process tree" : "End process", "Cancel"}, 0, icon("dialog-warning")) != 0)
        return;
    QList<Process> list{p};
    for (int i = 0; tree && i < list.size(); ++i)
        for (const auto &c : std::as_const(all))
            if (c.parent == list[i].pid)
                list << c;
    // politely first; what is still there after two seconds is ended for good
    const auto signal = [w, title](const QList<Process> &l, int number) {
        QStringList foreign;
        for (const auto &x : l)
            if (::kill(x.pid, number) && errno == EPERM)
                foreign << QString::number(x.pid);
        if (!foreign.isEmpty()) // other users' programs need an administrator
            runLater(w, "pkexec", QStringList{"kill", "-" + QString::number(number)} + foreign, [w, title](int code, const QString &out) {
                if (code && code != 126 && code != 127)
                    error(w->window(), title, "The process could not be ended", out.toHtmlEscaped());
            });
    };
    signal(list, SIGTERM);
    QTimer::singleShot(2000, w, [signal, list] {
        QList<Process> left;
        for (const auto &x : list)
            if (const auto now = Sampler::self()->processes.value(x.pid); now.pid && now.start == x.start && now.uid == int(getuid()))
                left << x;
        signal(left, SIGKILL);
    });
}

void suspendProcess(QWidget *w, const QString &title, int pid, bool stop)
{
    if (!::kill(pid, stop ? SIGSTOP : SIGCONT) || errno != EPERM)
        return;
    runLater(w, "pkexec", {"kill", stop ? "-STOP" : "-CONT", QString::number(pid)}, [w, title](int code, const QString &out) {
        if (code && code != 126 && code != 127)
            error(w->window(), title, "The process could not be changed", out.toHtmlEscaped());
    });
}
