// SPDX-License-Identifier: GPL-2.0-or-later
#include "jobs.h"
#include "foldbutton.h"
#include "../openwith/window.h"
#include "archivejob.h"
#include "model.h"
#include "places.h"
#include "system.h"
#include <KFileItem>
#include <KFileUtils>
#include <KIO/ApplicationLauncherJob>
#include <KIO/CopyJob>
#include <KIO/DeleteJob>
#include <KIO/DesktopExecParser>
#include <KIO/EmptyTrashJob>
#include <KIO/FileUndoManager>
#include <KIO/JobTracker>
#include <KIO/JobUiDelegate>
#include <KIO/JobUiDelegateFactory>
#include <KIO/MkdirJob>
#include <KIO/Paste>
#include <KIO/PasteJob>
#include <KIO/RestoreJob>
#include <KIO/StatJob>
#include <KIO/StoredTransferJob>
#include <KNotification>
#include <KProtocolManager>
#include <KUrlMimeData>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDir>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QMimeDatabase>
#include <QPainter>
#include <QProgressBar>
#include <QPushButton>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QTemporaryDir>
#include <QVBoxLayout>
#include <memory>

using namespace Lin09;

static QString bold(const QString &t) { return "<b>" + t.toHtmlEscaped() + "</b>"; }

static QString secondsText(qulonglong s)
{
    const auto unit = [](qulonglong n, const char *u) { return QStringLiteral("%1 %2%3").arg(n).arg(u, n == 1 ? "" : "s"); };
    if (s >= 3600)
        return "About " + unit(s / 3600, "hour") + (s / 60 % 60 ? " and " + unit(s / 60 % 60, "minute") : QString());
    if (s >= 60)
        return "About " + unit(s / 60, "minute") + (s % 60 >= 10 ? " and " + unit(s % 60 / 10 * 10, "second") : QString());
    return "About " + unit(qMax<qulonglong>(5, (s + 4) / 5 * 5), "second");
}

// ---------------------------------------------------------------- progress

ProgressWindow::ProgressWindow(KJob *job) : Dialog(nullptr, "Explorer"), m_job(job), m_what(label("", 1.22, blue())), m_left(label("")), m_more(label("")), m_bar(new QProgressBar), m_toggle(new FoldButton("More details", "Fewer details", this))
{
    setAttribute(Qt::WA_DeleteOnClose, false);
    setModal(false);
    setWindowIcon(icon("folder"));
    m_bar->setRange(0, 0);
    m_bar->setTextVisible(false);
    m_bar->setFixedHeight(15);
    m_more->hide();
    body()->setContentsMargins(4, 0, 4, 0);
    body()->addWidget(m_what);
    body()->addWidget(m_more);
    body()->addWidget(m_left);
    body()->addSpacing(6);
    body()->addWidget(m_bar);
    addFooter(m_toggle);
    auto *cancel = addButton("Cancel");
    cancel->disconnect();
    connect(cancel, &QPushButton::clicked, this, &QWidget::close);
    connect(m_toggle, &QAbstractButton::toggled, this, [this](bool on) {
        m_details = on;
        m_more->setVisible(on);
        refresh();
        QTimer::singleShot(0, this, [this] { adjustSize(); });
    });
    setFixedWidth(450);
    m_tick.setInterval(250);
    connect(&m_tick, &QTimer::timeout, this, &ProgressWindow::refresh);
    m_tick.start();
}

void ProgressWindow::describe(const QString &title, const QString &from, const QString &to)
{
    m_title = title;
    m_from = from;
    m_to = to;
}

void ProgressWindow::amount(KJob::Unit unit, qulonglong n, bool total)
{
    if (unit == KJob::Bytes)
        (total ? m_allBytes : m_bytes) = n;
    else if (unit == KJob::Files || unit == KJob::Items)
        (total ? m_allItems : m_items) = n;
}

void ProgressWindow::percent(int p) { m_percent = p; }
void ProgressWindow::speed(qulonglong s) { m_speed = s; }
void ProgressWindow::info(const QString &t) { m_name = t; }

void ProgressWindow::refresh()
{
    const auto t = m_title.toLower();
    QString verb = t.contains("mov") ? "Moving" : t.contains("delet") ? "Deleting" : t.contains("trash") ? "Recycling" : t.contains("link") || t.contains("symlink") ? "Creating shortcuts for" : t.contains("cop") ? "Copying" : m_title;
    if (m_title.isEmpty())
        verb = "Working on";
    QString what = m_allItems ? QStringLiteral("%1 %2 %3").arg(verb).arg(m_allItems).arg(m_allItems == 1 ? "item" : "items") : verb + " items...";
    if (m_allBytes)
        what += " (" + sizeText(m_allBytes) + ")";
    m_what->setText(what);
    const auto folder = [](const QString &p) {
        if (p.isEmpty())
            return QString();
        const QUrl u = QUrl::fromUserInput(p);
        const QUrl dir = u.adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash);
        return bold(Places::name(dir)) + " (" + Places::toText(dir).toHtmlEscaped() + ")";
    };
    QString places;
    if (!m_from.isEmpty())
        places += "from " + folder(m_from);
    if (!m_to.isEmpty())
        places += " to " + folder(m_to);
    QString left;
    if (m_bytes && m_speed && m_allBytes > m_bytes)
        left = secondsText((m_allBytes - m_bytes) / m_speed) + " remaining";
    else
        left = m_percent > 0 ? QStringLiteral("%1% complete").arg(m_percent) : QStringLiteral("Calculating...");
    m_left->setText(places + (places.isEmpty() ? "" : "<br>") + left);
    if (m_details) {
        QStringList l;
        const auto name = QUrl::fromUserInput(m_from).fileName();
        l << "Name: " + name.toHtmlEscaped();
        if (m_allItems)
            l << QStringLiteral("Items remaining: %1%2").arg(m_allItems - qMin(m_items, m_allItems)).arg(m_allBytes ? " (" + sizeText(m_allBytes - qMin(m_bytes, m_allBytes)) + ")" : "");
        if (m_speed)
            l << "Speed: " + sizeText(m_speed) + "/second";
        m_more->setText(l.join("<br>"));
    }
    if (m_percent > 0) {
        m_bar->setRange(0, 100);
        m_bar->setValue(m_percent);
        setWindowTitle(QStringLiteral("%1% complete").arg(m_percent));
    } else {
        setWindowTitle(verb + "...");
    }
}

