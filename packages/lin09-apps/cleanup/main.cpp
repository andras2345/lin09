// SPDX-License-Identifier: GPL-2.0-or-later
// Disk Cleanup: finds files that are not needed any more, and deletes those that were chosen
#include "dialogs.h"
#include "system.h"
#include <KIO/EmptyTrashJob>
#include <QCheckBox>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QGroupBox>
#include <QHeaderView>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QTabWidget>
#include <QThread>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <atomic>
#include <unistd.h>

using namespace Lin09;

static const QString helper = "/usr/libexec/lin09-cleanup-helper";

struct Item {
    QString id, name, icon, text;
    bool chosen = false;
    QString view;            ///< the folder behind "View Files"
    QStringList folders;     ///< what is in them goes away
    int days = 0;            ///< only files that nobody touched for so long
    qint64 size = 0;
    bool system = false;     ///< done by the helper
};

static QStringList matching(const QString &pattern)
{
    QStringList found{pattern.startsWith('/') ? "/" : ""};
    for (const auto &part : pattern.split('/', Qt::SkipEmptyParts)) {
        QStringList next;
        for (const auto &base : std::as_const(found)) {
            if (!part.contains('*')) {
                if (QFileInfo::exists(base + part))
                    next << base + part + '/';
                continue;
            }
            for (const auto &e : QDir(base).entryList({part}, QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot))
                next << base + e + '/';
        }
        found = next;
    }
    return found;
}

/// Goes through the files of an item. Links are never followed.
static void each(const Item &item, const std::function<void(const QFileInfo &)> &with)
{
    const auto limit = QDateTime::currentDateTime().addDays(-item.days);
    const auto me = getuid();
    for (const auto &folder : item.folders) {
        QDirIterator it(folder, QDir::Files | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const auto f = it.nextFileInfo();
            if (item.days && (f.lastModified() > limit || f.ownerId() != me || (!f.isFile() && !f.isSymLink())))
                continue;
            with(f);
        }
    }
}

static QList<Item> itemsOf(const QString &drive)
{
    const auto home = QDir::homePath(), cache = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation);
    const auto here = QStorageInfo(drive).device() == QStorageInfo(home).device() || drive == "/";
    const auto bin = here ? QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/Trash" : QDir(drive).filePath(QStringLiteral(".Trash-%1").arg(getuid()));
    const Item trash{"trash", "Recycle Bin", "user-trash-full", "The Recycle Bin contains files you have deleted from your computer. These files are not permanently removed until you empty the Recycle Bin.", false, "trash:/", {bin + "/files", bin + "/info"}};
    if (!here)
        return {trash};
    QStringList web;
    for (const auto &p : {"/mozilla/firefox/*/cache2", "/mozilla/firefox/*/startupCache", "/chromium/*/Cache", "/chromium/*/Code Cache", "/google-chrome/*/Cache", "/google-chrome/*/Code Cache"})
        web += matching(cache + p);
    web += matching(home + "/.var/app/*/cache/mozilla/firefox/*/cache2");
    return {{"web", "Temporary Internet Files", "applications-internet", "The Temporary Internet Files folder contains webpages stored on your hard disk for quick viewing. Your personalized settings for webpages will be left intact.", true, web.value(0), web},
            trash,
            {"temp", "Temporary Files", "folder-temp", "Programs sometimes store temporary information in a TEMP folder. Before a program closes, it usually deletes this information.\n\nYou can safely delete temporary files that have not been modified in over a week.", true, "/var/tmp", {"/tmp", "/var/tmp"}, 7},
            {"thumbnails", "Thumbnails", "image-x-generic", "Lin09 keeps a copy of all of your picture, video, and document thumbnails so they can be displayed quickly when you open a folder. If you delete these thumbnails, they will be automatically recreated as needed.", true, cache + "/thumbnails", {cache + "/thumbnails"}}};
}

