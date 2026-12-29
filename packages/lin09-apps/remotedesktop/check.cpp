// SPDX-License-Identifier: GPL-2.0-or-later
#include "check.h"
#include <QSslConfiguration>
#include <QSslSocket>
#include <QTimer>

Check::Check(const QString &host, int port, QObject *parent) : QObject(parent), m_socket(new QSslSocket(this)), m_host(host)
{
    const auto fail = [this](const QString &what) {
        if (!m_finished)
            m_finished = true, Q_EMIT failed(what);
    };
    connect(m_socket, &QSslSocket::connected, this, [this] {
        // [MS-RDPBCGR] 2.2.1.1: "I can do TLS (1) and CredSSP (2)"
        static const char request[] = "\x03\x00\x00\x13\x0e\xe0\x00\x00\x00\x00\x00\x01\x00\x08\x00\x03\x00\x00\x00";
        m_socket->write(request, 19);
    });
    connect(m_socket, &QSslSocket::readyRead, this, &Check::answer);
    connect(m_socket, &QSslSocket::errorOccurred, this, [this, fail](QAbstractSocket::SocketError e) {
        switch (e) {
        case QAbstractSocket::HostNotFoundError: return fail(QString("Lin09 can't find the computer \"%1\". Check the name and whether both computers are connected to the network.").arg(m_host));
        case QAbstractSocket::ConnectionRefusedError: return fail("The remote computer is there, but it does not accept remote connections. Remote access must be allowed on it.");
        case QAbstractSocket::SocketTimeoutError:
        case QAbstractSocket::NetworkError: return fail("The remote computer does not answer. It may be off, asleep or not on this network, or a firewall may block the connection.");
        default: return fail(m_socket->errorString() + '.');
        }
    });
    connect(m_socket, &QSslSocket::sslErrors, this, [this](const QList<QSslError> &errors) {
        // Only the certificate is wanted, nothing is sent over this connection
        const auto c = m_socket->peerCertificate();
        if (m_finished || c.isNull())
            return;
        m_finished = true;
        QStringList faults;
        for (const auto &e : errors)
            faults << e.errorString();
        faults.removeDuplicates();
        Q_EMIT done(c, false, faults);
        m_socket->abort();
    });
    connect(m_socket, &QSslSocket::encrypted, this, [this] {
        if (m_finished)
            return;
        m_finished = true;
        Q_EMIT done(m_socket->peerCertificate(), true, {});
        m_socket->abort();
    });
    QTimer::singleShot(15000, this, [fail] { fail("The remote computer does not answer. It may be off, asleep or not on this network, or a firewall may block the connection."); });
    m_socket->connectToHost(host, port);
}

void Check::answer()
{
    m_got += m_socket->readAll();
    if (m_got.size() < 4 || m_got.size() < (uchar(m_got[2]) << 8 | uchar(m_got[3])) || m_finished)
        return;
    disconnect(m_socket, &QSslSocket::readyRead, this, nullptr);
    if (m_got[0] != 3) {
        m_finished = true;
        Q_EMIT failed("Something answers at this address, but it is not a remote desktop.");
    } else if (m_got.size() >= 19 && m_got[11] == 2 && m_got[15])
        m_socket->startClientEncryption(); // it has chosen TLS or CredSSP
    else {
        m_finished = true;
        Q_EMIT done({}, false, {"The remote computer does not support encryption with certificates."});
    }
}
