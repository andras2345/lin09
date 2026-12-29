// SPDX-License-Identifier: GPL-2.0-or-later
#include "properties.h"
#include "../openwith/window.h"
#include "model.h"
#include "places.h"
#include "propertysheet.h"
#include "system.h"
#include "userfolders.h"
#include <KApplicationTrader>
#include <KDesktopFile>
#include <KFileMetaData/ExtractorCollection>
#include <KFileMetaData/PropertyInfo>
#include <KFileMetaData/SimpleExtractionResult>
#include <KIO/ChmodJob>
#include <KIO/DirectorySizeJob>
#include <KIO/FileUndoManager>
#include <KIO/JobUiDelegateFactory>
#include <KIO/SimpleJob>
#include <KIconLoader>
#include <KPropertiesDialog>
#include <KUser>
#include <QCheckBox>
#include <QComboBox>
#include <QDirIterator>
#include <QFileDialog>
#include <QGroupBox>
#include <QHeaderView>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <QStandardPaths>
#include <QTabWidget>
#include <QThread>
#include <QTimer>
#include <QTreeWidget>
#include <atomic>
#include <memory>
#include <optional>
#include <fcntl.h>
#include <fts.h>
#include <sys/stat.h>
#include <unistd.h>

using namespace Lin09;

namespace
{
QString bytes(qint64 n) { return QLocale().toString(n) + (n == 1 ? " byte" : " bytes"); }
QString sized(qint64 n) { return n < 1024 ? bytes(n) : sizeText(n) + " (" + bytes(n) + ")"; }
QString moment(const QDateTime &t) { return QLocale().toString(t.date(), QLocale::LongFormat) + ", " + QLocale().toString(t.time(), QLocale::ShortFormat); }
QString counted(qint64 files, qint64 dirs) { return QLocale().toString(files) + (files == 1 ? " File, " : " Files, ") + QLocale().toString(dirs) + (dirs == 1 ? " Folder" : " Folders"); }

/// Goes through folders in the background and adds up what is in them
class Counter : public QThread
{
public:
    explicit Counter(const QStringList &paths, QObject *parent) : QThread(parent), m_paths(paths) {}
    ~Counter() override
    {
        m_stop = true;
        wait();
    }
    std::atomic<qint64> size = 0, disk = 0, files = 0, dirs = 0;

protected:
    void run() override
    {
        QList<QByteArray> names;
        for (const auto &p : m_paths)
            names << QFile::encodeName(p);
        QList<char *> list;
        for (auto &n : names)
            list << n.data();
        list << nullptr;
        FTS *tree = fts_open(list.data(), FTS_PHYSICAL | FTS_NOCHDIR, nullptr);
        if (!tree)
            return;
        while (const FTSENT *e = m_stop ? nullptr : fts_read(tree)) {
            if (e->fts_info == FTS_D && e->fts_level)
                ++dirs;
            else if (e->fts_info != FTS_D && e->fts_info != FTS_DP && e->fts_info != FTS_DNR && e->fts_info != FTS_NS) {
                ++files;
                size += e->fts_statp->st_size;
                disk += qint64(e->fts_statp->st_blocks) * 512;
            }
        }
        fts_close(tree);
    }

private:
    const QStringList m_paths;
    std::atomic<bool> m_stop = false;
};

/// "Apply changes to this folder only" or to everything in it. Nothing when it was canceled.
std::optional<bool> alsoInside(QWidget *w, const QString &title, const QString &what)
{
    Dialog d(w, title);
    d.setInstruction("You have chosen to make the following changes:");
    d.body()->addWidget(label(what));
    d.body()->addWidget(label("Do you want to apply this change to this folder only, or do you want to apply it to all subfolders and files as well?", 1, {}, true));
    auto *here = new QRadioButton("Apply changes to this folder only"), *all = new QRadioButton("Apply changes to this folder, subfolders and files");
    all->setChecked(true);
    d.body()->addWidget(here), d.body()->addWidget(all);
    d.addButton("OK", true);
    d.addButton("Cancel");
    return d.choose() == 0 ? std::optional(all->isChecked()) : std::nullopt;
}

/// The program or address that a file for the desktop starts. One that belongs to the system is changed in a copy of the user's own.
QString ownCopy(const QString &path)
{
    if (QFileInfo(path).isWritable())
        return path;
    for (const auto &dir : QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation))
        if (path.startsWith(dir + '/')) {
            const auto to = QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation) + path.mid(dir.size());
            QDir().mkpath(QFileInfo(to).path());
            if (QFile::copy(path, to))
                QFile::setPermissions(to, QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);
            return to;
        }
    return {};
}
bool changeable(const QString &path)
{
    const auto dirs = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
    return QFileInfo(path).isWritable() || std::any_of(dirs.begin(), dirs.end(), [&path](const QString &d) { return path.startsWith(d + '/'); });
}

