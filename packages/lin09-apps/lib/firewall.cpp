// SPDX-License-Identifier: GPL-2.0-or-later
#include "firewall.h"
#include <QDBusArgument>

namespace Lin09::Firewall
{
Bus kept(const QString &zone)
{
    const Bus config{fw.service, fw.path + "/config"};
    return {fw.service, config.ask(face + ".config", "getZoneByName", {zone}).value<QDBusObjectPath>().path()};
}

QString problem(const QDBusMessage &r)
{
    if (r.type() != QDBusMessage::ErrorMessage)
        return {};
    for (const auto fine : {"ALREADY_ENABLED", "NOT_ENABLED", "NO_DEFAULTS"})
        if (r.errorMessage().contains(QLatin1String(fine)))
            return {};
    return r.errorMessage();
}

QString change(const QString &zone, const QString &what, const QVariantList &args, bool add)
{
    const QString method = (add ? "add" : "remove") + what;
    auto now = QVariantList{zone} + args;
    if (add)
        now << 0; // no end
    if (const auto e = problem(fw.call(zoneFace, method, now)); !e.isEmpty())
        return e;
    return problem(kept(zone).call(zoneConfig, method, args));
}

QString allow(const QString &zone, const QString &key, bool yes)
{
    return key.contains('/') ? change(zone, "Port", {key.section('/', 0, 0), key.section('/', 1)}, yes) : change(zone, "Service", {key}, yes);
}

QStringList allowed(const QString &zone)
{
    auto l = fw.ask(zoneFace, "getServices", {zone}).toStringList();
    const auto ports = fw.ask(zoneFace, "getPorts", {zone});
    if (ports.canConvert<QDBusArgument>())
        for (const auto &p : qdbus_cast<QList<QStringList>>(ports.value<QDBusArgument>()))
            l << p.join('/');
    return l;
}

/// The zones of the networks that this computer is connected to now. Without a network the next one counts, probably at home.
static QStringList current()
{
    const auto active = fw.ask(zoneFace, "getActiveZones");
    const bool isPublic = active.canConvert<QDBusArgument>() && qdbus_cast<QMap<QString, QMap<QString, QStringList>>>(active.value<QDBusArgument>()).contains("public");
    return zones[isPublic ? Public : Private];
}

bool passes(const QString &service)
{
    if (!fw.there())
        return true;
    const auto places = current();
    return std::all_of(places.begin(), places.end(), [&](const QString &zone) { return allowed(zone).contains(service); });
}

void letThrough(QObject *context, const QString &service, bool yes, std::function<void(const QString &)> then)
{
    if (!fw.there())
        return then({});
    authorize(context, changeServices, [=](bool may) {
        if (!may)
            return then(cancelled);
        // where the user is now, and in all private networks
        const auto places = yes && current() == zones[Private] ? zones[Private] : everywhere;
        for (const auto &zone : places)
            if (const auto e = allow(zone, service, yes); !e.isEmpty())
                return then(e);
        then({});
    });
}
}
