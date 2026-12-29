// SPDX-License-Identifier: GPL-2.0-or-later
// Disk Management: the drives, and the volumes on them
#include "dialogs.h"
#include "map.h"
#include "store.h"
#include "window.h"
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDBusMetaType>
#include <QFormLayout>
#include <QGridLayout>
#include <QHeaderView>
#include <QLineEdit>
#include <QMenuBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QSpinBox>
#include <QSplitter>
#include <QStatusBar>
#include <QToolBar>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <unistd.h>

using namespace Lin09;
using Step = Store::Step;

/// A line of /etc/fstab for UDisks: ("fstab", {...})
struct StartEntry {
    QString type;
    QVariantMap about;
};
Q_DECLARE_METATYPE(StartEntry)
static QDBusArgument &operator<<(QDBusArgument &a, const StartEntry &e)
{
    a.beginStructure();
    a << e.type << e.about;
    a.endStructure();
    return a;
}
static const QDBusArgument &operator>>(const QDBusArgument &a, StartEntry &e)
{
    a.beginStructure();
    a >> e.type >> e.about;
    a.endStructure();
    return a;
}

static constexpr qint64 MB = 1 << 20;

/// What the windows for "Format" and "New Simple Volume" have in common
class FormatFields : public QObject
{
public:
    FormatFields(QFormLayout *form, const Part &v)
        : QObject(form), label(new QLineEdit(v.empty() ? "New Volume" : v.label)), type(new QComboBox), quick(new QCheckBox("Perform a quick format")), lock(new QCheckBox("Protect it with a password")), word(new QLineEdit), again(new QLineEdit)
    {
        static const QHash<QString, QString> about{{"ntfs", "for Lin09 and Windows"}, {"exfat", "for sticks and cards, with large files"}, {"vfat", "for old devices, files up to 4 GB"}, {"ext4", "for Linux"}, {"btrfs", "for Linux, like Lin09's own drive"}, {"xfs", "for Linux"}};
        for (const auto &t : Store::self()->formats())
            if (t != "vfat" || v.size < (2ll << 40))
                type->addItem(fsName(t) + "  (" + about.value(t) + ")", t);
        type->setCurrentIndex(qMax(0, type->findData(v.type.isEmpty() ? "ntfs" : v.type)));
        quick->setChecked(true);
        for (auto *w : {word, again})
            w->setEchoMode(QLineEdit::Password);
        form->addRow("Volume label:", label);
        form->addRow("File system:", type);
        form->addRow("", quick);
        form->addRow("", lock);
        form->addRow("Password:", word);
        form->addRow("Again:", again);
        const auto show = [this, form] {
            const bool linux = QStringList{"ext4", "btrfs", "xfs"}.contains(type->currentData().toString());
            lock->setVisible(linux);
            const bool on = linux && lock->isChecked();
            form->setRowVisible(word, on), form->setRowVisible(again, on);
            QMetaObject::invokeMethod(form->parentWidget(), [w = form->parentWidget()] { w->window()->adjustSize(); }, Qt::QueuedConnection);
        };
        connect(type, &QComboBox::currentIndexChanged, this, show);
        connect(lock, &QCheckBox::toggled, this, show);
        show();
    }
    QString mistake() const
    {
        const auto t = type->currentData().toString();
        const int most = t == "vfat" ? 11 : t == "exfat" ? 15 : t == "ext4" ? 16 : t == "xfs" ? 12 : 32;
        if (label->text().trimmed().toUtf8().size() > most)
            return QStringLiteral("The label can have at most %1 letters with this file system.").arg(most);
        if (lock->isVisible() && lock->isChecked() && (word->text().isEmpty() || word->text() != again->text()))
            return word->text().isEmpty() ? "Enter a password for the volume." : "The passwords are not the same.";
        return {};
    }
    QString kind() const { return type->currentData().toString(); }
    QVariantMap options() const
    {
        const auto t = kind();
        auto name = label->text().trimmed();
        QVariantMap o{{"label", t == "vfat" ? name.toUpper() : name}, {"update-partition-type", true}};
        if (QStringList{"ext4", "btrfs", "xfs"}.contains(t))
            o["take-ownership"] = true;
        if (!quick->isChecked())
            o["erase"] = "zero";
        if (lock->isVisible() && lock->isChecked())
            o["encrypt.passphrase"] = word->text();
        return o;
    }

private:
    QLineEdit *label;
    QComboBox *type;
    QCheckBox *quick, *lock;
    QLineEdit *word, *again;
};