class FileSheet : public PropertySheet
{
public:
    FileSheet(const KFileItemList &items, QWidget *window) : PropertySheet(window, title(items), icon(items[0].iconName(), "unknown")), m_items(items), m_item(items[0])
    {
        setAttribute(Qt::WA_DeleteOnClose);
        const bool local = m_item.isLocalFile(), one = items.size() == 1;
        m_starter = one && local && KDesktopFile::isDesktopFile(m_item.localPath());
        general();
        if (one && local && !m_item.isDir() && (m_starter || m_item.isLink()))
            shortcut();
        if (one && local && m_item.isDir())
            sharing();
        if (local)
            security();
        if (const auto *own = one && local ? UserFolder::at(path()) : nullptr)
            location(*own);
        if (one && !m_item.isDir() && local && !m_starter)
            details();
        if (one && local && m_item.isDir() && m_item.isWritable())
            customize();
        resize(qMax(sizeHint().width(), 420), qMax(sizeHint().height(), 520));
    }

private:
    static QString nameOf(const KFileItem &i)
    {
        if (i.isLocalFile() && KDesktopFile::isDesktopFile(i.localPath()))
            return KDesktopFile(i.localPath()).readName();
        return i.name().isEmpty() ? Places::name(i.url()) : i.name();
    }
    static QString title(const KFileItemList &l) { return nameOf(l[0]) + (l.size() > 1 ? ", ... Properties" : " Properties"); }
    QString path() const { return m_item.localPath(); }

    // the first page: a picture, the name, and lines of facts between thin rules
    void rule()
    {
        auto *f = new QFrame;
        f->setFrameShape(QFrame::HLine);
        f->setFrameShadow(QFrame::Sunken);
        m_grid->addWidget(f, m_row++, 0, 1, 3);
    }
    QLabel *fact(const QString &name, const QString &value)
    {
        auto *l = label(value, 1, {}, false);
        l->setTextFormat(Qt::PlainText);
        l->setTextInteractionFlags(Qt::TextSelectableByMouse);
        l->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        l->setToolTip(value);
        m_grid->addWidget(label(name, 1, {}, false), m_row, 0);
        m_grid->addWidget(l, m_row++, 1, 1, 2);
        return l;
    }

