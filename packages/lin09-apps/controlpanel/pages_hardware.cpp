// SPDX-License-Identifier: GPL-2.0-or-later
// Network and Sharing Center, Devices and Printers, Device Manager
#include "firewall.h"
#include "pages.h"
#include "parts.h"
#include "system.h"
#include <QContextMenuEvent>
#include <QDBusMetaType>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGridLayout>
#include <QHeaderView>
#include <QHostAddress>
#include <QListWidget>
#include <QMenu>
#include <QNetworkInterface>
#include <QPainter>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QRadioButton>
#include <QScreen>
#include <QScrollArea>
#include <QTabWidget>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

using namespace Lin09;

// ---------------------------------------------------------------- Network and Sharing Center

static const Bus nm{"org.freedesktop.NetworkManager", "/org/freedesktop/NetworkManager"};

namespace
{
struct Connection {
    QString path, name, type, device, ap, config, dhcp, uuid;
    QString zone; ///< "home", "work" or "public": which rules the firewall uses here
    bool ready = false, isDefault = false;
    int strength = -1;
    bool wireless() const { return type == "802-11-wireless"; }
    bool hasZone() const { return wireless() || type == "802-3-ethernet" || type == "gsm"; }
    QString kind() const
    {
        static const QHash<QString, QString> names{{"802-11-wireless", "Wireless Network Connection"}, {"802-3-ethernet", "Local Area Connection"}, {"gsm", "Mobile Broadband Connection"}, {"cdma", "Mobile Broadband Connection"}, {"bluetooth", "Bluetooth Network Connection"}, {"vpn", "VPN Connection"}, {"wireguard", "VPN Connection"}, {"pppoe", "Broadband Connection"}};
        return names.value(type, "Network Connection");
    }
    QString icon() const
    {
        if (wireless())
            return QString("network-wireless-connected-%1").arg(qBound(20, (strength + 19) / 20 * 20, 100));
        return type == "vpn" || type == "wireguard" ? "network-vpn" : type == "gsm" ? "network-mobile-100" : "lin09-lan";
    }
};
}

static QList<QDBusObjectPath> paths(const QVariant &v) { return v.canConvert<QDBusArgument>() ? qdbus_cast<QList<QDBusObjectPath>>(v.value<QDBusArgument>()) : v.value<QList<QDBusObjectPath>>(); }

static QList<Connection> connections()
{
    QList<Connection> l;
    for (const auto &p : paths(nm.get(nm.service, "ActiveConnections"))) {
        const auto a = Bus{nm.service, p.path()}.all("org.freedesktop.NetworkManager.Connection.Active");
        Connection c;
        c.path = p.path(), c.name = a["Id"].toString(), c.type = a["Type"].toString();
        if (c.name.isEmpty() || c.type == "loopback" || c.type == "bridge" || c.type == "tun" || c.type == "veth")
            continue;
        c.ready = a["State"].toUInt() == 2, c.isDefault = a["Default"].toBool();
        c.config = a["Ip4Config"].value<QDBusObjectPath>().path(), c.dhcp = a["Dhcp4Config"].value<QDBusObjectPath>().path();
        if (const auto d = paths(a["Devices"]); !d.isEmpty())
            c.device = d[0].path();
        if (c.wireless()) {
            c.ap = a["SpecificObject"].value<QDBusObjectPath>().path();
            c.strength = Bus{nm.service, c.ap}.get("org.freedesktop.NetworkManager.AccessPoint", "Strength").toInt();
        }
        c.uuid = a["Uuid"].toString();
        const auto settings = Bus{nm.service, a["Connection"].value<QDBusObjectPath>().path()}.ask("org.freedesktop.NetworkManager.Settings.Connection", "GetSettings", {}, 2000);
        c.zone = qdbus_cast<QMap<QString, QVariantMap>>(settings.value<QDBusArgument>())["connection"]["zone"].toString();
        if (c.zone != "home" && c.zone != "work")
            c.zone = "public"; // the rules of all networks that nobody has sorted yet
        l << c;
    }
    std::stable_sort(l.begin(), l.end(), [](const Connection &a, const Connection &b) { return a.isDefault > b.isDefault; });
    return l;
}

QStringList activeNetworks(bool atHome)
{
    QStringList l;
    for (const auto &c : connections())
        if (c.hasZone() && c.ready && atHome == (c.zone != "public"))
            l << c.name;
    return l;
}

static bool laptop()
{
    static const QStringList portable{"8", "9", "10", "11", "14", "30", "31", "32"};
    return portable.contains(firstLine("/sys/class/dmi/id/chassis_type"));
}

