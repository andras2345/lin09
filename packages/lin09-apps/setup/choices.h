// SPDX-License-Identifier: GPL-2.0-or-later
// Lists for the first page: languages, formats and keyboards
#pragma once
#include <QList>
#include <QString>

namespace Setup
{
struct Entry {
    QString name; ///< what the list shows
    QString id;   ///< "hu_HU.UTF-8" or "hu (qwerty)"
};
QList<Entry> languages(); ///< all languages that the desktop is translated into
QList<Entry> formats();   ///< all countries that the system knows formats for
QList<Entry> keyboards();
QString currentLocale();
/// "hu(qwerty)" becomes the layout "hu" and the variant "qwerty"
QPair<QString, QString> splitKeyboard(const QString &id);
/// Uses a keyboard at once, for this session
void useKeyboard(const QString &id);
/// Language and formats of the desktop on the stick
void useLanguage(const QString &language, const QString &formats);
}