    void general()
    {
        auto *v = page("General");
        m_grid = new QGridLayout;
        m_grid->setHorizontalSpacing(12);
        m_grid->setVerticalSpacing(8);
        m_grid->setColumnMinimumWidth(0, 82);
        m_grid->setColumnStretch(1, 1);
        v->addLayout(m_grid);
        const bool one = m_items.size() == 1, local = m_item.isLocalFile();
        int files = 0, dirs = 0;
        for (const auto &i : m_items)
            i.isDir() ? ++dirs : ++files;

        auto *pic = new QLabel;
        pic->setPixmap(icon(one ? m_item.iconName() : QStringLiteral("document-multiple"), "unknown").pixmap(QSize(32, 32), devicePixelRatio()));
        m_grid->addWidget(pic, m_row, 0);
        if (one) {
            m_name = new QLineEdit(nameOf(m_item));
            const auto parent = m_item.url().adjusted(QUrl::RemoveFilename);
            m_name->setReadOnly(m_starter ? !changeable(path()) : m_item.name().isEmpty() || !local || !QFileInfo(parent.toLocalFile()).isWritable());
            m_grid->addWidget(m_name, m_row++, 1, 1, 2);
        } else
            m_grid->addWidget(label(counted(files, dirs)), m_row++, 1, 1, 2);
        rule();

        const auto mime = m_item.determineMimeType();
        if (one) {
            const auto suffix = QFileInfo(m_item.name()).suffix();
            fact("Type:", m_starter ? QStringLiteral("Shortcut") : m_item.isDir() ? QStringLiteral("File folder") : kindText(mime, m_item.name()) + (suffix.isEmpty() ? QString() : " (." + suffix + ")"));
            if (!m_item.isDir() && !m_starter && local) {
                auto *sign = new QLabel, *name = label({}, 1, {}, false);
                auto *row = new QHBoxLayout;
                row->setSpacing(6);
                const auto show = [this, sign, name, type = mime.name()] {
                    const auto p = KApplicationTrader::preferredService(type);
                    sign->setPixmap(icon(p ? p->icon() : QStringLiteral("unknown"), "unknown").pixmap(QSize(16, 16), devicePixelRatio()));
                    name->setText(p ? p->name() : QStringLiteral("Unknown application"));
                };
                show();
                row->addWidget(sign), row->addWidget(name, 1);
                row->addWidget(button("&Change...", [this, show, mime, suffix] {
                    if (OpenWith::chooseDefault(mime.name(), suffix.isEmpty() ? mime.comment() : '.' + suffix, this))
                        show();
                }));
                m_grid->addWidget(label("Opens with:", 1, {}, false), m_row, 0);
                m_grid->addLayout(row, m_row++, 1, 1, 2);
            }
            if (m_item.isLink() && local)
                fact("Points to:", m_item.linkDest());
        } else {
            const auto kind = kindText(mime, m_item.name());
            const bool same = !dirs && std::all_of(m_items.begin(), m_items.end(), [&](const KFileItem &i) { return i.determineMimeType() == mime; });
            fact("Type:", !files ? QStringLiteral("All of type File folder") : same ? "All of type " + kind : QStringLiteral("Multiple types"));
        }
        if (one)
            rule();
        const auto in = m_item.url().adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash);
        const bool together = std::all_of(m_items.begin(), m_items.end(), [&in](const KFileItem &i) { return i.url().adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash) == in; });
        const bool deleted = m_item.url().scheme() == "trash";
        const auto from = m_item.entry().stringValue(KIO::UDSEntry::UDS_EXTRA);
        fact(deleted ? "Origin:" : "Location:", deleted ? QFileInfo(from).path() : one ? Places::toText(in) : together ? "All in " + Places::toText(in) : QStringLiteral("Various folders"));
        auto *size = fact("Size:", one && files ? sized(m_item.size()) : QString());
        auto *disk = local ? fact("Size on disk:", {}) : nullptr;
        auto *contains = one && dirs ? fact("Contains:", {}) : nullptr;
        count(size, disk, contains);
        if (one) {
            rule();
            if (const auto t = m_item.time(KFileItem::CreationTime); t.isValid())
                fact("Created:", moment(t));
            if (const auto t = m_item.time(KFileItem::ModificationTime); t.isValid() && files)
                fact("Modified:", moment(t));
            if (const auto t = m_item.time(KFileItem::AccessTime); t.isValid() && files)
                fact("Accessed:", moment(t));
            if (deleted)
                fact("Deleted:", moment(QDateTime::fromString(m_item.entry().stringValue(KIO::UDSEntry::UDS_EXTRA + 1), Qt::ISODate)));
        }
        v->addStretch(1);
        if (!local || m_item.name().isEmpty())
            return;

        // the attributes
        rule();
        const auto readOnly = [](const KFileItem &i) { return !(i.permissions() & S_IWUSR); };
        const auto hidden = [](const KFileItem &i) { return i.name().startsWith('.'); };
        const auto box = [this](const QString &text, const auto &has) {
            auto *c = new QCheckBox(text);
            const auto n = std::count_if(m_items.begin(), m_items.end(), has);
            if (n && n < m_items.size())
                c->setTristate(true), c->setCheckState(Qt::PartiallyChecked);
            else
                c->setChecked(n);
            return c;
        };
        m_grid->addWidget(label("Attributes:", 1, {}, false), m_row, 0, Qt::AlignTop);
        auto *marks = new QVBoxLayout;
        marks->setSpacing(6);
        auto *ro = box(dirs ? "&Read-only (Only applies to files in folder)" : "&Read-only", readOnly);
        if (dirs) // nobody looks through a whole folder for this
            ro->setTristate(true), ro->setCheckState(Qt::PartiallyChecked);
        auto *hide = box("&Hidden", hidden);
        marks->addWidget(ro), marks->addWidget(hide);
        QCheckBox *runs = nullptr;
        if (one && files && (mime.inherits("application/x-executable") || mime.inherits("application/x-shellscript") || mime.name() == "application/vnd.appimage" || m_item.permissions() & S_IXUSR)) {
            runs = new QCheckBox("Can be started as a &program");
            runs->setChecked(m_item.permissions() & S_IXUSR);
            marks->addWidget(runs);
        }
        m_grid->addLayout(marks, m_row++, 1, 1, 2);
        const bool mine = m_item.user() == KUser().loginName();
        for (auto *c : {ro, runs})
            if (c)
                c->setEnabled(mine);
        hide->setEnabled(QFileInfo(in.toLocalFile()).isWritable());
        whenSaved([=, this, was = ro->checkState()] {
            if (ro->checkState() != was && ro->checkState() != Qt::PartiallyChecked && !setReadOnly(ro->isChecked()))
                return false;
            if (runs) {
                const auto p = QFile::permissions(path());
                const auto x = QFile::ExeOwner | QFile::ExeUser | QFile::ExeGroup | QFile::ExeOther;
                QFile::setPermissions(path(), runs->isChecked() ? p | x : p & ~x);
            }
            return rename(hide);
        });
    }

    /// Fills the lines that need a look into folders
    void count(QLabel *size, QLabel *disk, QLabel *contains)
    {
        QStringList paths;
        for (const auto &i : m_items)
            if (i.isLocalFile())
                paths << i.localPath();
        if (paths.size() == m_items.size()) {
            auto *c = new Counter(paths, this);
            auto *t = new QTimer(this);
            const auto show = [this, c, size, disk, contains] {
                size->setText(sized(c->size));
                disk->setText(sized(c->disk));
                if (contains)
                    contains->setText(counted(c->files, c->dirs));
            };
            connect(t, &QTimer::timeout, this, show);
            connect(c, &QThread::finished, t, [t, show] {
                t->stop();
                show();
            });
            c->start(QThread::LowPriority);
            t->start(120);
            return;
        }
        if (m_items.size() == 1 && !m_item.isDir())
            return;
        size->setText("Calculating...");
        auto *job = KIO::directorySize(m_items);
        connect(job, &KJob::result, this, [=] {
            size->setText(job->error() ? QStringLiteral("Not available") : sized(job->totalSize()));
            if (contains && !job->error())
                contains->setText(counted(job->totalFiles(), job->totalSubdirs()));
        });
    }

    bool setReadOnly(bool on)
    {
        const bool dirs = std::any_of(m_items.begin(), m_items.end(), [](const KFileItem &i) { return i.isDir(); });
        const auto inside = dirs ? alsoInside(this, "Confirm Attribute Changes", on ? "set attributes: read-only" : "unset attributes: read-only") : std::optional(false);
        if (!inside)
            return false;
        const auto one = [on](const QString &p) {
            const auto now = QFile::permissions(p);
            return QFile::setPermissions(p, on ? now & ~(QFile::WriteOwner | QFile::WriteUser | QFile::WriteGroup | QFile::WriteOther) : now | QFile::WriteOwner | QFile::WriteUser);
        };
        QApplication::setOverrideCursor(Qt::BusyCursor);
        int failed = 0;
        for (const auto &i : std::as_const(m_items)) {
            if (!i.isDir()) {
                failed += !one(i.localPath());
                continue;
            }
            for (QDirIterator d(i.localPath(), QDir::Files | QDir::Hidden | QDir::NoSymLinks, *inside ? QDirIterator::Subdirectories : QDirIterator::NoIteratorFlags); d.hasNext();)
                failed += !one(d.next());
        }
        QApplication::restoreOverrideCursor();
        if (failed)
            error(this, windowTitle(), "An error occurred applying attributes", failed == 1 ? QStringLiteral("One file belongs to someone else.") : QStringLiteral("%1 files belong to someone else.").arg(failed));
        return true;
    }

    /// A new name, and the dot before the name that hides a file
    bool rename(QCheckBox *hide)
    {
        for (auto &i : m_items) {
            auto name = i.name();
            if (m_name && m_name->isModified() && !m_starter)
                name = m_name->text().trimmed();
            if (m_name && m_name->isModified() && m_starter) {
                const auto to = ownCopy(i.localPath());
                KDesktopFile f(to);
                f.desktopGroup().writeEntry("Name", m_name->text().trimmed(), KConfigGroup::Persistent | KConfigGroup::Localized);
                f.sync();
            }
            if (hide->checkState() != Qt::PartiallyChecked && name.startsWith('.') != hide->isChecked()) {
                if (hide->isChecked())
                    name.prepend('.');
                else
                    while (name.startsWith('.'))
                        name.remove(0, 1);
            }
            if (name == i.name())
                continue;
            if (name.isEmpty() || name.contains('/') || name == "." || name == "..")
                return error(this, windowTitle(), "A file name can't be empty or contain /"), false;
            const auto to = i.url().adjusted(QUrl::RemoveFilename).resolved(QUrl::fromLocalFile(QFileInfo(i.localPath()).path() + '/' + name));
            if (QFileInfo::exists(to.toLocalFile()))
                return error(this, windowTitle(), "There is already a file with the same name in this location", name), false;
            auto *job = KIO::rename(i.url(), to, KIO::HideProgressInfo);
            KIO::FileUndoManager::self()->recordJob(KIO::FileUndoManager::Rename, {i.url()}, to, job);
            if (!job->exec())
                return error(this, windowTitle(), "The name could not be changed", job->errorString()), false;
            i.setUrl(to);
        }
        m_item = m_items[0];
        if (m_name)
            m_name->setModified(false);
        setWindowTitle(title(m_items));
        return true;
    }

    // ---------------------------------------------------------------- what a shortcut starts
    void shortcut()
    {
        auto *v = page("Shortcut");
        auto *g = new QGridLayout;
        g->setHorizontalSpacing(12);
        g->setVerticalSpacing(9);
        g->setColumnStretch(1, 1);
        auto *pic = new QLabel;
        pic->setPixmap(icon(m_item.iconName(), "unknown").pixmap(QSize(32, 32), devicePixelRatio()));
        g->addWidget(pic, 0, 0);
        g->addWidget(label(nameOf(m_item)), 0, 1);
        auto line = [g, row = 1](const QString &name, QWidget *w) mutable {
            if (qobject_cast<QLabel *>(w))
                g->addWidget(label(name, 1, {}, false), row, 0);
            else
                g->addWidget(caption(name, w), row, 0);
            g->addWidget(w, row++, 1);
        };
        auto *buttons = new QHBoxLayout;
        buttons->setSpacing(8);
        const auto place = [this](const QString &file) { return button("Open &File Location", [file] { run("lin09-explorer", {"--select", file}); }); };
        if (!m_starter) {
            const QFileInfo to(QFileInfo(path()).symLinkTarget());
            line("Target type:", label(to.exists() ? KFileItem(QUrl::fromLocalFile(to.filePath())).mimeComment() : QStringLiteral("It does not exist any more"), 1, {}, false));
            line("Target location:", label(QFileInfo(to.path()).fileName(), 1, {}, false));
            auto *target = new QLineEdit(m_item.linkDest());
            target->setReadOnly(!QFileInfo(QFileInfo(path()).path()).isWritable());
            line("&Target:", target);
            v->addLayout(g);
            buttons->addWidget(place(to.filePath())), buttons->addStretch(1);
            v->addSpacing(6), v->addLayout(buttons), v->addStretch(1);
            whenSaved([this, target] {
                if (target->text() == m_item.linkDest())
                    return true;
                const auto next = path() + ".new";
                QFile::remove(next);
                if (symlink(QFile::encodeName(target->text()).constData(), QFile::encodeName(next).constData()) || ::rename(QFile::encodeName(next).constData(), QFile::encodeName(path()).constData())) {
                    QFile::remove(next);
                    return error(this, windowTitle(), "The shortcut could not be changed"), false;
                }
                m_item.refresh();
                return true;
            });
            return;
        }
        const KDesktopFile f(path());
        const auto d = f.desktopGroup();
        const bool address = f.hasLinkType(), may = changeable(path());
        const auto edit = [&](const QString &text) {
            auto *e = new QLineEdit(text);
            e->setCursorPosition(0);
            e->setReadOnly(!may);
            return e;
        };
        QLineEdit *target = nullptr, *dir = nullptr, *comment = edit(f.readComment());
        QComboBox *how = nullptr;
        if (address)
            line("&Web address:", target = edit(f.readUrl()));
        else {
            const auto program = d.readEntry("Exec").section(' ', 0, 0).remove('"');
            const auto file = program.startsWith('/') ? program : QStandardPaths::findExecutable(program);
            line("Target type:", label("Application", 1, {}, false));
            line("Target location:", label(QFileInfo(QFileInfo(file).path()).fileName(), 1, {}, false));
            line("&Target:", target = edit(d.readEntry("Exec")));
            line("&Start in:", dir = edit(f.readPath()));
            how = new QComboBox;
            how->addItems({"Normal window", "In a Command Prompt"});
            how->setCurrentIndex(d.readEntry("Terminal", false));
            how->setEnabled(may);
            line("&Run:", how);
            if (!file.isEmpty())
                buttons->addWidget(place(file));
        }
        line("C&omment:", comment);
        auto *sign = button("&Change Icon...", {});
        sign->setEnabled(may);
        const auto chosen = std::make_shared<QString>(f.readIcon());
        connect(sign, &QPushButton::clicked, this, [this, pic, sign, chosen] {
            const auto n = chooseIcon(*chosen, this);
            if (n.isEmpty())
                return;
            *chosen = n;
            pic->setPixmap((n.startsWith('/') ? QIcon(n) : icon(n)).pixmap(QSize(32, 32), devicePixelRatio()));
            setChanged(sign);
        });
        buttons->addWidget(sign), buttons->addStretch(1);
        v->addLayout(g), v->addSpacing(6), v->addLayout(buttons), v->addStretch(1);
        whenSaved([=, this] {
            const auto to = ownCopy(path());
            KDesktopFile f(to);
            auto d = f.desktopGroup();
            const auto put = [&d](const char *key, const QString &text) { text.isEmpty() ? d.deleteEntry(key) : d.writeEntry(key, text); };
            if (address)
                put("URL", target->text().trimmed());
            else {
                if (target->text().trimmed().isEmpty())
                    return error(this, windowTitle(), "Enter the program that this shortcut starts"), false;
                put("Exec", target->text().trimmed());
                put("Path", dir->text().trimmed());
                d.writeEntry("Terminal", how->currentIndex() == 1);
            }
            if (comment->text() != f.readComment())
                d.writeEntry("Comment", comment->text(), KConfigGroup::Persistent | KConfigGroup::Localized);
            put("Icon", *chosen);
            if (!to.isEmpty() && f.sync())
                return true;
            return error(this, windowTitle(), "The shortcut could not be changed"), false;
        });
    }

    // ---------------------------------------------------------------- who can do what
    struct Who {
        QString name, sign;
        int shift; ///< of the three bits in the permissions
    };
    void security()
    {
        auto *v = page("Security");
        const bool one = m_items.size() == 1, dir = m_item.isDir();
        const auto me = KUser().loginName();
        const bool mine = std::all_of(m_items.begin(), m_items.end(), [&me](const KFileItem &i) { return i.user() == me; }) || !geteuid();
        auto *object = new QHBoxLayout;
        object->addWidget(label("Object name:", 1, {}, false));
        auto *name = label(one ? path() : QStringLiteral("Multiple items are selected"), 1, {}, false);
        name->setTextFormat(Qt::PlainText);
        name->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        name->setToolTip(path());
        object->addSpacing(8), object->addWidget(name, 1);
        v->addLayout(object);
        v->addSpacing(4);
        auto *people = new QListWidget;
        people->setFixedHeight(78);
        const KUser owner(m_item.user());
        const auto full = owner.property(KUser::FullName).toString();
        const QList<Who> who{{(full.isEmpty() ? m_item.user() : full + " (" + m_item.user() + ")") + ", owner", "user-identity", 6}, {m_item.group() + ", group", "system-users", 3}, {"Everyone", "system-users", 0}};
        for (const auto &w : who)
            new QListWidgetItem(icon(w.sign, "system-users"), w.name, people);
        v->addWidget(caption("&Group or user names:", people));
        v->addWidget(people);
        auto *change = new QHBoxLayout;
        change->addWidget(label(mine ? QStringLiteral("To give the %1 to someone else, click Edit.").arg(dir ? "folder" : "file") : QStringLiteral("It belongs to someone else. To change permissions, click Edit."), 1, {}, true), 1);
        m_owner = m_item.user();
        change->addWidget(button("&Edit...", [this, people] { giveTo(people); }, true), 0, Qt::AlignTop);
        v->addLayout(change);

        auto *t = new QTreeWidget;
        t->setRootIsDecorated(false);
        t->setHeaderLabels({"Permissions", "Allow"});
        t->header()->setStretchLastSection(false);
        t->header()->setSectionResizeMode(0, QHeaderView::Stretch);
        t->header()->resizeSection(1, 70);
        t->setSelectionMode(QAbstractItemView::NoSelection);
        t->setFixedHeight(116);
        const QList<QPair<QString, int>> rights{{dir ? "List folder contents" : "Read", 4}, {dir ? "Create, change and delete files in it" : "Change", 2}, {dir ? "Open the folder" : "Start as a program", 1}};
        for (const auto &r : rights)
            t->addTopLevelItem(new QTreeWidgetItem({r.first}));
        auto *title = label({}, 1, {}, false);
        title->setTextFormat(Qt::PlainText);
        v->addSpacing(4), v->addWidget(title), v->addWidget(t);
        // what is set (1), not set (0) or different among the files (-1)
        for (int bit = 0; bit < 9; ++bit) {
            const auto n = std::count_if(m_items.begin(), m_items.end(), [bit](const KFileItem &i) { return i.permissions() >> bit & 1; });
            m_bits << (n == m_items.size() ? 1 : n ? -1 : 0);
        }
        m_oldBits = m_bits;
        const auto show = [=, this] {
            const int row = qMax(0, people->currentRow());
            title->setText("Permissions for " + who[row].name);
            quietly([&] {
                const QSignalBlocker b(t);
                for (int r = 0; r < 3; ++r) {
                    const int bit = who[row].shift + (r == 0 ? 2 : r == 1 ? 1 : 0), now = m_bits[bit];
                    auto *i = t->topLevelItem(r);
                    i->setFlags(mine ? Qt::ItemIsEnabled | Qt::ItemIsUserCheckable : Qt::NoItemFlags);
                    i->setCheckState(1, now < 0 ? Qt::PartiallyChecked : now ? Qt::Checked : Qt::Unchecked);
                    i->setData(1, Qt::UserRole, bit);
                }
            });
        };
        connect(people, &QListWidget::currentRowChanged, this, show);
        connect(t, &QTreeWidget::itemChanged, this, [this, t](QTreeWidgetItem *i) {
            m_bits[i->data(1, Qt::UserRole).toInt()] = i->checkState(1) == Qt::Checked;
            setChanged(t);
        });
        people->setCurrentRow(0);
        show();
        v->addWidget(new Lin09::Link("Learn about permissions", nullptr, [] { help("security"); }));
        v->addStretch(1);
        whenSaved([this] { return savePermissions(); });
    }

    void giveTo(QListWidget *people)
    {
        Dialog d(this, "Owner");
        d.setInstruction("Who does it belong to?");
        auto *l = new QListWidget;
        l->setMinimumSize(300, 150);
        for (const auto &u : KUser::allUsers()) {
            const auto id = u.userId().nativeId();
            if ((id < 1000 && id) || id > 60000)
                continue;
            const auto full = u.property(KUser::FullName).toString();
            auto *i = new QListWidgetItem(icon("user-identity"), id ? full.isEmpty() ? u.loginName() : full + " (" + u.loginName() + ")" : QStringLiteral("The system (root)"), l);
            i->setData(Qt::UserRole, u.loginName());
            if (u.loginName() == m_owner)
                l->setCurrentItem(i);
        }
        d.body()->addWidget(l);
        d.addButton("OK", true);
        d.addButton("Cancel");
        if (d.choose() != 0 || !l->currentItem())
            return;
        m_owner = l->currentItem()->data(Qt::UserRole).toString();
        people->item(0)->setText(l->currentItem()->text() + ", owner");
        setChanged(people);
    }

    bool savePermissions()
    {
        int mask = 0, value = 0;
        for (int b = 0; b < 9; ++b)
            if (m_bits[b] != m_oldBits[b] && m_bits[b] >= 0)
                mask |= 1 << b, value |= m_bits[b] << b;
        const auto owner = m_owner == m_item.user() ? QString() : m_owner;
        if (!mask && owner.isEmpty())
            return true;
        bool inside = false;
        if (std::any_of(m_items.begin(), m_items.end(), [](const KFileItem &i) { return i.isDir(); })) {
            const auto all = alsoInside(this, "Confirm Changes", owner.isEmpty() ? QStringLiteral("other permissions") : "new owner: " + owner);
            if (!all)
                return false;
            inside = *all;
        }
        // KIO asks for the password of an administrator when the files belong to someone else
        auto *job = KIO::chmod(m_items, value, mask, owner, {}, inside, KIO::HideProgressInfo);
        job->setUiDelegate(KIO::createDefaultJobUiDelegate(KJobUiDelegate::Flags(), this));
        if (!job->exec())
            return job->error() == KIO::ERR_USER_CANCELED ? false : (error(this, windowTitle(), "The permissions could not be changed", job->errorString()), false);
        m_oldBits = m_bits;
        for (auto &i : m_items)
            i.refresh();
        m_item = m_items[0];
        return true;
    }

    // ---------------------------------------------------------------- what is in the file
    void details()
    {
        auto *v = page("Details");
        auto *t = new QTreeWidget;
        t->setRootIsDecorated(false);
        t->setIndentation(8);
        t->setHeaderLabels({"Property", "Value"});
        t->header()->resizeSection(0, 150);
        t->setMinimumHeight(300);
        v->addWidget(t, 1);
        const auto group = [t](const QString &name) {
            auto *g = new QTreeWidgetItem(t, {name});
            g->setFirstColumnSpanned(true);
            g->setForeground(0, blue());
            g->setExpanded(true);
            return g;
        };
        const auto put = [](QTreeWidgetItem *g, const QString &name, const QString &value) {
            if (value.isEmpty())
                return;
            auto *i = new QTreeWidgetItem(g, {name, value});
            i->setToolTip(1, value);
        };
        namespace M = KFileMetaData;
        const auto mime = m_item.mimetype();
        static thread_local M::ExtractorCollection collection;
        M::SimpleExtractionResult r(path(), mime, M::ExtractionResult::ExtractMetaData);
        for (auto *e : collection.fetchExtractors(mime))
            e->extract(&r);
        QTreeWidgetItem *text = nullptr, *media = nullptr, *camera = nullptr;
        const auto all = r.properties();
        static const QSet<M::Property::Property> words{M::Property::Title, M::Property::Subject, M::Property::Comment, M::Property::Description, M::Property::Keywords, M::Property::Author, M::Property::Copyright, M::Property::Publisher, M::Property::Language, M::Property::Rating, M::Property::Generator};
        for (auto it = all.keyBegin(); it != all.keyEnd(); ++it) {
            if (it != all.keyBegin() && *it == *std::prev(it))
                continue;
            const M::PropertyInfo info(*it);
            QStringList values;
            for (const auto &x : all.values(*it))
                values.prepend(info.formatAsDisplayString(x));
            const bool photo = info.name().startsWith("photo", Qt::CaseInsensitive);
            auto *&g = words.contains(*it) ? text : photo ? camera : media;
            if (!g)
                g = group(words.contains(*it) ? "Description" : photo ? "Camera" : mime.startsWith("image/") ? "Image" : mime.startsWith("audio/") || mime.startsWith("video/") ? "Media" : "Content");
            put(g, info.displayName(), values.join("; "));
        }
        auto *file = group("File");
        put(file, "Name", m_item.name());
        put(file, "Item type", kindText(m_item.determineMimeType(), m_item.name()));
        put(file, "Folder path", QFileInfo(path()).path());
        put(file, "Date created", m_item.time(KFileItem::CreationTime).isValid() ? dateText(m_item.time(KFileItem::CreationTime)) : QString());
        put(file, "Date modified", dateText(m_item.time(KFileItem::ModificationTime)));
        put(file, "Size", sizeText(m_item.size()));
        put(file, "Owner", m_item.user());
        put(file, "Kind (MIME)", mime);
        t->setFocusPolicy(Qt::StrongFocus);
    }

    // ---------------------------------------------------------------- folders
    void sharing()
    {
        auto *v = page("Sharing");
        auto *b = box(v, "Network File and Folder Sharing");
        auto *h = new QHBoxLayout;
        auto *pic = new QLabel;
        pic->setPixmap(icon("folder-remote", "folder").pixmap(QSize(32, 32), devicePixelRatio()));
        auto *words = new QVBoxLayout;
        words->setSpacing(2);
        auto *name = label(m_item.name(), 1, {}, false), *state = label({}, 1, {}, false);
        name->setTextFormat(Qt::PlainText);
        words->addWidget(name), words->addWidget(state);
        h->addWidget(pic), h->addSpacing(6), h->addLayout(words, 1);
        b->addLayout(h);
        auto *where = label({}, 1, {}, false);
        where->setTextInteractionFlags(Qt::TextSelectableByMouse);
        b->addSpacing(6), b->addWidget(label("Network Path:", 1, {}, false)), b->addWidget(where);
        const auto look = [this, state, where] {
            runLater(this, "net", {"usershare", "info", "--long"}, [this, state, where](int, const QString &out) {
                QString share, shares;
                for (const auto &l : out.split('\n')) {
                    if (l.startsWith('['))
                        share = l.mid(1).section(']', 0, 0);
                    else if (l.startsWith("path=") && QDir::cleanPath(l.mid(5)) == QDir::cleanPath(path()))
                        shares = share;
                }
                state->setText(shares.isEmpty() ? "Not Shared" : "Shared");
                where->setText(shares.isEmpty() ? QStringLiteral("Not Shared") : "\\\\" + QSysInfo::machineHostName().section('.', 0, 0).toUpper() + '\\' + shares);
            });
        };
        look();
        row(b, {button("&Share...", [this, look] { shareWindow(look); }), nullptr});
        b = box(v, "Password Protection");
        b->addWidget(label("Whether people need an account and a password on this computer to open shared folders is decided when you share a folder.", 1, {}, true));
        b->addWidget(new Lin09::Link("Network and Sharing Center", nullptr, [] { run("lin09-controlpanel", {"network/1"}); }));
        v->addStretch(1);
    }
    void shareWindow(const std::function<void()> &then)
    {
        auto *d = new KPropertiesDialog(m_item, this);
        d->setAttribute(Qt::WA_DeleteOnClose);
        d->setWindowTitle("File Sharing");
        d->showFileSharingPage();
        connect(d, &QObject::destroyed, this, then);
        d->show();
    }

    /// Only for Documents, Pictures and the user's other own folders
    void location(const UserFolder &f)
    {
        auto *v = page("Location");
        v->addWidget(label("Files in the " + f.name + " folder are stored in the target location below.\n\nYou can change where files in this folder are stored to another place on this hard disk, another drive, or another computer on your network."));
        v->addSpacing(8);
        auto *e = new QLineEdit(path());
        v->addWidget(e);
        v->addSpacing(4);
        row(v, {button("&Restore Default", [e, f] { e->setText(f.usual()); }), button("&Move...", [this, e] {
                    const auto to = QFileDialog::getExistingDirectory(this, "Select a Destination", e->text());
                    if (!to.isEmpty())
                        e->setText(to);
                }), button("&Find Target...", [this] { run("lin09-explorer", {"--select", path()}); }), nullptr});
        v->addStretch(1);
        whenSaved([this, e, f] {
            f.moveTo(e->text().trimmed(), this, [] {});
            return true;
        });
    }

    void customize()
    {
        auto *v = page("Customize");
        auto *b = box(v, "What kind of folder do you want?");
        b->addWidget(label("Optimize this folder for:", 1, {}, false));
        static const QList<QPair<QString, QString>> kinds{{"", "General items"}, {"documents", "Documents"}, {"pictures", "Pictures"}, {"music", "Music"}, {"videos", "Videos"}};
        auto *kind = new QComboBox;
        for (const auto &[id, text] : kinds)
            kind->addItem(text, id);
        kind->setCurrentIndex(qMax(0, kind->findData(Places::folderKind(m_item.url()))));
        b->addWidget(kind);
        auto *below = check(b, "Also apply this template to all &subfolders", Places::folderKindBelow(m_item.url()));

        b = box(v, "Folder icons");
        auto *h = new QHBoxLayout;
        h->addWidget(label("You can change the folder icon. If you change the icon, it no longer shows a preview of what is in the folder.", 1, {}, true), 1);
        auto *pic = new QLabel;
        h->addWidget(pic);
        b->addLayout(h);
        const auto file = path() + "/.directory";
        const auto chosen = std::make_shared<QString>(KDesktopFile(file).readIcon());
        const auto show = [this, pic, chosen] { pic->setPixmap((chosen->startsWith('/') ? QIcon(*chosen) : icon(chosen->isEmpty() ? QStringLiteral("folder") : *chosen, "folder")).pixmap(QSize(48, 48), devicePixelRatio())); };
        show();
        auto *restore = button("&Restore Default", {});
        auto *choose = button("Change &Icon...", {});
        restore->setEnabled(!chosen->isEmpty());
        connect(choose, &QPushButton::clicked, this, [this, chosen, show, restore, choose] {
            if (const auto n = chooseIcon(*chosen, this); !n.isEmpty()) {
                *chosen = n;
                show(), restore->setEnabled(true), setChanged(choose);
            }
        });
        connect(restore, &QPushButton::clicked, this, [this, chosen, show, restore] {
            chosen->clear();
            show(), restore->setEnabled(false), setChanged(restore);
        });
        row(b, {choose, restore, nullptr});
        v->addStretch(1);
        whenSaved([this, kind, below, chosen, file] {
            Places::setFolderKind(m_item.url(), kind->currentData().toString(), below->isChecked());
            KDesktopFile f(file);
            if (f.readIcon() == *chosen)
                return true;
            auto g = f.desktopGroup();
            chosen->isEmpty() ? g.deleteEntry("Icon") : g.writeEntry("Icon", *chosen);
            f.sync();
            if (g.keyList().isEmpty())
                QFile::remove(file);
            ::utimensat(AT_FDCWD, QFile::encodeName(path()).constData(), nullptr, 0); // so that open windows look at it again
            return true;
        });
    }

    KFileItemList m_items;
    KFileItem m_item;
    QGridLayout *m_grid = nullptr;
    int m_row = 0;
    QLineEdit *m_name = nullptr;
    bool m_starter = false; ///< a .desktop file
    QString m_owner;
    QList<int> m_bits, m_oldBits;
};
}

