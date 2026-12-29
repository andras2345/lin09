// SPDX-License-Identifier: GPL-2.0-or-later
// Network Connections, Manage Wireless Networks, and the properties of both. NetworkManager keeps the connections; nmcli
// asks it and tells it what to change.
#include "../properties/sheets.h"
#include "nmcli.h"
#include "pages.h"
#include "parts.h"
#include "system.h"
#include <QCheckBox>
#include <QComboBox>
#include <QHeaderView>
#include <QHostAddress>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QStyledItemDelegate>
#include <QTabWidget>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

using namespace Lin09;

namespace
{
/// A network adapter, or a connection that needs none of its own such as a VPN
struct Item {
    QString device, type, state, profile, uuid, product, driver;
    bool cable = true;
    bool operator==(const Item &) const = default;
    bool virtualOne() const { return device.isEmpty(); }
    bool on() const { return state.startsWith("connected"); }
    bool busy() const { return state.startsWith("connecting"); }
    bool disabled() const { return state == "unavailable" ? type == "wifi" : state == "unmanaged"; }
    QString key() const { return device.isEmpty() ? uuid : device; }
    QString kind() const
    {
        return type == "wifi" ? "Wireless Network Connection" : type == "ethernet" ? "Local Area Connection" : type == "gsm" || type == "cdma" ? "Mobile Broadband Connection" : type == "bt" ? "Bluetooth Network Connection" : type == "pppoe" ? "Broadband Connection" : profile;
    }
    QString icon() const { return type == "wifi" ? "lin09-wifi" : type == "vpn" || type == "wireguard" ? "network-vpn" : type == "gsm" ? "network-mobile-100" : type == "bt" ? "lin09-bluetooth" : "lin09-lan"; }
    QString stateText() const
    {
        if (busy())
            return "Connecting...";
        if (on())
            return virtualOne() ? QStringLiteral("Connected") : profile;
        return disabled() ? "Disabled" : type == "ethernet" && !cable ? "Network cable unplugged" : virtualOne() ? "Disconnected" : "Not connected";
    }
};

/// Names that people gave to their adapters
QString nameOf(const Item &i, int number)
{
    if (i.virtualOne())
        return i.profile;
    const auto own = App::config("Adapters").readEntry(i.device, QString());
    return !own.isEmpty() ? own : i.kind() + (number > 1 ? " " + QString::number(number) : QString());
}

QList<Item> items()
{
    QList<Item> l;
    const auto shown = Nmcli::blocks({"-f", "GENERAL.DEVICE,GENERAL.TYPE,GENERAL.VENDOR,GENERAL.PRODUCT,GENERAL.DRIVER,GENERAL.STATE,GENERAL.CONNECTION,GENERAL.CON-UUID,WIRED-PROPERTIES.CARRIER", "device", "show"});
    for (const auto &b : shown) {
        Item i;
        i.device = b["GENERAL.DEVICE"], i.type = b["GENERAL.TYPE"], i.driver = b["GENERAL.DRIVER"];
        if (!QStringList{"ethernet", "wifi", "gsm", "cdma", "bt"}.contains(i.type) || i.device.startsWith("veth") || i.device.startsWith("vnet"))
            continue;
        i.product = (b["GENERAL.VENDOR"] + " " + b["GENERAL.PRODUCT"]).simplified();
        if (i.product.isEmpty())
            i.product = i.device;
        i.state = b["GENERAL.STATE"].section('(', 1).section(')', 0, 0), i.profile = b["GENERAL.CONNECTION"], i.uuid = b["GENERAL.CON-UUID"];
        i.cable = b["WIRED-PROPERTIES.CARRIER"] != "off";
        l << i;
    }
    for (const auto &r : Nmcli::rows("NAME,UUID,TYPE,STATE", {"connection", "show"}))
        if (r.size() > 3 && (r[2] == "vpn" || r[2] == "wireguard" || r[2] == "pppoe")) {
            Item i;
            i.profile = r[0], i.uuid = r[1], i.type = r[2], i.state = r[3] == "activated" ? "connected" : r[3] == "activating" ? "connecting" : "disconnected";
            i.product = i.type == "vpn" ? QStringLiteral("VPN") : i.type == "wireguard" ? QStringLiteral("WireGuard VPN") : QStringLiteral("Broadband (PPPoE)");
            l << i;
        }
    return l;
}

// ---------------------------------------------------------------- "Internet Protocol Version 4 (TCP/IPv4) Properties"

QString maskOf(int bits) { return QHostAddress(bits <= 0 ? 0u : 0xffffffffu << (32 - qMin(bits, 32))).toString(); }
int bitsOf(const QString &mask)
{
    bool number = false;
    if (const int n = QString(mask).remove('/').toInt(&number); number)
        return n;
    const quint32 m = QHostAddress(mask).toIPv4Address();
    return m && !(~m & (~m + 1)) ? qPopulationCount(m) : -1;
}

/// @p v is "4" or "6". The values wait in @p change until the properties are saved.
void protocol(QWidget *window, const QMap<QString, QString> &now, const QString &v, QMap<QString, QString> *change)
{
    const auto key = [&](const char *k) { return "ipv" + v + "." + k; };
    const auto value = [&](const char *k) { return change->value(key(k), now.value(key(k))); };
    const bool four = v == "4";
    Dialog d(window, QString("Internet Protocol Version %1 (TCP/IPv%1) Properties").arg(v));
    d.body()->addWidget(label(QString("You can get IP settings assigned automatically if your network supports this capability. Otherwise, you need to ask your network administrator for the appropriate %1 settings.").arg(four ? "IP" : "IPv6")));
    d.body()->addSpacing(8);
    const bool manual = value("method") == "manual";
    const auto address = value("addresses").section(',', 0, 0).trimmed();
    auto *first = new QWidget;
    auto *a = new QVBoxLayout(first);
    a->setContentsMargins(0, 0, 0, 0);
    auto *automatic = PropertySheet::radio(a, four ? "&Obtain an IP address automatically" : "&Obtain an IPv6 address automatically", !manual);
    auto *own = PropertySheet::radio(a, four ? "U&se the following IP address:" : "U&se the following IPv6 address:", manual);
    auto *ip = new QLineEdit(manual ? address.section('/', 0, 0) : QString()), *mask = new QLineEdit(!manual || address.isEmpty() ? QString() : four ? maskOf(address.section('/', 1).toInt()) : address.section('/', 1));
    auto *gate = new QLineEdit(manual ? value("gateway") : QString());
    auto *g = new QGridLayout;
    g->setContentsMargins(20, 0, 0, 0);
    int row = 0;
    for (const auto &[text, e] : {std::pair<const char *, QLineEdit *>{four ? "&IP address:" : "&IPv6 address:", ip}, {four ? "S&ubnet mask:" : "S&ubnet prefix length:", mask}, {"&Default gateway:", gate}})
        g->addWidget(PropertySheet::caption(text, e), row, 0), g->addWidget(e, row++, 1);
    g->setColumnStretch(1, 1);
    a->addLayout(g);
    d.body()->addWidget(first);
    d.body()->addSpacing(6);
    auto *second = new QWidget;
    auto *n = new QVBoxLayout(second);
    n->setContentsMargins(0, 0, 0, 0);
    const auto servers = value("dns").split(QRegularExpression("[,\\s]+"), Qt::SkipEmptyParts);
    const bool ownNames = !servers.isEmpty();
    auto *autoNames = PropertySheet::radio(n, "O&btain DNS server address automatically", !ownNames);
    auto *names = PropertySheet::radio(n, "Us&e the following DNS server addresses:", ownNames);
    auto *dns1 = new QLineEdit(servers.value(0)), *dns2 = new QLineEdit(servers.value(1));
    g = new QGridLayout;
    g->setContentsMargins(20, 0, 0, 0);
    g->addWidget(PropertySheet::caption("&Preferred DNS server:", dns1), 0, 0), g->addWidget(dns1, 0, 1);
    g->addWidget(PropertySheet::caption("&Alternate DNS server:", dns2), 1, 0), g->addWidget(dns2, 1, 1);
    g->setColumnStretch(1, 1);
    n->addLayout(g);
    d.body()->addWidget(second);
    auto *ok = d.addButton("OK", true);
    d.addButton("Cancel");
    const auto good = [four](const QString &t) {
        const QHostAddress h(t.trimmed());
        return h.protocol() == (four ? QAbstractSocket::IPv4Protocol : QAbstractSocket::IPv6Protocol) && (!four || t.count('.') == 3);
    };
    const auto enable = [=] {
        for (auto *e : {ip, mask, gate})
            e->setEnabled(own->isChecked());
        if (own->isChecked() && autoNames->isChecked())
            names->setChecked(true); // nobody tells the computer a server then
        autoNames->setEnabled(!own->isChecked());
        for (auto *e : {dns1, dns2})
            e->setEnabled(names->isChecked());
        const int bits = four ? bitsOf(mask->text()) : mask->text().toInt();
        const bool a = !own->isChecked() || (good(ip->text()) && bits > 0 && bits <= (four ? 32 : 128) && (gate->text().trimmed().isEmpty() || good(gate->text())));
        const auto empty = [](QLineEdit *e) { return e->text().trimmed().isEmpty(); };
        const bool b = !names->isChecked() || ((empty(dns1) || good(dns1->text())) && (empty(dns2) || good(dns2->text())) && (own->isChecked() || !empty(dns1) || !empty(dns2)));
        ok->setEnabled(a && b);
    };
    for (auto *r : {automatic, own, autoNames, names})
        QObject::connect(r, &QRadioButton::toggled, &d, enable);
    for (auto *e : {ip, mask, gate, dns1, dns2})
        QObject::connect(e, &QLineEdit::textChanged, &d, enable);
    // the usual mask for the kind of address, as soon as one is typed
    QObject::connect(mask, &QLineEdit::cursorPositionChanged, &d, [=] {
        if (mask->text().isEmpty() && good(ip->text()))
            mask->setText(four ? "255.255.255.0" : "64");
    });
    enable();
    d.setMinimumWidth(400);
    if (d.choose() != 0)
        return;
    if (own->isChecked()) {
        const int bits = four ? bitsOf(mask->text()) : mask->text().toInt();
        (*change)[key("addresses")] = ip->text().trimmed() + "/" + QString::number(bits);
        (*change)[key("gateway")] = gate->text().trimmed();
        (*change)[key("method")] = "manual";
    } else {
        (*change)[key("gateway")] = QString(), (*change)[key("addresses")] = QString();
        (*change)[key("method")] = "auto";
    }
    QStringList l;
    if (names->isChecked())
        for (auto *e : {dns1, dns2})
            if (!e->text().trimmed().isEmpty())
                l << e->text().trimmed();
    (*change)[key("dns")] = l.join(',');
    (*change)[key("ignore-auto-dns")] = l.isEmpty() ? "no" : "yes";
}

// ---------------------------------------------------------------- the properties of a connection

/// The page "Networking": which protocols the connection uses
void networking(PropertySheet *w, const QMap<QString, QString> &now, const QString &with, const QString &picture, std::shared_ptr<QMap<QString, QString>> change)
{
    auto *v = w->page("Networking");
    v->addWidget(label("Connect using:"));
    auto *pic = new QLabel;
    pic->setPixmap(icon(picture).pixmap(QSize(16, 16), qApp->devicePixelRatio()));
    auto *line = new QFrame;
    line->setFrameShape(QFrame::StyledPanel);
    auto *h = new QHBoxLayout(line);
    h->setContentsMargins(6, 4, 6, 4);
    h->addWidget(pic), h->addWidget(label(with, 1, {}, false), 1);
    v->addWidget(line);
    PropertySheet::row(v, {nullptr, PropertySheet::button("&Configure...", [] { run("lin09-controlpanel", {"devicemanager"}); })});
    auto *l = new QListWidget;
    l->setFixedHeight(92);
    struct Kind {
        QString v, name;
    };
    static const Kind kinds[] = {{"6", "Internet Protocol Version 6 (TCP/IPv6)"}, {"4", "Internet Protocol Version 4 (TCP/IPv4)"}};
    for (const auto &k : kinds) {
        auto *i = new QListWidgetItem(icon("lin09-lan"), k.name, l);
        i->setCheckState(now.value("ipv" + k.v + ".method") == "disabled" || now.value("ipv" + k.v + ".method") == "ignore" ? Qt::Unchecked : Qt::Checked);
        i->setData(Qt::UserRole, k.v);
    }
    v->addWidget(PropertySheet::caption("This c&onnection uses the following items:", l));
    v->addWidget(l);
    auto *more = PropertySheet::button("P&roperties", [=] {
        const auto old = *change;
        protocol(w, now, l->currentItem()->data(Qt::UserRole).toString(), change.get());
        if (*change != old)
            w->setChanged(l);
    });
    QObject::connect(l, &QListWidget::itemDoubleClicked, more, &QPushButton::click);
    const auto select = [=] { more->setEnabled(l->currentItem() && l->currentItem()->checkState() == Qt::Checked); };
    QObject::connect(l, &QListWidget::currentRowChanged, w, select);
    QObject::connect(l, &QListWidget::itemChanged, w, select);
    l->setCurrentRow(1);
    select();
    PropertySheet::row(v, {nullptr, more});
    auto *b = PropertySheet::box(v, "Description");
    b->addWidget(label("Transmission Control Protocol/Internet Protocol. The default wide area network protocol that provides communication across diverse interconnected networks."));
    v->addStretch(1);
    // the list belongs to the values that wait
    QObject::connect(l, &QListWidget::itemChanged, w, [=](QListWidgetItem *i) {
        const auto key = "ipv" + i->data(Qt::UserRole).toString() + ".method";
        if (i->checkState() == Qt::Unchecked)
            (*change)[key] = "disabled";
        else if (now.value(key) == "disabled" || now.value(key) == "ignore")
            (*change)[key] = "auto";
        else
            change->remove(key);
    });
}

const QList<QPair<QString, QString>> &securities()
{
    static const QList<QPair<QString, QString>> all{{"", "No authentication (Open)"}, {"wpa-psk", "WPA2-Personal"}, {"sae", "WPA3-Personal"}, {"owe", "Enhanced Open (OWE)"}, {"none", "WEP"}, {"wpa-eap", "WPA2-Enterprise"}, {"ieee8021x", "802.1X"}, {"wpa-eap-suite-b-192", "WPA3-Enterprise"}};
    return all;
}
QString securityName(const QString &key)
{
    for (const auto &[k, name] : securities())
        if (k == key)
            return name;
    return key;
}

/// Saves what waits, and lets a connection that is on use it at once
void save(QWidget *window, const QString &uuid, const QMap<QString, QString> &change, const QString &device, const std::function<void()> &then)
{
    QStringList args{"connection", "modify", "uuid", uuid};
    // an address has to be there before the method says that it is used
    for (auto i = change.cbegin(); i != change.cend(); ++i)
        if (!i.key().endsWith(".method"))
            args << i.key() << i.value();
    for (auto i = change.cbegin(); i != change.cend(); ++i)
        if (i.key().endsWith(".method"))
            args << i.key() << i.value();
    if (args.size() == 4)
        return then();
    const QPointer<QWidget> w = window;
    runLater(qApp, "nmcli", args, [=](int code, const QString &out) {
        if (code)
            return error(w, "Network Connections", "The settings could not be saved", Nmcli::plain(out));
        if (device.isEmpty())
            return then();
        runLater(qApp, "nmcli", {"device", "reapply", device}, [=](int bad, const QString &) {
            if (!bad)
                return then();
            // some settings need a new connection
            runLater(qApp, "nmcli", {"connection", "up", "uuid", uuid}, [then](int, const QString &) { then(); });
        });
    });
}

/// "Local Area Connection Properties", "HomeNet Wireless Network Properties", "Office Properties"
void properties(QWidget *window, const QString &uuid, const QString &title, const QString &with, const QString &picture, const QString &device, const std::function<void()> &then)
{
    const auto now = Nmcli::connection(uuid);
    if (now.isEmpty())
        return error(window, title, "The settings of this connection could not be read", "It may have been deleted meanwhile.");
    const auto type = now["connection.type"];
    PropertySheet w(window, title + (type == "802-11-wireless" ? " Wireless Network Properties" : " Properties"), icon(picture));
    const auto change = std::make_shared<QMap<QString, QString>>();
    const auto put = [change, now](const QString &key, const QString &value) {
        if (now.value(key) != value)
            (*change)[key] = value;
        else
            change->remove(key);
    };
    if (type == "802-11-wireless") {
        auto *v = w.page("Connection");
        const bool hotspot = now["802-11-wireless.mode"] == "ap";
        auto *g = new QGridLayout;
        g->setHorizontalSpacing(24), g->setVerticalSpacing(9);
        int r = 0;
        for (const auto &[n, x] : {std::pair<QString, QString>{"Name:", now["connection.id"]}, {"SSID:", now["802-11-wireless.ssid"]}, {"Network type:", hotspot ? "Hotspot of this computer" : now["802-11-wireless.mode"] == "adhoc" ? "Ad hoc" : "Access point"}, {"Network availability:", now["connection.permissions"].isEmpty() ? "All users" : "Me only"}})
            g->addWidget(label(n, 1, {}, false), r, 0), g->addWidget(label(x), r++, 1);
        g->setColumnStretch(1, 1);
        v->addLayout(g);
        v->addSpacing(14);
        auto *self = PropertySheet::check(v, hotspot ? "Turn the hotspot on when Lin09 starts" : "Connect auto&matically when this network is in range", now["connection.autoconnect"] != "no");
        auto *hidden = PropertySheet::check(v, "Connect even if the network is not &broadcasting its name (SSID)", now["802-11-wireless.hidden"] == "yes");
        hidden->setVisible(!hotspot);
        auto *metered = PropertySheet::check(v, "This network costs money for each megabyte (&metered)", now["connection.metered"] == "yes");
        metered->setVisible(!hotspot);
        v->addStretch(1);
        w.whenSaved([=] {
            put("connection.autoconnect", self->isChecked() ? "yes" : "no");
            put("802-11-wireless.hidden", hidden->isChecked() ? "yes" : "no");
            if (metered->isChecked() != (now["connection.metered"] == "yes"))
                put("connection.metered", metered->isChecked() ? "yes" : "unknown");
            return true;
        });
        v = w.page("Security");
        auto *kind = new QComboBox;
        const auto old = now["802-11-wireless-security.key-mgmt"];
        for (const auto &[k, name] : securities())
            if (k.isEmpty() || k == "wpa-psk" || k == "sae" || k == old)
                kind->addItem(name, k);
        kind->setCurrentIndex(qMax(0, kind->findData(old)));
        auto *secret = new QLineEdit;
        secret->setEchoMode(QLineEdit::Password);
        const bool readable = old == "wpa-psk" || old == "sae" || old.isEmpty();
        const auto password = old == "wpa-psk" || old == "sae" ? Nmcli::secret(uuid, "802-11-wireless-security.psk") : QString();
        secret->setText(password);
        g = new QGridLayout;
        g->setHorizontalSpacing(24), g->setVerticalSpacing(9);
        g->addWidget(PropertySheet::caption("S&ecurity type:", kind), 0, 0), g->addWidget(kind, 0, 1);
        g->addWidget(PropertySheet::caption("Network security &key:", secret), 1, 0), g->addWidget(secret, 1, 1);
        g->setColumnStretch(1, 1);
        v->addLayout(g);
        auto *showIt = new QCheckBox("S&how characters");
        showIt->setProperty("quiet", true);
        QObject::connect(showIt, &QCheckBox::toggled, secret, [secret](bool on) { secret->setEchoMode(on ? QLineEdit::Normal : QLineEdit::Password); });
        g->addWidget(showIt, 2, 1);
        const auto enable = [=] { secret->setEnabled(readable && kind->currentIndex() > 0), showIt->setEnabled(secret->isEnabled()); };
        QObject::connect(kind, &QComboBox::currentIndexChanged, &w, enable);
        enable();
        if (!readable)
            v->addSpacing(8), v->addWidget(label("This network checks the name and password of each person. Delete the network and connect again to enter others."));
        v->addStretch(1);
        w.whenSaved([=, &w] {
            const auto k = kind->currentData().toString();
            if (!readable && k == old)
                return true;
            if (k.isEmpty()) {
                if (!old.isEmpty())
                    (*change)["remove"] = "802-11-wireless-security";
                return true;
            }
            const auto t = secret->text();
            if (k != "sae" && (t.size() < 8 || t.size() > 64)) {
                error(&w, "Wireless Network Properties", "The network security key isn't correct", "It has 8 to 63 characters.");
                return false;
            }
            if (k != old)
                (*change)["802-11-wireless-security.key-mgmt"] = k;
            if (t != password)
                (*change)["802-11-wireless-security.psk"] = t;
            return true;
        });
    } else if (type == "vpn") {
        auto *v = w.page("General");
        QMap<QString, QString> data;
        for (const auto &x : now["vpn.data"].split(','))
            if (x.contains('='))
                data[x.section('=', 0, 0).trimmed()] = x.section('=', 1).trimmed();
        const QString gate = data.contains("remote") ? "remote" : data.contains("right") ? "right" : "gateway";
        auto *host = new QLineEdit(data[gate]);
        v->addWidget(PropertySheet::caption("&Host name or IP address of destination:", host));
        v->addWidget(host);
        v->addSpacing(8);
        const QString person = data.contains("username") ? "username" : data.contains("leftusername") ? "leftusername" : "user";
        auto *user = new QLineEdit(data[person]);
        v->addWidget(PropertySheet::caption("&User name:", user));
        v->addWidget(user);
        v->addSpacing(12);
        auto *more = new Link("Change certificates, encryption and other settings of this connection", nullptr, [uuid] { run("lin09-controlpanel", {"kcm:kcm_networkmanagement", "--args", "Uuid=" + uuid}); });
        v->addWidget(more);
        v->addStretch(1);
        w.whenSaved([=] {
            if (host->text().trimmed() != data[gate])
                (*change)["+vpn.data"] = gate + "=" + host->text().trimmed();
            if (user->text().trimmed() != data[person])
                (*change)["vpn.user-name"] = user->text().trimmed(), (*change)["+vpn.data "] = person + "=" + user->text().trimmed();
            return true;
        });
    } else if (type == "pppoe") {
        auto *v = w.page("General");
        auto *user = new QLineEdit(now["pppoe.username"]), *password = new QLineEdit;
        password->setEchoMode(QLineEdit::Password);
        password->setPlaceholderText("(not changed)");
        v->addWidget(PropertySheet::caption("&User name:", user)), v->addWidget(user), v->addSpacing(8);
        v->addWidget(PropertySheet::caption("&Password:", password)), v->addWidget(password);
        v->addStretch(1);
        w.whenSaved([=] {
            put("pppoe.username", user->text().trimmed());
            if (!password->text().isEmpty())
                (*change)["pppoe.password"] = password->text();
            return true;
        });
    }
    networking(&w, now, with, picture, change);
    w.whenSaved([] { return true; });
    if (type == "802-3-ethernet") {
        auto *v = w.page("Sharing");
        auto *b = PropertySheet::box(v, "Internet Connection Sharing");
        auto *share = PropertySheet::check(b, "Let computers on this cable &use this computer's Internet connection", now["ipv4.method"] == "shared");
        b->addWidget(label("This computer gives them their addresses. It needs a second connection that leads to the Internet, for example a wireless one."));
        v->addStretch(1);
        w.whenSaved([=] {
            if (share->isChecked() != (now["ipv4.method"] == "shared"))
                (*change)["ipv4.method"] = share->isChecked() ? "shared" : "auto";
            return true;
        });
    }
    QObject::connect(&w, &PropertySheet::applied, &w, [=] {
        if (const auto x = change->take("remove"); !x.isEmpty())
            runLater(qApp, "nmcli", {"connection", "modify", "uuid", uuid, "remove", x});
        if (change->isEmpty())
            return;
        save(window, uuid, *change, device, then);
        change->clear();
    });
    w.setFixedWidth(410);
    w.exec();
}

// ---------------------------------------------------------------- Network Connections

/// Three lines beside a big picture
class Tile : public QStyledItemDelegate
{
public:
    enum { State = Qt::UserRole + 1, Product, Off };
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override { return {262, 66}; }
    void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &i) const override
    {
        auto o = option;
        initStyleOption(&o, i);
        const auto text = o.text;
        const auto pic = o.icon;
        o.text.clear(), o.icon = {};
        const auto *w = o.widget;
        w->style()->drawControl(QStyle::CE_ItemViewItem, &o, p, w);
        const QRect at(o.rect.x() + 8, o.rect.y() + 9, 48, 48);
        const bool off = i.data(Off).toBool();
        pic.paint(p, at, Qt::AlignCenter, off ? QIcon::Disabled : QIcon::Normal);
        if (off)
            icon("dialog-error").paint(p, QRect(at.right() - 20, at.bottom() - 20, 20, 20));
        const QFontMetrics m(o.font);
        const int x = at.right() + 9, room = o.rect.right() - 6 - x, top = o.rect.y() + (o.rect.height() - 3 * m.height()) / 2;
        const QString lines[] = {text, i.data(State).toString(), i.data(Product).toString()};
        for (int k = 0; k < 3; ++k) {
            p->setPen(k ? QColor(0x6d6d6d) : o.palette.color(QPalette::Text));
            p->drawText(QRect(x, top + k * m.height(), room, m.height()), Qt::AlignLeft | Qt::AlignVCenter, m.elidedText(lines[k], Qt::ElideRight, room));
        }
    }
};

