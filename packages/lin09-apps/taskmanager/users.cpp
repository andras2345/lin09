// SPDX-License-Identifier: GPL-2.0-or-later
#include "dialogs.h"
#include "pages.h"
#include "system.h"
#include <QDBusArgument>
#include <QMenu>
#include <QTimer>
#include <QVBoxLayout>
#include <unistd.h>

using namespace Lin09;

static const Bus login{"org.freedesktop.login1", "/org/freedesktop/login1"};

UsersPage::UsersPage(QWidget *parent) : QWidget(parent)
{
    auto *v = new QVBoxLayout(this);
    m_table = new Table({{"User", 110}, {"ID", 40, true}, {"Status", 90}, {"Client Name", 90}, {"Session", 80}}, 0, Qt::AscendingOrder);
    v->addWidget(m_table, 1);
    auto *h = new QHBoxLayout;
    h->addStretch(1);
    m_lock = new QPushButton("&Lock"), m_out = new QPushButton("Lo&g off");
    for (auto *b : {m_lock, m_out})
        b->setMinimumWidth(88), h->addWidget(b);
    v->addLayout(h);
    connect(m_lock, &QPushButton::clicked, this, &UsersPage::lock);
    connect(m_out, &QPushButton::clicked, this, &UsersPage::signOut);
    const auto check = [this] { m_lock->setEnabled(!m_table->current().isEmpty()), m_out->setEnabled(!m_table->current().isEmpty()); };
    connect(m_table, &Table::changed, this, check);
    connect(m_table, &Table::menuWanted, this, [this](const QPoint &at) {
        QMenu m;
        m.addAction("Lock", this, [this] { lock(); });
        m.addAction("Log off", this, [this] { signOut(); });
        m.exec(at);
    });
    check();
}

void UsersPage::refresh()
{
    login.later(this, "org.freedesktop.login1.Manager", "ListSessions", {}, [this](const QDBusMessage &r) {
        if (r.type() != QDBusMessage::ReplyMessage || r.arguments().isEmpty())
            return;
        const auto a = r.arguments()[0].value<QDBusArgument>();
        QList<Table::Row> rows;
        m_all.clear();
        a.beginArray();
        while (!a.atEnd()) {
            QString id, user, seat;
            uint uid;
            QDBusObjectPath path;
            a.beginStructure();
            a >> id >> uid >> user >> seat >> path;
            a.endStructure();
            const auto s = Bus{login.service, path.path()}.all("org.freedesktop.login1.Session");
            if (s.value("Class").toString() != "user")
                continue;
            const auto state = s.value("State").toString();
            const bool locked = s.value("LockedHint").toBool(), remote = s.value("Remote").toBool();
            m_all[id] = {path.path(), user, state, int(uid), uid == getuid()};
            rows << Table::Row{id, {{user}, {id, id.toInt()}, {locked ? "Locked" : state == "active" ? "Active" : state == "closing" ? "Closing" : "Disconnected"}, {remote ? s.value("RemoteHost").toString() : QString()}, {remote ? "Remote" : seat.isEmpty() ? "Services" : s.value("TTY").toString().isEmpty() ? "Console" : s.value("TTY").toString()}}, icon("user-identity", "system-users")};
        }
        a.endArray();
        m_table->sync(rows);
    });
}
void UsersPage::lock()
{
    act("LockSession", "org.freedesktop.login1.lock-sessions", "The session could not be locked");
}
/// Sessions of other users need the password
void UsersPage::act(const QString &method, const QString &action, const QString &failed)
{
    const auto id = m_table->current();
    const auto go = [=, this](bool yes) {
        if (!yes)
            return;
        login.later(this, "org.freedesktop.login1.Manager", method, {id}, [this, failed](const QDBusMessage &r) {
            if (r.type() == QDBusMessage::ErrorMessage)
                QTimer::singleShot(0, this, [=, this, why = r.errorMessage()] { error(window(), "Task Manager", failed, why.toHtmlEscaped()); });
            refresh();
        });
    };
    if (m_all.value(id).own)
        go(true);
    else
        authorize(this, action, go);
}
void UsersPage::signOut()
{
    const auto id = m_table->current();
    const auto s = m_all.value(id);
    if (ask(window(), "Task Manager", "Do you want to log off " + s.user.toHtmlEscaped() + "?", s.own ? "Your programs will be closed. Programs with unsaved work ask first." : "Unsaved work of this user will be lost.", {"Log off", "Cancel"}, 1, icon("dialog-warning")) != 0)
        return;
    if (s.own && id == qEnvironmentVariable("XDG_SESSION_ID", id)) {
        Bus{"org.kde.Shutdown", "/Shutdown", true}.later(this, "org.kde.Shutdown", "logout", {}, [](const QDBusMessage &) {});
        return;
    }
    act("TerminateSession", "org.freedesktop.login1.manage", "The user could not be logged off");
}