/// What only the administrator can delete
static QList<Item> systemItems()
{
    return {{"updates", "Downloaded updates", "lin09-update", "Files of updates and programs that were downloaded and are already installed.", true, {}, {}, 0, 0, true},
            {"logs", "System log files", "text-x-log", "Reports of the system and of programs that are older than a week. The Event Viewer shows them.", true, {}, {}, 0, 0, true},
            {"crashes", "System error memory dump files", "application-x-core", "Files that were made when a program stopped working. Only programmers need them.", true, "/var/lib/systemd/coredump", {}, 0, 0, true},
            {"kernels", "Earlier versions of Linux", "lin09-features", "After an update, Lin09 keeps the versions of its core from before. You can start them if the newest one makes trouble. The version that is running now and the newest one stay.", false, {}, {}, 0, 0, true}};
}

/// The window with a green bar, while files are counted or deleted
class Working : public Dialog
{
public:
    Working(const QString &title, const QString &text, const QString &verb) : Dialog(nullptr, title), m_verb(verb)
    {
        auto *row = new QHBoxLayout;
        auto *pic = new QLabel;
        pic->setPixmap(icon("org.lin09.cleanup").pixmap(QSize(32, 32), devicePixelRatio()));
        row->addWidget(pic, 0, Qt::AlignTop);
        row->addSpacing(8);
        row->addWidget(label(text), 1);
        body()->addLayout(row);
        body()->addSpacing(8);
        m_bar->setTextVisible(false);
        m_bar->setFixedHeight(15);
        body()->addWidget(m_bar);
        body()->addWidget(m_what);
        addButton("Cancel");
        setFixedWidth(420);
    }
    void step(const QString &name, int n, int of)
    {
        m_bar->setRange(0, of);
        m_bar->setValue(n);
        m_what->setText(m_verb + " " + name);
    }

private:
    QString m_verb;
    QProgressBar *m_bar = new QProgressBar;
    QLabel *m_what = label(" ");
};

class Cleanup : public QObject
{
    Q_OBJECT
public:
    explicit Cleanup(const QString &drive) : m_drive(drive), m_items(itemsOf(drive))
    {
        m_name = drive == "/" ? "(/)" : drive;
        measure();
    }

private:
    void measure()
    {
        auto *w = new Working("Disk Cleanup", "Disk Cleanup is calculating how much space you will be able to free on " + m_name + ". This may take a few minutes to complete.", "Scanning:");
        w->setAttribute(Qt::WA_DeleteOnClose);
        auto cancel = std::make_shared<std::atomic<bool>>(false);
        auto *t = QThread::create([this, w = QPointer<Working>(w), cancel, items = m_items] {
            for (int n = 0; n < items.size() && !*cancel; ++n) {
                QMetaObject::invokeMethod(qApp, [=] { if (w) w->step(items[n].name, n, items.size()); });
                if (items[n].system)
                    continue;
                qint64 size = 0;
                each(items[n], [&](const QFileInfo &f) { size += f.isSymLink() ? 0 : f.size(); });
                QMetaObject::invokeMethod(qApp, [this, n, size] { m_items[n].size = size; });
            }
        });
        connect(t, &QThread::finished, this, [this, w = QPointer<Working>(w), t, cancel] {
            t->deleteLater();
            if (*cancel)
                return qApp->quit();
            if (w)
                w->disconnect(), w->close();
            choose();
        });
        connect(w, &QDialog::finished, this, [cancel] { *cancel = true; });
        w->show();
        t->start();
    }

    void askHelper(Dialog *from)
    {
        from->setEnabled(false);
        runLater(this, "pkexec", {helper, "sizes"}, [this, d = QPointer<Dialog>(from)](int code, const QString &out) {
            if (!d)
                return;
            d->setEnabled(true);
            if (code)
                return;
            auto all = systemItems();
            for (const auto &line : out.split('\n'))
                for (auto &i : all)
                    if (line.section(' ', 0, 0) == i.id)
                        i.size = line.section(' ', 1, 1).toLongLong();
            m_items += all;
            m_again = true;
            disconnect(d, nullptr, this, nullptr);
            d->close();
            choose();
        });
    }

