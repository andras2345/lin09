// SPDX-License-Identifier: GPL-2.0-or-later
// The Internet, shared folders, and updates
#include "checks.h"
#include "firewall.h"
#include "system.h"
#include <KConfigGroup>
#include <KSharedConfig>
#include <QDBusArgument>

#include <QProcess>
#include <QRegularExpression>
#include <QStorageInfo>
#include <QTcpSocket>
#include <QTimer>
#include <QUrl>

using namespace Lin09;

// ---------------------------------------------------------------- the network

static const Bus nm{"org.freedesktop.NetworkManager", "/org/freedesktop/NetworkManager"};

namespace
{
/// A network adapter that NetworkManager looks after
struct Adapter {
    enum { Cable = 1, Wireless = 2, Mobile = 8 };
    QString path, name;
    uint type = 0, state = 0;
    bool plugged = true;
    bool connected() const { return state == 100; }
};
}

static QList<Adapter> adapters()
{
    QList<Adapter> l;
    const auto paths = qdbus_cast<QList<QDBusObjectPath>>(nm.get(nm.service, "Devices"));
    for (const auto &path : paths) {
        const Bus device{nm.service, path.path()};
        const auto d = device.all(nm.service + ".Device");
        Adapter a{path.path(), d["Interface"].toString(), d["DeviceType"].toUInt(), d["State"].toUInt()};
        if ((a.type != Adapter::Cable && a.type != Adapter::Wireless && a.type != Adapter::Mobile) || !d["Managed"].toBool() || !d["Real"].toBool())
            continue;
        if (a.type == Adapter::Cable)
            a.plugged = device.get(nm.service + ".Device.Wired", "Carrier").toBool();
        l << a;
    }
    std::stable_sort(l.begin(), l.end(), [](const Adapter &a, const Adapter &b) { return a.connected() > b.connected(); });
    return l;
}

/// Addresses, router and so on of the adapter that is connected
static QVariantMap address(int version)
{
    for (const auto &a : adapters())
        if (a.connected()) {
            const QString what = version == 4 ? "Ip4Config" : "Ip6Config";
            const auto path = Bus{nm.service, a.path}.get(nm.service + ".Device", what).value<QDBusObjectPath>().path();
            return Bus{nm.service, path}.all(nm.service + (version == 4 ? ".IP4Config" : ".IP6Config"));
        }
    return {};
}

/// Connects again, with a cable or the wireless network that is known
static void connectAgain(QObject *o, Answer answer, Progress)
{
    QStringList names;
    for (const auto &a : adapters())
        if (a.plugged)
            names << a.name;
    if (names.isEmpty())
        return answer("There is nothing to connect with.");
    ask(o, "nmcli", {"--wait", "25", "device", "connect", names[0]}, [=](int code, const QString &out) {
        QTimer::singleShot(1500, o, [=] { answer(code ? out.section('\n', -1) : QString()); });
    });
}

