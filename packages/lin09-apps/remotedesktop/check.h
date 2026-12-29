// SPDX-License-Identifier: GPL-2.0-or-later
// Looks at the certificate of a remote computer before a password goes there
#pragma once
#include <QByteArray>
#include <QObject>
#include <QSslCertificate>

class QSslSocket;

class Check : public QObject
{
    Q_OBJECT
public:
    Check(const QString &host, int port, QObject *parent);

Q_SIGNALS:
    /// @p trusted: a known authority has signed it for this name. Without a certificate the computer only knows the old, open way.
    void done(const QSslCertificate &certificate, bool trusted, const QStringList &faults);
    void failed(const QString &what);

private:
    void answer();
    QSslSocket *m_socket;
    QByteArray m_got;
    QString m_host;
    bool m_finished = false;
};
