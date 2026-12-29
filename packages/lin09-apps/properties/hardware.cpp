// SPDX-License-Identifier: GPL-2.0-or-later
#include "../controlpanel/parts.h"
#include "sheets.h"
#include <QGroupBox>
#include <QHeaderView>
#include <QPushButton>
#include <QTreeWidget>

using namespace Lin09;

QWidget *hardwarePage(const QStringList &kinds)
{
    static const QHash<QString, QString> names{{"mouse", "Mice and other pointing devices"}, {"touchpad", ""}, {"keyboard", "Keyboards"}, {"sound", "Sound controllers"}};
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    v->setContentsMargins(12, 12, 12, 12);
    auto *list = new QTreeWidget;
    v->addWidget(PropertySheet::caption("&Devices:", list));
    list->setProperty("quiet", true);
    list->setHeaderLabels({"Name", "Type"});
    list->setRootIsDecorated(false);
    list->setMaximumHeight(120);
    list->header()->setStretchLastSection(true);
    list->header()->resizeSection(0, 230);
    v->addWidget(list);
    auto *b = PropertySheet::box(v, "Device Properties");
    auto *g = new QGridLayout;
    g->setHorizontalSpacing(14);
    g->setColumnStretch(1, 1);
    QList<QLabel *> values;
    for (const auto *t : {"Manufacturer:", "Location:", "Device status:"}) {
        g->addWidget(label(t, 1, {}, false), values.size(), 0, Qt::AlignTop);
        values << label({});
        g->addWidget(values.last(), values.size() - 1, 1);
    }
    b->addLayout(g);
    b->addStretch(1);
    PropertySheet::row(b, {nullptr, PropertySheet::button("P&roperties", [] { run("lin09-controlpanel", {"devicemanager"}); })});
    const auto all = parts();
    QList<Part> shown;
    for (const auto &p : all)
        for (const auto &k : kinds)
            if (p.group == names.value(k)) {
                shown << p;
                auto *i = new QTreeWidgetItem(list, {p.name, p.group});
                for (const auto &[name, picture] : groups())
                    if (name == p.group)
                        i->setIcon(0, icon(picture));
            }
    QObject::connect(list, &QTreeWidget::currentItemChanged, w, [=](QTreeWidgetItem *i) {
        const auto p = shown.value(i ? list->indexOfTopLevelItem(i) : -1);
        values[0]->setText(p.maker.isEmpty() ? QStringLiteral("(Standard)") : p.maker);
        values[1]->setText(p.place.section('/', -1).isEmpty() ? p.place : p.place.startsWith('/') ? "on " + p.place.section('/', -1) : p.place);
        values[2]->setText(p.noDriver ? "The drivers for this device are not installed." : "This device is working properly.");
    });
    list->setCurrentItem(list->topLevelItem(0));
    return w;
}
