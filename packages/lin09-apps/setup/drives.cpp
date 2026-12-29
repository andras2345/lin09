// SPDX-License-Identifier: GPL-2.0-or-later
// "Where do you want to install Lin09?"
#include "dialogs.h"
#include "installer.h"
#include <QGridLayout>
#include <QHeaderView>
#include <QPushButton>
#include <QSpinBox>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace Setup
{
constexpr double MB = 1024. * 1024, GB = 1024 * MB, Smallest = 20 * GB;

static QString systemName(const QJsonObject &part)
{
    return part["system"].toObject()["name"].toString();
}

DrivesPage::DrivesPage(Plan *plan, Engine *engine)
    : Page("Where do you want to install Lin09?")
    , m_plan(plan)
    , m_engine(engine)
    , m_list(new QTreeWidget)
    , m_note(label({}))
    , m_tools(new QWidget)
    , m_advanced(new QWidget)
    , m_size(new QWidget)
    , m_mb(new QSpinBox)
    , m_mbLabel(label("&Size:", 1, {}, false))
{
    m_note->setTextFormat(Qt::PlainText);
    m_list->setHeaderLabels({"Name", "Total Size", "Free Space", "Type"});
    for (int c : {1, 2})
        m_list->headerItem()->setTextAlignment(c, Qt::AlignRight | Qt::AlignVCenter);
    m_list->setRootIsDecorated(false);
    m_list->setUniformRowHeights(true);
    m_list->setAllColumnsShowFocus(true);
    m_list->setIconSize({32, 24});
    m_list->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_list->header()->setStretchLastSection(true);
    m_list->header()->setSectionsClickable(false);
    m_list->setMinimumHeight(150);
    body()->addWidget(m_list, 1);
    body()->addSpacing(4);

    const auto tool = [this](const QString &text, const char *name, const std::function<void()> &action) {
        auto *l = new Link(text, nullptr, action);
        l->setIcon(icon(name));
        l->wrap = false;
        l->mnemonic = true;
        return l;
    };
    auto *rows = new QGridLayout(m_tools);
    rows->setContentsMargins(0, 0, 0, 0);
    rows->setHorizontalSpacing(34);
    rows->setVerticalSpacing(8);
    rows->addWidget(tool("&Refresh", "lin09-setup-refresh", [this] { Q_EMIT refresh(); }), 0, 0);
    auto *own = tool("Fedora's &installer", "media-optical", [this] { Q_EMIT special(); });
    own->setToolTip("Opens Fedora's own installer, for special layouts such as encrypted drives, RAID or several drives together.");
    rows->addWidget(own, 1, 0);
    m_options = new Link("Drive options (&advanced)", nullptr, [this] {
        m_options->hide();
        m_advanced->show();
    });
    m_options->wrap = false;
    m_options->mnemonic = true;
    rows->addWidget(m_options, 0, 2, Qt::AlignRight);
    rows->addWidget(m_advanced, 0, 1, 2, 1, Qt::AlignLeft | Qt::AlignTop);
    rows->setColumnStretch(2, 1);
    auto *more = new QGridLayout(m_advanced);
    more->setContentsMargins(0, 0, 0, 0);
    more->setHorizontalSpacing(34);
    more->setVerticalSpacing(8);
    m_delete = tool("&Delete", "edit-delete", [this] {
        const QJsonObject o = current();
        const QString system = systemName(o), name = placeName(m_drives, o["path"].toString());
        change("delete", {{"partition", o["path"]}},
               QString("Everything on %1%2 will be lost. This partition might also contain files that the computer or another system needs to start.").arg(name, system.isEmpty() ? QString() : " (" + system + ')'));
    });
    m_format = tool("&Format", "drive-harddisk", [this] {
        const QJsonObject o = current();
        change("format", {{"partition", o["path"]}}, QString("All files on %1 will be lost.").arg(placeName(m_drives, o["path"].toString())));
    });
    m_new = tool("N&ew", "lin09-setup-new", [this] { showSize("new", current()["size"].toDouble()); });
    m_extend = tool("E&xtend", "lin09-setup-extend", [this] {
        m_engine->ask("room_behind", {{"partition", current()["path"]}}, [this](const QJsonObject &o) {
            if (o["event"].toString() != "done")
                error(this, "Install Lin09", "Setup can't extend this partition", o["text"].toString());
            else
                showSize("extend", o["largest"].toDouble());
        });
    });
    m_erase = tool("Erase &whole drive", "edit-clear-all", [this] {
        const QJsonObject o = current();
        const QString drive = o["drive"].toString();
        change("erase", {{"drive", drive}}, QString("All partitions on %1 will be deleted, with every system and all files on them.").arg(placeName(m_drives, drive)));
    });
    more->addWidget(m_delete, 0, 0);
    more->addWidget(m_format, 0, 1);
    more->addWidget(m_new, 0, 2);
    more->addWidget(m_extend, 1, 0);
    more->addWidget(m_erase, 1, 1, 1, 2);
    body()->addWidget(m_tools);
    m_advanced->hide();

    auto *size = new QHBoxLayout(m_size);
    size->setContentsMargins(0, 0, 0, 0);
    m_mbLabel->setBuddy(m_mb);
    m_mb->setMinimumWidth(110);
    size->addWidget(m_mbLabel);
    size->addWidget(m_mb);
    size->addWidget(label("MB", 1, {}, false));
    auto *apply = new QPushButton("A&pply"), *cancel = new QPushButton("&Cancel");
    size->addWidget(apply);
    size->addWidget(cancel);
    size->addStretch(1);
    body()->addWidget(m_size);
    m_size->hide();
    connect(cancel, &QPushButton::clicked, m_size, &QWidget::hide);
    connect(apply, &QPushButton::clicked, this, [this] {
        const QJsonObject o = current();
        m_size->hide();
        const double bytes = m_mb->value() * MB;
        if (m_sizeFor == "new")
            change("new", {{"drive", o["drive"]}, {"start", o["start"]}, {"size", bytes}}, {});
        else
            change("extend", {{"partition", o["path"]}, {"size", bytes}},
                   QString("%1 becomes larger. This can't be undone here.").arg(placeName(m_drives, o["path"].toString())));
    });

    body()->addWidget(m_note);
    m_note->setMinimumHeight(m_note->fontMetrics().height() * 2);
    addButton("&Next", true);
    connect(m_list, &QTreeWidget::itemSelectionChanged, this, &DrivesPage::updateTools);
}

void DrivesPage::setDrives(const QJsonArray &drives)
{
    const QString before = current()["path"].toString();
    m_drives = drives;
    m_list->clear();
    QTreeWidgetItem *best = nullptr;
    double bestSize = 0;
    for (int i = 0; i < drives.size(); i++) {
        const QJsonObject drive = drives[i].toObject();
        const QString disk = QString("Disk %1").arg(i), model = drive["model"].toString();
        const auto add = [&](QJsonObject o, const QString &name, const QString &type) {
            o["drive"] = drive["path"];
            auto *item = new QTreeWidgetItem(m_list, {name, gigabytes(o["size"].toDouble()), o["free"].isDouble() ? gigabytes(o["free"].toDouble()) : QString(), type});
            item->setIcon(0, icon(drive["external"].toBool() ? "drive-removable-media" : "drive-harddisk"));
            item->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
            item->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);
            item->setData(0, Qt::UserRole, o);
            item->setToolTip(0, disk + ": " + (model.isEmpty() ? "drive" : model) + ", " + gigabytes(drive["size"].toDouble()));
            return item;
        };
        const QJsonArray parts = drive["partitions"].toArray();
        for (const QJsonValue &v : parts) {
            QJsonObject o = v.toObject();
            if (o["gap"].toBool()) {
                o.insert("free", o.value("size"));
                QTreeWidgetItem *item = add(o, disk + " Unallocated Space", {});
                if (o["size"].toDouble() > bestSize && !drive["external"].toBool())
                    best = item, bestSize = o["size"].toDouble();
                continue;
            }
            const QString system = systemName(o), title = system.isEmpty() ? o["label"].toString() : system;
            QTreeWidgetItem *item = add(o, QString("%1 Partition %2").arg(disk).arg(o["number"].toInt()) + (title.isEmpty() ? QString() : ": " + title), o["type"].toString());
            if (!before.isEmpty() && o["path"].toString() == before)
                m_list->setCurrentItem(item);
        }
        if (parts.isEmpty()) {
            // a file system without a table, or a table of another kind of computer: only all of it can be used
            QJsonObject o = drive["whole"].toObject();
            o["whole"] = true;
            o["size"] = drive["size"];
            const QString system = systemName(o), title = system.isEmpty() ? o["label"].toString() : system;
            add(o, disk + (title.isEmpty() ? QString() : ": " + title), "Whole drive");
        }
    }
    if (!m_list->currentItem() && best && bestSize >= Smallest)
        m_list->setCurrentItem(best);
    for (int c = 0; c < 3; c++)
        m_list->resizeColumnToContents(c);
    m_list->setColumnWidth(0, qMax(m_list->columnWidth(0) + 16, 320));
    m_list->setColumnWidth(1, m_list->columnWidth(1) + 18);
    m_list->setColumnWidth(2, m_list->columnWidth(2) + 18);
    m_size->hide();
    updateTools();
    if (drives.isEmpty())
        m_note->setText("Setup found no drive for Lin09. Check that the drive is connected and turned on in the settings of the computer (UEFI or BIOS), and click Refresh.");
}