void ProgressWindow::finish()
{
    m_job = nullptr;
    hide();
    deleteLater();
}

void ProgressWindow::closeEvent(QCloseEvent *e)
{
    if (m_job)
        m_job->kill(KJob::EmitResult);
    e->accept();
}

void ProgressWindow::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Escape)
        close();
    else
        Dialog::keyPressEvent(e);
}

void JobTracker::registerJob(KJob *job)
{
    KJobTrackerInterface::registerJob(job);
    if (m_windows.contains(job))
        return;
    auto *w = new ProgressWindow(job);
    m_windows[job] = w;
    w->age.start();
    QTimer::singleShot(700, w, [w] {
        if (w->busy() && !w->held)
            w->show();
    });
}

JobTracker *JobTracker::self()
{
    static auto *t = new JobTracker(qApp);
    return t;
}
void JobTracker::hold(KJob *job, bool on)
{
    const auto w = m_windows.value(job);
    if (!w)
        return;
    w->held = on;
    if (on)
        w->hide();
    else if (w->busy() && w->age.elapsed() > 700)
        w->show();
}
void JobTracker::unregisterJob(KJob *job)
{
    KJobTrackerInterface::unregisterJob(job);
    if (const auto w = m_windows.take(job))
        w->finish();
    taskbar();
}

void JobTracker::finished(KJob *job)
{
    if (const auto w = m_windows.take(job))
        w->finish();
    taskbar();
}

void JobTracker::description(KJob *job, const QString &title, const std::pair<QString, QString> &a, const std::pair<QString, QString> &b)
{
    if (const auto w = m_windows.value(job))
        w->describe(title, a.second, b.second);
}
void JobTracker::infoMessage(KJob *job, const QString &m)
{
    if (const auto w = m_windows.value(job))
        w->info(m);
}
void JobTracker::totalAmount(KJob *job, KJob::Unit unit, qulonglong n)
{
    if (const auto w = m_windows.value(job))
        w->amount(unit, n, true);
}
void JobTracker::processedAmount(KJob *job, KJob::Unit unit, qulonglong n)
{
    if (const auto w = m_windows.value(job))
        w->amount(unit, n, false);
}
void JobTracker::percent(KJob *job, unsigned long p)
{
    if (const auto w = m_windows.value(job))
        w->percent(int(p));
    taskbar();
}
void JobTracker::speed(KJob *job, unsigned long v)
{
    if (const auto w = m_windows.value(job))
        w->speed(v);
}

void JobTracker::taskbar()
{
    int sum = 0, n = 0;
    for (const auto &w : std::as_const(m_windows))
        if (w && w->isVisible())
            sum += w->value(), ++n;
    static int last = -1;
    const int now = n ? sum / n : -1;
    if (now == last)
        return;
    last = now;
    auto m = QDBusMessage::createSignal("/org/lin09/explorer", "com.canonical.Unity.LauncherEntry", "Update");
    m << QStringLiteral("application://org.lin09.explorer.desktop") << QVariantMap{{"progress-visible", now >= 0}, {"progress", qMax(0, now) / 100.0}};
    QDBusConnection::sessionBus().send(m);
}

// ---------------------------------------------------------------- questions

static bool confirm(const QList<QUrl> &urls, bool forGood, QWidget *window)
{
    if (!forGood && !App::config().readEntry("ConfirmDelete", true))
        return true;
    const QFileInfo f(urls[0].isLocalFile() ? urls[0].toLocalFile() : QString());
    const bool one = urls.size() == 1, dir = one && f.isDir();
    const QString what = one ? dir ? "this folder" : "this file" : QStringLiteral("these %1 items").arg(urls.size());
    Dialog d(window, one ? dir ? "Delete Folder" : "Delete File" : "Delete Multiple Items");
    d.setInstruction(forGood ? "Are you sure you want to permanently delete " + what + "?" : "Are you sure you want to move " + what + " to the Recycle Bin?", icon(forGood ? "edit-delete" : "user-trash-full", "user-trash"));
    if (one) {
        auto *row = new QHBoxLayout;
        auto *pic = new QLabel;
        const auto type = QMimeDatabase().mimeTypeForUrl(urls[0]);
        pic->setPixmap(icon(dir ? Places::iconName(urls[0]) : type.iconName(), "text-x-generic").pixmap(QSize(48, 48), d.devicePixelRatio()));
        row->addSpacing(10);
        row->addWidget(pic, 0, Qt::AlignTop);
        QString t = urls[0].fileName();
        if (f.exists())
            t += "\nType: " + (dir ? QStringLiteral("File folder") : kindText(type, urls[0].fileName())) + (dir ? QString() : "\nSize: " + sizeText(f.size())) + "\nDate modified: " + dateText(f.lastModified());
        row->addWidget(label(t), 1);
        d.body()->addLayout(row);
    }
    d.addButton("Yes", true);
    d.addButton("No");
    d.setMinimumWidth(430);
    return d.choose() == 0;
}

