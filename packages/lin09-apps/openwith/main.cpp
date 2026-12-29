// SPDX-License-Identifier: GPL-2.0-or-later
// lin09-openwith [--type TYPE] FILE...: asks for a program and opens the files with it. The desktop calls it.
#include "window.h"
#include "app.h"
#include <KIO/ApplicationLauncherJob>
#include <KIO/JobUiDelegateFactory>
#include <KIO/MimeTypeFinderJob>
#include <QDir>

using namespace Lin09;

int main(int argc, char **argv)
{
    App app(argc, argv, {"openwith", "Open with", "Chooses the program that opens a file"});
    auto args = app.arguments().mid(1);
    QString type;
    if (args.value(0) == "--type")
        type = args.value(1), args = args.mid(2);
    QList<QUrl> files;
    for (const auto &a : std::as_const(args))
        files << QUrl::fromUserInput(a, QDir::currentPath(), QUrl::AssumeLocalFile);
    if (files.isEmpty())
        return 1;
    const auto go = [&files, &type] {
        const auto program = OpenWith::choose(files, type);
        if (!program)
            return qApp->quit();
        auto *job = new KIO::ApplicationLauncherJob(program);
        job->setUrls(files);
        job->setUiDelegate(KIO::createDefaultJobUiDelegate(KJobUiDelegate::AutoHandlingEnabled, nullptr));
        QObject::connect(job, &KJob::finished, qApp, &QCoreApplication::quit);
        job->start();
    };
    app.setQuitOnLastWindowClosed(false);
    if (type.isEmpty() || type == "application/octet-stream") {
        auto *find = new KIO::MimeTypeFinderJob(files.first());
        QObject::connect(find, &KJob::result, qApp, [&, find] {
            type = find->mimeType();
            go();
        });
        find->start();
    } else {
        QMetaObject::invokeMethod(qApp, go, Qt::QueuedConnection);
    }
    return app.exec();
}