void DrivesPage::shown()
{
    m_list->setFocus();
}

QJsonObject DrivesPage::current() const
{
    const QTreeWidgetItem *item = m_list->currentItem();
    return item && item->isSelected() ? item->data(0, Qt::UserRole).toJsonObject() : QJsonObject();
}

void DrivesPage::updateTools()
{
    const QJsonObject o = current();
    const bool any = !o.isEmpty(), gap = o["gap"].toBool(), whole = o["whole"].toBool();
    const bool part = any && !gap && !whole, extended = o["extended"].toBool();
    m_delete->setEnabled(part);
    m_format->setEnabled(part && !extended && !o["efi"].toBool() && !o["biosboot"].toBool());
    m_new->setEnabled(gap);
    m_extend->setEnabled(part && !extended);
    m_erase->setEnabled(any);

    QString note;
    bool possible = any;
    if (part && (extended || o["efi"].toBool() || o["biosboot"].toBool() || o["type"].toString().startsWith("MSR"))) {
        note = "The computer needs this partition to start. Choose another place.";
        possible = false;
    } else if (any && o["size"].toDouble() < Smallest) {
        note = "Lin09 can't be installed to this place. It needs at least 20 GB.";
        possible = false;
    } else if (gap) {
        note = "Setup creates the partitions that Lin09 needs in this unallocated space.";
    } else if (part && !o["empty"].toBool()) {
        note = "Setup deletes this partition with everything on it, and uses its place for Lin09.";
    } else if (whole) {
        note = "Setup deletes everything on this drive, and uses it for Lin09.";
    }
    m_note->setText(note);
    nextButton()->setEnabled(possible);
}

