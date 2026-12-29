// SPDX-License-Identifier: GPL-2.0-or-later
#include "table.h"
#include <QCheckBox>
#include <QHeaderView>
#include <QKeyEvent>
#include <QMenu>
#include <QSortFilterProxyModel>
#include <QStandardItemModel>

static constexpr int KeyRole = Qt::UserRole + 1, SortRole = Qt::UserRole + 2;

namespace
{
class Order : public QSortFilterProxyModel
{
public:
    using QSortFilterProxyModel::QSortFilterProxyModel;

protected:
    bool lessThan(const QModelIndex &a, const QModelIndex &b) const override
    {
        const bool on = a.siblingAtColumn(0).data(Qt::CheckStateRole).toInt(), other = b.siblingAtColumn(0).data(Qt::CheckStateRole).toInt();
        return on != other ? on == (sortOrder() == Qt::AscendingOrder) : QSortFilterProxyModel::lessThan(a, b);
    }
};
}

Table::Table(const QList<Column> &columns, int sortBy, Qt::SortOrder order, QWidget *parent) : QTreeView(parent), m_model(new QStandardItemModel(0, int(columns.size()), this)), m_proxy(new Order(this)), m_columns(columns)
{
    m_proxy->setSourceModel(m_model);
    m_proxy->setSortRole(SortRole);
    m_proxy->setSortCaseSensitivity(Qt::CaseInsensitive);
    m_proxy->setSortLocaleAware(true);
    setModel(m_proxy);
    setRootIsDecorated(false);
    setUniformRowHeights(true);
    setAllColumnsShowFocus(true);
    setEditTriggers(NoEditTriggers);
    setSelectionBehavior(SelectRows);
    setContextMenuPolicy(Qt::CustomContextMenu);
    setTextElideMode(Qt::ElideRight);
    setVerticalScrollMode(ScrollPerPixel);
    for (int i = 0; i < columns.size(); ++i) {
        m_model->setHeaderData(i, Qt::Horizontal, columns[i].title);
        m_model->setHeaderData(i, Qt::Horizontal, int(columns[i].right ? Qt::AlignRight | Qt::AlignVCenter : Qt::AlignLeft | Qt::AlignVCenter), Qt::TextAlignmentRole);
        setColumnWidth(i, columns[i].width);
    }
    header()->setStretchLastSection(true);
    header()->setSectionsMovable(true);
    setSortingEnabled(true);
    sortByColumn(sortBy, order);
    connect(selectionModel(), &QItemSelectionModel::selectionChanged, this, &Table::changed);
    connect(this, &QTreeView::doubleClicked, this, [this] { Q_EMIT opened(current()); });
    connect(this, &QWidget::customContextMenuRequested, this, [this](const QPoint &p) {
        if (indexAt(p).isValid())
            Q_EMIT menuWanted(viewport()->mapToGlobal(p));
    });
}

void Table::sync(const QList<Row> &rows)
{
    m_proxy->setDynamicSortFilter(false); // sorted once, at the end
    QHash<QString, int> at;
    for (int i = 0; i < rows.size(); ++i)
        at[rows[i].key] = i;
    // what is gone is no longer selected, and its neighbour must not take its place: "End Process" would hit that one
    for (const auto &k : selected())
        if (!at.contains(k)) {
            selectionModel()->clear();
            break;
        }
    for (int i = m_model->rowCount() - 1; i >= 0; --i)
        if (!at.contains(m_model->item(i)->data(KeyRole).toString()))
            m_model->removeRow(i);
    QHash<QString, int> have;
    for (int i = 0; i < m_model->rowCount(); ++i)
        have[m_model->item(i)->data(KeyRole).toString()] = i;
    for (const auto &r : rows) {
        const int k = have.value(r.key, -1);
        QList<QStandardItem *> line;
        for (int c = 0; c < m_columns.size(); ++c) {
            auto *item = k < 0 ? new QStandardItem : m_model->item(k, c);
            const auto cell = r.cells.value(c);
            if (item->text() != cell.text)
                item->setText(cell.text);
            const auto sort = cell.sort.isValid() ? cell.sort : QVariant(cell.text);
            if (item->data(SortRole) != sort)
                item->setData(sort, SortRole);
            if (k < 0 && m_columns[c].right)
                item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            line << item;
        }
        if (k < 0) {
            line[0]->setData(r.key, KeyRole);
            line[0]->setIcon(r.icon);
            if (m_every) {
                line[0]->setCheckable(true);
                line[0]->setCheckState(m_checked.contains(r.key) ? Qt::Checked : Qt::Unchecked);
            }
            m_model->appendRow(line);
        } else if (line[0]->icon().cacheKey() != r.icon.cacheKey())
            line[0]->setIcon(r.icon);
    }
    m_proxy->setDynamicSortFilter(true);
    m_proxy->sort(header()->sortIndicatorSection(), header()->sortIndicatorOrder());
}