void UndoAsker::jobError(KIO::Job *job)
{
    // later, because this runs inside of the job
    QTimer::singleShot(0, qApp, [w = QPointer<QWidget>(parentWidget()), t = job->errorString()] { error(w, "Explorer", "This could not be undone", t); });
}
bool UndoAsker::copiedFileWasModified(const QUrl &, const QUrl &dest, const QDateTime &, const QDateTime &destTime)
{
    return ask(parentWidget(), "Undo Copy", QStringLiteral("'%1' has been changed since it was copied").arg(dest.fileName()),
               QStringLiteral("Date modified: %1\n\nUndo deletes the copy together with the changes.").arg(dateText(destTime)), {"Delete the copy", "Keep it"}, 1, icon("dialog-warning")) == 0;
}
void UndoAsker::virtual_hook(int id, void *data)
{
    if (id != HookGetAskUserActionInterface)
        return UiInterface::virtual_hook(id, data);
    m_asker = std::make_unique<Asker>(parentWidget());
    *static_cast<KIO::AskUserActionInterface **>(data) = m_asker.get();
}

Asker::Asker(QWidget *window) : KIO::WidgetsAskUserActionHandler(window), m_window(window) { setWindow(window); }

void Asker::askUserDelete(const QList<QUrl> &urls, DeletionType type, ConfirmationType, QWidget *parent)
{
    QMetaObject::invokeMethod(this, [this, urls, type, w = QPointer<QWidget>(parent ? parent : m_window.data())] {
        const bool yes = confirm(urls, type != Trash, w);
        Q_EMIT askUserDeleteResult(yes, urls, type, w);
    }, Qt::QueuedConnection);
}
void Asker::askUserRename(KJob *job, const QString &title, const QUrl &src, const QUrl &dest, KIO::RenameDialog_Options o, KIO::filesize_t sizeSrc, KIO::filesize_t sizeDest, const QDateTime &cs, const QDateTime &cd, const QDateTime &mtimeSrc, const QDateTime &mtimeDest)
{
    if (!(o & KIO::RenameDialog_Overwrite) || (o & KIO::RenameDialog_OverwriteItself)) { // the odd cases stay with KDE's own window
        if (src == dest && o & KIO::RenameDialog_OverwriteItself) {
            const QUrl dir = dest.adjusted(QUrl::RemoveFilename);
            QUrl to = dir;
            to.setPath(dir.path() + KFileUtils::suggestName(dir, dest.fileName()));
            QMetaObject::invokeMethod(this, [=, this] { Q_EMIT askUserRenameResult(KIO::Result_Rename, to, job); }, Qt::QueuedConnection);
            return;
        }
        WidgetsAskUserActionHandler::askUserRename(job, title, src, dest, o, sizeSrc, sizeDest, cs, cd, mtimeSrc, mtimeDest);
        return;
    }
    const auto *copy = qobject_cast<KIO::CopyJob *>(job);
    const bool move = copy && copy->operationMode() == KIO::CopyJob::Move;
    const bool dir = o & KIO::RenameDialog_DestIsDirectory, many = o & KIO::RenameDialog_MultipleItems;
    auto *d = new Dialog(m_window, dir ? "Confirm Folder Replace" : move ? "Move File" : "Copy File");
    d->setAttribute(Qt::WA_DeleteOnClose);
    d->setModal(true);
    const QUrl folder = dest.adjusted(QUrl::RemoveFilename);
    QUrl other = folder;
    other.setPath(folder.path() + KFileUtils::suggestName(folder, dest.fileName()));
    auto *all = new QCheckBox("Do this for all conflicts");
    all->setVisible(many);
    auto answer = std::make_shared<bool>(false);
    const auto say = [=, this](KIO::RenameDialog_Result r, const QUrl &to = {}) {
        if (*answer)
            return;
        *answer = true;
        JobTracker::self()->hold(job, false);
        Q_EMIT askUserRenameResult(r, to, job);
        d->close();
    };
    connect(d, &QDialog::finished, this, [=] { say(KIO::Result_Cancel); });
    if (dir) {
        d->setInstruction(QStringLiteral("This destination already contains a folder named '%1'.").arg(dest.fileName()), icon("dialog-warning"));
        d->body()->addWidget(label("If any files have the same names, you will be asked if you want to replace those files.\n\nDo you still want to merge this folder with the one that is there?"));
        d->body()->addWidget(all);
        QPushButton *b = d->addButton("Yes", true);
        b->disconnect();
        connect(b, &QPushButton::clicked, d, [=] { say(all->isChecked() ? KIO::Result_OverwriteAll : KIO::Result_Overwrite, dest); });
        b = d->addButton("No");
        b->disconnect();
        connect(b, &QPushButton::clicked, d, [=] { say(all->isChecked() ? KIO::Result_AutoSkip : KIO::Result_Skip); });
        b = d->addButton("Cancel");
    } else {
        d->setInstruction("There is already a file with the same name in this location.");
        d->body()->addWidget(label("Click the file you want to keep"));
        const auto facts = [](const QUrl &u, KIO::filesize_t size, const QDateTime &t, const QDateTime &t2, KIO::filesize_t size2) {
            QString s = u.fileName() + "\n" + Places::name(u.adjusted(QUrl::RemoveFilename)) + " (" + Places::toText(u.adjusted(QUrl::RemoveFilename)) + ")";
            if (size != KIO::filesize_t(-1))
                s += "\nSize: " + sizeText(qint64(size)) + (size2 != KIO::filesize_t(-1) && size > size2 ? " (larger)" : "");
            if (t.isValid())
                s += "\nDate modified: " + dateText(t.toLocalTime()) + (t2.isValid() && t > t2 ? " (newer)" : "");
            return s;
        };
        const auto pic = icon(QMimeDatabase().mimeTypeForUrl(dest).iconName(), "text-x-generic");
        auto *a = new CommandLink(move ? "Move and Replace" : "Copy and Replace", QStringLiteral("Replace the file in the destination folder with the file you are %1:\n").arg(move ? "moving" : "copying") + facts(src, sizeSrc, mtimeSrc, mtimeDest, sizeDest), d, pic);
        auto *b = new CommandLink(move ? "Don't move" : "Don't copy", "No files will be changed. Leave this file in the destination folder:\n" + facts(dest, sizeDest, mtimeDest, mtimeSrc, sizeSrc), d, pic);
        auto *c = new CommandLink(move ? "Move, but keep both files" : "Copy, but keep both files", QStringLiteral("The file you are %1 will be renamed \"%2\"").arg(move ? "moving" : "copying", other.fileName()), d);
        connect(a, &QAbstractButton::clicked, d, [=] { say(all->isChecked() ? KIO::Result_OverwriteAll : KIO::Result_Overwrite, dest); });
        connect(b, &QAbstractButton::clicked, d, [=] { say(all->isChecked() ? KIO::Result_AutoSkip : KIO::Result_Skip); });
        connect(c, &QAbstractButton::clicked, d, [=] { say(all->isChecked() ? KIO::Result_AutoRename : KIO::Result_Rename, all->isChecked() ? QUrl() : other); });
        for (QWidget *x : {static_cast<QWidget *>(a), static_cast<QWidget *>(b), static_cast<QWidget *>(c)})
            d->body()->addWidget(x);
        d->addFooter(all);
        if (many) {
            auto *s = d->addButton("Skip");
            s->disconnect();
            connect(s, &QPushButton::clicked, d, [=] { say(KIO::Result_Skip); });
        }
        d->addButton("Cancel");
        a->setFocus();
    }
    d->setMinimumWidth(520);
    JobTracker::self()->hold(job, true);
    d->show();
}