class Disks : public Window
{
    Q_OBJECT
public:
    Disks()
    {
        qDBusRegisterMetaType<StartEntry>();
        setAttribute(Qt::WA_DeleteOnClose);
        setWindowTitle("Disk Management");
        m_list->setHeaderLabels({"Volume", "Layout", "Type", "File System", "Status", "Capacity", "Free Space", "% Free"});
        m_list->setRootIsDecorated(false);
        m_list->setUniformRowHeights(true);
        m_list->setAllColumnsShowFocus(true);
        m_list->setContextMenuPolicy(Qt::CustomContextMenu);
        m_list->setSortingEnabled(false);
        m_list->header()->setStretchLastSection(false);
        m_list->setMinimumHeight(90);
        const int widths[] = {180, 64, 64, 96, 210, 84, 84, 64};
        for (int i = 0; i < 8; ++i)
            m_list->setColumnWidth(i, widths[i]);
        auto *below = new QWidget;
        auto *l = new QVBoxLayout(below);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(0);
        l->addWidget(m_map, 1);
        l->addWidget(m_legend);
        auto *split = new QSplitter(Qt::Vertical);
        split->addWidget(m_list);
        split->addWidget(below);
        split->setStretchFactor(1, 1);
        split->setSizes({170, 330});
        split->setChildrenCollapsible(false);
        setCentralWidget(split);

        a_refresh = action("view-refresh", "Refresh", QKeySequence("F5"), [] { Store::self()->refresh(); });
        a_open = action("folder-open", "Open", {}, [this] { open(); });
        a_format = action("lin09-format", "Format...", {}, [this] { format(); });
        a_delete = action("edit-delete", "Delete Volume...", QKeySequence::Delete, [this] { remove(); });
        a_properties = action("document-properties", "Properties", QKeySequence("Alt+Return"), [this] { properties(); });
        a_help = action("help-contents", "Help", QKeySequence::HelpContents, [] { help("disks"); });
        auto *bar = addToolBar("Tools");
        bar->setMovable(false);
        bar->setIconSize({16, 16});
        bar->setToolButtonStyle(Qt::ToolButtonIconOnly);
        bar->addActions({a_refresh, a_delete, a_properties, a_open, a_format});
        bar->addSeparator();
        bar->addAction(a_help);
        setContextMenuPolicy(Qt::NoContextMenu);

        auto *file = menuBar()->addMenu("&File");
        file->addAction("E&xit", this, &QWidget::close);
        auto *act = menuBar()->addMenu("&Action");
        connect(act, &QMenu::aboutToShow, this, [this, act] {
            act->clear();
            act->addAction(a_refresh);
            act->addSeparator();
            fill(act);
        });
        auto *view = menuBar()->addMenu("&View");
        const auto toggle = [&](const QString &text, QWidget *w) {
            auto *a = view->addAction(text);
            a->setCheckable(true);
            a->setChecked(true);
            connect(a, &QAction::toggled, w, &QWidget::setVisible);
        };
        toggle("Volume List", m_list);
        toggle("Graphical View", below);
        view->addSeparator();
        view->addAction(a_refresh);
        auto *h = menuBar()->addMenu("&Help");
        h->addAction(a_help);
        h->addAction("About Disk Management", this, [this] { about(this); });

        statusBar()->addWidget(m_state, 1);
        connect(Store::self(), &Store::changed, this, &Disks::load);
        connect(m_map, &Map::chosen, this, [this] { chosen(m_map->current()); });
        connect(m_map, &Map::opened, this, &Disks::open);
        connect(m_map, &Map::menu, this, &Disks::popup);
        connect(m_list, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *i) {
            if (i && !m_loading)
                chosen(m_places.value(m_list->indexOfTopLevelItem(i)));
        });
        connect(m_list, &QTreeWidget::itemActivated, this, &Disks::open);
        connect(m_list, &QWidget::customContextMenuRequested, this, [this](const QPoint &p) {
            if (m_list->itemAt(p))
                popup(m_list->viewport()->mapToGlobal(p));
        });
        setStartSize({900, 600});
        load();
        if (!Store::self()->there())
            QTimer::singleShot(300, this, [this] { error(this, "Disk Management", "Lin09 can't look at the drives", "The service \"udisks2\" is not running. Start it in the Task Manager under Services."); });
    }