/// The first checks of the Internet and of shared folders
static QList<Check> connectionChecks()
{
    QList<Check> l;
    l << Check{
        .doing = "Checking the network service",
        .problem = "The network service does not run",
        .look = now([] { return nm.there() ? QString() : QStringLiteral("It does not answer."); }),
        .fixing = "Starting the network service",
        .fix = [](QObject *o, Answer answer, Progress) { Units::restart(o, "NetworkManager.service", [=](const QString &e) { QTimer::singleShot(4000, o, [=] { answer(e); }); }); },
        .admin = true,
        .advice = "Restart the computer.",
        .essential = true,
    };
    l << Check{
        .doing = "Checking whether networks are turned on",
        .problem = "All networks are turned off",
        .look = now([] { return nm.get(nm.service, "NetworkingEnabled").toBool() ? QString() : QStringLiteral("The computer uses neither cable nor wireless."); }),
        .fixing = "Turning networks on",
        .fix = [](QObject *o, Answer answer, Progress) {
            nm.later(o, nm.service, "Enable", {true}, [=](const QDBusMessage &r) { QTimer::singleShot(4000, o, [=] { answer(r.type() == QDBusMessage::ErrorMessage ? r.errorMessage() : QString()); }); });
        },
        .advice = "Click the network sign near the clock.",
        .essential = true,
    };
    l << Check{
        .doing = "Looking for network adapters",
        .problem = "No network adapter was found",
        .look = now([] { return adapters().isEmpty() ? QStringLiteral("The computer has none, or its software is missing.") : QString(); }),
        .advice = "Connect a cable or a small USB adapter for wireless networks. The Hardware and Devices troubleshooter finds adapters whose software is missing.",
        .link = "run:lin09-troubleshoot devices",
        .linkText = "Troubleshoot hardware and devices",
        .essential = true,
    };
    l << Check{
        .doing = "Checking airplane mode",
        .problem = "Wireless networks are turned off",
        .look = now([] {
            bool wireless = false;
            for (const auto &a : adapters()) {
                if (a.connected())
                    return QString();
                wireless |= a.type == Adapter::Wireless;
            }
            return !wireless || nm.get(nm.service, "WirelessEnabled").toBool() ? QString() : nm.get(nm.service, "WirelessHardwareEnabled").toBool() ? QStringLiteral("Airplane mode is on.") : QStringLiteral("A switch or a key of the computer turned them off.");
        }),
        .fixing = "Turning wireless networks on",
        .fix = [](QObject *o, Answer answer, Progress) {
            const auto e = nm.set(nm.service, "WirelessEnabled", true);
            QTimer::singleShot(6000, o, [=] { answer(e); }); // it looks for networks, and connects to one that it knows
        },
        .advice = "Look for a small switch at the edge of the computer, or for a key with an airplane or an antenna on it.",
        .essential = true,
    };
    l << Check{
        .doing = "Checking the connection to a network",
        .problem = "This computer is not connected to a network",
        .look = now([] {
            const auto all = adapters();
            if (all.isEmpty() || all[0].connected())
                return QString();
            const bool wireless = std::any_of(all.begin(), all.end(), [](const Adapter &a) { return a.type == Adapter::Wireless; });
            return wireless ? QStringLiteral("No wireless network is chosen, and no cable is plugged in.") : all[0].plugged ? QStringLiteral("The network at the other end of the cable does not answer.") : QStringLiteral("The network cable is not plugged in.");
        }),
        .fixing = "Connecting",
        .fix = connectAgain,
        .advice = "Click the network sign near the clock, and choose your network. With a cable, check that it is plugged in at both ends and that the router is on.",
        .link = "network",
        .linkText = "Open the Network and Sharing Center",
        .essential = true,
    };
    return l;
}

QList<Check> internetChecks()
{
    auto l = connectionChecks();
    l << Check{
        .doing = "Checking the address of this computer",
        .problem = "This computer has no valid address in the network",
        .look = now([] {
            const auto first = [](int version) {
                const auto all = qdbus_cast<QList<QVariantMap>>(address(version)["AddressData"]);
                for (const auto &a : all)
                    if (const auto text = a["address"].toString(); !text.startsWith("169.254.") && !text.startsWith("fe80"))
                        return text;
                return QString();
            };
            return first(4).isEmpty() && first(6).isEmpty() ? QStringLiteral("The router did not give it one.") : QString();
        }),
        .fixing = "Asking the router for a new address",
        .fix = connectAgain,
        .advice = "Turn the router off, wait half a minute, and turn it on again.",
        .link = "network",
        .linkText = "Open the Network and Sharing Center",
        .essential = true,
    };
    l << Check{
        .doing = "Calling the router",
        .problem = "The router does not answer",
        .look = [](QObject *o, Answer answer, Progress) {
            const auto router = address(4)["Gateway"].toString();
            if (router.isEmpty())
                return answer({});
            ask(o, "ping", {"-n", "-c", "3", "-i", "0.3", "-W", "2", router}, [=](int code, const QString &) {
                if (!code)
                    return answer({});
                // many routers keep silent, but the computer has their address when they are there
                ask(o, "ip", {"neigh", "show", router}, [=](int, const QString &out) { answer(out.contains("lladdr") && !out.contains("FAILED") ? QString() : router); });
            });
        },
        .fixing = "Connecting again",
        .fix = connectAgain,
        .advice = "Turn the router off, wait half a minute, and turn it on again. With a wireless network, go nearer to the router.",
        .essential = true,
    };
    l << Check{
        .doing = "Checking the way to the Internet",
        .problem = "The network has no connection to the Internet",
        .look = [](QObject *o, Answer answer, Progress) {
            nm.later(o, nm.service, "CheckConnectivity", {}, [=](const QDBusMessage &r) {
                switch (r.arguments().value(0).toUInt()) {
                case 1:
                case 3: return answer("Neither this computer nor the router reaches it.");
                case 2: return answer("The network wants you to sign in with your browser first, as in hotels and trains.");
                default: return answer({});
                }
            });
        },
        .advice = "If this is the network of a hotel or a train, open any web site and sign in there. Otherwise turn the router off and on again. If that does not help, ask your Internet provider whether there is a problem.",
        .link = "http://fedoraproject.org/static/hotspot.txt",
        .linkText = "Open a web site",
    };
    l << Check{
        .doing = "Looking up the name of a web site",
        .problem = "Web sites are not found by their name",
        .look = [](QObject *o, Answer answer, Progress) {
            ask(o, "resolvectl", {"query", "--legend=no", "--cache=no", "fedoraproject.org"}, [=](int code, const QString &) {
                if (!code)
                    return answer({});
                ask(o, "resolvectl", {"query", "--legend=no", "--cache=no", "kernel.org"}, [=](int code, const QString &out) { answer(code ? out.section('\n', -1).section(": ", -1) : QString()); });
            });
        },
        .fixing = "Starting the search for names again",
        .fix = [](QObject *o, Answer answer, Progress) { Units::restart(o, "systemd-resolved.service", [=](const QString &e) { QTimer::singleShot(2500, o, [=] { answer(e); }); }); },
        .admin = true,
        .advice = "Turn the router off and on again: it usually looks up the names.",
        .link = "network",
        .linkText = "Open the Network and Sharing Center",
        .seconds = 60,
    };
    l << Check{
        .doing = "Checking the proxy server",
        .problem = "The proxy server does not answer",
        .look = [](QObject *o, Answer answer, Progress) {
            const auto g = KSharedConfig::openConfig("kioslaverc", KConfig::SimpleConfig)->group("Proxy Settings");
            const auto text = g.readEntry("httpsProxy", g.readEntry("httpProxy")).trimmed();
            const QUrl url(QString(text).replace(' ', ':'));
            if (g.readEntry("ProxyType", 0) != 1 || url.host().isEmpty())
                return answer({});
            auto *s = new QTcpSocket(o);
            const auto done = [=](const QString &found) { s->disconnect(), s->deleteLater(), answer(found); };
            QObject::connect(s, &QTcpSocket::connected, o, [=] { done({}); });
            QObject::connect(s, &QTcpSocket::errorOccurred, o, [=] { done(url.host()); });
            QTimer::singleShot(6000, s, [=] { done(url.host()); });
            s->connectToHost(url.host(), url.port(8080));
        },
        .advice = "A proxy server stands between the computer and the Internet, usually in a company. At home you need none: choose \"No Proxy\".",
        .link = "internet",
        .linkText = "Open Internet Options",
    };
    return l;
}

