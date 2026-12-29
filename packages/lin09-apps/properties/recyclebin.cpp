// SPDX-License-Identifier: GPL-2.0-or-later
// "Recycle Bin Properties": how much deleted files may take on each drive. KDE's trash reads "ktrashrc".
// "User Folders": where Documents, Pictures and the other folders are
#include "sheets.h"
#include "system.h"
#include "userfolders.h"
#include <QCheckBox>
#include <QDir>
#include <QFileDialog>
#include <QGroupBox>
#include <QHeaderView>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QTreeWidget>
#include <unistd.h>

using namespace Lin09;

namespace
{
struct Bin {
    QString name, icon, path; ///< of the folder with the deleted files
    qint64 total = 0;
    // its settings
    bool limited = true, timed = false, off = false;
    double percent = 10;
    int days = 30;

    void load()
    {
        const Settings k("ktrashrc", path);
        limited = k.get("UseSizeLimit", true), timed = k.get("UseTimeLimit", false);
        percent = k.get("Percent", 10.0), days = k.get("Days", 7);
        off = Settings("lin09-explorerrc", "Recycle Bin Off").get(path.toUtf8().constData(), false);
    }
    void save() const
    {
        Settings k("ktrashrc", path);
        k.set("UseSizeLimit", limited), k.set("UseTimeLimit", timed), k.set("Percent", percent), k.set("Days", days);
        if (!k.group.hasKey("LimitReachedAction") || (limited && !k.get("LimitReachedAction", 0)))
            k.set("LimitReachedAction", 1); // delete the oldest files instead of refusing to delete anything more
        Settings("lin09-explorerrc", "Recycle Bin Off").set(path.toUtf8().constData(), off);
    }
    /// The home folder has one bin, and every drive that this user can write to has its own
    static QList<Bin> all()
    {
        const QStorageInfo home(QDir::homePath());
        QList<Bin> l{{home.isRoot() ? QStringLiteral("Local Disk (/)") : "Local Disk (" + home.rootPath() + ")", "drive-harddisk", QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/Trash", home.bytesTotal()}};
        for (const auto &s : QStorageInfo::mountedVolumes()) {
            const auto p = s.rootPath();
            if (s.device() == home.device() || !s.device().startsWith("/dev/") || s.isReadOnly() || !(p.startsWith("/run/media/") || p.startsWith("/mnt/") || p.startsWith("/media/") || p == "/home") || !QFileInfo(p).isWritable())
                continue;
            const auto name = s.displayName().isEmpty() || s.displayName() == p ? QFileInfo(p).fileName() : s.displayName();
            l << Bin{name + " (" + p + ")", "drive-removable-media", p + "/.Trash-" + QString::number(getuid()), s.bytesTotal()};
        }
        for (auto &b : l)
            b.load();
        return l;
    }
};
}

QDialog *recycleBinProperties()
{
    auto *d = new PropertySheet(nullptr, "Recycle Bin Properties", icon("user-trash"));
    auto *v = d->page("General");
    const auto bins = std::make_shared<QList<Bin>>(Bin::all());
    auto *t = new QTreeWidget;
    t->setRootIsDecorated(false);
    t->setHeaderLabels({"Recycle Bin Location", "Space Available"});
    t->header()->setStretchLastSection(false);
    t->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    t->header()->resizeSection(1, 120);
    t->setFixedHeight(120);
    for (const auto &b : *bins)
        (new QTreeWidgetItem(t, {b.name, sizeText(b.total)}))->setIcon(0, icon(b.icon));
    v->addWidget(t);
    v->addSpacing(6);
    QGroupBox *frame;
    auto *b = PropertySheet::box(v, "Settings for selected location", &frame);
    auto *custom = PropertySheet::radio(b, "&Custom size:", true);
    auto *size = new QSpinBox;
    size->setMinimumWidth(110);
    size->setSuffix(" MB");
    PropertySheet::row(b, {PropertySheet::caption("Ma&ximum size:", size), size, nullptr}, 20);
    auto *endless = PropertySheet::radio(b, "&No limit: files stay until you empty the Recycle Bin", false);
    auto *off = PropertySheet::radio(b, "Do&n't move files to the Recycle Bin. Remove files immediately when deleted.", false);
    auto *timed = new QCheckBox("Delete files that are in the Recycle Bin for longer than");
    auto *days = new QSpinBox;
    days->setRange(1, 3650);
    days->setSuffix(" days");
    PropertySheet::row(v, {timed, days, nullptr});
    auto *sure = PropertySheet::check(v, "&Display delete confirmation dialog", Settings("lin09-explorerrc", "General").get("ConfirmDelete", true));
    v->addStretch(1);

    const auto now = std::make_shared<int>(-1);
    const auto enable = [=] { size->setEnabled(custom->isChecked()), timed->setEnabled(!off->isChecked()), days->setEnabled(timed->isEnabled() && timed->isChecked()); };
    const auto keep = [=] { // what the fields say belongs to the bin that is selected
        if (*now < 0)
            return;
        auto &x = (*bins)[*now];
        x.off = off->isChecked(), x.limited = custom->isChecked(), x.timed = timed->isChecked(), x.days = days->value();
        x.percent = x.total ? 100.0 * size->value() * 1048576 / x.total : 10;
    };
    const auto show = [=](int row) {
        *now = row;
        const auto &x = bins->at(row);
        d->quietly([&] {
            size->setRange(1, qMax(1, int(x.total / 1048576)));
            size->setValue(qRound(x.percent / 100 * x.total / 1048576));
            (x.off ? off : x.limited ? custom : endless)->setChecked(true);
            timed->setChecked(x.timed), days->setValue(x.days);
            enable();
        });
    };
    QObject::connect(t, &QTreeWidget::currentItemChanged, d, [=](QTreeWidgetItem *i) { keep(), show(t->indexOfTopLevelItem(i)); });
    for (auto *r : {custom, endless, off})
        QObject::connect(r, &QRadioButton::toggled, d, enable);
    QObject::connect(timed, &QCheckBox::toggled, d, enable);
    t->setCurrentItem(t->topLevelItem(0));
    d->whenSaved([=] {
        keep();
        for (const auto &x : *bins)
            x.save();
        Settings("lin09-explorerrc", "General").set("ConfirmDelete", sure->isChecked());
        return true;
    });
    return d;
}

QDialog *userFolders()
{
    auto *d = new PropertySheet(nullptr, "User Folders", icon("lin09-folderoptions", "folder"));
    auto *v = d->page("Location");
    v->addWidget(label("Your folders can be in another place, for example on a drive with more room. Programs find them there."));
    v->addSpacing(4);
    auto *t = new QTreeWidget;
    t->setRootIsDecorated(false);
    t->setHeaderLabels({"Folder", "Location"});
    t->header()->resizeSection(0, 150);
    t->setMinimumSize(460, 230);
    v->addWidget(t, 1);
    const auto fill = [t] {
        const int row = qMax(0, t->indexOfTopLevelItem(t->currentItem()));
        t->clear();
        for (const auto &f : UserFolder::all()) {
            auto *i = new QTreeWidgetItem(t, {f.name, f.path() == QDir::homePath() ? QStringLiteral("(turned off)") : f.path()});
            i->setIcon(0, icon(f.icon, "folder"));
            i->setToolTip(1, f.path());
        }
        t->setCurrentItem(t->topLevelItem(row));
    };
    fill();
    const auto at = [t] { return UserFolder::all()[t->indexOfTopLevelItem(t->currentItem())]; };
    auto *restore = PropertySheet::button("&Restore Default", [=] { at().moveTo(at().usual(), d, fill); });
    auto *move = PropertySheet::button("&Move...", [=] {
        const auto to = QFileDialog::getExistingDirectory(d, "Select a Destination", at().path());
        if (!to.isEmpty())
            at().moveTo(to, d, fill);
    });
    auto *find = PropertySheet::button("&Find Target...", [=] { run("lin09-explorer", {"--select", at().path()}); });
    const auto enable = [=] { restore->setEnabled(t->currentItem() && at().path() != at().usual()); };
    QObject::connect(t, &QTreeWidget::currentItemChanged, d, enable);
    enable();
    PropertySheet::row(v, {restore, move, find, nullptr});
    d->onlyClose();
    return d;
}
