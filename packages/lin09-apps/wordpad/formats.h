// SPDX-License-Identifier: GPL-2.0-or-later
// Reading and writing of Rich Text, Word and OpenDocument files, and plain text
#pragma once
#include <QTextDocument>
struct PageSetup {
    QSizeF size{595.3, 841.9};           ///< points; A4
    QMarginsF margins{72, 72, 72, 72};   ///< points
};
/// Fills @p doc. Returns an empty text, or what went wrong.
QString readFile(const QString &file, QTextDocument *doc, PageSetup *page);
QString writeFile(const QString &file, const QTextDocument *doc, const PageSetup &page);
bool losesFormat(const QString &file); ///< plain text