class ConnectionsPage : public PageView
{
public:
    explicit ConnectionsPage(Panel *panel) : PageView(panel)
    {
        tabs = false;
        pane = false;
        search = "Search Network Connections";
        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(0);
        auto *bar = new CommandBar;
        auto *menu = new QMenu(this);
        const auto action = [&](const QString &name, std::function<void()> f) {
            auto *a = new QAction(name, this);
            connect(a, &QAction::triggered, this, [f = std::move(f)] { f(); });
            return a;
        };
        m_make = action("&New Connection...", [] { run("lin09-connect"); });
        m_connect = action("C&onnect", [this] { connectOrNot(); });
        m_enable = action("Disa&ble this network device", [this] { enable(); });
        m_repair = action("Dia&gnose this connection", [] { run("lin09-troubleshoot", {"internet"}); });
        m_rename = action("Rena&me this connection", [this] { rename(); });
        m_status = action("View stat&us of this connection", [this] { status(); });
        m_delete = action("&Delete this connection", [this] { remove(); });
        m_change = action("Change settings of this connection", [this] { change(); });
        menu->addAction(m_make);
        menu->addSeparator();
        for (auto *a : {m_connect, m_enable, m_status, m_repair, m_rename, m_delete, m_change})
            menu->addAction(a);
        bar->addMenu("Organize", menu);
        bar->add(m_make);
        for (auto *a : {m_connect, m_enable, m_repair, m_rename, m_status, m_delete, m_change})
            bar->add(a);
        bar->addStretch();
        bar->addHelp("network");
        v->addWidget(bar);
        m_list = new QListWidget;
        m_list->setFrameShape(QFrame::NoFrame);
        m_list->setViewMode(QListView::IconMode);
        m_list->setMovement(QListView::Static);
        m_list->setResizeMode(QListView::Adjust);
        m_list->setSpacing(4);
        m_list->setIconSize({48, 48});
        m_list->setItemDelegate(new Tile(m_list));
        m_list->setMouseTracking(true);
        m_list->setContextMenuPolicy(Qt::CustomContextMenu);
        m_none = label("There are no network adapters in this computer, or the network service is not running.");
        m_none->setContentsMargins(20, 16, 20, 16);
        v->addWidget(m_none);
        v->addWidget(m_list, 1);
        connect(m_list, &QListWidget::itemSelectionChanged, this, &ConnectionsPage::selected);
        connect(m_list, &QListWidget::itemActivated, this, [this] { status(); });
        connect(m_list, &QListWidget::customContextMenuRequested, this, [this](const QPoint &at) {
            QMenu m;
            if (m_list->itemAt(at)) {
                for (auto *a : {m_enable, m_connect, m_status, m_repair})
                    if (a->isEnabled())
                        m.addAction(a);
                m.setDefaultAction(m_status->isEnabled() ? m_status : m_connect);
                m.addSeparator();
                for (auto *a : {m_delete, m_rename, m_change})
                    if (a->isEnabled())
                        m.addAction(a);
            } else
                m.addAction(m_make);
            m.exec(m_list->viewport()->mapToGlobal(at));
        });
        setFocusProxy(m_list);
        selected();
        fill();
        auto *t = new QTimer(this);
        connect(t, &QTimer::timeout, this, &ConnectionsPage::fill);
        t->start(2500);
    }
    void filter(const QString &words) override
    {
        for (int i = 0; i < m_list->count(); ++i)
            m_list->item(i)->setHidden(!m_list->item(i)->text().contains(words, Qt::CaseInsensitive));
    }

private:
    void fill()
    {
        const auto all = items();
        if (all == m_all && m_list->count() == all.size())
            return;
        const auto was = one() ? one()->key() : QString();
        m_all = all;
        m_list->clear();
        QHash<QString, int> count;
        for (const auto &x : m_all) {
            auto *i = new QListWidgetItem(icon(x.icon(), "network-wired"), nameOf(x, ++count[x.type]), m_list);
            i->setData(Tile::State, x.stateText());
            i->setData(Tile::Product, x.product);
            i->setData(Tile::Off, !x.on() && !x.busy());
            i->setToolTip(i->text() + "\n" + x.stateText() + "\n" + x.product);
            if (x.key() == was)
                m_list->setCurrentItem(i);
        }
        m_none->setVisible(m_all.isEmpty());
        selected();
    }
    const Item *one() const { return m_list->currentRow() >= 0 && m_list->currentRow() < m_all.size() && !m_list->selectedItems().isEmpty() ? &m_all[m_list->currentRow()] : nullptr; }
    void selected()
    {
        const auto *x = one();
        const bool there = x, line = there && x->virtualOne();
        m_connect->setText(line && (x->on() || x->busy()) ? "Disc&onnect" : "C&onnect");
        m_enable->setText(there && x->disabled() ? "Ena&ble this network device" : "Disa&ble this network device");
        m_connect->setEnabled(line || (there && x->type == "wifi" && !x->disabled()));
        m_enable->setEnabled(there && !line);
        m_status->setEnabled(there && x->on());
        m_repair->setEnabled(there && !x->on() && !x->disabled());
        m_rename->setEnabled(there);
        m_delete->setEnabled(line);
        m_change->setEnabled(there && !x->uuid.isEmpty());
        for (auto *a : {m_connect, m_enable, m_repair, m_rename, m_status, m_delete, m_change})
            a->setVisible(a->isEnabled());
    }
    void ask(const QStringList &args, const QString &what)
    {
        QApplication::setOverrideCursor(Qt::BusyCursor);
        const QPointer<ConnectionsPage> self = this;
        runLater(qApp, "nmcli", args, [self, what](int code, const QString &out) {
            QApplication::restoreOverrideCursor();
            if (!self)
                return;
            if (code)
                error(self->m_panel, "Network Connections", what, Nmcli::plain(out));
            self->fill();
        });
    }
    void connectOrNot()
    {
        const auto x = *one();
        if (x.type == "wifi") // the list of networks is in the window of the tray
            return void(run("lin09-connect", {"join"}));
        ask({"--wait", "45", "connection", x.on() || x.busy() ? "down" : "up", "uuid", x.uuid}, x.on() ? "The connection could not be ended" : "Lin09 can't connect to " + x.profile);
    }
    void enable()
    {
        const auto x = *one();
        const bool on = x.disabled();
        if (x.type == "wifi")
            return ask({"radio", "wifi", on ? "on" : "off"}, "The network device could not be changed");
        ask({"device", "set", x.device, "managed", on ? "yes" : "no"}, "The network device could not be changed");
    }
    void rename()
    {
        const auto x = *one();
        Dialog d(m_panel, "Rename");
        auto *e = new QLineEdit(m_list->currentItem()->text());
        e->selectAll();
        d.body()->addWidget(PropertySheet::caption("&Name of this connection:", e));
        d.body()->addWidget(e);
        auto *ok = d.addButton("OK", true);
        d.addButton("Cancel");
        connect(e, &QLineEdit::textChanged, ok, [ok](const QString &t) { ok->setEnabled(!t.trimmed().isEmpty()); });
        d.setMinimumWidth(360);
        if (d.choose() != 0)
            return;
        const auto name = e->text().trimmed();
        if (x.virtualOne())
            return ask({"connection", "modify", "uuid", x.uuid, "connection.id", name}, "The connection could not be renamed");
        auto c = App::config("Adapters");
        c.writeEntry(x.device, name == x.kind() ? QString() : name);
        c.sync();
        m_all.clear();
        fill();
    }
    void remove()
    {
        const auto x = *one();
        if (Lin09::ask(m_panel, "Network Connections", "Are you sure you want to delete the connection " + x.profile + "?", "Its settings and passwords are deleted from this computer.", {"Yes", "No"}, 1) == 0)
            ask({"connection", "delete", "uuid", x.uuid}, "The connection could not be deleted");
    }
    void status()
    {
        const auto *x = one();
        if (!x)
            return;
        if (!x->on())
            return m_connect->isEnabled() ? connectOrNot() : m_change->isEnabled() ? change() : void();
        if (const auto after = showConnectionStatus(m_panel, x->uuid); after == "properties")
            change();
        fill();
    }
    void change()
    {
        const auto x = *one();
        const QPointer<ConnectionsPage> self = this;
        properties(m_panel, x.uuid, x.type == "wifi" ? x.profile : m_list->currentItem()->text(), x.product, x.icon(), x.device, [self] {
            if (self)
                self->fill();
        });
    }

