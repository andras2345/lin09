// SPDX-License-Identifier: GPL-2.0-or-later
// Copying, moving and deleting with windows like those of Windows 7
#pragma once
#include "dialogs.h"
#include <KIO/FileUndoManager>
#include <KIO/WidgetsAskUserActionHandler>
#include <KService>
#include <KJobTrackerInterface>
#include <QElapsedTimer>
#include <QPointer>
#include <QTimer>
#include <QUrl>

class QProgressBar;
class QLabel;
class QDropEvent;
class QMimeData;
class QCheckBox;

/// "Copying 12 items (1.21 GB)"
class ProgressWindow : public Lin09::Dialog
{
    Q_OBJECT
public:
    explicit ProgressWindow(KJob *job);
    void describe(const QString &title, const QString &from, const QString &to);
    void amount(KJob::Unit unit, qulonglong n, bool total);
    void percent(int p);
    void speed(qulonglong bytes);
    void info(const QString &t);
    int value() const { return m_percent; }
    bool busy() const { return m_job; }
    bool held = false;
    QElapsedTimer age;
    void finish();

protected:
    void closeEvent(QCloseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;

private:
    void refresh();
    QPointer<KJob> m_job;
    QString m_title, m_from, m_to, m_name;
    qulonglong m_bytes = 0, m_allBytes = 0, m_items = 0, m_allItems = 0, m_speed = 0;
    int m_percent = 0;
    bool m_details = false;
    QLabel *m_what, *m_left, *m_more;
    QProgressBar *m_bar;
    QAbstractButton *m_toggle;
    QTimer m_tick;
};

class JobTracker : public KJobTrackerInterface
{
    Q_OBJECT
public:
    explicit JobTracker(QObject *parent = nullptr) : KJobTrackerInterface(parent) {}
    void registerJob(KJob *job) override;
    void unregisterJob(KJob *job) override;
    void hold(KJob *job, bool on); ///< no progress window while there is a question about this job
    static JobTracker *self();

protected:
    void finished(KJob *job) override;
    void description(KJob *job, const QString &title, const std::pair<QString, QString> &a, const std::pair<QString, QString> &b) override;
    void infoMessage(KJob *job, const QString &message) override;
    void totalAmount(KJob *job, KJob::Unit unit, qulonglong amount) override;
    void processedAmount(KJob *job, KJob::Unit unit, qulonglong amount) override;
    void percent(KJob *job, unsigned long percent) override;
    void speed(KJob *job, unsigned long value) override;

private:
    void taskbar();
    QHash<KJob *, QPointer<ProgressWindow>> m_windows;
};

/// Undo and Redo ask and complain like everything else here
class UndoAsker : public KIO::FileUndoManager::UiInterface
{
public:
    void jobError(KIO::Job *job) override;
    bool copiedFileWasModified(const QUrl &src, const QUrl &dest, const QDateTime &srcTime, const QDateTime &destTime) override;
    void virtual_hook(int id, void *data) override;

private:
    std::unique_ptr<KIO::AskUserActionInterface> m_asker;
};

/// Questions while files are copied or deleted
class Asker : public KIO::WidgetsAskUserActionHandler
{
    Q_OBJECT
public:
    explicit Asker(QWidget *window);
    void askUserRename(KJob *job, const QString &title, const QUrl &src, const QUrl &dest, KIO::RenameDialog_Options options, KIO::filesize_t sizeSrc, KIO::filesize_t sizeDest, const QDateTime &ctimeSrc, const QDateTime &ctimeDest, const QDateTime &mtimeSrc, const QDateTime &mtimeDest) override;
    void askUserDelete(const QList<QUrl> &urls, DeletionType type, ConfirmationType confirmation, QWidget *parent) override;
    void askUserSkip(KJob *job, KIO::SkipDialog_Options options, const QString &text) override;

private:
    QPointer<QWidget> m_window;
};

namespace Files
{
enum class What { Copy, Move, Link };
void transfer(What what, const QList<QUrl> &urls, const QUrl &to, QWidget *window, std::function<void(const QList<QUrl> &)> then = {});
void paste(const QUrl &to, QWidget *window, bool links = false, std::function<void(const QList<QUrl> &)> then = {});
bool canPaste();
void toClipboard(const QList<QUrl> &urls, bool cut);
QList<QUrl> cutUrls();
void remove(const QList<QUrl> &urls, bool forGood, QWidget *window);
void emptyTrash(QWidget *window);
void restore(const QList<QUrl> &urls, QWidget *window);
void drop(QDropEvent *e, const QUrl &to, QWidget *window, std::function<void(const QList<QUrl> &)> then = {});
void newFolder(const QUrl &in, QWidget *window, std::function<void(const QUrl &)> then);
void newFile(const QUrl &in, const QString &name, const QByteArray &data, QWidget *window, std::function<void(const QUrl &)> then);
void compress(const QList<QUrl> &urls, QWidget *window, std::function<void(const QUrl &)> then = {}); ///< makes a zipped folder beside them
void extract(const QUrl &archive, QWidget *window);
void mapDrive(QWidget *window, const QString &folder = {});
/// Files as paths for a program. KIO-FUSE shows those of the network and of a camera as if they were on the disk; those of a phone or in an archive are copied first.
void withPaths(const QList<QUrl> &urls, QWidget *window, std::function<void(const QStringList &)> then);
void open(const QList<QUrl> &urls, const KService::Ptr &program, QWidget *window); ///< also with programs that only know paths
void openWith(const QList<QUrl> &urls, QWidget *window);                           ///< asks for the program
void attach(KJob *job, QWidget *window); ///< our questions and error messages for this job
}