void Asker::askUserSkip(KJob *job, KIO::SkipDialog_Options o, const QString &text)
{
    auto *d = new Dialog(m_window, "Explorer");
    d->setAttribute(Qt::WA_DeleteOnClose);
    d->setModal(true);
    d->setInstruction("This file could not be finished", icon("dialog-warning"));
    d->body()->addWidget(label(text));
    auto *all = new QCheckBox("Do this for all current items");
    all->setVisible(o & KIO::SkipDialog_MultipleItems);
    d->addFooter(all);
    auto done = std::make_shared<bool>(false);
    const auto say = [=, this](KIO::SkipDialog_Result r) {
        if (*done)
            return;
        *done = true;
        JobTracker::self()->hold(job, false);
        Q_EMIT askUserSkipResult(r, job);
        d->close();
    };
    connect(d, &QDialog::finished, this, [=] { say(KIO::Result_Cancel); });
    const auto add = [&](const QString &t, auto f, bool def = false) {
        auto *b = d->addButton(t, def);
        b->disconnect();
        connect(b, &QPushButton::clicked, d, f);
    };
    add("Try Again", [=] { say(KIO::Result_Retry); }, true);
    if (o & KIO::SkipDialog_MultipleItems)
        add("Skip", [=] { say(all->isChecked() ? KIO::Result_AutoSkip : KIO::Result_Skip); });
    d->addButton("Cancel");
    d->setMinimumWidth(460);
    JobTracker::self()->hold(job, true);
    d->show();
}

// ---------------------------------------------------------------- work with files

namespace
{
class Delegate : public KIO::JobUiDelegate
{
public:
    explicit Delegate(QWidget *w) : JobUiDelegate(KJobUiDelegate::AutoHandlingDisabled, w, {new Asker(w)}) {}
};

bool sameDrive(const QUrl &a, const QUrl &b)
{
    if (!a.isLocalFile() || !b.isLocalFile())
        return a.scheme() == b.scheme() && a.host() == b.host() && !a.isLocalFile();
    // the numbers of the devices differ between the parts of a Btrfs drive, the drive itself doesn't
    const QStorageInfo x(a.adjusted(QUrl::RemoveFilename).toLocalFile()), y(b.toLocalFile());
    return x.isValid() && y.isValid() && x.device() == y.device();
}
}

