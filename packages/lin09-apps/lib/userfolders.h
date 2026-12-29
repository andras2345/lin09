// SPDX-License-Identifier: GPL-2.0-or-later
// The user's own folders (Documents, Pictures, ...). They can be anywhere, for example on another drive.
#pragma once
#include "app.h"
#include <QList>
#include <functional>

class QWidget;

namespace Lin09
{
struct LIN09UI UserFolder {
    QString key, name, icon; ///< "DOCUMENTS", "Documents"
    QString path() const;
    QString usual() const; ///< where it is on a new computer
    /// Another place for it. Asks whether the files go there too; @p then runs when everything is done.
    void moveTo(const QString &path, QWidget *window, std::function<void()> then) const;

    static const QList<UserFolder> &all();
    static const UserFolder *at(const QString &path); ///< the one that is there
};
}
