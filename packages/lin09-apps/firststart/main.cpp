// SPDX-License-Identifier: GPL-2.0-or-later
// Runs once, before the first sign-in: makes the account and asks for the first settings
#include "firststart.h"
#include <QCommandLineParser>
#include <QProcess>

int main(int argc, char **argv)
{
    QApplication::setQuitOnLastWindowClosed(false);
    Lin09::App app(argc, argv, {.id = "setup", .name = "Set Up Lin09", .text = "Makes your account at the first start", .unique = true});
    app.setProperty("lin09Underline", true); // the letters for the keyboard always show, as there is no other help here
    QCommandLineParser parser;
    const QCommandLineOption helper("helper", "The command that makes the account, for tests.", "command", "pkexec /usr/libexec/lin09-firststart-helper");
    parser.addOption(helper);
    parser.addHelpOption();
    parser.process(app);
    Setup::FirstStart first(QProcess::splitCommand(parser.value(helper)));
    QObject::connect(&first, &Setup::FirstStart::finished, &app, &QApplication::exit, Qt::QueuedConnection);
    first.show();
    return app.exec();
}
