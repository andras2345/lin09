// SPDX-License-Identifier: GPL-2.0-or-later
// Media Player: music, videos and playlists, in the manner of Windows Media Player 12
#include "again.h"
#include "mainwindow.h"
#include <QDir>
#include <QPointer>

using namespace Lin09;

static int program(int &argc, char **argv)
{
    App app(argc, argv, {"mediaplayer", "Media Player", "Plays your music and videos.", true});
    QPointer<MainWindow> window = new MainWindow;
    QObject::connect(&app, &App::started, &app, [&window](const QStringList &args, const QString &dir) {
        if (!window)
            return;
        window->setWindowState(window->windowState() & ~Qt::WindowMinimized);
        window->show();
        window->raise();
        window->activateWindow();
        window->start(args, dir);
    });
    window->start(app.arguments().mid(1), QDir::currentPath());
    window->show();
    return app.exec();
}

int main(int argc, char **argv) { return runProgram(argc, argv, program); }
