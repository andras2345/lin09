// SPDX-License-Identifier: GPL-2.0-or-later
// What a program file for Windows says about itself
#pragma once
#include "app.h"
#include <QIcon>

namespace Lin09
{
struct LIN09UI WindowsFile {
    QIcon icon;                         ///< null when it has none
    QString name, company, version;     ///< empty when it doesn't tell
    static WindowsFile read(const QString &file); ///< .exe, .dll and the like; reads only the part with the icons
    static bool fits(const QString &mimeType);    ///< whether read() can find something in such a file
};
}