/// This computer - the network - the internet
class NetworkMap : public QWidget
{
public:
    NetworkMap(const QString &network, bool connected, bool internet) : m_network(network), m_connected(connected), m_internet(internet) { setMinimumSize(420, 104); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const int w = qMin(width(), 560), step = (w - 120) / 2;
        const int x[] = {60, 60 + step, 60 + 2 * step};
        const bool ok[] = {m_connected, m_internet};
        for (int i = 0; i < 2; ++i) {
            const QRectF line(x[i] + 34, 29, step - 68, 4);
            QLinearGradient g(0, line.top(), 0, line.bottom());
            const QColor c = ok[i] ? QColor(0x4fae3c) : QColor(0xb7bcc4);
            g.setColorAt(0, c.lighter(140)), g.setColorAt(1, c);
            p.setPen(QPen(c.darker(115), .8));
            p.setBrush(g);
            p.drawRoundedRect(line, 2, 2);
            if (!ok[i])
                icon("dialog-error").paint(&p, QRect(int(line.center().x()) - 11, 20, 22, 22));
        }
        const QString names[] = {QSysInfo::machineHostName(), m_network, "Internet"};
        const QIcon pics[] = {icon(laptop() ? "computer-laptop" : "computer"), icon("lin09-network-home", "folder-remote"), icon("lin09-internet", "internet-web-browser")};
        for (int i = 0; i < 3; ++i) {
            if (i && !ok[i - 1])
                p.setOpacity(.55);
            pics[i].paint(&p, QRect(x[i] - 24, 6, 48, 48));
            p.setOpacity(1);
            p.setPen(palette().color(QPalette::Text));
            p.drawText(QRect(x[i] - 90, 58, 180, 20), Qt::AlignHCenter | Qt::AlignTop, fontMetrics().elidedText(names[i], Qt::ElideRight, 176));
            if (!i) {
                p.setPen(Qt::gray);
                p.drawText(QRect(x[0] - 90, 76, 180, 20), Qt::AlignHCenter | Qt::AlignTop, "(This computer)");
            }
        }
    }

private:
    QString m_network;
    bool m_connected, m_internet;
};

static QString speedText(double bits)
{
    return bits >= 1e9 ? QString::number(bits / 1e9, 'f', 1) + " Gbps" : bits >= 1e6 ? QString::number(bits / 1e6, 'f', 1) + " Mbps" : QString::number(bits / 1e3, 'f', 1) + " Kbps";
}

/// "Wireless Network Connection Status". Returns "properties" when that button was pressed.
static QString connectionStatus(Panel *panel, const Connection &c)
{
    Dialog d(panel, c.kind() + " Status");
    const Bus dev{nm.service, c.device};
    const auto name = dev.get("org.freedesktop.NetworkManager.Device", "Interface").toString();
    auto *tabs = new QTabWidget;
    const auto page = [&](const QString &title) {
        auto *w = new QWidget;
        auto *g = new QGridLayout(w);
        g->setContentsMargins(14, 12, 14, 12);
        g->setVerticalSpacing(6);
        g->setHorizontalSpacing(22);
        g->setColumnStretch(1, 1);
        tabs->addTab(w, title);
        return g;
    };
    const auto row = [](QGridLayout *g, const QString &n, const QString &v) {
        auto *l = label(v, 1, {}, false);
        l->setTextInteractionFlags(Qt::TextSelectableByMouse);
        const int r = g->rowCount();
        g->addWidget(label(n, 1, {}, false), r, 0, Qt::AlignTop);
        g->addWidget(l, r, 1);
        return l;
    };
    auto *g = page("General");
    const auto heading = [](QGridLayout *g, const QString &t) { g->addWidget(new Heading(t), g->rowCount(), 0, 1, 2); };
    heading(g, "Connection");
    const uint net = nm.get(nm.service, "Connectivity").toUInt();
    row(g, "Internet:", net == 4 ? "Connected" : net == 2 ? "Sign-in needed" : net == 3 ? "No Internet access" : "Not connected");
    row(g, "Media State:", c.ready ? "Enabled" : "Connecting...");
    QLabel *quality = nullptr;
    const Bus ap{nm.service, c.ap};
    if (c.wireless()) {
        row(g, "SSID:", QString::fromUtf8(ap.get("org.freedesktop.NetworkManager.AccessPoint", "Ssid").toByteArray()));
        row(g, "Speed:", speedText(dev.get("org.freedesktop.NetworkManager.Device.Wireless", "Bitrate").toUInt() * 1e3));
        quality = row(g, "Signal Quality:", {});
    } else if (const auto s = dev.get("org.freedesktop.NetworkManager.Device.Wired", "Speed").toUInt())
        row(g, "Speed:", speedText(s * 1e6));
    heading(g, "Activity");
    auto *sent = row(g, "Sent:", {}), *got = row(g, "Received:", {});
    g->setRowStretch(g->rowCount(), 1);

    auto *t = page("Details");
    row(t, "Name:", c.name);
    row(t, "Adapter:", name);
    row(t, "Driver:", dev.get("org.freedesktop.NetworkManager.Device", "Driver").toString());
    const auto iface = QNetworkInterface::interfaceFromName(name);
    row(t, "Physical Address:", iface.hardwareAddress().isEmpty() ? dev.get("org.freedesktop.NetworkManager.Device", "HwAddress").toString() : iface.hardwareAddress());
    QStringList four, six;
    for (const auto &a : iface.addressEntries())
        (a.ip().protocol() == QAbstractSocket::IPv4Protocol ? four : six) << a.ip().toString().section('%', 0, 0) + "/" + QString::number(a.prefixLength());
    const auto options = Bus{nm.service, c.dhcp}.get("org.freedesktop.NetworkManager.DHCP4Config", "Options");
    const auto dhcp = options.canConvert<QDBusArgument>() ? qdbus_cast<QVariantMap>(options.value<QDBusArgument>()) : options.toMap();
    row(t, "IPv4 Address:", four.join("\n"));
    row(t, "IPv4 Default Gateway:", Bus{nm.service, c.config}.get("org.freedesktop.NetworkManager.IP4Config", "Gateway").toString());
    row(t, "IPv4 DNS Servers:", dhcp["domain_name_servers"].toString().replace(' ', '\n'));
    row(t, "DHCP:", dhcp.isEmpty() ? "No" : "Yes");
    if (const auto e = dhcp["expiry"].toLongLong())
        row(t, "Lease Expires:", dateText(QDateTime::fromSecsSinceEpoch(e)));
    row(t, "IPv6 Address:", six.join("\n"));
    t->setRowStretch(t->rowCount(), 1);
    d.body()->addWidget(tabs);

    QTimer tick;
    const auto update = [=] {
        const auto n = [&](const char *f) { return QLocale().toString(firstLine("/sys/class/net/" + name + "/statistics/" + f).toLongLong()); };
        sent->setText(n("tx_bytes") + " bytes"), got->setText(n("rx_bytes") + " bytes");
        if (quality) {
            const int s = ap.get("org.freedesktop.NetworkManager.AccessPoint", "Strength").toInt();
            quality->setText(QString("%1%  (%2)").arg(s).arg(s > 75 ? "Excellent" : s > 50 ? "Good" : s > 25 ? "Fair" : "Weak"));
        }
    };
    QObject::connect(&tick, &QTimer::timeout, &d, update);
    update();
    tick.start(1000);
    d.addButton("Properties");
    d.addButton("Disconnect");
    d.addButton("Diagnose");
    d.addButton("Close", true);
    d.setMinimumWidth(430);
    switch (d.choose()) {
    case 0:
        return "properties";
    case 1: {
        const auto r = nm.call(nm.service, "DeactivateConnection", {QVariant::fromValue(QDBusObjectPath(c.path))});
        if (r.type() == QDBusMessage::ErrorMessage)
            error(panel, "Network Connections", "The connection could not be ended", r.errorMessage());
        break;
    }
    case 2:
        run("lin09-troubleshoot", {"internet"});
    }
    return {};
}
QString showConnectionStatus(Panel *panel, const QString &uuid)
{
    for (const auto &c : connections())
        if (c.uuid == uuid)
            return connectionStatus(panel, c);
    return {};
}