protected:
    void closeEvent(QCloseEvent *e) override
    {
        if (!Store::self()->busy.isEmpty()
            && ask(this, "Disk Management", "Lin09 is still working on a volume", "It goes on when you close this window. You only won't see when it is finished.", {"Close", "Cancel"}, 1, icon("dialog-warning")) != 0)
            return e->ignore();
        Window::closeEvent(e);
    }

private:
    QAction *action(const QString &pic, const QString &text, const QKeySequence &key, std::function<void()> then)
    {
        auto *a = new QAction(icon(pic), text, this);
        a->setShortcut(key);
        a->setShortcutVisibleInContextMenu(false);
        connect(a, &QAction::triggered, this, then);
        addAction(a);
        return a;
    }

    void load()
    {
        m_loading = true;
        const auto before = m_place;
        m_map->load();
        m_legend->update();
        m_list->clear();
        m_places.clear();
        const auto &disks = Store::self()->disks();
        for (int d = 0; d < disks.size(); ++d)
            for (int n = 0; n < disks[d].volumes.size(); ++n) {
                const auto &v = disks[d].volumes[n];
                if (v.empty())
                    continue;
                const auto name = v.name();
                auto *i = new QTreeWidgetItem(m_list, {name.isEmpty() ? "(" + v.device.section('/', -1) + ")" : name, "Simple", disks[d].removable ? "Removable" : "Basic", v.fs, v.status(), sizeText(v.size), v.free < 0 ? QString() : sizeText(v.free), v.free < 0 || !v.size ? QString() : QStringLiteral("%1 %").arg(v.free * 100 / v.size)});
                i->setIcon(0, icon(disks[d].optical ? "media-optical" : disks[d].removable ? "drive-removable-media" : "drive-harddisk", "drive-harddisk"));
                m_places << Map::Place{d, n};
            }
        m_loading = false;
        const bool still = before.disk >= 0 && before.disk < disks.size() && before.volume < disks[before.disk].volumes.size();
        chosen(still ? before : disks.isEmpty() ? Map::Place{} : Map::Place{0, disks[0].volumes.isEmpty() ? -1 : 0});
        m_state->setText(Store::self()->busy.isEmpty() ? QString() : m_state->text());
    }

    void chosen(const Map::Place &p)
    {
        m_place = p;
        m_map->choose(p);
        m_loading = true;
        const int row = m_places.indexOf(p);
        m_list->setCurrentItem(row < 0 ? nullptr : m_list->topLevelItem(row));
        if (row < 0)
            m_list->clearSelection();
        m_loading = false;
        const auto v = volume();
        const bool some = p.volume >= 0 && !v.empty(), idle = Store::self()->busy.isEmpty();
        a_open->setEnabled(some && canOpen(v));
        a_format->setEnabled(some && idle && canChange(v) && !v.container);
        a_delete->setEnabled(some && idle && canChange(v) && v.partition);
        a_properties->setEnabled(p.disk >= 0);
    }

    Disk disk() const { return Store::self()->disks().value(m_place.disk); }
    Part volume() const { return m_place.disk < 0 || m_place.volume < 0 ? Part() : disk().volumes.value(m_place.volume); }
    static bool canOpen(const Part &v) { return v.filesystem || v.encrypted; }
    static bool canChange(const Part &v) { return !v.system && !v.readOnly; }
    /// Where the file system is: in the volume, or in the unlocked one inside
    static QString files(const Part &v) { return v.inner.isEmpty() ? v.path : v.inner; }

    void popup(const QPoint &at)
    {
        QMenu m(this);
        fill(&m);
        if (!m.isEmpty())
            m.exec(at);
    }

    void fill(QMenu *m)
    {
        if (m_place.disk < 0)
            return;
        const auto d = disk();
        const auto v = volume();
        const bool idle = Store::self()->busy.isEmpty() && !d.readOnly;
        const auto add = [&](const QString &text, bool on, auto then) {
            auto *a = m->addAction(text, this, then);
            a->setEnabled(on);
            return a;
        };
        if (m_place.volume < 0) { // the drive
            const bool blank = std::all_of(d.volumes.cbegin(), d.volumes.cend(), [](const Part &v) { return v.empty(); });
            if (!d.optical && d.table.isEmpty())
                add("Initialize Disk...", idle && blank && !d.noMedia, [this] { initialize("gpt"); });
            else if (!d.optical)
                add(d.table == "gpt" ? "Convert to MBR Disk" : "Convert to GPT Disk", idle && blank, [this, to = d.table == "gpt" ? QString("dos") : QString("gpt")] { initialize(to); });
            if (d.removable || d.optical)
                add("Eject", idle && !d.noMedia, [this] { eject(); });
            m->addSeparator();
            m->addAction(a_properties);
        } else if (v.empty()) {
            add("New Simple Volume...", idle, [this] { create(); });
            m->addSeparator();
            add("Properties", true, [this] { chosen({m_place.disk, -1}), properties(); });
        } else {
            const auto how = v.encrypted ? QString() : Store::self()->resizing(v.type);
            const bool open = !v.mount.isEmpty();
            const auto may = [&](char on, char off) { return idle && v.partition && (how.contains(on) || (!v.system && how.contains(off))); };
            m->setDefaultAction(add("Open", canOpen(v), [this] { this->open(); }));
            if (v.encrypted && !v.inner.isEmpty())
                add("Lock", idle && !v.system, [this] { close(); });
            else
                add("Dismount", idle && open && !v.system, [this] { close(); });
            m->addSeparator();
            add("Change Volume Label...", idle && v.filesystem && !v.readOnly, [this] { rename(); });
            auto *start = add("Open at Every Start", idle && v.filesystem && !v.system && !d.optical && !v.uuid.isEmpty(), [this] { atStart(); });
            start->setCheckable(true);
            start->setChecked(v.atStart || v.system);
            add("Format...", idle && canChange(v) && !v.container && !d.optical, [this] { format(); });
            m->addSeparator();
            add("Extend Volume...", may('G', 'g') && Store::self()->spaceBehind(v) > 0, [this] { extend(); });
            add("Shrink Volume...", may('S', 's'), [this] { shrink(); });
            add("Delete Volume...", idle && canChange(v) && v.partition, [this] { remove(); });
            m->addSeparator();
            m->addAction(a_properties);
        }
        m->addSeparator();
        m->addAction(a_help);
    }

    /// Runs the steps and shows that something is going on
    void act(const Part &v, const QString &doing, const QList<Step> &steps, const QString &failed, std::function<void(const QVariant &)> then = {})
    {
        Store::self()->busy = v.path.isEmpty() ? v.disk : v.path;
        m_state->setText(doing);
        load();
        m_state->setText(doing);
        Store::self()->act(steps, [this, failed, then](const QString &wrong, const QVariant &answer) {
            m_state->clear();
            if (!wrong.isEmpty()) {
                if (wrong != "-")
                    error(this, "Disk Management", failed, wrong);
            } else if (then) {
                then(answer);
            }
        });
    }
    static Step unmount(const Part &v) { return {files(v), UD::Filesystem, "Unmount", {QVariantMap()}}; }
    /// What is open can't be erased or pulled out
    static QList<Step> closing(const Part &v)
    {
        QList<Step> steps;
        if (!v.mount.isEmpty())
            steps << unmount(v);
        if (!v.inner.isEmpty())
            steps << Step{v.path, UD::Encrypted, "Lock", {QVariantMap()}};
        return steps;
    }

    void open()
    {
        const auto v = volume();
        if (!canOpen(v))
            return;
        if (!v.mount.isEmpty())
            return void(run("lin09-explorer", {v.mount}));
        const auto show = [this, v](const QString &path) {
            act(v, "Opening the volume...", {{path, UD::Filesystem, "Mount", {QVariantMap()}}}, "The volume can't be opened", [](const QVariant &at) { run("lin09-explorer", {at.toString()}); });
        };
        if (!v.encrypted || !v.inner.isEmpty())
            return show(files(v));
        Dialog d(this, "Disk Management");
        d.setInstruction("This volume is protected with a password", icon("dialog-password"));
        d.body()->addWidget(label("Password of " + (v.label.isEmpty() ? v.device : v.label) + ":"));
        auto *word = new QLineEdit;
        word->setEchoMode(QLineEdit::Password);
        d.body()->addWidget(word);
        d.addButton("OK", true);
        d.addButton("Cancel");
        d.setMinimumWidth(400);
        word->setFocus();
        if (d.choose() == 0)
            act(v, "Unlocking the volume...", {{v.path, UD::Encrypted, "Unlock", {word->text(), QVariantMap()}}}, "The volume can't be unlocked. Is the password correct?", [show](const QVariant &in) { show(in.value<QDBusObjectPath>().path()); });
    }

    void close()
    {
        const auto v = volume();
        act(v, "Closing the volume...", closing(v), "The volume is in use. Close the programs that use its files.");
    }

    void eject()
    {
        const auto d = disk();
        QList<Step> steps;
        for (const auto &v : d.volumes)
            steps << closing(v);
        steps << Step{d.drive, UD::Drive, "Eject", {QVariantMap()}};
        act({.disk = d.path}, "Ejecting...", steps, "The drive can't be ejected");
    }

    void rename()
    {
        const auto v = volume();
        Dialog d(this, "Change Volume Label");
        d.body()->addWidget(label("Volume label:"));
        auto *name = new QLineEdit(v.label);
        d.body()->addWidget(name);
        d.addButton("OK", true);
        d.addButton("Cancel");
        d.setMinimumWidth(340);
        name->selectAll();
        name->setFocus();
        if (d.choose() != 0 || name->text() == v.label)
            return;
        // some kinds can only be changed while they are closed
        const bool close = !v.mount.isEmpty() && !v.system && v.type != "ext4" && v.type != "btrfs";
        QList<Step> steps;
        if (close)
            steps << unmount(v);
        steps << Step{files(v), UD::Filesystem, "SetLabel", {name->text().trimmed(), QVariantMap()}};
        if (close)
            steps << Step{files(v), UD::Filesystem, "Mount", {QVariantMap()}};
        act(v, "Changing the label...", steps, "The label can't be changed");
    }

    /// The volume gets a folder in /mnt, where it is found after every start
    void atStart()
    {
        const auto v = volume();
        const auto bytes = [](const QString &t) { return t.toUtf8() + '\0'; };
        auto name = v.label.isEmpty() ? v.uuid : v.label;
        name.replace(QRegularExpression("[^\\w.-]+"), "-");
        QString options = "nofail,x-gvfs-show,x-systemd.device-timeout=5";
        if (v.type == "ntfs" || v.type == "vfat" || v.type == "exfat")
            options += QStringLiteral(",uid=%1,gid=%2").arg(getuid()).arg(getgid());
        const auto entry = [&](const QVariantMap &about) { return QVariant::fromValue(StartEntry{"fstab", about}); };
        const QVariantMap all{{"fsname", bytes("UUID=" + v.uuid)}, {"dir", bytes("/mnt/" + name)}, {"type", bytes("auto")}, {"opts", bytes(options)}, {"freq", 0}, {"passno", 0}};
        QList<Step> steps;
        if (!v.mount.isEmpty())
            steps << unmount(v);
        if (v.atStart) {
            steps << Step{v.path, UD::Block, "RemoveConfigurationItem", {entry({{"fsname", bytes("UUID=" + v.uuid)}}), QVariantMap()}};
            return act(v, "Changing the start...", steps, "The volume is still opened at every start");
        }
        steps << Step{v.path, UD::Block, "AddConfigurationItem", {entry(all), QVariantMap()}} << Step{files(v), UD::Filesystem, "Mount", {QVariantMap()}};
        act(v, "Changing the start...", steps, "The volume can't be opened at every start");
    }

    bool sure(const QString &title, const QString &question, const QString &text) { return ask(this, title, question, text, {"Yes", "No"}, 1, icon("dialog-warning")) == 0; }

    void format()
    {
        const auto v = volume();
        if (v.empty() || !canChange(v))
            return;
        Dialog d(this, "Format " + (v.label.isEmpty() ? v.device : v.label));
        auto *form = new QFormLayout;
        form->setHorizontalSpacing(14);
        d.body()->addLayout(form);
        const FormatFields fields(form, v);
        d.addButton("OK", true);
        d.addButton("Cancel");
        d.setMinimumWidth(400);
        while (true) {
            if (d.choose() != 0)
                return;
            const auto wrong = fields.mistake();
            if (wrong.isEmpty())
                break;
            message(this, "Format", wrong);
        }
        if (!sure("Format", "Formatting this volume will erase all data on it", "Volume: " + (v.name().isEmpty() ? v.device : v.name()) + ", " + sizeText(v.size) + (v.free >= 0 ? ", " + sizeText(v.size - v.free) + " used" : QString()) + "\n\nBack up any data you want to keep before formatting. Do you want to continue?"))
            return;
        auto options = fields.options();
        if (v.atStart)
            options["tear-down"] = true; // it is not opened at every start any more
        act(v, "Formatting...", closing(v) << Step{v.path, UD::Block, "Format", {fields.kind(), options}}, "The volume could not be formatted");
    }

    void create()
    {
        const auto v = volume();
        const auto d = disk();
        if (d.table.isEmpty()) { // a new drive needs a table first
            if (ask(this, "Disk Management", "This drive has to be initialized first", "Lin09 writes an empty partition table (GPT) to " + d.device + ".", {"Continue", "Cancel"}, 0) != 0)
                return;
            return act(v, "Initializing the disk...", {{d.path, UD::Block, "Format", {"gpt", QVariantMap()}}}, "The disk could not be initialized", [this] (const QVariant &) { QTimer::singleShot(900, this, [this] { if (volume().empty() && !disk().table.isEmpty()) create(); }); });
        }
        Dialog w(this, "New Simple Volume Wizard");
        w.setInstruction("Specify Volume Size and Format");
        auto *form = new QFormLayout;
        form->setHorizontalSpacing(14);
        const auto most = v.size / MB;
        auto *size = new QSpinBox;
        size->setRange(8, int(most));
        size->setValue(int(most));
        form->addRow("Maximum disk space in MB:", label(QLocale().toString(most), 1, {}, false));
        form->addRow("Simple volume size in MB:", size);
        w.body()->addLayout(form);
        w.body()->addSpacing(6);
        auto *form2 = new QFormLayout;
        form2->setHorizontalSpacing(14);
        w.body()->addLayout(form2);
        const FormatFields fields(form2, v);
        w.addButton("Finish", true);
        w.addButton("Cancel");
        w.setMinimumWidth(460);
        while (true) {
            if (w.choose() != 0)
                return;
            const auto wrong = fields.mistake();
            if (wrong.isEmpty())
                break;
            message(this, "New Simple Volume Wizard", wrong);
        }
        auto options = fields.options();
        const auto bytes = size->value() == most ? qulonglong(v.size) : qulonglong(size->value()) * MB;
        act(v, "Creating the volume...", {{d.path, UD::Table, "CreatePartitionAndFormat", {qulonglong(v.offset), bytes, QString(), QString(), QVariantMap(), fields.kind(), options}}}, "The volume could not be created");
    }

    /// The window with the four numbers; 0 when it was closed
    qint64 askSize(const QString &title, const QString &verb, const QStringList &lines, qint64 now, qint64 most, int sign, const QString &hint)
    {
        Dialog d(this, title);
        auto *g = new QGridLayout;
        g->setHorizontalSpacing(24);
        g->setVerticalSpacing(9);
        const auto number = [&](int row, qint64 n) {
            auto *e = new QLineEdit(QString::number(n));
            e->setReadOnly(true);
            e->setEnabled(false);
            g->addWidget(e, row, 1);
            return e;
        };
        for (int i = 0; i < 4; ++i)
            g->addWidget(label(lines[i], 1, {}, false), i, 0);
        number(0, now);
        number(1, most);
        auto *size = new QSpinBox;
        size->setRange(1, int(most));
        size->setValue(int(most));
        g->addWidget(size, 2, 1);
        auto *after = number(3, now + sign * most);
        connect(size, &QSpinBox::valueChanged, &d, [=](int n) { after->setText(QString::number(now + sign * n)); });
        g->setColumnMinimumWidth(1, 130);
        d.body()->addLayout(g);
        auto *row = new QHBoxLayout;
        auto *pic = new QLabel;
        pic->setPixmap(icon("dialog-information").pixmap(QSize(16, 16), devicePixelRatio()));
        row->addWidget(pic, 0, Qt::AlignTop);
        row->addWidget(label(hint), 1);
        d.body()->addSpacing(8);
        d.body()->addLayout(row);
        d.addButton(verb, true);
        d.addButton("Cancel");
        d.setFixedWidth(460);
        size->setFocus();
        size->selectAll();
        return d.choose() == 0 ? qint64(size->value()) : 0;
    }

    void shrink()
    {
        const auto v = volume();
        if (v.free < 0) { // the free space is only known while it is open
            const auto place = m_place;
            return act(v, "Querying volume for available shrink space...", {{files(v), UD::Filesystem, "Mount", {QVariantMap()}}}, "The volume can't be opened", [this, place](const QVariant &) {
                QTimer::singleShot(900, this, [this, place] {
                    chosen(place);
                    if (volume().free >= 0)
                        shrink();
                });
            });
        }
        const auto used = v.size - v.free;
        const auto most = (v.free - qMax<qint64>(512 * MB, used / 10)) / MB; // room that the file system needs for itself
        if (most < 1)
            return message(this, "Shrink", "There is not enough free space to shrink this volume");
        const auto less = askSize("Shrink " + (v.name().isEmpty() ? v.device : v.name()), "Shrink", {"Total size before shrink in MB:", "Size of available shrink space in MB:", "Enter the amount of space to shrink in MB:", "Total size after shrink in MB:"}, v.size / MB, most, -1,
                                  "Back up important files before you shrink a volume. It can take a while when there are many files on it. Do not turn off the computer.");
        if (!less)
            return;
        const auto to = qulonglong(v.size / MB - less) * MB;
        const bool closed = !v.system && !Store::self()->resizing(v.type).contains('S') && !v.mount.isEmpty();
        QList<Step> steps;
        if (closed)
            steps << unmount(v);
        steps << Step{files(v), UD::Filesystem, "Resize", {to, QVariantMap()}} << Step{v.path, UD::Partition, "Resize", {to, QVariantMap()}};
        if (closed)
            steps << Step{files(v), UD::Filesystem, "Mount", {QVariantMap()}};
        act(v, "Shrinking the volume...", steps, "The volume could not be made smaller");
    }

    void extend()
    {
        const auto v = volume();
        const auto space = Store::self()->spaceBehind(v) / MB;
        const auto more = askSize("Extend " + (v.name().isEmpty() ? v.device : v.name()), "Extend", {"Total size before extending in MB:", "Unallocated space behind it in MB:", "Enter the amount of space to add in MB:", "Total size after extending in MB:"}, v.size / MB, space, 1,
                                  "Only unallocated space right behind the volume can be added.");
        if (!more)
            return;
        const auto to = more == space ? qulonglong(v.size + Store::self()->spaceBehind(v)) : qulonglong(v.size / MB + more) * MB;
        const bool closed = !v.system && !Store::self()->resizing(v.type).contains('G') && !v.mount.isEmpty();
        QList<Step> steps;
        if (closed)
            steps << unmount(v);
        steps << Step{v.path, UD::Partition, "Resize", {to, QVariantMap()}} << Step{files(v), UD::Filesystem, "Resize", {qulonglong(0), QVariantMap()}};
        if (closed)
            steps << Step{files(v), UD::Filesystem, "Mount", {QVariantMap()}};
        act(v, "Extending the volume...", steps, "The volume could not be made larger");
    }

    void remove()
    {
        const auto v = volume();
        if (v.empty() || !v.partition || !canChange(v))
            return;
        if (sure("Delete simple volume", "Deleting this volume will erase all data on it", "Volume: " + (v.name().isEmpty() ? v.device : v.name()) + ", " + sizeText(v.size) + (v.fs.isEmpty() ? "" : ", " + v.fs) + "\n\nBack up any data you want to keep before deleting. Do you want to continue?"))
            act(v, "Deleting the volume...", closing(v) << Step{v.path, UD::Partition, "Delete", {v.atStart ? QVariantMap{{"tear-down", true}} : QVariantMap()}}, "The volume could not be deleted");
    }

    void initialize(const QString &table)
    {
        const auto d = disk();
        if (ask(this, "Initialize Disk", "You must initialize a disk before Lin09 can use it", QStringLiteral("Disk %1: %2, %3\n\n").arg(d.number).arg(d.model.isEmpty() ? d.device : d.model, sizeText(d.size)) + (table == "gpt" ? "It gets a GUID Partition Table (GPT)." : "It gets a Master Boot Record (MBR). Very old computers need it. It can't use more than 2 TB."), {"OK", "Cancel"}, 0) == 0)
            act({.disk = d.path}, "Initializing the disk...", {{d.path, UD::Block, "Format", {table, QVariantMap()}}}, "The disk could not be initialized");
    }

    void properties()
    {
        if (m_place.disk < 0)
            return;
        const auto d = disk();
        const auto v = volume();
        const bool drive = m_place.volume < 0 || v.empty();
        const auto title = drive ? d.model.isEmpty() ? d.device : d.model : v.name().isEmpty() ? v.device : v.name();
        Dialog w(this, title + " Properties");
        auto *top = new QHBoxLayout;
        auto *pic = new QLabel;
        pic->setPixmap(icon(d.optical ? "drive-optical" : d.removable ? "drive-removable-media-usb" : "drive-harddisk").pixmap(QSize(32, 32), devicePixelRatio()));
        top->addWidget(pic);
        top->addSpacing(8);
        top->addWidget(label(title, 1.15), 1);
        w.body()->addLayout(top);
        w.body()->addWidget(new Heading(""));
        auto *g = new QGridLayout;
        g->setHorizontalSpacing(24);
        g->setColumnStretch(1, 1);
        const auto line = [&](const QString &a, const QString &b) {
            if (b.isEmpty())
                return;
            const int r = g->rowCount();
            g->addWidget(label(a, 1, {}, false), r, 0, Qt::AlignTop);
            auto *l = label(b);
            l->setTextInteractionFlags(Qt::TextSelectableByMouse);
            g->addWidget(l, r, 1);
        };
        if (drive) {
            const Bus b{UD::service, d.drive};
            const auto about = b.all(UD::Drive), ata = b.all(UD::Ata), nvme = b.all(UD::Nvme);
            line("Disk:", QStringLiteral("%1 %2").arg(d.optical ? "CD-ROM" : "Disk").arg(d.number));
            line("Device:", d.device);
            line("Capacity:", d.noMedia ? "No disc" : sizeText(d.size));
            line("Partition style:", d.table == "gpt" ? "GUID Partition Table (GPT)" : d.table == "dos" ? "Master Boot Record (MBR)" : d.table);
            line("Connection:", about["ConnectionBus"].toString().toUpper());
            const int turns = about["RotationRate"].toInt();
            line("Kind:", d.optical ? "" : turns > 0 ? QStringLiteral("Hard disk, %1 rpm").arg(turns) : turns == 0 && !d.removable ? "Solid-state drive" : "");
            line("Serial number:", about["Serial"].toString());
            line("Firmware:", about["Revision"].toString());
            const auto warm = ata.contains("SmartTemperature") ? ata["SmartTemperature"].toDouble() : nvme["SmartTemperature"].toDouble();
            if (ata["SmartEnabled"].toBool() || !nvme.isEmpty()) {
                const bool bad = ata["SmartFailing"].toBool() || nvme["SmartCriticalWarning"].toStringList().size();
                line("Health:", bad ? "The drive reports that it will fail soon. Back up your files now." : "Good");
                const auto hours = nvme.contains("SmartPowerOnHours") ? nvme["SmartPowerOnHours"].toLongLong() : ata["SmartPowerOnSeconds"].toLongLong() / 3600;
                line("Was turned on for:", hours > 0 ? QLocale().toString(hours) + " hours" : QString());
                line("Temperature:", warm > 0 ? QStringLiteral("%1 °C").arg(qRound(warm - 273.15)) : QString());
            }
        } else {
            line("Device:", v.device);
            line("File system:", v.fs.isEmpty() ? "RAW" : v.fs);
            line("Status:", v.status());
            line("Location:", v.mount);
            line("Capacity:", sizeText(v.size));
            line("Used space:", v.free < 0 ? QString() : sizeText(v.size - v.free));
            line("Free space:", v.free < 0 ? QString() : sizeText(v.free));
            line("Begins at:", v.partition ? QLocale().toString(v.offset / MB) + " MB" : QString());
            line("Volume ID:", v.uuid);
        }
        w.body()->addLayout(g);
        w.addButton("OK", true);
        w.setMinimumWidth(400);
        w.choose();
    }

    QTreeWidget *m_list = new QTreeWidget;
    Map *m_map = new Map;
    Legend *m_legend = new Legend;
    QLabel *m_state = new QLabel;
    QList<Map::Place> m_places; ///< for each line of the list
    Map::Place m_place;
    bool m_loading = false;
    QAction *a_refresh, *a_open, *a_format, *a_delete, *a_properties, *a_help;
};

int main(int argc, char **argv)
{
    App app(argc, argv, {"disks", "Disk Management", "Creates, formats, shrinks and deletes volumes on your drives.", true});
    auto *w = new Disks;
    QObject::connect(&app, &App::started, w, [w] { w->showNormal(), w->raise(), w->activateWindow(); });
    w->show();
    return app.exec();
}
#include "main.moc"