namespace Files
{
void attach(KJob *job, QWidget *window)
{
    if (auto *j = qobject_cast<KIO::Job *>(job))
        j->setUiDelegate(new Delegate(window));
    const QPointer<QWidget> w = window;
    QObject::connect(job, &KJob::result, qApp, [job, w] {
        if (job->error() && job->error() != KJob::KilledJobError && job->error() != KIO::ERR_USER_CANCELED)
            error(w, "Explorer", "This could not be done", job->errorString());
    });
}

/// Copies them to a folder for a program. The folders of yesterday go away, so nothing can be saved to a copy.
static void copyForProgram(const QList<QUrl> &urls, QWidget *window, std::function<void(const QString &folder)> then)
{
    const QDir all(QStandardPaths::writableLocation(QStandardPaths::CacheLocation));
    all.mkpath(".");
    for (const auto &old : all.entryInfoList({"files-*"}, QDir::Dirs))
        if (old.lastModified().daysTo(QDateTime::currentDateTime()) > 0)
            QDir(old.filePath()).removeRecursively();
    QTemporaryDir to(all.filePath("files-XXXXXX"));
    to.setAutoRemove(false);
    auto *job = KIO::copy(urls, QUrl::fromLocalFile(to.path()));
    attach(job, window);
    QObject::connect(job, &KJob::result, qApp, [job, then, path = to.path()] {
        if (job->error())
            return;
        for (const auto &f : QDir(path).entryInfoList(QDir::Files))
            QFile::setPermissions(f.filePath(), QFile::ReadOwner);
        then(path);
    });
}

void withPaths(const QList<QUrl> &urls, QWidget *window, std::function<void(const QStringList &)> then)
{
    struct Paths {
        QStringList list;
        QList<QUrl> toCopy;
        int open = 1;
    };
    auto p = std::make_shared<Paths>();
    p->list.resize(urls.size());
    const auto done = [p, urls, then, window = QPointer(window)] {
        if (--p->open)
            return;
        if (p->toCopy.isEmpty())
            return then(p->list);
        copyForProgram(p->toCopy, window, [p, urls, then](const QString &folder) {
            for (int n = 0; n < urls.size(); ++n)
                if (p->list[n].isEmpty())
                    p->list[n] = folder + '/' + urls[n].fileName();
            then(p->list);
        });
    };
    for (int n = 0; n < urls.size(); ++n) {
        if (urls[n].isLocalFile()) {
            p->list[n] = urls[n].toLocalFile();
            continue;
        }
        if (!Places::archiveFile(urls[n]).isEmpty()) { // the paths of KIO-FUSE into an archive lead nowhere
            p->toCopy << urls[n];
            continue;
        }
        ++p->open;
        Bus{"org.kde.KIOFuse", "/org/kde/KIOFuse", true}.later(qApp, "org.kde.KIOFuse.VFS", "mountUrl", {urls[n].toString()}, [p, n, done, url = urls[n]](const QDBusMessage &m) {
            if (m.type() == QDBusMessage::ReplyMessage)
                p->list[n] = m.arguments().value(0).toString();
            if (p->list[n].isEmpty())
                p->toCopy << url;
            done();
        });
    }
    if (!urls.isEmpty())
        done();
}

static bool local(const QList<QUrl> &urls)
{
    return std::all_of(urls.begin(), urls.end(), [](const QUrl &u) { return u.isLocalFile(); });
}

void open(const QList<QUrl> &urls, const KService::Ptr &program, QWidget *window)
{
    const auto start = [program, window = QPointer(window)](const QList<QUrl> &l) {
        auto *job = new KIO::ApplicationLauncherJob(program);
        job->setUrls(l);
        job->setUiDelegate(KIO::createDefaultJobUiDelegate(KJobUiDelegate::AutoHandlingEnabled, window));
        job->start();
    };
    const auto known = KIO::DesktopExecParser::supportedProtocols(*program);
    if (local(urls) || std::all_of(urls.begin(), urls.end(), [&](const QUrl &u) { return KIO::DesktopExecParser::isProtocolInSupportedList(u, known); }))
        return start(urls);
    withPaths(urls, window, [start](const QStringList &paths) {
        QList<QUrl> l;
        for (const auto &p : paths)
            l << QUrl::fromLocalFile(p);
        start(l);
    });
}

void openWith(const QList<QUrl> &urls, QWidget *window)
{
    if (urls.isEmpty())
        return;
    if (const auto program = OpenWith::choose(urls, KFileItem(urls.first()).determineMimeType().name(), window))
        open(urls, program, window);
}

static void collect(KIO::CopyJob *job, std::function<void(const QList<QUrl> &)> then)
{
    if (!then)
        return;
    auto made = std::make_shared<QList<QUrl>>();
    QObject::connect(job, &KIO::CopyJob::copyingDone, job, [made, job](KIO::Job *, const QUrl &, const QUrl &to) {
        if (Places::same(to.adjusted(QUrl::RemoveFilename), job->destUrl()) || Places::same(to, job->destUrl()))
            *made << to;
    });
    QObject::connect(job, &KIO::CopyJob::copyingLinkDone, job, [made](KIO::Job *, const QUrl &, const QString &, const QUrl &to) { *made << to; });
    QObject::connect(job, &KJob::result, qApp, [made, then] { then(*made); });
}

void transfer(What what, const QList<QUrl> &urls, const QUrl &to, QWidget *window, std::function<void(const QList<QUrl> &)> then)
{
    if (urls.isEmpty() || !to.isValid())
        return;
    if (what == What::Link && urls.size() == 1 && Places::same(urls[0].adjusted(QUrl::RemoveFilename), to)) { // "x - Shortcut" beside the file itself
        QUrl d = to;
        const auto name = urls[0].fileName() + " - Shortcut";
        d.setPath(to.path() + (to.path().endsWith('/') ? "" : "/") + (KFileUtils::suggestName(to, name) != name && QFileInfo::exists(to.toLocalFile() + '/' + name) ? KFileUtils::suggestName(to, name) : name));
        auto *job = KIO::linkAs(urls[0], d);
        attach(job, window);
        KIO::FileUndoManager::self()->recordCopyJob(job);
        if (then)
            QObject::connect(job, &KJob::result, qApp, [then, d] { then({d}); });
        return;
    }
    if (what == What::Copy && urls.size() <= 40 && to.isLocalFile() && Places::same(urls[0].adjusted(QUrl::RemoveFilename), to)) { // "Letter - Copy.txt"
        auto made = std::make_shared<QList<QUrl>>();
        auto left = std::make_shared<int>(urls.size());
        for (const auto &u : urls) {
            const QFileInfo f(u.toLocalFile());
            const auto end = f.isDir() ? QString() : QMimeDatabase().suffixForFileName(f.fileName());
            const auto base = end.isEmpty() ? f.fileName() : f.fileName().chopped(end.size() + 1);
            QString name;
            for (int n = 1; name.isEmpty() || QFileInfo::exists(to.toLocalFile() + '/' + name); ++n)
                name = base + (n == 1 ? QStringLiteral(" - Copy") : QStringLiteral(" - Copy (%1)").arg(n)) + (end.isEmpty() ? QString() : '.' + end);
            QUrl d = to;
            d.setPath(to.path() + (to.path().endsWith('/') ? "" : "/") + name);
            auto *job = KIO::copyAs(u, d);
            attach(job, window);
            KIO::FileUndoManager::self()->recordCopyJob(job);
            QObject::connect(job, &KJob::result, qApp, [=] {
                if (!job->error())
                    *made << d;
                if (!--*left && then)
                    then(*made);
            });
        }
        return;
    }
    auto *job = what == What::Copy ? KIO::copy(urls, to) : what == What::Move ? KIO::move(urls, to) : KIO::link(urls, to);
    attach(job, window);
    KIO::FileUndoManager::self()->recordCopyJob(job);
    collect(job, then);
}

bool canPaste() { return KIO::canPasteMimeData(QGuiApplication::clipboard()->mimeData()); }

void paste(const QUrl &to, QWidget *window, bool links, std::function<void(const QList<QUrl> &)> then)
{
    const auto *m = QGuiApplication::clipboard()->mimeData();
    const auto urls = KUrlMimeData::urlsFromMimeData(m);
    if (urls.isEmpty()) {
        if (!KIO::canPasteMimeData(m))
            return;
        auto *job = KIO::paste(m, to);
        attach(job, window);
        QObject::connect(job, &KIO::PasteJob::itemCreated, qApp, [then](const QUrl &u) {
            if (then)
                then({u});
        });
        return;
    }
    const bool cut = KIO::isClipboardDataCut(m);
    if (cut && Places::same(urls[0].adjusted(QUrl::RemoveFilename), to))
        return;
    transfer(links ? What::Link : cut ? What::Move : What::Copy, urls, to, window, then);
    if (cut && !links)
        QGuiApplication::clipboard()->clear();
}

void toClipboard(const QList<QUrl> &urls, bool cut)
{
    if (urls.isEmpty())
        return;
    auto *m = new QMimeData;
    KUrlMimeData::setUrls(urls, urls, m);
    KIO::setClipboardDataCut(m, cut);
    QStringList names;
    for (const auto &u : urls)
        names << (u.isLocalFile() ? u.toLocalFile() : u.toString());
    m->setText(names.join('\n'));
    QGuiApplication::clipboard()->setMimeData(m);
}

QList<QUrl> cutUrls()
{
    const auto *m = QGuiApplication::clipboard()->mimeData();
    return m && KIO::isClipboardDataCut(m) ? KUrlMimeData::urlsFromMimeData(m) : QList<QUrl>();
}

/// "Don't move files to the Recycle Bin" in the properties of the Recycle Bin. Each drive has its own.
static bool binIsOff(const QString &file)
{
    const auto off = App::config("Recycle Bin Off");
    if (off.keyList().isEmpty())
        return false;
    const QStorageInfo drive(QFileInfo(file).path());
    return off.readEntry(drive.device() == QStorageInfo(QDir::homePath()).device() ? QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/Trash" : drive.rootPath() + "/.Trash-" + QString::number(getuid()), false);
}

void remove(const QList<QUrl> &urls, bool forGood, QWidget *window)
{
    if (urls.isEmpty())
        return;
    const bool inTrash = urls[0].scheme() == "trash";
    forGood = forGood || inTrash || !urls[0].isLocalFile() || binIsOff(urls[0].toLocalFile());
    if (!confirm(urls, forGood, window))
        return;
    if (forGood) {
        auto *job = KIO::del(urls);
        attach(job, window);
        return;
    }
    auto *job = KIO::trash(urls);
    job->setUiDelegate(new Delegate(window));
    KIO::FileUndoManager::self()->recordJob(KIO::FileUndoManager::Trash, urls, Places::trash(), job);
    const QPointer<QWidget> w = window;
    QObject::connect(job, &KJob::result, qApp, [job, urls, w] {
        if (!job->error() || job->error() == KJob::KilledJobError || job->error() == KIO::ERR_USER_CANCELED)
            return;
        // no Recycle Bin on this drive, or it is full
        if (ask(w, "Delete", "These items can't go to the Recycle Bin", job->errorString() + "\n\nDo you want to delete them permanently instead?", {"Delete", "Cancel"}, 1, icon("dialog-warning")) == 0)
            attach(KIO::del(urls), w);
    });
}

void emptyTrash(QWidget *window)
{
    if (ask(window, "Empty Recycle Bin", "Are you sure you want to permanently delete all items in the Recycle Bin?", {}, {"Yes", "No"}, 0, icon("user-trash-full", "user-trash")) != 0)
        return;
    auto *job = KIO::emptyTrash();
    attach(job, window);
    KNotification::event("Trash: emptied", {}, {}, KNotification::DefaultEvent);
}

void restore(const QList<QUrl> &urls, QWidget *window)
{
    if (urls.isEmpty())
        return;
    auto *job = KIO::restoreFromTrash(urls);
    attach(job, window);
}

void drop(QDropEvent *e, const QUrl &to, QWidget *window, std::function<void(const QList<QUrl> &)> then)
{
    const auto *m = e->mimeData();
    const auto urls = KUrlMimeData::urlsFromMimeData(m, KUrlMimeData::PreferLocalUrls);
    if (to.scheme() == "trash") {
        e->setDropAction(Qt::MoveAction);
        e->accept();
        if (!urls.isEmpty())
            QTimer::singleShot(0, window, [urls, window] { remove(urls, false, window); });
        return;
    }
    if (urls.isEmpty()) { // text or a picture from another program becomes a file
        if (m->hasImage() || m->hasText()) {
            auto *copy = new QMimeData;
            for (const auto &f : m->formats())
                copy->setData(f, m->data(f));
            e->setDropAction(Qt::CopyAction);
            e->accept();
            auto *job = KIO::paste(copy, to);
            attach(job, window);
            QObject::connect(job, &KJob::finished, copy, &QObject::deleteLater);
        }
        return;
    }
    const auto mods = e->modifiers();
    if (to.isLocalFile() && urls.size() && QFileInfo(to.toLocalFile()).isExecutable() && !QFileInfo(to.toLocalFile()).isDir())
        return;
    What what = sameDrive(urls[0], to) ? What::Move : What::Copy;
    if (mods & Qt::AltModifier || (mods & Qt::ControlModifier && mods & Qt::ShiftModifier))
        what = What::Link;
    else if (mods & Qt::ControlModifier)
        what = What::Copy;
    else if (mods & Qt::ShiftModifier)
        what = What::Move;
    if (urls[0].scheme() == "trash")
        what = What::Move;
    const bool ask = e->buttons() & Qt::RightButton;
    e->setDropAction(what == What::Copy ? Qt::CopyAction : what == What::Move ? Qt::MoveAction : Qt::LinkAction);
    e->accept();
    if (what == What::Move && Places::same(urls[0].adjusted(QUrl::RemoveFilename), to))
        return;
    if (!ask) {
        QTimer::singleShot(0, window, [=] { transfer(what, urls, to, window, then); });
        return;
    }
    auto *menu = new QMenu(window);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    const auto add = [&](const QString &t, What w) {
        auto *a = menu->addAction(t, window, [=] { transfer(w, urls, to, window, then); });
        if (w == what)
            menu->setDefaultAction(a);
    };
    add("Copy here", What::Copy);
    add("Move here", What::Move);
    add("Create shortcuts here", What::Link);
    menu->addSeparator();
    menu->addAction("Cancel");
    menu->popup(QCursor::pos());
}

static QUrl child(const QUrl &dir, const QString &name)
{
    QUrl u = dir;
    u.setPath(dir.path() + (dir.path().endsWith('/') ? "" : "/") + name);
    return u;
}

void newFolder(const QUrl &in, QWidget *window, std::function<void(const QUrl &)> then)
{
    QString name = "New folder";
    if (in.isLocalFile())
        for (int n = 2; QFileInfo::exists(in.toLocalFile() + '/' + name); ++n)
            name = QStringLiteral("New folder (%1)").arg(n);
    const QUrl u = child(in, name);
    auto *job = KIO::mkdir(u);
    attach(job, window);
    KIO::FileUndoManager::self()->recordJob(KIO::FileUndoManager::Mkdir, {}, u, job);
    QObject::connect(job, &KJob::result, qApp, [job, u, then] {
        if (!job->error())
            then(u);
    });
}

void newFile(const QUrl &in, const QString &wanted, const QByteArray &data, QWidget *window, std::function<void(const QUrl &)> then)
{
    QString name = wanted;
    if (in.isLocalFile()) {
        const auto base = QFileInfo(wanted).completeBaseName(), end = QFileInfo(wanted).suffix();
        for (int n = 2; QFileInfo::exists(in.toLocalFile() + '/' + name); ++n)
            name = QStringLiteral("%1 (%2).%3").arg(base).arg(n).arg(end);
    }
    const QUrl u = child(in, name);
    auto *job = KIO::storedPut(data, u, -1, KIO::HideProgressInfo);
    attach(job, window);
    KIO::FileUndoManager::self()->recordJob(KIO::FileUndoManager::Put, {}, u, job);
    QObject::connect(job, &KJob::result, qApp, [job, u, then] {
        if (!job->error())
            then(u);
    });
}

static void runJob(ArchiveJob *job, const QString &failed, QWidget *window, std::function<void(ArchiveJob *)> then)
{
    const QPointer<QWidget> w = window;
    KIO::getJobTracker()->registerJob(job);
    QObject::connect(job, &KJob::result, qApp, [job, failed, w, then] {
        if (job->error() == ArchiveJob::Failed)
            error(w, "Explorer", failed, job->errorText());
        else if (job->error() != KJob::KilledJobError)
            then(job);
    });
    job->start();
}

void compress(const QList<QUrl> &urls, QWidget *window, std::function<void(const QUrl &)> then)
{
    QStringList files;
    for (const auto &u : urls)
        if (u.isLocalFile())
            files << u.adjusted(QUrl::StripTrailingSlash).toLocalFile();
    if (files.isEmpty())
        return error(window, "Explorer", "The zipped folder could not be made", "This works only with files on this computer. Copy them to it first.");
    // named after the first item, beside it
    const QFileInfo f(files[0]);
    const auto base = f.path() + '/' + (f.isDir() || f.completeBaseName().isEmpty() ? f.fileName() : f.completeBaseName());
    auto to = base + ".zip";
    for (int n = 2; QFileInfo::exists(to); ++n)
        to = base + QStringLiteral(" (%1).zip").arg(n);
    runJob(ArchiveJob::pack(files, to), "The zipped folder could not be made", window, [to, then](ArchiveJob *) {
        if (then)
            then(QUrl::fromLocalFile(to));
    });
}

static ArchiveJob::Answer askReplace(ArchiveJob *job, const QString &file, QWidget *window)
{
    using Answer = ArchiveJob::Answer;
    const QFileInfo old(file);
    Dialog d(window, "Copy File");
    d.setInstruction("There is already a file with the same name in this location.");
    d.body()->addWidget(label("Click the file you want to keep"));
    auto answer = Answer::Cancel;
    const auto pic = icon(QMimeDatabase().mimeTypeForFile(old).iconName(), "text-x-generic");
    auto *all = new QCheckBox("Do this for all conflicts");
    const auto add = [&](const QString &title, const QString &text, Answer one, Answer every) {
        auto *b = new CommandLink(title, text, &d, pic);
        QObject::connect(b, &QAbstractButton::clicked, &d, [&, one, every] { answer = all->isChecked() ? every : one, d.accept(); });
        d.body()->addWidget(b);
    };
    add("Copy and Replace", "Replace the file in the destination folder with the file from the zipped folder.", Answer::Replace, Answer::ReplaceAll);
    add("Don't copy", "No files will be changed. Leave this file in the destination folder:\n" + old.fileName() + "\nSize: " + sizeText(old.size()) + "\nDate modified: " + dateText(old.lastModified()), Answer::Skip, Answer::SkipAll);
    d.addFooter(all);
    d.addButton("Cancel");
    d.setMinimumWidth(500);
    JobTracker::self()->hold(job, true);
    d.choose();
    JobTracker::self()->hold(job, false);
    return answer;
}

/// Unpacks, and asks for the password as often as it takes
static void unpack(const QString &archive, const QString &to, const QString &password, QWidget *window, std::function<void()> then)
{
    const QPointer<QWidget> w = window;
    auto *job = ArchiveJob::unpack(archive, to, password);
    job->exists = [job, w](const QString &file) { return askReplace(job, file, w); };
    runJob(job, "The files could not be extracted. The zipped folder may be damaged.", window, [=](ArchiveJob *job) {
        if (job->error() != ArchiveJob::NeedsPassword)
            return then();
        Dialog d(w, "Password needed");
        d.setInstruction(password.isEmpty() ? "These files are password protected" : "The password you entered is not correct", icon("dialog-password"));
        d.body()->addWidget(label("Enter the password of \"" + QFileInfo(archive).fileName() + "\":"));
        auto *line = new QLineEdit;
        line->setEchoMode(QLineEdit::Password);
        d.body()->addWidget(line);
        d.addButton("OK", true);
        d.addButton("Cancel");
        d.setMinimumWidth(400);
        line->setFocus();
        if (d.choose() == 0 && !line->text().isEmpty())
            unpack(archive, to, line->text(), w, then);
    });
}

void extract(const QUrl &archive, QWidget *window)
{
    const QFileInfo f(archive.toLocalFile());
    auto name = f.completeBaseName();
    if (name.endsWith(".tar", Qt::CaseInsensitive))
        name.chop(4);
    Dialog d(window, "Extract Compressed (Zipped) Folders");
    d.setInstruction("Select a Destination and Extract Files", icon("application-zip"));
    d.body()->addWidget(label("Files will be extracted to this folder:"));
    auto *row = new QHBoxLayout;
    auto *path = new QLineEdit(f.path() + '/' + name);
    auto *browse = new QPushButton("Browse...");
    row->addWidget(path, 1);
    row->addWidget(browse);
    d.body()->addLayout(row);
    auto *showThem = new QCheckBox("Show extracted files when complete");
    showThem->setChecked(true);
    d.body()->addWidget(showThem);
    QObject::connect(browse, &QPushButton::clicked, &d, [&] {
        const auto p = QFileDialog::getExistingDirectory(&d, "Select a destination", f.path());
        if (!p.isEmpty())
            path->setText(p);
    });
    d.addButton("Extract", true);
    d.addButton("Cancel");
    d.setMinimumWidth(500);
    if (d.choose() != 0 || path->text().trimmed().isEmpty())
        return;
    auto to = path->text().trimmed();
    if (to.startsWith("~/"))
        to = QDir::homePath() + to.mid(1);
    if (!QDir(f.path()).mkpath(to) || !QFileInfo(to = QDir(f.path()).absoluteFilePath(to)).isWritable())
        return error(window, "Explorer", "The files can't be extracted there", "You don't have permission to write to this folder:\n" + to);
    unpack(f.filePath(), to, {}, window, [to, open = showThem->isChecked()] {
        if (open)
            Lin09::run("lin09-explorer", {to});
    });
}
}