void DrivesPage::change(const QString &what, const QJsonObject &values, const QString &text)
{
    if (!text.isEmpty()) {
        const QString verb = what == "delete" ? "Delete" : what == "format" ? "Format" : what == "erase" ? "Erase" : "Extend";
        const QString title = what == "erase" ? "Erase the whole drive?" : verb + " this partition?";
        if (ask(this, "Install Lin09", title, text, {verb, "Cancel"}, 1, icon("dialog-warning")) != 0)
            return;
    }
    setEnabled(false);
    m_engine->ask(what, values, [this](const QJsonObject &o) {
        setEnabled(true);
        if (o["event"].toString() != "done")
            error(this, "Install Lin09", "The drive could not be changed", o["text"].toString());
        Q_EMIT refresh();
    });
}

void DrivesPage::showSize(const QString &what, qint64 largest)
{
    const int most = int(largest / MB), least = what == "extend" ? int(current()["size"].toDouble() / MB) + 1 : 16;
    if (most <= least) {
        message(this, "Install Lin09", "This partition can't become larger", "There is no unallocated space directly behind it.");
        return;
    }
    m_sizeFor = what;
    m_mb->setRange(least, most);
    m_mb->setValue(most);
    m_size->show();
    m_mb->setFocus();
    m_mb->selectAll();
}

bool DrivesPage::confirm()
{
    const QJsonObject o = current();
    if (o.isEmpty())
        return false;
    QJsonObject target{{"drive", o["drive"]}};
    if (o["gap"].toBool()) {
        target["kind"] = "free";
        target["start"] = o["start"];
        target["size"] = o["size"];
    } else {
        const bool whole = o["whole"].toBool();
        const QString name = placeName(m_drives, o[whole ? "drive" : "path"].toString()), system = systemName(o);
        if ((whole || !o["empty"].toBool())
            && ask(this, "Install Lin09", QString("Delete everything on %1?").arg(name),
                   QString("%1 is used for Lin09. All files, settings and programs on it will be lost, and can't be brought back.")
                       .arg(system.isEmpty() ? QString("%1 (%2)").arg(name, gigabytes(o["size"].toDouble())) : QString("%1 with %2 (%3)").arg(name, system, gigabytes(o["size"].toDouble()))),
                   {"Delete and install", "Cancel"}, 1, icon("dialog-warning"))
                != 0)
            return false;
        target["kind"] = whole ? "drive" : "partition";
        if (!whole)
            target["partition"] = o["path"];
    }
    m_plan->target = target;
    return true;
}
}