/// "Change sharing options for this computer"
static PageView *sharingPage(Panel *panel)
{
    auto *s = new Sheet(panel, "Change sharing options for this computer", "Lin09 only lets other computers see what you turn on here.");
    const auto choice = [s](const QString &title, const QString &text, const QString &what, bool on, std::function<void(bool, std::function<void(const QString &)>)> set) {
        s->section(title);
        s->text(text);
        auto *box = new QWidget;
        auto *v = new QVBoxLayout(box);
        v->setContentsMargins(0, 2, 0, 0);
        auto *yes = new QRadioButton("Turn on " + what), *no = new QRadioButton("Turn off " + what);
        (on ? yes : no)->setChecked(true);
        v->addWidget(yes), v->addWidget(no);
        s->add(box, 14);
        QObject::connect(yes, &QRadioButton::toggled, s, [=](bool now) {
            if (box->property("back").toBool())
                return;
            box->setEnabled(false);
            set(now, [=, b = QPointer<QWidget>(box)](const QString &e) {
                if (!b)
                    return;
                box->setEnabled(true);
                if (e.isEmpty())
                    return;
                box->setProperty("back", true);
                (now ? no : yes)->setChecked(true);
                box->setProperty("back", false);
                if (e != cancelled)
                    error(s, "Network and Sharing Center", "This could not be changed", e);
            });
        });
    };
    const auto both = [s](const QString &unit, const QString &service) {
        return [=](bool on, std::function<void(const QString &)> done) {
            Units::set(s, unit, on, [=](const QString &e) {
                if (!e.isEmpty())
                    return done(e);
                Firewall::letThrough(s, service, on, done);
            });
        };
    };
    choice("Network discovery", "When network discovery is on, this computer can see other network computers and devices and is visible to them.", "network discovery", Units::state("avahi-daemon.service") == "active", both("avahi-daemon.service", "mdns"));
    if (QFileInfo::exists("/usr/sbin/smbd") || QFileInfo::exists("/usr/bin/smbd"))
        choice("File and printer sharing", "When file and printer sharing is on, people on the network can open the folders that you share. To share a folder, click it with the right button in Explorer and choose Share with.", "file and printer sharing", Units::state("smb.service") == "active", both("smb.service", "samba"));
    else {
        s->section("File and printer sharing");
        s->text("To let Windows computers open your folders, turn on the feature \"File sharing (Samba)\". It is downloaded first.");
        s->link("Turn Lin09 features on or off", "features");
    }
    s->section("More");
    s->link("Let other computers see and control your screen", "remote");
    s->link("Allow a program through the firewall", "firewall/1");
    s->link("Share your internet connection (hotspot)", "run:lin09-connect hotspot");
    s->stretch();
    return s;
}

