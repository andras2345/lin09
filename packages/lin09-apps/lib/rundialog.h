// SPDX-License-Identifier: GPL-2.0-or-later
// "Run": opens what was typed, whether it is a program, a folder, a document or an address
#pragma once
#include "app.h"

namespace Lin09
{
/// Programs, folders, documents, addresses, and the names that Windows users know ("cmd", "control", "calc").
/// Empty when it was opened, else what is wrong. @p dir is where a short path starts.
LIN09UI QString openTyped(const QString &text, const QString &dir = {}, bool asRoot = false);
LIN09UI bool runDialog(QWidget *parent, const QString &title); ///< true when something was opened
LIN09UI void runWindow();                                      ///< "Run" as a window of its own, which blocks no other window
}
