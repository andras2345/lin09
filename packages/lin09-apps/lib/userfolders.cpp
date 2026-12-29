// SPDX-License-Identifier: GPL-2.0-or-later
#include "userfolders.h"
#include "dialogs.h"
#include "system.h"
#include <KIO/CopyJob>
#include <KIO/JobUiDelegateFactory>
#include <QApplication>
#include <QDir>
#include <QPointer>
#include <QStandardPaths>
#include <QWidget>

namespace Lin09
{
static QStandardPaths::StandardLocation placeOf(const QString &key)
{
    static const QHash<QString, QStandardPaths::StandardLocation> all{
        {"DESKTOP", QStandardPaths::DesktopLocation}, {"DOCUMENTS", QStandardPaths::DocumentsLocation}, {"DOWNLOAD", QStandardPaths::DownloadLocation}, {"MUSIC", QStandardPaths::MusicLocation},
        {"PICTURES", QStandardPaths::PicturesLocation}, {"VIDEOS", QStandardPaths::MoviesLocation}, {"TEMPLATES", QStandardPaths::TemplatesLocation}, {"PUBLICSHARE", QStandardPaths::PublicShareLocation},
    };
    return all[key];
}

const QList<UserFolder> &UserFolder::all()
{
    static const QList<UserFolder> l{
        {"DESKTOP", "Desktop", "user-desktop"}, {"DOCUMENTS", "Documents", "folder-documents"}, {"DOWNLOAD", "Downloads", "folder-download"}, {"MUSIC", "Music", "folder-music"},
        {"PICTURES", "Pictures", "folder-pictures"}, {"VIDEOS", "Videos", "folder-videos"}, {"TEMPLATES", "Templates", "folder-templates"}, {"PUBLICSHARE", "Public", "folder-publicshare"},
    };
    return l;
}
QString UserFolder::path() const { return QDir::cleanPath(QStandardPaths::writableLocation(placeOf(key))); }
QString UserFolder::usual() const { return QDir::homePath() + '/' + name; }

const UserFolder *UserFolder::at(const QString &path)
{
    const auto p = QDir::cleanPath(path);
    if (p != QDir::homePath()) // a folder that was turned off is the user's folder itself
        for (const auto &f : all())
            if (f.path() == p)
                return &f;
    return nullptr;
}

void UserFolder::moveTo(const QString &path, QWidget *window, std::function<void()> then) const
{
    const auto from = this->path(), to = QDir::cleanPath(path);
    if (to == from)
        return;
    const auto title = "Move Folder";
    if (to == QDir::homePath() || to == "/" || to.startsWith(from + '/'))
        return error(window, title, "The folder can't be redirected here", to == QDir::homePath() || to == "/" ? "Choose a folder that is meant for these files only." : "The new place is inside of the old one.");
    if (const auto *other = at(to))
        return error(window, title, "The folder can't be redirected here", QStringLiteral("Your folder \"%1\" is already there.").arg(other->name));
    if (!QDir().mkpath(to) || !QFileInfo(to).isWritable())
        return error(window, title, "The folder can't be redirected here", to + "\n\nYou do not have the permission to write there.");
    int files = 1;
    if (QFileInfo(from).isDir() && from != QDir::homePath() && !QDir(from).isEmpty(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden))
        files = ask(window, title, "Do you want to move all of the files from the old location to the new location?", QStringLiteral("Old location: %1\nNew location: %2\n\nLin09 recommends moving all of the files so that programs find them.").arg(from, to), {"Yes", "No", "Cancel"}, 0);
    if (files == 2 || files < 0)
        return;
    const auto save = [*this, to, then] {
        output("xdg-user-dirs-update", {"--set", key, to});
        then();
    };
    if (files == 1)
        return save();
    QList<QUrl> list;
    for (const auto &f : QDir(from).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System))
        list << QUrl::fromLocalFile(f.filePath());
    auto *job = KIO::move(list, QUrl::fromLocalFile(to));
    job->setUiDelegate(KIO::createDefaultJobUiDelegate(KJobUiDelegate::Flags(), window));
    QObject::connect(job, &KJob::result, qApp, [job, save, from, w = QPointer<QWidget>(window)] {
        if (job->error() == KIO::ERR_USER_CANCELED || job->error() == KJob::KilledJobError)
            return;
        if (job->error())
            return error(w, "Move Folder", "The files could not be moved", job->errorString() + "\n\nThe folder stays where it was.");
        QDir().rmdir(from);
        save();
    });
}
}