/// "Set Network Location"
static bool chooseLocation(QWidget *window, const Connection &c)
{
    Dialog d(window, "Set Network Location");
    d.setInstruction("Select a location for the '" + c.name + "' network");
    d.body()->addWidget(label("This computer is connected to a network. Lin09 will automatically apply the correct network settings based on the network's location."));
    const struct {
        const char *zone, *title, *text;
    } places[] = {{"home", "Home network", "If all the computers on this network are at your home, and you recognize them, this is a trusted home network. Don't choose this for public places such as coffee shops or airports."},
                  {"work", "Work network", "If all the computers on this network are at your workplace, and you recognize them, this is a trusted work network. Don't choose this for public places such as coffee shops or airports."},
                  {"public", "Public network", "If you don't recognize all the computers on the network (for example, you're in a coffee shop or airport, or you have mobile broadband), this is a public network and is not trusted."}};
    for (int i = 0; i < 3; i++) {
        auto *l = new CommandLink(places[i].title, places[i].text, nullptr, icon(QString("lin09-network-") + places[i].zone));
        QObject::connect(l, &QAbstractButton::clicked, &d, [&d, i] { d.done(100 + i); });
        d.body()->addWidget(l);
        if (c.zone == places[i].zone)
            l->setFocus();
    }
    d.addButton("Cancel");
    d.choose();
    if (d.result() < 100)
        return false;
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start("nmcli", {"connection", "modify", "uuid", c.uuid, "connection.zone", places[d.result() - 100].zone});
    if (!p.waitForFinished(60000) || p.exitCode() != 0) {
        error(window, "Set Network Location", "The location could not be changed", QString::fromUtf8(p.readAll()).trimmed());
        return false;
    }
    return true;
}

PageView *networkPage(Panel *panel, const QString &args)
{
    if (args == "sharing")
        return sharingPage(panel);
    auto *s = new Sheet(panel, "View your basic network information and set up connections");
    s->left = {{"Manage wireless networks", "connections/1"}, {"Change adapter settings", "connections"}, {"Change advanced sharing settings", "network?sharing"}};
    auto *box = new QWidget;
    s->add(box);
    auto *in = new QVBoxLayout(box);
    in->setContentsMargins(0, 0, 0, 0);
    in->setSpacing(7);
    s->section("Change your networking settings");
    s->bigLink("Set up a new connection or network", "Set up a wireless, broadband, VPN or cable connection.", "lin09-cat-network", "run:lin09-connect");
    s->bigLink("Connect to a network", "Connect or reconnect to a wireless, wired, mobile broadband or VPN network connection.", "lin09-wifi", "run:lin09-connect join");
    s->bigLink("Choose sharing options", "Access files and printers on other network computers, or change sharing settings.", "folder-network", "network?sharing");
    s->bigLink("Troubleshoot problems", "Diagnose and repair network problems.", "lin09-troubleshoot", "run:lin09-troubleshoot internet");
    s->stretch();

    // looks again now and then, and draws only what has changed
    auto last = std::make_shared<QString>();
    const auto fill = [=] {
        const auto l = connections();
        const uint net = nm.get(nm.service, "Connectivity").toUInt();
        QString now = QString::number(net) + (nm.there() ? "" : "-");
        for (const auto &c : l)
            now += c.path + c.name + (c.ready ? "1" : "0") + c.icon() + c.zone;
        if (*last == now)
            return;
        *last = now;
        while (in->count()) {
            auto *i = in->takeAt(0);
            delete i->widget();
            delete i;
        }
        const bool any = !l.isEmpty() && l[0].ready;
        in->addWidget(new NetworkMap(any ? l[0].name : "Network", any, any && net == 4));
        in->addWidget(new Heading("View your active networks"));
        if (!nm.there())
            in->addWidget(label("The network service is not running."));
        else if (l.isEmpty())
            in->addWidget(label("You are currently not connected to any networks."));
        for (const auto &c : l) {
            auto *w = new QWidget;
            auto *g = new QGridLayout(w);
            g->setContentsMargins(12, 4, 0, 6);
            g->setHorizontalSpacing(12);
            auto *pic = new QLabel;
            pic->setPixmap(icon(c.hasZone() ? "lin09-network-" + c.zone : "folder-remote").pixmap(QSize(32, 32), panel->devicePixelRatio()));
            g->addWidget(pic, 0, 0, 2, 1, Qt::AlignTop);
            auto *n = label(c.name.toHtmlEscaped(), 1, {}, false);
            QFont f = n->font();
            f.setBold(true);
            n->setFont(f);
            g->addWidget(n, 0, 1);
            if (c.hasZone()) {
                auto *place = new Link(c.zone.left(1).toUpper() + c.zone.mid(1) + " network", nullptr, [panel, c] { chooseLocation(panel->window(), c); });
                place->wrap = false;
                place->setToolTip("Change the location of this network");
                g->addWidget(place, 1, 1, Qt::AlignLeft);
            } else {
                g->addWidget(label("Private network", 1, Qt::gray, false), 1, 1);
            }
            g->addWidget(label("Access type:", 1, {}, false), 0, 2);
            g->addWidget(label(!c.ready ? "Connecting..." : net == 4 ? "Internet" : net == 2 ? "Sign-in needed in the browser" : "No Internet access", 1, {}, false), 0, 3);
            g->addWidget(label("Connections:", 1, {}, false), 1, 2);
            auto *open = new Link(c.kind() + (c.wireless() ? " (" + c.name + ")" : QString()), nullptr, [panel, c] {
                if (connectionStatus(panel, c) == "properties")
                    showConnectionProperties(panel, c.uuid);
            });
            open->wrap = false;
            open->setIcon(icon(c.icon()));
            g->addWidget(open, 1, 3, Qt::AlignLeft);
            g->setColumnMinimumWidth(1, 200);
            g->setColumnStretch(3, 1);
            in->addWidget(w);
        }
    };
    fill();
    auto *t = new QTimer(s);
    QObject::connect(t, &QTimer::timeout, s, fill);
    t->start(3000);
    return s;
}

