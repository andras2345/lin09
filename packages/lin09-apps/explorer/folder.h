// SPDX-License-Identifier: GPL-2.0-or-later
// A half open folder that shows what is in it
#pragma once
#include <QPixmap>

struct Page {
    enum Kind { Picture, Paper, Folder } kind = Paper;
    QPixmap pic; ///< the picture, or the sign of the file type on a white sheet
};
/// One or two pages, the first one in front
QPixmap paintFolder(const QList<Page> &pages, int px, qreal dpr);
