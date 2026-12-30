// SPDX-License-Identifier: GPL-2.0-or-later
// The start of every Lin09 app
#pragma once
#include <QApplication>
#include <QIcon>
#include <KConfigGroup>
#define LIN09UI __attribute__((visibility("default")))

namespace Lin09
{
struct AppInfo {
    QString id;      ///< "notepad" for org.lin09.notepad
    QString name;    ///< "Notepad"
    QString text;    ///< one line for the About window
    bool unique = false; ///< a second start goes to the program that is running already
};

class LIN09UI App : public QApplication
{
    Q_OBJECT
public:
    App(int &argc, char **argv, const AppInfo &info);
    static App *self() { return static_cast<App *>(qApp); }
    const AppInfo &info() const { return m_info; }
    /// Files and addresses from the command line
    QStringList files(const QStringList &args, const QString &dir = {}) const;
    static KConfigGroup config(const QString &group = "General");

Q_SIGNALS:
    void started(const QStringList &args, const QString &dir); ///< started again (only with unique)

private:
    AppInfo m_info;
};

LIN09UI QIcon icon(const QString &name, const QString &other = {});
LIN09UI QString sizeText(qint64 bytes);       ///< "1.21 GB"
LIN09UI QString dateText(const QDate &d);     ///< "12/28/2026": the short date with the whole year
LIN09UI QString dateText(const QDateTime &t); ///< "12/28/2026 12:12 PM"
LIN09UI QColor blue();                        ///< headings
LIN09UI QColor linkBlue();
LIN09UI bool isDark(const QWidget *w);
LIN09UI QFont big(qreal factor, bool bold = false);
/// Plays the sound of an event from the user's sound scheme, for example "navigation-start"
LIN09UI void playSound(const QString &event);
LIN09UI QString findProgram(const QString &name);
/// Some programs of Lin09 can be turned off (controlpanel/pages_features.cpp). What leads to them is not shown then.
inline bool hasProgram(const QString &name) { return !findProgram(name).isEmpty(); }
LIN09UI bool run(const QString &program, const QStringList &args = {});
}
