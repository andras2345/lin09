// SPDX-License-Identifier: GPL-2.0-or-later
// Installs Lin09. Started from the stick before the desktop (--boot), or with the icon on the desktop of the stick.
#include "installer.h"
#include <QCommandLineParser>
#include <QProcess>

int main(int argc, char **argv)
{
    QApplication::setQuitOnLastWindowClosed(false);
    Lin09::App app(argc, argv, {.id = "setup", .name = "Install Lin09", .text = "Puts Lin09 on a drive of this computer", .unique = true});
    app.setProperty("lin09Underline", true); // the letters for the keyboard always show, as there is no other help here
    QCommandLineParser parser;
    const QCommandLineOption boot("boot", "The computer was started from the stick, and there is no desktop yet.");
    const QCommandLineOption engine("engine", "The command that works on the drives, for tests.", "command", "pkexec /usr/libexec/lin09-setup-engine");
    parser.addOptions({boot, engine});
    parser.addHelpOption();
    parser.process(app);
    Setup::Installer installer(QProcess::splitCommand(parser.value(engine)), parser.isSet(boot));
    QObject::connect(&installer, &Setup::Installer::finished, &app, &QApplication::exit, Qt::QueuedConnection);
    installer.show();
    return app.exec();
}