// ---------------------------------------------------------------- Devices and Printers

namespace
{
struct Device {
    QString name, kind, icon;
    QList<QPair<QString, QString>> facts;
    QString printer, bluetooth, target;
    bool connected = true, isDefault = false;
};
}

static QList<Device> usbDevices()
{
    QList<Device> l;
    static const QDir dir("/sys/bus/usb/devices");
    for (const auto &n : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const auto at = dir.filePath(n) + "/";
        if (n.contains(':') || firstLine(at + "bDeviceClass") == "09" || firstLine(at + "removable") == "fixed")
            continue;
        Device d;
        d.name = firstLine(at + "product");
        if (d.name.isEmpty())
            d.name = plainText("lsusb", {"-d", firstLine(at + "idVendor") + ":" + firstLine(at + "idProduct")}).section('\n', 0, 0).section(' ', 6);
        if (d.name.isEmpty())
            d.name = "USB device";
        // what its first interface does
        QString sort;
        for (const auto &i : QDir(at).entryList({n + ":*"}, QDir::Dirs)) {
            sort = firstLine(at + i + "/bInterfaceClass") + firstLine(at + i + "/bInterfaceProtocol");
            if (!sort.startsWith("ff"))
                break;
        }
        const auto c = sort.left(2);
        d.kind = c == "03" ? sort == "0301" ? "Keyboard" : sort == "0302" ? "Mouse" : "Input device" : c == "08" ? "Storage device" : c == "01" ? "Audio device" : c == "0e" ? "Camera" : c == "07" ? "Printer" : c == "06" ? "Phone or camera" : c == "e0" ? "Wireless adapter" : "USB device";
        d.icon = c == "03" ? sort == "0301" ? "input-keyboard" : "input-mouse" : c == "08" ? "drive-removable-media-usb" : c == "01" ? "audio-headphones" : c == "0e" ? "camera-web" : c == "07" ? "printer" : c == "06" ? "phone" : c == "e0" ? "network-wireless" : "drive-removable-media-usb-pendrive";
        d.target = c == "03" ? sort == "0301" ? "keyboard" : "mouse" : c == "01" ? "sound" : c == "07" ? "printers" : c == "08" ? "autoplay" : "";
        d.facts = {{"Manufacturer", firstLine(at + "manufacturer")}, {"Connection", "USB " + firstLine(at + "version").trimmed()}, {"Serial number", firstLine(at + "serial")}};
        l << d;
    }
    return l;
}

static QList<Device> allDevices()
{
    QList<Device> l;
    Device me{QSysInfo::machineHostName(), "Computer", laptop() ? "computer-laptop" : "computer", {{"Manufacturer", firstLine("/sys/class/dmi/id/sys_vendor")}, {"Model", firstLine("/sys/class/dmi/id/product_name")}}, {}, {}, "system"};
    l << me;
    for (const auto *s : QGuiApplication::screens())
        l << Device{(s->manufacturer() + " " + s->model()).trimmed().isEmpty() ? s->name() : (s->manufacturer() + " " + s->model()).trimmed(), "Monitor", "video-display", {{"Connection", s->name()}, {"Resolution", QString("%1 x %2").arg(int(s->geometry().width() * s->devicePixelRatio())).arg(int(s->geometry().height() * s->devicePixelRatio()))}, {"Refresh rate", QString::number(s->refreshRate(), 'f', 0) + " Hz"}}, {}, {}, "display"};
    l << usbDevices();
    const auto blue = Bus{"org.bluez", "/"}.managed();
    for (auto i = blue.begin(); i != blue.end(); ++i) {
        const auto b = i->value("org.bluez.Device1");
        if (!b["Paired"].toBool())
            continue;
        const auto pic = b["Icon"].toString();
        Device d{b["Alias"].toString(), "Bluetooth device", pic.isEmpty() ? "preferences-system-bluetooth" : pic, {{"Address", b["Address"].toString()}}, {}, i.key().path(), "bluetooth"};
        d.connected = b["Connected"].toBool();
        if (i->contains("org.bluez.Battery1"))
            d.facts << qMakePair(QStringLiteral("Battery"), QString::number(i->value("org.bluez.Battery1")["Percentage"].toInt()) + "%");
        l << d;
    }
    return l;
}
static QList<Device> allPrinters()
{
    QList<Device> l;
    if (findProgram("lpstat").isEmpty())
        return l;
    const auto standard = plainText("lpstat", {"-d"}).section(": ", 1).trimmed();
    const auto jobs = plainText("lpstat", {"-o"}).split('\n', Qt::SkipEmptyParts);
    for (const auto &x : plainText("lpstat", {"-e"}).split('\n', Qt::SkipEmptyParts)) {
        const auto name = x.trimmed();
        int n = 0;
        for (const auto &j : jobs)
            n += j.startsWith(name + "-");
        const auto state = plainText("lpstat", {"-p", name}).section('\n', 0, 0);
        QString shown = name;
        Device d{shown.replace('_', ' '), "Printer", "printer", {{"Status", state.contains("disabled") ? "Paused" : n ? QString("%1 document%2 in queue").arg(n).arg(n == 1 ? "" : "s") : QStringLiteral("Ready")}}, name, {}, "printers"};
        d.isDefault = name == standard;
        l << d;
    }
    return l;
}