    void choose()
    {
        auto *d = new Dialog(nullptr, "Disk Cleanup for " + m_name);
        d->setAttribute(Qt::WA_DeleteOnClose);
        qint64 sum = 0;
        for (const auto &i : std::as_const(m_items))
            sum += i.size;
        auto *tabs = new QTabWidget;
        auto *page = new QWidget;
        auto *l = new QVBoxLayout(page);
        l->setContentsMargins(12, 12, 12, 10);
        auto *top = new QHBoxLayout;
        auto *pic = new QLabel;
        pic->setPixmap(icon("org.lin09.cleanup").pixmap(QSize(32, 32), d->devicePixelRatio()));
        top->addWidget(pic);
        top->addSpacing(8);
        top->addWidget(label("You can use Disk Cleanup to free up to " + sizeText(sum) + " of disk space on " + m_name + "."), 1);
        l->addLayout(top);
        l->addSpacing(6);
        l->addWidget(label("Files to delete:"));
        auto *list = new QTreeWidget;
        list->setHeaderHidden(true);
        list->setRootIsDecorated(false);
        list->setColumnCount(2);
        list->header()->setStretchLastSection(false);
        list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
        list->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
        list->setFixedHeight(128);
        l->addWidget(list);
        auto *gain = new QHBoxLayout;
        auto *total = label("", 1, {}, false);
        gain->addWidget(label("Total amount of disk space you gain:", 1, {}, false));
        gain->addStretch(1);
        gain->addWidget(total);
        l->addLayout(gain);
        auto *box = new QGroupBox("Description");
        auto *b = new QVBoxLayout(box);
        auto *text = label("");
        text->setAlignment(Qt::AlignTop | Qt::AlignLeft);
        text->setMinimumHeight(96);
        b->addWidget(text, 1);
        auto *row = new QHBoxLayout;
        auto *view = new QPushButton("View Files");
        if (m_drive == "/" && !m_again) {
            auto *more = new QPushButton(icon("lin09-shield"), "Clean up system files");
            row->addWidget(more);
            connect(more, &QPushButton::clicked, d, [this, d] { askHelper(d); });
        }
        row->addStretch(1);
        row->addWidget(view);
        b->addLayout(row);
        l->addWidget(box);
        l->addWidget(new Link("How does Disk Cleanup work?", nullptr, [] { help("diskcleanup"); }), 0, Qt::AlignLeft);
        tabs->addTab(page, "Disk Cleanup");
        if (m_again) {
            auto *other = new QWidget;
            auto *o = new QVBoxLayout(other);
            o->setContentsMargins(12, 12, 12, 10);
            auto *g = new QGroupBox("Programs and Features");
            auto *gl = new QHBoxLayout(g);
            auto *p = new QPushButton("Clean up...");
            gl->addWidget(label("You can free up more disk space by uninstalling programs that you don't use."), 1);
            gl->addWidget(p, 0, Qt::AlignBottom);
            connect(p, &QPushButton::clicked, d, [] { run("lin09-controlpanel", {"programs"}); });
            o->addWidget(g);
            o->addStretch(1);
            tabs->addTab(other, "More Options");
        }
        d->body()->addWidget(tabs);

        for (int n = 0; n < m_items.size(); ++n) {
            auto *i = new QTreeWidgetItem(list, {m_items[n].name, sizeText(m_items[n].size)});
            i->setIcon(0, icon(m_items[n].icon));
            i->setCheckState(0, m_items[n].chosen ? Qt::Checked : Qt::Unchecked);
            i->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
        }
        const auto add = [=, this] {
            qint64 s = 0;
            for (int n = 0; n < m_items.size(); ++n)
                if (list->topLevelItem(n)->checkState(0) == Qt::Checked)
                    s += m_items[n].size;
            total->setText(sizeText(s));
        };
        connect(list, &QTreeWidget::itemChanged, d, [=, this](QTreeWidgetItem *i) {
            m_items[list->indexOfTopLevelItem(i)].chosen = i->checkState(0) == Qt::Checked;
            add();
        });
        connect(list, &QTreeWidget::currentItemChanged, d, [=, this](QTreeWidgetItem *i) {
            const auto &item = m_items[list->indexOfTopLevelItem(i)];
            text->setText(item.text);
            view->setVisible(!item.view.isEmpty());
        });
        connect(view, &QPushButton::clicked, d, [=, this] { run("lin09-explorer", {m_items[list->indexOfTopLevelItem(list->currentItem())].view}); });
        list->setCurrentItem(list->topLevelItem(0));
        QTimer::singleShot(0, list, [list] { list->setFocus(); });
        add();

        d->addButton("OK", true);
        d->addButton("Cancel");
        d->setFixedWidth(420);
        connect(d, &QDialog::finished, this, [this](int button) {
            if (button != 0 || std::none_of(m_items.cbegin(), m_items.cend(), [](const Item &i) { return i.chosen; }))
                return qApp->quit();
            ask(nullptr, "Disk Cleanup", "Are you sure you want to permanently delete these files?", {}, {"Delete Files", "Cancel"}, 0, icon("dialog-warning")) == 0 ? clean() : choose();
        });
        d->show();
        d->raise();
        d->activateWindow();
    }

