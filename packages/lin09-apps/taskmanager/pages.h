// SPDX-License-Identifier: GPL-2.0-or-later
// The tabs of the Task Manager
#pragma once
#include "graphs.h"
#include "sampler.h"
#include "table.h"
#include <QCheckBox>
#include <QLabel>
#include <QPushButton>
#include <functional>

namespace TaskManager
{
class TasksModel;
}
class QActionGroup;
class QGridLayout;
class QHBoxLayout;
class QListView;
class QStackedLayout;
class QTimer;

/// The programs with windows
class ApplicationsPage : public QWidget
{
    Q_OBJECT
public:
    explicit ApplicationsPage(QWidget *parent = nullptr);
    void setView(int view); ///< 0 large icons, 1 small icons, 2 details
    int view() const { return m_view; }
    bool any() const;
    void switchTo(bool leave = true);
    void minimize();
    void maximize();
    void endTask();
    void keepOwnAbove(bool on); ///< only the window manager can do that, and it listens to this list
    static void arrange(const QString &how);

Q_SIGNALS:
    void goToProcess(int pid);
    void switched();     ///< another window is in front now
    void ownMinimized(); ///< this program's window was minimised

private:
    void refresh();
    QModelIndex source(const QString &key) const;
    QList<QModelIndex> chosen() const;
    TaskManager::TasksModel *m_tasks;
    Table *m_table;
    QListView *m_icons;
    QStackedLayout *m_stack;
    QPushButton *m_end, *m_switch;
    QTimer *m_later;
    int m_view = 2;
    bool m_ownMinimized = false;
};

class ProcessesPage : public QWidget
{
    Q_OBJECT
public:
    explicit ProcessesPage(QWidget *parent = nullptr);
    void refresh();
    void choose(int pid);
    void selectColumns();

Q_SIGNALS:
    void goToService(const QString &unit);

private:
    void menu(const QPoint &at);
    void end(int pid, bool tree);
    void setPriority(int pid, int nice);
    void setAffinity(int pid);
    void showColumns();
    Table *m_table;
    QCheckBox *m_all;
    QPushButton *m_end;
};

class PerformancePage : public QWidget
{
    Q_OBJECT
public:
    explicit PerformancePage(QWidget *parent = nullptr);
    void refresh();
    void setOneGraph(bool one);
    void setKernelTimes(bool on);

private:
    void makeGraphs();
    Meter *m_cpu, *m_memory;
    QGridLayout *m_graphs;
    QList<Graph *> m_cores;
    Graph *m_history;
    QMap<QString, QLabel *> m_numbers;
    bool m_one = false, m_kernel = false;
};

class NetworkPage : public QWidget
{
    Q_OBJECT
public:
    explicit NetworkPage(QWidget *parent = nullptr);
    void refresh();
    void show(int line, bool on); ///< 0 total, 1 sent, 2 received

private:
    struct Part {
        QWidget *box;
        Graph *graph;
        QLabel *title;
    };
    QMap<QString, Part> m_parts;
    QHBoxLayout *m_none;
    QWidget *m_area;
    Table *m_table;
    bool m_shown[3] = {true, true, true};
};

class UsersPage : public QWidget
{
    Q_OBJECT
public:
    explicit UsersPage(QWidget *parent = nullptr);
    void refresh();

private:
    void lock();
    void signOut();
    void act(const QString &method, const QString &action, const QString &failed);
    Table *m_table;
    QPushButton *m_lock, *m_out;
    struct Session {
        QString path, user, state;
        int uid;
        bool own;
    };
    QMap<QString, Session> m_all;
};
