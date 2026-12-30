// SPDX-License-Identifier: GPL-2.0-or-later
#include "again.h"
#include <QFile>
#include <unistd.h>
#include <vector>

namespace Lin09
{
static QByteArrayList again;

int runProgram(int argc, char **argv, int (*program)(int &argc, char **argv))
{
    const int code = program(argc, argv);
    if (again.isEmpty())
        return code;
    std::vector<char *> args{argv[0]};
    for (auto &a : again)
        args.push_back(a.data());
    args.push_back(nullptr);
    execvp(argv[0], args.data()); // not /proc/self/exe: Task Manager would show "exe" as its name
    return code;
}

void startAgain(const QStringList &args)
{
    again.clear();
    for (const auto &a : args)
        again << QFile::encodeName(a);
}
}
