// SPDX-License-Identifier: GPL-2.0-or-later
#include "options.h"
#include <KConfigGroup>
#include <KSharedConfig>
#include <QButtonGroup>
#include <QCheckBox>
#include <QGroupBox>
#include <QPointer>
#include <QPushButton>
#include <QRadioButton>
#include <QTabWidget>
#include <QTreeWidget>
#include <QVBoxLayout>

using namespace Lin09;

bool singleClick() { return KSharedConfig::openConfig("kdeglobals")->group("KDE").readEntry("SingleClick", false); }

void folderOptions(QWidget *window, std::function<void(bool, bool)> apply)
{
    static QPointer<Dialog> open;
    if (open) {
        open->activateWindow();
        return;
    }
    auto *d = new Dialog(window, "Folder Options");
    open = d;
    d->setAttribute(Qt::WA_DeleteOnClose);
    auto *tabs = new QTabWidget;
    d->body()->addWidget(tabs);
    const auto c = App::config();
    const auto page = [&](const QString &name) {
        auto *w = new QWidget;
        auto *v = new QVBoxLayout(w);
        v->setContentsMargins(12, 12, 12, 12);
        v->setSpacing(10);
        tabs->addTab(w, name);
        return v;
    };
    const auto box = [&](QVBoxLayout *in, const QString &title) {
        auto *b = new QGroupBox(title);
        auto *v = new QVBoxLayout(b);
        v->setSpacing(6);
        in->addWidget(b);
        return v;
    };
    const auto two = [&](QVBoxLayout *in, const QString &a, const QString &b, bool second) {
        auto *x = new QRadioButton(a), *y = new QRadioButton(b);
        in->addWidget(x);
        in->addWidget(y);
        (second ? y : x)->setChecked(true);
        return QPair<QRadioButton *, QRadioButton *>(x, y);
    };

    // General
    auto *g = page("General");
    auto browse = two(box(g, "Browse folders"), "Open each folder in the same window", "Open each folder in its own window", c.readEntry("OwnWindow", false));
    auto click = two(box(g, "Click items as follows"), "Single-click to open an item (point to select)", "Double-click to open an item (single-click to select)", !singleClick());
    auto *nav = box(g, "Navigation pane");
    auto *all = new QCheckBox("Show all folders"), *follow = new QCheckBox("Automatically expand to current folder");
    all->setChecked(c.readEntry("ShowAllFolders", false));
    follow->setChecked(c.readEntry("ExpandToCurrent", false));
    nav->addWidget(all);
    nav->addWidget(follow);
    auto *defaults = new QPushButton("Restore Defaults");
    g->addWidget(defaults, 0, Qt::AlignRight);
    g->addStretch(1);

    // View
    auto *v = page("View");
    auto *views = box(v, "Folder views");
    views->addWidget(label("You can apply the view (such as Details or Icons) that you are using for this folder to all folders."));
    auto *row = new QHBoxLayout;
    auto *toAll = new QPushButton("Apply to Folders"), *reset = new QPushButton("Reset Folders");
    row->addStretch(1);
    row->addWidget(toAll);
    row->addWidget(reset);
    views->addLayout(row);
    v->addWidget(label("Advanced settings:"));
    auto *tree = new QTreeWidget;
    tree->setHeaderHidden(true);
    tree->setRootIsDecorated(false);
    tree->setMinimumHeight(210);
    auto *top = new QTreeWidgetItem(tree, {"Files and Folders"});
    top->setIcon(0, icon("folder"));
    struct Check {
        const char *key, *text;
        bool usual;
    };
    static const Check checks[] = {{"NoThumbs", "Always show icons, never thumbnails", false},
                                   {"MenuBar", "Always show menus", false},
                                   {"DetailsIcons", "Display file size information in folder tips", true},
                                   {"FullPath", "Display the full path in the title of the window", false},
                                   {"ShowHidden", "Show hidden files, folders, and drives", false},
                                   {"HideExtensions", "Hide extensions for known file types", false},
                                   {"PreviewHandlers", "Show preview handlers in preview pane", true},
                                   {"CheckBoxes", "Use check boxes to select items", false},
                                   {"ConfirmDelete", "Ask before files go to the Recycle Bin", true}};
    QList<QTreeWidgetItem *> items;
    for (const auto &k : checks) {
        auto *i = new QTreeWidgetItem(top, {k.text});
        i->setCheckState(0, c.readEntry(k.key, k.usual) ? Qt::Checked : Qt::Unchecked);
        i->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable | Qt::ItemIsSelectable);
        items << i;
    }
    tree->expandAll();
    v->addWidget(tree, 1);
    auto *defaults2 = new QPushButton("Restore Defaults");
    v->addWidget(defaults2, 0, Qt::AlignRight);

    // Search
    auto *s = page("Search");
    auto what = two(box(s, "What to search"), "Search file names only", "Always search file names and contents (this might take several minutes)", c.readEntry("SearchContents", false));
    s->addStretch(1);

    auto *ok = d->addButton("OK", true);
    d->addButton("Cancel");
    auto *use = d->addButton("Apply");
    use->disconnect(); // does not close the window
    bool *resetViews = new bool(false), *applyView = new bool(false);
    QObject::connect(d, &QObject::destroyed, [resetViews, applyView] {
        delete resetViews;
        delete applyView;
    });
    const auto store = [=] {
        auto w = App::config();
        w.writeEntry("OwnWindow", browse.second->isChecked());
        w.writeEntry("ShowAllFolders", all->isChecked());
        w.writeEntry("ExpandToCurrent", follow->isChecked());
        w.writeEntry("SearchContents", what.second->isChecked());
        for (int n = 0; n < items.size(); ++n)
            w.writeEntry(checks[n].key, items[n]->checkState(0) == Qt::Checked);
        w.config()->syncNow();
        if (click.first->isChecked() != singleClick()) { // the whole desktop follows this
            auto k = KSharedConfig::openConfig("kdeglobals")->group("KDE");
            k.writeEntry("SingleClick", click.first->isChecked(), KConfig::Notify);
            k.config()->syncNow();
        }
        apply(*resetViews, *applyView);
        *resetViews = *applyView = false;
    };
    QObject::connect(ok, &QPushButton::clicked, d, store);
    QObject::connect(use, &QPushButton::clicked, d, store);
    QObject::connect(defaults, &QPushButton::clicked, d, [=] {
        browse.first->setChecked(true);
        click.second->setChecked(true);
        all->setChecked(false);
        follow->setChecked(false);
    });
    QObject::connect(defaults2, &QPushButton::clicked, d, [=] {
        for (int n = 0; n < items.size(); ++n)
            items[n]->setCheckState(0, checks[n].usual ? Qt::Checked : Qt::Unchecked);
    });
    QObject::connect(toAll, &QPushButton::clicked, d, [=] {
        if (ask(d, "Folder Views", "Do you want all folders to look like this one?", {}, {"Yes", "No"}) == 0)
            *applyView = true, *resetViews = true;
    });
    QObject::connect(reset, &QPushButton::clicked, d, [=] {
        if (ask(d, "Folder Views", "Do you want to reset all folders to their usual look?", {}, {"Yes", "No"}) == 0)
            *resetViews = true, *applyView = false;
    });
    d->show();
}
