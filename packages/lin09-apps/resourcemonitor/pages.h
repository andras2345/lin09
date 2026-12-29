// SPDX-License-Identifier: GPL-2.0-or-later
// The five tabs
#pragma once
#include "parts.h"
#include "table.h"
#include "watch.h"

class QSplitter;

/// Lists in sections at the left, charts at the right
class Page : public QWidget
{
    Q_OBJECT
public:
    Page(Watch *watch, const QString &id);
    virtual void fill() = 0;   ///< the lists; only while the page can be seen
    virtual void sample() = 0; ///< the charts; every second
    void setChartSize(int size) { m_charts->setSize(size); }
    void save(KConfigGroup g) const;
    void load(const KConfigGroup &g);

Q_SIGNALS:
    void sizeWanted(int size);
    void goToService(const QString &unit);

protected:
    enum Marks { Plain, Boxes }; ///< whether the list has check boxes that filter the others
    Section *list(const QString &id, const QString &title, const QList<Table::Column> &columns, int sortBy, Qt::SortOrder order, int height, bool open = true, Marks marks = Plain, const QString &empty = {});
    static Table *table(const Section *s);
    void showFilters(); ///< the orange bars
    void processMenu(int pid, const QPoint &at);
    Watch *m_watch;
    Sections *m_sections;
    Charts *m_charts;

private:
    QString m_id;
    QSplitter *m_split;
    QWidget *m_side, *m_sideBody;
    Fold *m_fold;
    int m_sideWidth = 248;
    QList<Section *> m_filtered;
    QHash<QString, Table *> m_tables;
    QHash<QString, QByteArray> m_first; ///< the columns as they were at the beginning
    QByteArray m_firstSplit;
    void setSide(bool open);
};

Page *overviewPage(Watch *w);
Page *cpuPage(Watch *w);
Page *memoryPage(Watch *w);
Page *diskPage(Watch *w);
Page *networkPage(Watch *w);
