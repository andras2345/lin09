// SPDX-License-Identifier: GPL-2.0-or-later
// lin09-resource-probe: started as root by the Resource Monitor when the user wants to see the programs of everybody.
// It only reads. A line of words comes in, a line of JSON goes out:
//   look | handles PID... | modules PID... | search WORDS
#include "probe.h"
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <cstdio>
#include <iostream>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    Probe probe;
    probe.countPackets();
    for (std::string in; std::getline(std::cin, in);) {
        const auto line = QString::fromStdString(in);
        const auto verb = line.section(' ', 0, 0), rest = line.section(' ', 1);
        QJsonDocument out;
        if (verb == "look")
            out.setObject(toJson(probe.look()));
        else if (verb == "search" && !rest.isEmpty())
            out.setArray(toJson(Probe::search(rest)));
        else if (verb == "handles" || verb == "modules") {
            QList<Handle> l;
            for (const auto &pid : rest.split(' ', Qt::SkipEmptyParts))
                if (verb == "handles")
                    l += Probe::handles(pid.toInt());
                else
                    for (const auto &m : Probe::modules(pid.toInt()))
                        l << Handle{pid.toInt(), "Module", m};
            out.setArray(toJson(l));
        } else
            out.setArray({});
        const auto text = out.toJson(QJsonDocument::Compact) + '\n';
        if (std::fwrite(text.constData(), 1, size_t(text.size()), stdout) != size_t(text.size()) || std::fflush(stdout))
            return 1;
    }
    return 0;
}
