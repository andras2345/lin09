// SPDX-License-Identifier: GPL-2.0-or-later
// "Properties" of files, folders and shortcuts
#pragma once
#include <KFileItem>

/// @p page: "share", or nothing for the first one
void fileProperties(const KFileItemList &items, QWidget *window, const QString &page = {});
/// Asks for a picture. The name of an icon or the path of a file; nothing when it was canceled.
QString chooseIcon(const QString &now, QWidget *window);