    QListWidget *m_list;
    QLabel *m_none;
    QList<Item> m_all;
    QAction *m_make, *m_connect, *m_enable, *m_repair, *m_rename, *m_status, *m_delete, *m_change;
};

// ---------------------------------------------------------------- Manage Wireless Networks

class WirelessPage : public PageView
{
public:
    explicit WirelessPage(Panel *panel) : PageView(panel)
    {
        tabs = false;
        pane = false;
        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(0);
        auto *top = new QVBoxLayout;
        top->setContentsMargins(22, 14, 22, 10);
        top->addWidget(label("Manage wireless networks that this computer uses", 1.32, blue()));
        top->addWidget(label("Lin09 tries to connect to these networks in the order listed below."));
        v->addLayout(top);
        auto *bar = new CommandBar;
        const auto action = [&](const QString &name, std::function<void()> f) {
            auto *a = new QAction(name, this);
            connect(a, &QAction::triggered, this, [f = std::move(f)] { f(); });
            bar->add(a);
            return a;
        };
        action("Add", [] { run("lin09-connect", {"wifi"}); });
        m_remove = action("Remove", [this] { remove(); });
        m_up = action("Move up", [this] { move(-1); });
        m_down = action("Move down", [this] { move(1); });
        m_change = action("Properties", [this] { change(); });
        action("Network and Sharing Center", [this] { m_panel->go("network"); });
        bar->addStretch();
        bar->addHelp("network");
        v->addWidget(bar);
        m_list = new QTreeWidget;
        m_list->setFrameShape(QFrame::NoFrame);
        m_list->setRootIsDecorated(false);
        m_list->setHeaderLabels({"Network", "Security", "Type", "Mode"});
        m_list->header()->resizeSection(0, 280), m_list->header()->resizeSection(1, 200), m_list->header()->resizeSection(2, 160);
        m_list->setIconSize({24, 24});
        m_list->setContextMenuPolicy(Qt::CustomContextMenu);
        v->addWidget(m_list, 1);
        connect(m_list, &QTreeWidget::itemSelectionChanged, this, &WirelessPage::selected);
        connect(m_list, &QTreeWidget::itemActivated, this, [this] { change(); });
        connect(m_list, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint &at) {
            if (!m_list->itemAt(at))
                return;
            QMenu m;
            m.addAction(m_change);
            m.setDefaultAction(m_change);
            m.addSeparator();
            m.addActions({m_remove, m_up, m_down});
            m.exec(m_list->viewport()->mapToGlobal(at));
        });
        setFocusProxy(m_list);
        fill();
        auto *t = new QTimer(this);
        connect(t, &QTimer::timeout, this, &WirelessPage::fill);
        t->start(4000);
    }

