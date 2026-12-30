// SPDX-License-Identifier: GPL-2.0-or-later
// More codecs for videos, music and pictures. Fedora leaves them out because of patents; they come from RPM Fusion and are one of the Lin09 features.
#pragma once
#include "app.h"
#include <functional>

namespace Lin09::Codecs
{
LIN09UI bool there(); ///< the feature is turned on
/// Downloads them, or removes them. @p then gets nothing when all went well, Lin09::cancelled when the user gave no password
LIN09UI void turn(QObject *context, bool on, std::function<void(const QString &error)> then);
/// For a file that this program can't play. @p then gets the names of the codecs it needs, when it is because of them: either they
/// have to be downloaded, or, when they are there(), this program has to be started again to use them. Otherwise it gets nothing.
LIN09UI void needed(QObject *context, const QString &file, std::function<void(const QString &names)> then);
LIN09UI bool neededForPicture(const QString &file); ///< the same for a picture, at once. It is HEIC then, as iPhones make them.
LIN09UI QString about();                            ///< where they come from and how to get rid of them, for the questions
}