class DevicesPage : public PageView
{
public:
    explicit DevicesPage(Panel *panel) : PageView(panel)
    {
        pane = false;
        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(0);
        v->addWidget(m_bar = new CommandBar);
        auto *area = new QScrollArea;
        area->setFrameShape(QFrame::NoFrame);
        area->setWidgetResizable(true);
        auto *in = new QWidget;
        area->setBackgroundRole(QPalette::Base);
        in->setBackgroundRole(QPalette::Base);
        in->setAutoFillBackground(true);
        m_in = new QVBoxLayout(in);
        m_in->setContentsMargins(14, 8, 14, 8);
        area->setWidget(in);
        v->addWidget(area, 1);
        v->addWidget(m_details = new DetailsPane);
        refresh();
    }
    void refresh() override
    {
        while (m_in->count()) {
            auto *i = m_in->takeAt(0);
            if (i->widget())
                i->widget()->hide(), i->widget()->deleteLater();
            delete i;
        }
        m_views.clear();
        group("Devices", m_devices = allDevices());
        group("Printers", m_printers = allPrinters());
        if (m_printers.isEmpty())
            m_in->addWidget(label("There are no printers yet. Click \"Add a printer\"."));
        m_in->addStretch(1);
        choose(nullptr);
    }

private:
    void group(const QString &title, const QList<Device> &l)
    {
        m_in->addWidget(new Heading(QString("%1 (%2)").arg(title).arg(l.size())));
        if (l.isEmpty())
            return;
        auto *view = new Gallery({48, 48}, {126, 104});
        for (int n = 0; n < l.size(); ++n) {
            const auto &d = l[n];
            QPixmap pic = icon(d.icon, "computer").pixmap(QSize(48, 48), devicePixelRatio(), d.connected ? QIcon::Normal : QIcon::Disabled);
            if (d.isDefault) {
                QPainter p(&pic);
                icon("emblem-default", "dialog-ok").paint(&p, QRect(0, 28, 20, 20));
            }
            auto *i = new QListWidgetItem(QIcon(pic), d.name, view);
            i->setData(Qt::UserRole, n);
            i->setTextAlignment(Qt::AlignHCenter | Qt::AlignTop);
            i->setToolTip(d.kind);
        }
        QObject::connect(view, &QListWidget::itemSelectionChanged, this, [=, this, &all = title == "Devices" ? m_devices : m_printers] {
            const auto s = view->selectedItems();
            if (s.isEmpty())
                return;
            for (auto *o : m_views)
                if (o != view)
                    o->clearSelection();
            choose(&all[s[0]->data(Qt::UserRole).toInt()]);
        });
        QObject::connect(view, &QListWidget::itemActivated, this, [this] { open(); });
        QObject::connect(view, &QWidget::customContextMenuRequested, this, [this, view](const QPoint &p) {
            QMenu menu;
            if (view->itemAt(p) && m_now)
                fill(menu);
            else {
                menu.addAction("Add a device", this, [this] { m_panel->go("bluetooth"); });
                menu.addAction("Add a printer", this, [this] { m_panel->go("printers"); });
                menu.addSeparator();
                menu.addAction("Refresh", this, [this] { refresh(); });
            }
            menu.exec(view->viewport()->mapToGlobal(p));
        });
        m_views << view;
        m_in->addWidget(view);
    }
    void open()
    {
        if (!m_now)
            return;
        if (!m_now->printer.isEmpty() && run("plasma-print-queue", {m_now->printer}))
            return;
        properties();
    }
    void job(const QString &program, const QStringList &args, const QString &failed)
    {
        runLater(this, program, args, [this, failed](int code, const QString &out) {
            if (code)
                error(this, "Devices and Printers", failed, out);
            refresh();
        });
    }
    void fill(QMenu &m)
    {
        const Device d = *m_now;
        QAction *first = nullptr;
        if (!d.printer.isEmpty()) {
            first = m.addAction("See what's printing", this, [this] { open(); });
            m.addAction("Set as default printer", this, [=, this] { job("lpoptions", {"-d", d.printer}, "The default printer could not be changed"); })->setEnabled(!d.isDefault);
            m.addAction("Printer properties", this, [this] { m_panel->go("printers"); });
            m.addSeparator();
            m.addAction("Remove device", this, [=, this] {
                if (ask(this, "Remove Device", "Are you sure you want to remove this device?", d.name, {"Yes", "No"}, 1, icon("printer")) == 0)
                    job("lpadmin", {"-x", d.printer}, "The printer could not be removed");
            });
        } else if (!d.bluetooth.isEmpty()) {
            const Bus b{"org.bluez", d.bluetooth};
            first = m.addAction(d.connected ? "Disconnect" : "Connect", this, [=, this] {
                b.later(this, "org.bluez.Device1", d.connected ? "Disconnect" : "Connect", {}, [this](const QDBusMessage &r) {
                    if (r.type() == QDBusMessage::ErrorMessage)
                        error(this, "Devices and Printers", "The device did not answer", r.errorMessage());
                    refresh();
                });
            });
            m.addAction("Bluetooth settings", this, [this] { m_panel->go("bluetooth"); });
            m.addSeparator();
            m.addAction("Remove device", this, [=, this] {
                if (ask(this, "Remove Device", "Are you sure you want to remove this device?", d.name, {"Yes", "No"}, 1, icon(d.icon)) != 0)
                    return;
                b.bus().call([&] {
                    auto c = QDBusMessage::createMethodCall("org.bluez", d.bluetooth.section('/', 0, -2), "org.bluez.Adapter1", "RemoveDevice");
                    c << QVariant::fromValue(QDBusObjectPath(d.bluetooth));
                    return c;
                }());
                refresh();
            });
        } else if (!d.target.isEmpty()) {
            const auto *i = Catalog::item(d.target);
            first = m.addAction(i ? i->name + " settings" : QStringLiteral("Settings"), this, [=, this] { m_panel->go(d.target); });
        }
        if (first)
            m.setDefaultAction(first);
        m.addSeparator();
        m.addAction("Properties", this, [this] { properties(); });
    }
    void properties()
    {
        const Device d = *m_now;
        Dialog w(this, d.name + " Properties");
        w.setInstruction(d.name, icon(d.icon, "computer"));
        auto *g = new QGridLayout;
        g->setHorizontalSpacing(20);
        g->setColumnStretch(1, 1);
        const auto row = [&](const QString &n, const QString &v) {
            if (v.isEmpty())
                return;
            const int r = g->rowCount();
            g->addWidget(label(n + ":", 1, {}, false), r, 0, Qt::AlignTop);
            auto *l = label(v);
            l->setTextInteractionFlags(Qt::TextSelectableByMouse);
            g->addWidget(l, r, 1);
        };
        row("Category", d.kind);
        for (const auto &f : d.facts)
            row(f.first, f.second);
        row("Device status", d.connected ? "This device is working properly." : "This device is not connected.");
        w.body()->addLayout(g);
        const bool more = !d.target.isEmpty() && d.target != "system";
        if (more)
            w.addButton("Settings...");
        w.addButton("OK", true);
        w.setMinimumWidth(400);
        if (w.choose() == 0 && more)
            m_panel->go(d.target);
    }
    void choose(const Device *d)
    {
        m_now = d;
        m_bar->clear();
        const auto button = [this](const QString &t, std::function<void()> f) {
            auto *a = new QAction(t, m_bar);
            QObject::connect(a, &QAction::triggered, this, f);
            m_bar->add(a);
        };
        button("Add a device", [this] { m_panel->go("bluetooth"); });
        button("Add a printer", [this] { m_panel->go("printers"); });
        if (d && !d->printer.isEmpty())
            button("See what's printing", [this] { open(); });
        if (d) {
            auto *m = new QMenu(m_bar);
            QObject::connect(m, &QMenu::aboutToShow, this, [this, m] { m->clear(), fill(*m); });
            m_bar->addMenu("Manage", m);
        }
        m_bar->addStretch();
        m_bar->addHelp("devices");
        if (!d)
            return m_details->show(icon("lin09-devices", "computer").pixmap(QSize(48, 48), devicePixelRatio()), QString("%1 items").arg(m_devices.size() + m_printers.size()), {}, {});
        auto f = d->facts;
        f.removeIf([](const auto &x) { return x.second.isEmpty(); });
        if (d->isDefault)
            f.prepend({"State", "Default"});
        else if (!d->connected)
            f.prepend({"State", "Not connected"});
        m_details->show(icon(d->icon, "computer").pixmap(QSize(48, 48), devicePixelRatio()), d->name, d->kind, f);
    }
    CommandBar *m_bar;
    DetailsPane *m_details;
    QVBoxLayout *m_in;
    QList<Gallery *> m_views;
    QList<Device> m_devices, m_printers;
    const Device *m_now = nullptr;
};

