// SPDX-License-Identifier: GPL-2.0-or-later
// What other computers may reach. firewalld does the work. Each network belongs to one of its zones: "home" and "work" are
// the private networks, "public" is every other network. What a zone lets through is a service that firewalld knows by its
// name, or a port.
#pragma once
#include "system.h"

namespace Lin09::Firewall
{
inline const Bus fw{"org.fedoraproject.FirewallD1", "/org/fedoraproject/FirewallD1"};
inline const QString unit = "firewalld.service", face = "org.fedoraproject.FirewallD1", zoneFace = face + ".zone", zoneConfig = face + ".config.zone";

enum Place { Private, Public };
inline const QStringList zones[] = {{"home", "work"}, {"public"}};
inline const QStringList everywhere{"home", "work", "public"};

LIN09UI Bus kept(const QString &zone);                    ///< the settings of a zone that stay after a restart
LIN09UI QString problem(const QDBusMessage &r);           ///< an answer that says "it is so already" is fine
/// Adds something to a zone or takes it away, now and at every start. @p what is "Service", "Port" or "RichRule".
LIN09UI QString change(const QString &zone, const QString &what, const QVariantList &args, bool add);
/// @p key is the name of a service or something like "8080/tcp"
LIN09UI QString allow(const QString &zone, const QString &key, bool yes);
LIN09UI QStringList allowed(const QString &zone);
/// Whether other computers in the networks of this computer can use a service ("rdp")
LIN09UI bool passes(const QString &service);
/// Lets other computers use a service (or stops them), now and at every start
LIN09UI void letThrough(QObject *context, const QString &service, bool yes, std::function<void(const QString &error)> then);
}
