// SPDX-License-Identifier: GPL-2.0-or-later
// The settings of a connection, in the words of .rdp files, so that Windows can open them too
#pragma once
#include <QMap>
#include <QStringList>

class Rdp
{
public:
    Rdp();
    bool load(const QString &file);
    bool save(const QString &file) const;
    QString text(const QString &key) const { return m_values.value(key).second; }
    int number(const QString &key) const { return text(key).toInt(); }
    bool on(const QString &key) const { return number(key) != 0; }
    void set(const QString &key, const QString &value) { m_values[key] = {'s', value}; }
    void set(const QString &key, int value) { m_values[key] = {'i', QString::number(value)}; }

    QString host() const; ///< without the port
    int port() const;
    /// What FreeRDP wants to know, one argument on a line. @p print is the SHA-256 of the certificate that the user trusts, empty for any.
    QStringList arguments(const QString &user, const QString &password, const QString &print) const;

private:
    QMap<QString, std::pair<QChar, QString>> m_values;
};