// ---------------------------------------------------------------- shared folders

QList<Check> sharingChecks()
{
    auto l = connectionChecks();
    l << Check{
        .doing = "Checking network discovery",
        .problem = "Network discovery is turned off",
        .look = now([] { return Units::state("avahi-daemon.service") == "active" ? QString() : QStringLiteral("The Explorer can't find other computers."); }),
        .fixing = "Turning network discovery on",
        .fix = [](QObject *o, Answer answer, Progress) { Units::restart(o, "avahi-daemon.service", [=](const QString &e) { QTimer::singleShot(1500, o, [=] { answer(e); }); }); },
        .admin = true,
        .advice = "Turn \"Network discovery\" on in Lin09 Features.",
        .link = "features",
        .linkText = "Turn Lin09 features on or off",
    };
    for (const auto &[service, name] : {std::pair{"mdns", "network discovery"}, {"samba-client", "shared folders of other computers"}})
        l << Check{
            .doing = QString("Checking the firewall for ") + name,
            .problem = QString("The firewall blocks ") + name,
            .look = now([=] { return Firewall::passes(service) ? QString() : QStringLiteral("Answers of other computers do not arrive."); }),
            .fixing = "Changing the firewall",
            .fix = [=](QObject *o, Answer answer, Progress) { Firewall::letThrough(o, service, true, answer); },
            .admin = true,
            .advice = "Allow it in the firewall.",
            .link = "firewall/1",
            .linkText = "Allow a program through the firewall",
        };
    l << Check{
        .doing = "Looking for other computers",
        .problem = "No other computer in this network shares folders",
        .look = [](QObject *o, Answer answer, Progress) {
            ask(o, "avahi-browse", {"--terminate", "--parsable", "_smb._tcp"}, [=](int code, const QString &out) { answer(code || !out.isEmpty() ? QString() : QStringLiteral("Windows computers don't always say that they are there.")); });
        },
        .advice = "Check that the other computer is on and shares a folder. Then type its name in the address bar of the Explorer, for example \\\\OFFICE-PC, or its address, for example \\\\192.168.1.20.",
        .link = "run:lin09-explorer remote:/",
        .linkText = "Open Network in the Explorer",
    };
    return l;
}

// ---------------------------------------------------------------- updates

