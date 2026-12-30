// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

class QWidget;

/// The window that asks for the password of a network folder, for all programs that open one. KDE's service for passwords
/// (kiod6) shows it, keeps the answers and stores them in the wallet. Here its windows only get the look and the words of
/// Lin09. The fields stay KDE's own: this code never touches a password.
namespace Passwords
{
bool here(); ///< this program is that service
void dress(QWidget *w); ///< when it gets the event Show: then KDE has filled the window, and it isn't on the screen yet
}