QString Table::current() const { return selected().value(0); }
QStringList Table::selected() const
{
    QStringList l;
    for (const auto &i : selectionModel()->selectedRows(0))
        l << i.data(KeyRole).toString();
    return l;
}
void Table::choose(const QString &key)
{
    for (int i = 0; i < m_proxy->rowCount(); ++i)
        if (const auto x = m_proxy->index(i, 0); x.data(KeyRole).toString() == key) {
            setCurrentIndex(x);
            scrollTo(x, PositionAtCenter);
            return;
        }
}

void Table::setCheckable()
{
    m_every = new QCheckBox(header()->viewport());
    m_every->setToolTip("Clear all check boxes");
    m_every->setFocusPolicy(Qt::NoFocus);
    connect(header(), &QHeaderView::geometriesChanged, this, [this] { m_every->move(5, (header()->height() - m_every->sizeHint().height()) / 2); });
    m_model->setHeaderData(0, Qt::Horizontal, "      " + m_columns[0].title); // room for the box
    header()->setSectionsMovable(false); // it stays where the box is
    connect(m_every, &QCheckBox::clicked, this, [this] {
        m_checked.clear();
        showChecks();
        Q_EMIT checksChanged();
    });
    connect(m_model, &QStandardItemModel::itemChanged, this, [this](QStandardItem *i) {
        const auto key = i->data(KeyRole).toString();
        if (i->column() || key.isEmpty() || m_checked.contains(key) == (i->checkState() == Qt::Checked))
            return;
        i->checkState() == Qt::Checked ? m_checked.append(key) : void(m_checked.removeAll(key));
        m_every->setChecked(!m_checked.isEmpty());
        QMetaObject::invokeMethod(this, &Table::checksChanged, Qt::QueuedConnection); // the list must not change below the click
    });
}
void Table::setChecked(const QStringList &keys)
{
    if (keys != m_checked) {
        m_checked = keys;
        showChecks();
    }
}
void Table::showChecks()
{
    m_every->setChecked(!m_checked.isEmpty());
    for (int i = 0; i < m_model->rowCount(); ++i) {
        auto *item = m_model->item(i);
        const auto state = m_checked.contains(item->data(KeyRole).toString()) ? Qt::Checked : Qt::Unchecked;
        if (item->checkState() != state)
            item->setCheckState(state);
    }
}

void Table::setColumnMenu()
{
    header()->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(header(), &QWidget::customContextMenuRequested, this, [this](const QPoint &p) {
        const int c = header()->logicalIndexAt(p);
        QMenu m;
        m.addAction("Size Column to Fit", this, [this, c] { resizeColumnToContents(c); })->setEnabled(c >= 0);
        m.addAction("Size All Columns to Fit", this, [this] {
            for (int i = 0; i < m_columns.size(); ++i)
                resizeColumnToContents(i);
        });
        m.addSeparator();
        for (int i = 1; i < m_columns.size(); ++i) {
            auto *a = m.addAction(m_columns[i].title);
            a->setCheckable(true);
            a->setChecked(!isColumnHidden(i));
            connect(a, &QAction::toggled, this, [this, i](bool on) { setColumnHidden(i, !on); });
        }
        m.exec(header()->viewport()->mapToGlobal(p));
    });
}

void Table::keyPressEvent(QKeyEvent *e)
{
    if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) && !current().isEmpty())
        Q_EMIT opened(current());
    else
        QTreeView::keyPressEvent(e);
}
