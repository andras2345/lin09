// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "widgets.h"
#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QTreeWidget>

/// A list with a picture, a name and an explanation at the left and a choice at the right
class Choices : public QTreeWidget
{
public:
    struct Row {
        QString key, name, text, icon;
    };
    Choices(const QString &left, const QString &right)
    {
        setHeaderLabels({left, right});
        setRootIsDecorated(false);
        setSelectionMode(NoSelection);
        setFocusPolicy(Qt::NoFocus);
        setIndentation(0);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        header()->setStretchLastSection(false);
        header()->setSectionsClickable(false);
        header()->setSectionResizeMode(0, QHeaderView::Stretch);
        header()->setSectionResizeMode(1, QHeaderView::Fixed);
        header()->resizeSection(1, 250);
    }
    QComboBox *addRow(const Row &sign, const QStringList &all, int now)
    {
        auto *item = new QTreeWidgetItem(this);
        item->setSizeHint(0, {200, 46});
        auto *left = new QWidget;
        auto *h = new QHBoxLayout(left);
        h->setContentsMargins(10, 4, 8, 4);
        h->setSpacing(10);
        auto *picture = new QLabel;
        picture->setPixmap(Lin09::icon(sign.icon, "application-x-executable").pixmap(QSize(32, 32), devicePixelRatio()));
        picture->setFixedSize(32, 32);
        h->addWidget(picture);
        auto *v = new QVBoxLayout;
        v->setSpacing(0);
        v->addStretch(1);
        v->addWidget(Lin09::label(sign.name, 1, {}, false));
        if (!sign.text.isEmpty())
            v->addWidget(Lin09::label(sign.text, 1, "#6d6d6d", false));
        v->addStretch(1);
        h->addLayout(v, 1);
        setItemWidget(item, 0, left);
        auto *box = new QWidget;
        auto *r = new QHBoxLayout(box);
        r->setContentsMargins(6, 0, 10, 0);
        auto *choice = new QComboBox;
        choice->addItems(all);
        choice->setCurrentIndex(now);
        choice->setAccessibleName(sign.name);
        r->addWidget(choice, 1, Qt::AlignVCenter);
        setItemWidget(item, 1, box);
        m_rows.append({sign.key, choice});
        setFixedHeight(header()->sizeHint().height() + 46 * int(m_rows.size()) + 2 * frameWidth());
        return choice;
    }
    const QList<std::pair<QString, QComboBox *>> &rows() const { return m_rows; }

private:
    QList<std::pair<QString, QComboBox *>> m_rows;
};
