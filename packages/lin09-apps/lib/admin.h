// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "app.h"

namespace Lin09
{
/// Starts a program with the rights of the administrator, after the question for the password. Its windows open on the desktop of the user.
LIN09UI bool runAsAdmin(const QString &program, const QStringList &args = {}, const QString &dir = {});
/// The same for a program of the Start menu: a name such as "org.lin09.notepad.desktop", or the path of such a file
LIN09UI bool runServiceAsAdmin(const QString &desktopFile);

/// How often User Account Control asks, as chosen in the Control Panel. lin09-uac-level writes these numbers down.
enum class Notify {
    Never,    ///< an administrator may change everything without a question
    Undimmed, ///< as the next one, in a normal window
    Programs, ///< when programs make changes, not for settings; the desktop gets dark
    Always
};
LIN09UI Notify notifyLevel();
}
