// SPDX-License-Identifier: GPL-2.0-or-later
// A list with columns that is filled again and again without losing the place or the selection
#pragma once
#include <QIcon>
#include <QTreeView>

class QCheckBox;
class QSortFilterProxyModel;
class QStandardItemModel;

class Table : public QTreeView
{
    Q_OBJECT
public:
    struct Cell {
        QString text;
        QVariant sort = {}; ///< when the text itself does not give the order
    };
    struct Row {
        QString key;
        QList<Cell> cells;
        QIcon icon = {};
    };
    struct Column {
        QString title;
        int width;
        bool right = false;
    };
    Table(const QList<Column> &columns, int sortBy, Qt::SortOrder order, QWidget *parent = nullptr);
    void sync(const QList<Row> &rows);
    QString current() const; ///< the key of the selected line
    QStringList selected() const;
    void choose(const QString &key);
    /// Check boxes before the first column. What is checked stands above all others, whatever the order is.
    void setCheckable();
    void setChecked(const QStringList &keys); ///< without a signal
    QStringList checked() const { return m_checked; }
    void setColumnMenu();                     ///< a right click on the heads: sizes, and which columns there are

Q_SIGNALS:
    void checksChanged();
    void changed();                        ///< another line is selected
    void opened(const QString &key);       ///< double click or Enter
    void menuWanted(const QPoint &global); ///< a right click on a line

protected:
    void keyPressEvent(QKeyEvent *e) override;

private:
    void showChecks();
    QStandardItemModel *m_model;
    QSortFilterProxyModel *m_proxy;
    QList<Column> m_columns;
    QStringList m_checked;
    QCheckBox *m_every = nullptr; ///< in the head: takes all checks away
};
