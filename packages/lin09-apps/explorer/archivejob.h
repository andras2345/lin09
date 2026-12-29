// SPDX-License-Identifier: GPL-2.0-or-later
// Zipped folders and other archives: packs and unpacks them, with the same window as copying
#pragma once
#include <KJob>
#include <QElapsedTimer>
#include <QStringList>
#include <atomic>
#include <functional>

class QThread;
struct archive;
struct archive_entry;

class ArchiveJob : public KJob
{
    Q_OBJECT
public:
    enum { NeedsPassword = KJob::UserDefinedError + 1, Failed };
    enum class Answer { Replace, ReplaceAll, Skip, SkipAll, Cancel };

    /// A new zipped folder with these files and folders, which are all in the same folder
    static ArchiveJob *pack(const QStringList &files, const QString &archive);
    static ArchiveJob *unpack(const QString &archive, const QString &folder, const QString &password = {});
    ~ArchiveJob() override;
    void start() override;

    /// Asked when a file is there already. Runs in the thread of the windows.
    std::function<Answer(const QString &file)> exists;

protected:
    bool doKill() override;

private:
    explicit ArchiveJob(const QString &archive);
    void packAll();
    void unpackAll();
    bool write(archive *out, const QString &file, const QString &name); ///< false after an error
    void stop(int code, const QString &text);
    void tell(qint64 bytes, qint64 items, const QString &file = {});

    const QString m_archive;
    QStringList m_files;
    QString m_folder, m_password;
    QThread *m_thread = nullptr;
    std::atomic<bool> m_cancel = false;
    int m_code = 0;
    QString m_text;
    QElapsedTimer m_clock, m_told;
    qint64 m_done = 0, m_items = 0;
};
