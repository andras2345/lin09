// SPDX-License-Identifier: GPL-2.0-or-later
// The accounts of the people who use this computer
#pragma once
#include "app.h"
#include <QList>
#include <QPixmap>

namespace Lin09
{
struct LIN09UI Account {
    uint uid = 0;
    QString login, name; ///< "zoe", "Zoë Müller"
    QString home;
    bool administrator = false; ///< may change the system, after typing the password
    bool password = true;       ///< it has one
    bool own() const;           ///< of the user who looks at this window
    QString kind() const { return administrator ? QStringLiteral("Administrator") : QStringLiteral("Standard user"); }
    QString picture() const;    ///< the file; empty when none was chosen
};
LIN09UI QList<Account> accounts();                 ///< of people, not of the system, sorted by name
LIN09UI Account account(const QString &login = {}); ///< without a login name the own one

/// A picture for an account in a frame of glass
LIN09UI QPixmap accountPicture(const QString &file, int size, qreal ratio);
/// The one that an account has. Without one it is the first letter of the name, as in the Start menu and at sign-in.
LIN09UI QPixmap accountPicture(const Account &a, int size, qreal ratio);

/// Letters of any alphabet as simple ones: "Zoë" and "Зоя" become "Zoe" and "Zoa"
LIN09UI QString plainLetters(const QString &text);
/// The name of the folder and for signing in of somebody called @p name: only letters that every program accepts, and not taken yet
LIN09UI QString loginName(const QString &name);
/// What is wrong with a name for an account; empty when it can be used
LIN09UI QString nameProblem(const QString &name);
}
