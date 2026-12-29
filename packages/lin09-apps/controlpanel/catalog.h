// SPDX-License-Identifier: GPL-2.0-or-later
// What there is in the Control Panel and where it belongs
#pragma once
#include <KPluginMetaData>
#include <QList>
#include <QString>

/// Where a link leads: "home", "all", "cat:security", "display", "display/2", "run:program arguments"
struct Task {
    QString text, target;
};
/// A settings module of KDE, or a page of our own when the name begins with "own:"
struct Tab {
    QString text, module;
};
struct Item {
    QString id, name, icon, about;
    QStringList categories;
    QList<Task> tasks;
    QList<Tab> tabs;
    QString run;      ///< a program instead of pages
    QString keywords;
    QList<Task> also = {}; ///< links at the lower left
};
struct Category {
    QString id, name, icon;
    QList<Task> tasks;
};

namespace Catalog
{
const QList<Category> &categories();
const QList<Item> &items();
const Item *item(const QString &id);
const Category *category(const QString &id);
QString replacement(const QString &module); ///< the page of our own that has its settings
const Item *itemOf(const QString &module, int *tab = nullptr);
KPluginMetaData module(const QString &id);
QStringList allModules(); ///< everything that is installed
bool available(const Item &i); ///< has at least one page or program that exists here
/// Items and tasks that fit the words, best first
struct Hit {
    const Item *item;
    QList<Task> tasks;
    int score;
};
QList<Hit> search(const QString &words);
}
