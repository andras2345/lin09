// SPDX-License-Identifier: GPL-2.0-or-later
// For a program that may have to begin anew, for example because it goes on with a library that has been replaced
#pragma once
#include "app.h"

namespace Lin09
{
/// The whole of main(). @p program makes the App and returns what exec() does.
LIN09UI int runProgram(int argc, char **argv, int (*program)(int &argc, char **argv));
/// When this program has ended, it begins once more in its place, with these arguments
LIN09UI void startAgain(const QStringList &args);
}
