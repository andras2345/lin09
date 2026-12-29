// SPDX-License-Identifier: GPL-2.0-or-later
// Programs that were made for Windows. Wine runs them; it is one of the Lin09 features and has to be turned on first.
#pragma once
#include "app.h"
#include <QDateTime>
#include <functional>

namespace Lin09::Wine
{
/// How far the work is, from 0 to 1, and what is done right now
using Progress = std::function<void(qreal value, const QString &text)>;
/// Empty when all went well, Lin09::cancelled when the user gave no password
using Then = std::function<void(const QString &error)>;

LIN09UI bool there();                                                       ///< the feature is turned on
LIN09UI void install(QObject *context, Progress progress, Then then);       ///< downloads it, and prepares it for this user
LIN09UI QString folder();                                                   ///< drive C: and the registry of this user
LIN09UI bool ready();                                                       ///< the folder is there, with Lin09's settings
LIN09UI void prepare(QObject *context, Progress progress, Then then);       ///< makes it so; needed once for every user
/// The command for a program, an installation file, a batch file or a shortcut. It has to start in the folder of @p file.
LIN09UI QStringList command(const QString &file, const QStringList &args = {});

struct LIN09UI Program {
    QString key; ///< its name in the registry
    QString name, publisher, version, about, web;
    QString icon; ///< a file with an icon in it, or empty
    QDateTime date;
    qint64 size = 0;
    bool package = false; ///< it came as an .msi file
};
LIN09UI QList<Program> programs();                                          ///< what is installed for this user
LIN09UI void uninstall(QObject *context, const Program &p, Then then);      ///< runs its own uninstaller; a package goes without a question
LIN09UI void tidyMenu(QObject *context);                                    ///< takes programs that are gone out of the Start menu
}
