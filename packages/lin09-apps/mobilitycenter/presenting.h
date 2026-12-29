// SPDX-License-Identifier: GPL-2.0-or-later
// While a presentation is given: the screen stays on, and nobody is disturbed by notices
#pragma once
#include <QString>

class QApplication;
class QWidget;

namespace Presenting
{
struct Settings {
    bool screen = true, notices = true, volume = false, background = false;
    int level = 0;
    static Settings saved();
    void save() const;
};
bool now();
void set(bool on);
bool settings(QWidget *window); ///< the window "Presentation Settings"; true when something changed
int run(QApplication &app); ///< the program in the tray that lives as long as the presentation
}