PageView *devicesPage(Panel *panel, const QString &) { return new DevicesPage(panel); }

// ---------------------------------------------------------------- Device Manager

class DeviceManager : public PageView
{
public:
    explicit DeviceManager(Panel *panel) : PageView(panel)
    {
        pane = false;
        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(0);
        auto *bar = new CommandBar;
        const auto button = [&](const QString &t, std::function<void()> f) {
            auto *a = new QAction(t, bar);
            QObject::connect(a, &QAction::triggered, this, f);
            bar->add(a);
            return a;
        };
        button("Scan for hardware changes", [this] { refresh(); });
        m_show = button("Properties", [this] { properties(); });
        button("Update driver", [this] { m_panel->go("drivers"); });
        button("Update firmware", [this] { m_panel->go("update?check"); });
        bar->addStretch();
        bar->addHelp("devices");
        v->addWidget(bar);
        v->addWidget(m_tree = new QTreeWidget, 1);
        m_tree->setHeaderHidden(true);
        m_tree->setFrameShape(QFrame::NoFrame);
        m_tree->setIconSize({16, 16});
        m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
        QObject::connect(m_tree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *i) {
            if (!i->childCount())
                properties();
        });
        QObject::connect(m_tree, &QTreeWidget::itemSelectionChanged, this, [this] { m_show->setEnabled(part()); });
        QObject::connect(m_tree, &QWidget::customContextMenuRequested, this, [this](const QPoint &p) {
            QMenu m;
            const bool one = m_tree->itemAt(p) && part();
            if (one) {
                m.addAction("Update Driver Software...", this, [this] { m_panel->go("drivers"); });
                m.addSeparator();
            }
            m.addAction("Scan for hardware changes", this, [this] { refresh(); });
            if (one) {
                m.addSeparator();
                m.setDefaultAction(m.addAction("Properties", this, [this] { properties(); }));
            }
            m.exec(m_tree->viewport()->mapToGlobal(p));
        });
        refresh();
    }
    void refresh() override
    {
        QStringList open;
        for (int i = 0; m_tree->topLevelItemCount() && i < m_tree->topLevelItem(0)->childCount(); ++i)
            if (m_tree->topLevelItem(0)->child(i)->isExpanded())
                open << m_tree->topLevelItem(0)->child(i)->text(0);
        m_tree->clear();
        m_parts = parts();
        auto *root = new QTreeWidgetItem(m_tree, {QSysInfo::machineHostName()});
        root->setIcon(0, icon("computer"));
        for (const auto &g : groups()) {
            QTreeWidgetItem *top = nullptr;
            for (int n = 0; n < m_parts.size(); ++n) {
                const auto &p = m_parts[n];
                if ((p.noDriver ? QStringLiteral("Other devices") : p.group) != g.first)
                    continue;
                if (!top) {
                    top = new QTreeWidgetItem(root, {g.first});
                    top->setIcon(0, icon(g.second, "computer"));
                }
                auto *i = new QTreeWidgetItem(top, {p.name});
                i->setIcon(0, icon(p.noDriver ? "dialog-warning" : g.second, "computer"));
                i->setData(0, Qt::UserRole, n);
            }
            if (top)
                top->setExpanded(open.contains(g.first) || g.first == "Other devices");
        }
        root->setExpanded(true);
        m_show->setEnabled(false);
    }