    void clean()
    {
        auto *w = new Working("Disk Cleanup", "The Disk Cleanup utility is cleaning up unnecessary files on your machine.", "Cleaning:");
        QStringList root;
        QList<Item> mine;
        bool trash = false;
        for (const auto &i : std::as_const(m_items)) {
            if (!i.chosen)
                continue;
            if (i.system)
                root << i.id;
            else if (i.id == "trash" && i.folders[0].startsWith(QDir::homePath()))
                trash = true;
            else
                mine << i;
        }
        auto cancel = std::make_shared<std::atomic<bool>>(false);
        connect(w, &QDialog::finished, this, [cancel] { *cancel = true; });
        w->show();
        const int all = mine.size() + trash + !root.isEmpty();
        const auto system = [this, w, root, all, cancel] {
            if (root.isEmpty() || *cancel)
                return qApp->quit();
            w->step("System files", all - 1, all);
            runLater(this, "pkexec", QStringList{helper, "clean"} + root, [w](int code, const QString &out) {
                if (code && code != 126 && code != 127)
                    error(w, "Disk Cleanup", "Some files could not be deleted", out);
                qApp->quit();
            });
        };
        auto *t = QThread::create([mine, w, all, cancel] {
            for (int n = 0; n < mine.size() && !*cancel; ++n) {
                QMetaObject::invokeMethod(w, [=] { w->step(mine[n].name, n, all); });
                each(mine[n], [&](const QFileInfo &f) { if (!*cancel) QFile::remove(f.filePath()); });
                if (!mine[n].days) // the empty folders go too
                    for (const auto &folder : mine[n].folders)
                        for (const auto &e : QDir(folder).entryInfoList(QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot | QDir::NoSymLinks))
                            QDir().rmpath(e.filePath());
            }
        });
        connect(t, &QThread::finished, this, [=, this] {
            t->deleteLater();
            if (!trash || *cancel)
                return system();
            w->step("Recycle Bin", mine.size(), all);
            connect(KIO::emptyTrash(), &KJob::result, this, system);
        });
        t->start();
    }

    QString m_drive, m_name;
    QList<Item> m_items;
    bool m_again = false;
};

int main(int argc, char **argv)
{
    App app(argc, argv, {"cleanup", "Disk Cleanup", "Finds files on your hard disk that you can safely delete."});
    app.setQuitOnLastWindowClosed(false);
    const auto path = app.arguments().value(1, "/");
    Cleanup c(QStorageInfo(path).rootPath().isEmpty() ? "/" : QStorageInfo(path).device() == QStorageInfo("/").device() ? "/" : QStorageInfo(path).rootPath());
    return app.exec();
}
#include "main.moc"