QString chooseIcon(const QString &now, QWidget *window)
{
    Dialog d(window, "Change Icon");
    auto *find = new QLineEdit;
    find->setPlaceholderText("Search");
    find->setClearButtonEnabled(true);
    d.body()->addWidget(find);
    d.body()->addWidget(label("Select an icon from the list below:", 1, {}, false));
    auto *l = new QListWidget;
    l->setViewMode(QListView::IconMode);
    l->setResizeMode(QListView::Adjust);
    l->setMovement(QListView::Static);
    l->setUniformItemSizes(true);
    l->setIconSize({32, 32});
    l->setGridSize({46, 46});
    l->setMinimumSize(420, 260);
    QStringList names;
    for (const auto c : {KIconLoader::Place, KIconLoader::Device, KIconLoader::Application, KIconLoader::MimeType, KIconLoader::Category, KIconLoader::Emblem})
        for (const auto &f : KIconLoader::global()->queryIcons(KIconLoader::Desktop, c)) {
            const auto n = QFileInfo(f).completeBaseName();
            if (n.endsWith("-symbolic") || names.contains(n))
                continue;
            names << n;
            auto *i = new QListWidgetItem(QIcon::fromTheme(n), {}, l);
            i->setToolTip(n);
            if (n == now)
                l->setCurrentItem(i);
        }
    d.body()->addWidget(l, 1);
    QString file;
    auto *more = new QHBoxLayout;
    more->addStretch(1);
    more->addWidget(PropertySheet::button("&Browse...", [&] {
        const auto f = QFileDialog::getOpenFileName(&d, "Change Icon", QStandardPaths::writableLocation(QStandardPaths::PicturesLocation), "Pictures (*.png *.svg *.svgz *.ico *.xpm *.jpg *.webp)");
        if (f.isEmpty())
            return;
        file = f;
        auto *i = new QListWidgetItem(QIcon(f), {});
        i->setToolTip(f);
        l->insertItem(0, i);
        l->setCurrentItem(i);
        l->scrollToItem(i);
    }));
    d.body()->addLayout(more);
    QObject::connect(find, &QLineEdit::textChanged, l, [l](const QString &t) {
        for (int i = 0; i < l->count(); ++i)
            l->item(i)->setHidden(!l->item(i)->toolTip().contains(t, Qt::CaseInsensitive));
    });
    auto *ok = d.addButton("OK", true);
    d.addButton("Cancel");
    QObject::connect(l, &QListWidget::itemDoubleClicked, ok, &QAbstractButton::click);
    if (d.choose() != 0 || !l->currentItem())
        return {};
    return l->currentItem()->toolTip();
}

void fileProperties(const KFileItemList &items, QWidget *window, const QString &page)
{
    if (items.isEmpty())
        return;
    auto *d = new FileSheet(items, window);
    if (page == "share")
        for (int i = 0; i < d->tabs()->count(); ++i)
            if (d->tabs()->tabText(i).remove('&') == "Sharing")
                d->tabs()->setCurrentIndex(i);
    d->show();
}