private:
    const Part *part() const
    {
        const auto l = m_tree->selectedItems();
        return l.isEmpty() || l[0]->childCount() || !l[0]->parent() ? nullptr : &m_parts[l[0]->data(0, Qt::UserRole).toInt()];
    }
    void properties()
    {
        if (!part())
            return;
        const Part p = *part();
        Dialog d(this, p.name + " Properties");
        auto *tabs = new QTabWidget;
        const auto page = [&](const QString &title) {
            auto *w = new QWidget;
            auto *g = new QGridLayout(w);
            g->setContentsMargins(14, 14, 14, 14);
            g->setHorizontalSpacing(20);
            g->setVerticalSpacing(7);
            g->setColumnStretch(1, 1);
            tabs->addTab(w, title);
            return g;
        };
        const auto row = [](QGridLayout *g, const QString &n, const QString &v) {
            if (v.trimmed().isEmpty())
                return;
            const int r = g->rowCount();
            g->addWidget(label(n + ":", 1, {}, false), r, 0, Qt::AlignTop);
            auto *l = label(v);
            l->setTextInteractionFlags(Qt::TextSelectableByMouse);
            g->addWidget(l, r, 1);
        };
        auto *g = page("General");
        auto *pic = new QLabel;
        QString image = "computer";
        for (const auto &x : groups())
            if (x.first == p.group)
                image = x.second;
        pic->setPixmap(icon(image, "computer").pixmap(QSize(32, 32), devicePixelRatio()));
        g->addWidget(pic, 0, 0);
        g->addWidget(label(p.name.toHtmlEscaped()), 0, 1);
        g->setRowMinimumHeight(0, 44);
        row(g, "Device type", p.group);
        row(g, "Manufacturer", p.maker);
        row(g, "Location", p.place);
        row(g, "Device status", p.noDriver ? "No driver is in use for this device.\nIt may start to work after an update of Lin09." : "This device is working properly.");
        g->setRowStretch(g->rowCount(), 1);
        bool other = false;
        const auto otherDriver = [&](QGridLayout *g) {
            auto *b = new QPushButton("Update Driver...");
            connect(b, &QPushButton::clicked, &d, [&] {
                other = true;
                d.reject();
            });
            g->addWidget(b, g->rowCount(), 0, 1, 2, Qt::AlignLeft);
        };
        if (!p.driver.isEmpty()) {
            auto *t = page("Driver");
            const auto info = plainText("modinfo", {p.driver.section(',', 0, 0)});
            const auto field = [&](const char *n) {
                for (const auto &line : info.split('\n'))
                    if (line.startsWith(n))
                        return line.section(':', 1).trimmed();
                return QString();
            };
            row(t, "Driver", p.driver);
            row(t, "Description", field("description:"));
            row(t, "Provider", field("author:"));
            row(t, "Signed by", field("signer:"));
            row(t, "File", info.isEmpty() ? "Part of the kernel" : field("filename:"));
            row(t, "Version", "Linux " + QSysInfo::kernelVersion());
            t->setRowStretch(t->rowCount(), 1);
            otherDriver(t);
        }
        if (!p.more.isEmpty() || !p.id.isEmpty()) {
            auto *t = page("Details");
            row(t, "Hardware ID", p.id);
            for (const auto &m : p.more)
                row(t, m.first, m.second);
            t->setRowStretch(t->rowCount(), 1);
        }
        d.body()->addWidget(tabs);
        d.addButton("OK", true);
        d.setMinimumWidth(430);
        d.choose();
        if (other)
            m_panel->go("drivers");
    }
    QTreeWidget *m_tree;
    QAction *m_show;
    QList<Part> m_parts;
};

PageView *deviceManagerPage(Panel *panel, const QString &) { return new DeviceManager(panel); }
