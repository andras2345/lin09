// SPDX-License-Identifier: GPL-2.0-or-later
#include "greeter.h"
#include <KConfigGroup>
#include <KDesktopFile>
#include <KSharedConfig>
#include <QDataStream>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <pwd.h>

// The messages of plasma-login-manager, see src/common/Messages.h there.
enum class ToService : quint32 { Connect, Login };
enum class FromService : quint32 { LoginSucceeded, LoginFailed, InformationMessage };

// Plasma's own sign-in screen keeps the last user and the last session in this file too.
static KConfigGroup state()
{
    return KSharedConfig::openConfig("plasma-login-greeterstaterc", KConfig::SimpleConfig, QStandardPaths::GenericStateLocation)->group("General");
}

static QStringList lines(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).split('\n', Qt::SkipEmptyParts) : QStringList();
}

Greeter::Greeter(bool test, QObject *parent)
    : QObject(parent)
    , m_test(test)
    , m_socket(new QLocalSocket(this))
{
    findUsers();
    findSessions();
    if (test)
        return;
    connect(m_socket, &QLocalSocket::readyRead, this, &Greeter::read);
    connect(m_socket, &QLocalSocket::connected, this, [this] {
        QByteArray data;
        QDataStream(&data, QIODevice::WriteOnly) << quint32(ToService::Connect);
        m_socket->write(data);
    });
    connect(m_socket, &QLocalSocket::errorOccurred, this, [this] {
        qWarning() << "The sign-in service doesn't answer:" << m_socket->errorString();
    });
    m_socket->connectToServer(qEnvironmentVariable("SDDM_SOCKET"));
}

void Greeter::findUsers()
{
    // written by lin09-signin-accounts
    const QStringList open = lines("/run/lin09/no-password");
    // the numbers that people's accounts have
    int lowest = 1000, highest = 60000;
    if (QFile f("/etc/login.defs"); f.open(QIODevice::ReadOnly)) {
        const QString text = QString::fromUtf8(f.readAll());
        const auto number = [&](const QString &key, int fallback) {
            const auto m = QRegularExpression("^" + key + "\\s+(\\d+)", QRegularExpression::MultilineOption).match(text);
            return m.hasMatch() ? m.captured(1).toInt() : fallback;
        };
        lowest = number("UID_MIN", lowest);
        highest = number("UID_MAX", highest);
    }
    setpwent();
    while (const passwd *p = getpwent()) {
        const QString shell = QString::fromLocal8Bit(p->pw_shell);
        const bool person = (int(p->pw_uid) >= lowest && int(p->pw_uid) <= highest) || (p->pw_uid >= 60001 && p->pw_uid <= 60513);
        if (!person || shell.endsWith("/nologin") || shell.endsWith("/false"))
            continue;
        const QString login = QString::fromLocal8Bit(p->pw_name), name = QString::fromLocal8Bit(p->pw_gecos).section(',', 0, 0), home = QString::fromLocal8Bit(p->pw_dir);
        QString picture;
        for (const QString &path : QStringList{home + "/.face.icon", home + "/.face", "/var/lib/AccountsService/icons/" + login}) {
            if (QFileInfo(path).isReadable()) {
                picture = QUrl::fromLocalFile(path).toString();
                break;
            }
        }
        m_users << QVariantMap{{"login", login}, {"name", name.isEmpty() ? login : name}, {"picture", picture}, {"needsPassword", !open.contains(login)}};
    }
    endpwent();
    std::sort(m_users.begin(), m_users.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap()["name"].toString().localeAwareCompare(b.toMap()["name"].toString()) < 0;
    });
}

void Greeter::findSessions()
{
    const std::pair<const char *, SessionType> kinds[] = {{"wayland-sessions", Wayland}, {"xsessions", X11}};
    for (const auto &[folder, type] : kinds) {
        for (const QString &path : QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, folder, QStandardPaths::LocateDirectory)) {
            for (const QFileInfo &file : QDir(path).entryInfoList({"*.desktop"}, QDir::Files)) {
                if (std::ranges::any_of(m_sessions, [&](const Session &s) { return s.type == type && s.file == file.fileName(); }))
                    continue;
                const KDesktopFile desktop(file.filePath());
                if (!desktop.noDisplay())
                    m_sessions << Session{type, file.fileName(), desktop.readName()};
            }
        }
    }
    // Lin09's own desktop first
    std::ranges::stable_sort(m_sessions, [](const Session &a, const Session &b) { return a.file.startsWith("plasma") > b.file.startsWith("plasma"); });
}

QStringList Greeter::sessions() const
{
    QStringList names;
    for (const Session &s : m_sessions)
        names << s.name;
    return names;
}

int Greeter::lastSession() const
{
    const QString last = state().readEntry("LastLoggedInSession");
    for (int i = 0; i < m_sessions.size(); i++) {
        if (m_sessions[i].file == last)
            return i;
    }
    return 0;
}

bool Greeter::offersOther() const
{
    // The accounts of a company network are not in the list.
    QFile f("/etc/nsswitch.conf");
    static const QRegularExpression network("^passwd:.*\\b(sss|winbind|ldap)\\b", QRegularExpression::MultilineOption);
    return f.open(QIODevice::ReadOnly) && network.match(QString::fromUtf8(f.readAll())).hasMatch();
}

QVariantMap Greeter::first()
{
    QFile f("/run/lin09-signin/first");
    if (!f.open(QIODevice::ReadOnly))
        return {};
    const QVariantMap account = QJsonDocument::fromJson(f.readAll()).toVariant().toMap();
    f.remove();
    return account;
}

void Greeter::signIn(const QString &login, const QString &password, int session)
{
    if (m_test) {
        QTimer::singleShot(1500, this, password == "lin09" ? &Greeter::succeeded : &Greeter::failed);
        return;
    }
    const Session s = m_sessions.value(session, {Wayland, "plasma.desktop", {}});
    m_login = login;
    m_session = s.file;
    QByteArray data;
    QDataStream(&data, QIODevice::WriteOnly) << quint32(ToService::Login) << login << password << quint32(s.type) << s.file;
    m_socket->write(data);
    m_socket->flush();
}

void Greeter::read()
{
    QDataStream in(m_socket);
    while (m_socket->bytesAvailable()) {
        in.startTransaction();
        quint32 kind;
        QString text;
        in >> kind;
        if (FromService(kind) == FromService::InformationMessage)
            in >> text;
        if (!in.commitTransaction())
            return;                     // the rest is still on its way
        switch (FromService(kind)) {
        case FromService::LoginSucceeded: {
            KConfigGroup g = state();
            g.writeEntry("LastLoggedInUser", m_login);
            g.writeEntry("LastLoggedInSession", m_session);
            g.syncNow();
            Q_EMIT succeeded();
            break;
        }
        case FromService::LoginFailed:
            Q_EMIT failed();
            break;
        case FromService::InformationMessage:
            Q_EMIT message(text);
            break;
        }
    }
}
