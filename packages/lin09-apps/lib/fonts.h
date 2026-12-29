// SPDX-License-Identifier: GPL-2.0-or-later
// The installed fonts, and those that programs do not offer
#pragma once
#include "app.h"
#include <QFontComboBox>

namespace Lin09
{
struct FontFace {
    QString file, style, name; ///< name: "Arial Bold"
    int number = 0;            ///< of the font in a file with several
};
struct FontFamily {
    QString name;
    QList<FontFace> faces;
    bool hidden = false;
};
LIN09UI QList<FontFamily> fontFamilies();
LIN09UI bool isFontHidden(const QString &family);
LIN09UI void setFontHidden(const QString &family, bool hidden);
LIN09UI bool hidesForeignFonts(); ///< fonts that are not made for the languages of this computer
LIN09UI void setHidesForeignFonts(bool on);
LIN09UI void restoreFonts();                          ///< the usual choice of what is hidden
LIN09UI QString fontSample(const QString &family);    ///< "Abg", or three letters that the font is made for
LIN09UI QStringList designedFor(const QString &family); ///< "Latin", "Greek"
LIN09UI bool isOwnFont(const QString &file);          ///< installed by this user, who can also delete it
LIN09UI QString installFont(const QString &file);     ///< empty, or what went wrong

/// The window "Font": name, style and size. False: the user changed nothing.
LIN09UI bool chooseFont(QWidget *parent, QFont &font);

/// A list of fonts without the hidden ones
class LIN09UI FontBox : public QFontComboBox
{
    Q_OBJECT
public:
    explicit FontBox(QWidget *parent = nullptr);
};
}
