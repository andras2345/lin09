// SPDX-License-Identifier: GPL-2.0-or-later
// Questions to NetworkManager through its command line program
#pragma once
#include "system.h"
#include <QMap>
#include <QStringList>

namespace Lin09::Nmcli
{
/// A line of "nmcli --terse": a colon that belongs to a value has a backslash before it
inline QStringList fields(const QString &line)
{
    QStringList l{QString()};
    for (qsizetype i = 0; i < line.size(); ++i) {
        if (line[i] == '\\' && i + 1 < line.size())
            l.last() += line[++i];
        else if (line[i] == ':')
            l << QString();
        else
            l.last() += line[i];
    }
    return l;
}
/// Lists: one entry for each line, with the values of @p names
inline QList<QStringList> rows(const QString &names, const QStringList &command)
{
    QList<QStringList> all;
    for (const auto &l : output("nmcli", QStringList{"-t", "-f", names} + command).split('\n', Qt::SkipEmptyParts))
        all << fields(l);
    return all;
}
/// Lines with a name and a value, and an empty line between the things that they describe
inline QList<QMap<QString, QString>> blocks(const QStringList &command)
{
    QList<QMap<QString, QString>> all;
    bool fresh = true;
    for (const auto &l : output("nmcli", QStringList{"-t", "-e", "no"} + command).split('\n')) {
        if (l.isEmpty()) {
            fresh = true;
            continue;
        }
        if (fresh)
            all << QMap<QString, QString>(), fresh = false;
        const auto v = l.section(':', 1);
        all.last()[l.section(':', 0, 0)] = v == "--" ? QString() : v;
    }
    return all;
}
/// The settings of a connection
inline QMap<QString, QString> connection(const QString &uuid) { return blocks({"connection", "show", "uuid", uuid}).value(0); }
/// A password. NetworkManager asks who wants to know when the connection belongs to everybody.
inline QString secret(const QString &uuid, const QString &key) { return output("nmcli", {"-s", "-g", key, "-e", "no", "connection", "show", "uuid", uuid}).trimmed(); }
/// What went wrong, without the word "Error"
inline QString plain(const QString &out)
{
    auto t = out.trimmed().section('\n', -1);
    for (const auto *x : {"Error: ", "Connection activation failed: "})
        if (t.startsWith(x))
            t = t.mid(QString(x).size());
    if (!t.isEmpty())
        t[0] = t[0].toUpper();
    return t;
}
}