private:
    struct Net {
        QString name, uuid, security;
        int rank;
        bool self, hotspot;
        qint64 used;
        bool operator==(const Net &) const = default;
    };
    void fill()
    {
        QList<Net> all;
        for (const auto &r : Nmcli::rows("NAME,UUID,TYPE,AUTOCONNECT,AUTOCONNECT-PRIORITY,TIMESTAMP", {"connection", "show"}))
            if (r.size() > 5 && r[2] == "802-11-wireless") {
                if (!m_known.contains(r[1])) {
                    const auto c = Nmcli::connection(r[1]);
                    m_known[r[1]] = {c["802-11-wireless-security.key-mgmt"], c["802-11-wireless.mode"]};
                }
                all << Net{r[0], r[1], m_known[r[1]].first, r[4].toInt(), r[3] == "yes", m_known[r[1]].second == "ap", r[5].toLongLong()};
            }
        std::stable_sort(all.begin(), all.end(), [](const Net &a, const Net &b) { return a.rank != b.rank ? a.rank > b.rank : a.used > b.used; });
        if (all == m_all && m_filled)
            return;
        m_filled = true;
        m_all = all;
        const auto was = current();
        m_list->clear();
        for (const auto &n : m_all) {
            auto *i = new QTreeWidgetItem(m_list, {n.name, "Security: " + securityName(n.security), n.hotspot ? "Hotspot" : "Any supported", n.self ? "Automatically connect" : "Manually connect"});
            i->setIcon(0, icon("lin09-wifi"));
            i->setData(0, Qt::UserRole, n.uuid);
            if (n.uuid == was)
                m_list->setCurrentItem(i);
        }
        if (m_all.isEmpty()) {
            auto *i = new QTreeWidgetItem(m_list, {"No wireless networks have been saved on this computer."});
            i->setFlags(Qt::NoItemFlags);
            i->setFirstColumnSpanned(true);
        }
        selected();
    }
    QString current() const { return m_list->currentItem() ? m_list->currentItem()->data(0, Qt::UserRole).toString() : m_keep; }
    int row() const { return m_list->selectedItems().isEmpty() ? -1 : m_list->indexOfTopLevelItem(m_list->currentItem()); }
    void selected()
    {
        const int r = row();
        const bool one = r >= 0 && r < m_all.size();
        m_remove->setEnabled(one), m_change->setEnabled(one), m_up->setEnabled(one && r > 0), m_down->setEnabled(one && r < m_all.size() - 1);
    }
    /// The first of the list has the highest priority
    void move(int by)
    {
        auto l = m_all;
        l.move(row(), row() + by);
        m_list->setEnabled(false);
        const auto left = std::make_shared<int>(l.size());
        for (int i = 0; i < l.size(); ++i)
            runLater(this, "nmcli", {"connection", "modify", "uuid", l[i].uuid, "connection.autoconnect-priority", QString::number(l.size() - i)}, [this, left](int, const QString &) {
                if (--*left == 0)
                    m_list->setEnabled(true), fill();
            });
    }
    void remove()
    {
        const auto n = m_all[row()];
        if (ask(m_panel, "Manage Wireless Networks", "Do you want to remove the network \"" + n.name + "\"?", "If you remove it, you may not be able to connect to it automatically any more. Lin09 forgets its security key.", {"Yes", "No"}, 0) == 0)
            runLater(this, "nmcli", {"connection", "delete", "uuid", n.uuid}, [this](int code, const QString &out) {
                if (code)
                    error(m_panel, "Manage Wireless Networks", "The network could not be removed", Nmcli::plain(out));
                fill();
            });
    }
    void change()
    {
        const int r = row();
        if (r < 0 || r >= m_all.size())
            return;
        const auto n = m_all[r];
        QString device;
        for (const auto &x : items())
            if (x.uuid == n.uuid)
                device = x.device;
        const QPointer<WirelessPage> self = this;
        properties(m_panel, n.uuid, n.name, "Wireless network", "lin09-wifi", device, [self, id = n.uuid] {
            if (self)
                self->m_known.remove(id), self->m_filled = false, self->fill();
        });
    }

    QTreeWidget *m_list;
    QAction *m_remove, *m_up, *m_down, *m_change;
    QList<Net> m_all;
    QHash<QString, QPair<QString, QString>> m_known; ///< security and mode, which take a question each
    QString m_keep;
    bool m_filled = false;
};
}

void showConnectionProperties(Panel *panel, const QString &uuid)
{
    QHash<QString, int> count;
    for (const auto &x : items()) {
        const auto name = nameOf(x, ++count[x.type]);
        if (x.uuid == uuid)
            return properties(panel, uuid, x.type == "wifi" ? x.profile : name, x.product, x.icon(), x.device, [] {});
    }
}
PageView *connectionsPage(Panel *panel, const QString &args)
{
    auto *p = new ConnectionsPage(panel);
    if (!args.isEmpty()) // the network window near the clock asks for the properties of one connection
        QTimer::singleShot(200, p, [panel, args] { showConnectionProperties(panel, args); });
    return p;
}
PageView *wirelessPage(Panel *panel, const QString &) { return new WirelessPage(panel); }
