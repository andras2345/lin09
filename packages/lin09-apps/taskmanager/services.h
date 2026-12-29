// SPDX-License-Identifier: GPL-2.0-or-later
// The services of systemd: the tab of the Task Manager and the window "Services"
#pragma once
#include "table.h"
#include "window.h"
#include <functional>

struct Service {
    QString id;      ///< "cups.service"
    QString text;    ///< "CUPS Scheduler"
    QString active;  ///< "active", "inactive", "failed", "activating"
    QString sub;     ///< "running", "exited", "dead"
    QString startup; ///< "enabled", "disabled", "static", "masked"
    QString group;   ///< the slice
    QString account; ///< who it runs as
    QString file;
    int pid = 0;
    bool own = false; ///< of the user, not of the system
    QString key() const { return (own ? "u/" : "s/") + id; }
    QString name() const { return id.section(".service", 0, 0).replace("\\x2d", "-"); }
    QString status() const { return active == "active" ? (sub == "exited" ? "Finished" : "Running") : active == "failed" ? "Failed" : active == "activating" ? "Starting" : active == "deactivating" ? "Stopping" : active == "reloading" ? "Running" : "Stopped"; }
    QString startupText() const;
};

/// All services that are installed; asked once, then called with the list.
void loadServices(QObject *context, std::function<void(const QList<Service> &)> then);

class ServicesPage : public QWidget
{
    Q_OBJECT
public:
    explicit ServicesPage(QWidget *parent = nullptr);
    void refresh();
    void choose(const QString &unit);

Q_SIGNALS:
    void goToProcess(int pid);
    void loaded(const QMap<QString, QString> &texts);

private:
    Table *m_table;
    QMap<QString, Service> m_all;
    QString m_wanted;
    bool m_busy = false;
};

class ServicesWindow : public Lin09::Window
{
    Q_OBJECT
public:
    ServicesWindow();

private:
    void refresh();
    void select();
    void act(const QString &verb);
    void properties();
    Table *m_table;
    QWidget *m_side;
    QMap<QString, Service> m_all;
    QString m_filter;
    bool m_busy = false;
    QAction *m_start, *m_stop, *m_restart, *m_properties;
};
