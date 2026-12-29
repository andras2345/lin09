// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "dialogs.h"

/// "Folder Options". @p apply gets called when something was changed, with true when all folders lose their own views.
void folderOptions(QWidget *window, std::function<void(bool resetViews, bool applyView)> apply);
bool singleClick();