QList<Check> updateChecks()
{
    auto l = connectionChecks();
    l << Check{
        .doing = "Checking the way to the Internet",
        .problem = "The network has no connection to the Internet",
        .look = [](QObject *o, Answer answer, Progress) {
            nm.later(o, nm.service, "CheckConnectivity", {}, [=](const QDBusMessage &r) {
                const auto state = r.arguments().value(0).toUInt();
                answer(state == 0 || state == 4 ? QString() : QStringLiteral("Updates can't be downloaded."));
            });
        },
        .advice = "Let the Internet Connections troubleshooter look for the problem.",
        .link = "run:lin09-troubleshoot internet",
        .linkText = "Troubleshoot the connection to the Internet",
        .essential = true,
    };
    l << Check{
        .doing = "Checking the clock",
        .problem = "The clock is not set by the Internet",
        .look = now([] {
            const Bus clock{"org.freedesktop.timedate1", "/org/freedesktop/timedate1"};
            return clock.get(clock.service, "NTP").toBool() ? QString() : QStringLiteral("With a wrong date no secure connection works.");
        }),
        .fixing = "Setting the clock",
        .fix = [](QObject *o, Answer answer, Progress) {
            const Bus clock{"org.freedesktop.timedate1", "/org/freedesktop/timedate1"};
            clock.later(o, clock.service, "SetNTP", {true, true}, [=](const QDBusMessage &r) { QTimer::singleShot(3000, o, [=] { answer(r.type() == QDBusMessage::ErrorMessage ? r.errorMessage() : QString()); }); });
        },
        .admin = true,
        .advice = "Set date and time.",
        .link = "datetime",
        .linkText = "Open Date and Time",
    };
    l << Check{
        .doing = "Checking the space on the drive",
        .problem = "There is not enough space for updates",
        .look = now([] {
            QStringList full;
            for (const auto &[path, name, needed] : {std::tuple{"/", "The system drive", 3000}, {"/boot", "The partition for starting the computer", 120}})
                if (const QStorageInfo drive(path); drive.isValid() && drive.bytesAvailable() / 1'000'000 < needed)
                    full << QString("%1 has only %2 left.").arg(QLatin1String(name), sizeText(drive.bytesAvailable()));
            return full.join(' ');
        }),
        .advice = "Delete what you don't need any more, and empty the Recycle Bin.",
        .link = "run:lin09-cleanup",
        .linkText = "Open Disk Cleanup",
    };
    l << Check{
        .doing = "Checking the service for updates",
        .problem = "The service for updates does not start",
        .look = [](QObject *o, Answer answer, Progress) { startPackageKit(o, answer); },
        .fixing = "Starting it again",
        .fix = [](QObject *o, Answer answer, Progress) { Units::restart(o, "packagekit.service", answer); },
        .admin = true,
        .advice = "Restart the computer, and then check for updates again.",
        .link = "run:lin09-events",
        .linkText = "Open the Event Viewer",
        .essential = true,
        .seconds = 300,
    };
    const auto load = [](bool all) -> Work {
        return [all](QObject *o, Answer answer, Progress progress) {
            auto *p = processOf(o);
            auto said = std::make_shared<QString>();
            p->setProcessChannelMode(QProcess::MergedChannels);
            QObject::connect(p, &QProcess::readyRead, o, [=] {
                *said += QString::fromUtf8(p->readAll());
                static const QRegularExpression percent("Percentage:\\s*(\\d+)");
                auto m = percent.globalMatch(*said);
                int last = -1;
                while (m.hasNext())
                    last = m.next().captured(1).toInt();
                if (last >= 0)
                    progress(last / 100.);
            });
            QObject::connect(p, &QProcess::finished, o, [=](int code) {
                p->deleteLater();
                // 5: there is nothing new
                answer(code && code != 5 ? said->trimmed().section('\n', -1).section(": ", 1).left(300) : QString());
            });
            p->start("pkcon", all ? QStringList{"-p", "refresh", "force"} : QStringList{"-p", "refresh"});
        };
    };
    l << Check{
        .doing = "Loading the lists of updates",
        .problem = "The lists of updates can't be loaded",
        .look = load(false),
        .fixing = "Loading all lists from the beginning",
        .fix = load(true),
        .advice = "Wait an hour and try again: a server can be busy. If you added a source of programs yourself, turn it off.",
        .link = "update",
        .linkText = "Open Lin09 Update",
        .seconds = 600,
    };
    l << Check{
        .doing = "Checking the last installation",
        .problem = "The last updates were not installed",
        .look = [](QObject *o, Answer answer, Progress) {
            const Bus kit{"org.freedesktop.PackageKit", "/org/freedesktop/PackageKit"};
            kit.later(o, "org.freedesktop.PackageKit.Offline", "GetResults", {}, [=](const QDBusMessage &m) {
                const auto a = m.arguments();
                answer(m.type() == QDBusMessage::ReplyMessage && a.size() > 5 && !a[0].toBool() ? a[5].toString().left(300) : QString());
            });
        },
        .advice = "Check for updates, and install them again.",
        .link = "update",
        .linkText = "Open Lin09 Update",
    };
    return l;
}
