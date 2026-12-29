// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QObject>
#include <QStringList>
#include <QVariantList>

class QLocalSocket;

// Talks to the sign-in service, which checks the password and opens the desktop.
class Greeter : public QObject
{
    Q_OBJECT
    // {login, name, picture, needsPassword}
    Q_PROPERTY(QVariantList users READ users CONSTANT)
    Q_PROPERTY(bool offersOther READ offersOther CONSTANT)
    Q_PROPERTY(QStringList sessions READ sessions CONSTANT)
    Q_PROPERTY(int lastSession READ lastSession CONSTANT)
    Q_PROPERTY(bool test MEMBER m_test CONSTANT)

public:
    // In a test nothing is signed in: the password "lin09" is right, and every other one is wrong.
    explicit Greeter(bool test, QObject *parent = nullptr);
    QVariantList users() const { return m_users; }
    bool offersOther() const;
    QStringList sessions() const;
    int lastSession() const;
    Q_INVOKABLE void signIn(const QString &login, const QString &password, int session);
    // The account that the first start of Lin09 has just made, as {login, password}. The answer comes only once.
    Q_INVOKABLE QVariantMap first();

Q_SIGNALS:
    void succeeded();
    void failed();
    void message(const QString &text);

private:
    enum SessionType { X11, Wayland };
    struct Session {
        SessionType type;
        QString file;
        QString name;
    };

    void findUsers();
    void findSessions();
    void read();

    const bool m_test;
    QLocalSocket *const m_socket;
    QVariantList m_users;
    QList<Session> m_sessions;
    QString m_login;
    QString m_session;
};
