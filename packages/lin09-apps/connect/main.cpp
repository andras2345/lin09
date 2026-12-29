// SPDX-License-Identifier: GPL-2.0-or-later
// "Set Up a Connection or Network": lin09-connect [join|wifi|vpn|broadband|hotspot]. Each word opens the page for one of
// the choices; without one, the first page asks. nmcli does the work.
#include "app.h"
#include "dialogs.h"
#include "nmcli.h"
#include "propertysheet.h"
#include "wizard.h"
#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QGridLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QPushButton>
#include <QRandomGenerator>
#include <QStyledItemDelegate>
#include <QTimer>

using namespace Lin09;

namespace
{
struct Net {
    QString name, security;
    int strength;
    bool now;
};

/// The networks in range, each name once with its strongest sender
QList<Net> inRange()
{
    QList<Net> all;
    for (const auto &r : Nmcli::rows("IN-USE,SSID,SIGNAL,SECURITY", {"device", "wifi", "list", "--rescan", "no"})) {
        if (r.size() < 4 || r[1].isEmpty())
            continue;
        const Net n{r[1], r[3], r[2].toInt(), r[0] == "*"};
        const auto old = std::find_if(all.begin(), all.end(), [&](const Net &x) { return x.name == n.name; });
        if (old == all.end())
            all << n;
        else
            old->strength = qMax(old->strength, n.strength), old->now |= n.now;
    }
    std::stable_sort(all.begin(), all.end(), [](const Net &a, const Net &b) { return a.now != b.now ? a.now : a.strength > b.strength; });
    return all;
}

class NetDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override { return {200, 34}; }
    void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &i) const override
    {
        auto o = option;
        initStyleOption(&o, i);
        const auto text = o.text;
        const auto pic = o.icon;
        o.text.clear(), o.icon = {};
        o.widget->style()->drawControl(QStyle::CE_ItemViewItem, &o, p, o.widget);
        pic.paint(p, QRect(o.rect.right() - 36, o.rect.y() + 5, 24, 24));
        p->setPen(o.palette.color(QPalette::Text));
        p->drawText(o.rect.adjusted(12, 0, -230, 0), Qt::AlignVCenter, QFontMetrics(o.font).elidedText(text, Qt::ElideRight, o.rect.width() - 242));
        p->setPen(QColor(0x6d6d6d));
        p->drawText(o.rect.adjusted(0, 0, -46, 0), Qt::AlignVCenter | Qt::AlignRight, i.data(Qt::UserRole).toString());
    }
};

class Connect : public Wizard
{
public:
    Connect() : Wizard("Set Up a Connection or Network", icon("lin09-connections", "network-wired"))
    {
        resize(610, 480);
    }
    void start(const QString &what)
    {
        m_single = !what.isEmpty();
        what == "join" ? join() : what == "wifi" ? manual() : what == "vpn" ? vpn() : what == "broadband" ? broadband() : what == "hotspot" ? hotspot() : options();
    }

private:
    void back(std::function<void()> f)
    {
        if (!m_single)
            setBack(std::move(f));
    }
    void cancelButton() { addButton("Cancel", [this] { close(); }); }
    /// Names on the left, fields on the right
    static QGridLayout *form(QVBoxLayout *in)
    {
        auto *g = new QGridLayout;
        g->setHorizontalSpacing(16), g->setVerticalSpacing(9);
        g->setColumnMinimumWidth(0, 130), g->setColumnStretch(1, 1);
        g->setContentsMargins(0, 8, 60, 0);
        in->addLayout(g);
        return g;
    }
    static void field(QGridLayout *g, const QString &name, QWidget *w)
    {
        const int r = g->rowCount();
        g->addWidget(PropertySheet::caption(name, w), r, 0), g->addWidget(w, r, 1);
    }
    static QCheckBox *characters(QGridLayout *g, QLineEdit *of)
    {
        of->setEchoMode(QLineEdit::Password);
        auto *c = new QCheckBox("&Hide characters");
        c->setChecked(true);
        connect(c, &QCheckBox::toggled, of, [of](bool on) { of->setEchoMode(on ? QLineEdit::Password : QLineEdit::Normal); });
        g->addWidget(c, g->rowCount(), 1);
        return c;
    }

    void options()
    {
        auto *v = page("Choose a connection option");
        auto *l = new QListWidget;
        l->setIconSize({40, 40});
        l->setSpacing(1);
        struct Choice {
            const char *pic, *title, *text;
            void (Connect::*go)();
        };
        static const Choice all[] = {
            {"lin09-wifi", "Connect to the Internet", "Connect to a wireless network in range.", &Connect::join},
            {"lin09-connections", "Set up a broadband connection", "Sign in with the user name and password of your Internet provider (PPPoE).", &Connect::broadband},
            {"lin09-network-home", "Manually connect to a wireless network", "Connect to a hidden network or create a new wireless profile.", &Connect::manual},
            {"lin09-network-work", "Connect to a workplace", "Set up a VPN connection to your workplace.", &Connect::vpn},
            {"lin09-network-public", "Share this computer's Internet connection", "Set up a wireless hotspot for phones and other computers.", &Connect::hotspot},
        };
        for (const auto &c : all) {
            auto *i = new QListWidgetItem(icon(c.pic, "network-wired"), QString(c.title) + "\n" + c.text, l);
            i->setSizeHint({0, 52});
        }
        l->setCurrentRow(0);
        v->addWidget(l, 1);
        const auto next = [this, l] { (this->*all[l->currentRow()].go)(); };
        connect(l, &QListWidget::itemActivated, this, next);
        addButton("&Next", next, true);
        cancelButton();
        l->setFocus();
    }

    // ---- wireless networks in range
    void join()
    {
        auto *v = page("Choose a wireless network", "These networks are in range of your computer.");
        back([this] { options(); });
        auto *l = new QListWidget;
        l->setItemDelegate(new NetDelegate(l));
        l->setIconSize({24, 24});
        v->addWidget(l, 1);
        auto *none = label({});
        v->addWidget(none);
        auto *again = new Lin09::Link("Look for networks again", nullptr);
        again->wrap = false;
        v->addWidget(again, 0, Qt::AlignLeft);
        auto *next = addButton("&Connect", [this, l] {
            if (const auto *i = l->currentItem()) {
                if (i->data(Qt::UserRole + 1).toBool())
                    close();
                else
                    enter(i->text(), i->data(Qt::UserRole + 2).toString());
            }
        }, true);
        cancelButton();
        next->setEnabled(false);
        const auto fill = [l, none] {
            const auto was = l->currentItem() ? l->currentItem()->text() : QString();
            l->clear();
            for (const auto &n : inRange()) {
                auto *i = new QListWidgetItem(icon(QString("network-wireless-connected-%1").arg(qBound(20, (n.strength + 19) / 20 * 20, 100)), "lin09-wifi"), n.name, l);
                i->setData(Qt::UserRole, n.now ? QStringLiteral("Connected") : n.security.isEmpty() ? QStringLiteral("Not secured") : QString());
                i->setData(Qt::UserRole + 1, n.now), i->setData(Qt::UserRole + 2, n.security);
                i->setToolTip("Name: " + n.name + "\nSignal Strength: " + (n.strength > 75 ? "Excellent" : n.strength > 50 ? "Good" : n.strength > 25 ? "Fair" : "Weak") + "\nSecurity Type: " + (n.security.isEmpty() ? "Unsecured" : n.security));
                if (n.name == was)
                    l->setCurrentItem(i);
            }
            const bool on = output("nmcli", {"radio", "wifi"}).trimmed() == "enabled", device = output("nmcli", {"-t", "-f", "TYPE", "device"}).contains("wifi\n");
            none->setText(l->count() ? QString() : !device ? "This computer has no wireless network adapter, or it has no driver." : !on ? "Wireless networks are turned off. Turn them on in Network Connections." : "No networks were found.");
        };
        connect(l, &QListWidget::currentItemChanged, next, [next](QListWidgetItem *i) {
            next->setEnabled(i);
            next->setText(i && i->data(Qt::UserRole + 1).toBool() ? "&Close" : "&Connect");
        });
        connect(l, &QListWidget::itemActivated, next, &QPushButton::click);
        const QPointer<QListWidget> there = l;
        const auto scan = [this, there, fill] {
            runLater(this, "nmcli", {"device", "wifi", "rescan"}, [this, there, fill](int, const QString &) {
                QTimer::singleShot(2500, this, [there, fill] {
                    if (there)
                        fill();
                });
            });
        };
        connect(again, &QAbstractButton::clicked, this, scan);
        fill();
        scan();
        l->setFocus();
    }
    void enter(const QString &name, const QString &security)
    {
        // a network that was used before has everything it needs
        for (const auto &r : Nmcli::rows("NAME,UUID,TYPE", {"connection", "show"}))
            if (r.size() > 2 && r[0] == name && r[2] == "802-11-wireless")
                return work("Connecting to " + name + "...", {"--wait", "45", "connection", "up", "uuid", r[1]}, [this] { done("You have successfully connected to the Internet", {}); }, [this, name, security, id = r[1]] { key(name, security, id); });
        if (security.isEmpty())
            return connectTo(name, {});
        if (security.contains("802.1X")) {
            run("lin09-controlpanel", {"kcm:kcm_networkmanagement"});
            return void(close());
        }
        key(name, security, {});
    }
    void key(const QString &name, const QString &security, const QString &old)
    {
        auto *v = page("Type the network security key", "The network \"" + name + "\" is protected (" + security + "). The person who set it up can give you the key. It is often printed on the router.");
        setBack([this] { join(); });
        auto *g = form(v);
        auto *k = new QLineEdit;
        field(g, "Security &key:", k);
        characters(g, k);
        v->addStretch(1);
        auto *next = addButton("&Connect", [this, name, k, old] {
            if (!old.isEmpty())
                output("nmcli", {"connection", "delete", "uuid", old});
            connectTo(name, k->text());
        }, true);
        cancelButton();
        const auto check = [=] { next->setEnabled(security.contains("WEP") ? k->text().size() >= 5 : k->text().size() >= 8); };
        connect(k, &QLineEdit::textChanged, next, check);
        check();
        k->setFocus();
    }
    void connectTo(const QString &name, const QString &secret)
    {
        QStringList args{"--wait", "45", "device", "wifi", "connect", name};
        if (!secret.isEmpty())
            args << "password" << secret;
        work("Connecting to " + name + "...", args, [this] { done("You have successfully connected to the Internet", {}); }, [this] { join(); });
    }

    // ---- a wireless network by hand
    void manual()
    {
        auto *v = page("Enter information for the wireless network you want to add");
        back([this] { options(); });
        auto *g = form(v);
        auto *name = new QLineEdit, *secret = new QLineEdit;
        auto *kind = new QComboBox;
        for (const auto &[k, t] : {std::pair{"wpa-psk", "WPA2-Personal"}, {"sae", "WPA3-Personal"}, {"", "No authentication (Open)"}})
            kind->addItem(t, QString(k));
        field(g, "N&etwork name:", name), field(g, "&Security type:", kind), field(g, "Se&curity key:", secret);
        auto *hide = characters(g, secret);
        v->addSpacing(8);
        auto *self = PropertySheet::check(v, "Start &this connection automatically", true);
        auto *hidden = PropertySheet::check(v, "C&onnect even if the network is not broadcasting", false);
        v->addWidget(label("Warning: If you select this option, your computer's privacy might be at risk, because it asks for this network everywhere."));
        v->addStretch(1);
        auto *next = addButton("&Next", [=, this] {
            QStringList args{"connection", "add", "type", "wifi", "con-name", name->text().trimmed(), "ssid", name->text().trimmed(), "connection.autoconnect", self->isChecked() ? "yes" : "no", "802-11-wireless.hidden", hidden->isChecked() ? "yes" : "no"};
            if (const auto k = kind->currentData().toString(); !k.isEmpty())
                args << "wifi-sec.key-mgmt" << k << "wifi-sec.psk" << secret->text();
            work("Adding " + name->text().trimmed() + "...", args, [this, n = name->text().trimmed()] { done("Successfully added " + n, "Lin09 connects to it as soon as it is in range."); }, [this] { manual(); });
        }, true);
        cancelButton();
        const auto check = [=] {
            const bool open = kind->currentData().toString().isEmpty();
            secret->setEnabled(!open), hide->setEnabled(!open);
            next->setEnabled(!name->text().trimmed().isEmpty() && (open || (secret->text().size() >= 8 && secret->text().size() <= 63)));
        };
        connect(name, &QLineEdit::textChanged, next, check), connect(secret, &QLineEdit::textChanged, next, check), connect(kind, &QComboBox::currentIndexChanged, next, check);
        check();
        name->setFocus();
    }

    // ---- VPN
    void vpn()
    {
        auto *v = page("How do you want to connect?", "Your workplace or your VPN provider can tell you which kind of connection it uses.");
        back([this] { options(); });
        auto *file = new CommandLink("Use a file from my provider", "For OpenVPN (.ovpn) and WireGuard (.conf). The file contains all settings.", nullptr, icon("document-open"));
        auto *typed = new CommandLink("Enter the address myself", "For L2TP/IPsec, PPTP, IPsec (IKEv2), Cisco AnyConnect and similar connections.", nullptr, icon("lin09-network-work", "network-vpn"));
        v->addWidget(file), v->addWidget(typed);
        v->addStretch(1);
        connect(file, &QAbstractButton::clicked, this, [this] {
            const auto f = QFileDialog::getOpenFileName(this, "Choose the file of your VPN provider", QStandardPaths::writableLocation(QStandardPaths::DownloadLocation), "VPN files (*.ovpn *.conf);;All files (*)");
            if (f.isEmpty())
                return;
            QFile in(f);
            const bool wire = in.open(QIODevice::ReadOnly) && in.readAll().contains("[Interface]");
            work("Reading " + QFileInfo(f).fileName() + "...", {"connection", "import", "type", wire ? "wireguard" : "openvpn", "file", f}, [this] { done("The connection to your workplace is ready to use", "You find it in the network window near the clock and in Network Connections."); }, [this] { vpn(); });
        });
        connect(typed, &QAbstractButton::clicked, this, [this] { vpnAddress(); });
        cancelButton();
        file->setFocus();
    }
    void vpnAddress()
    {
        auto *v = page("Type the Internet address to connect to", "Your network administrator can give you this address.");
        setBack([this] { vpn(); });
        auto *g = form(v);
        auto *address = new QLineEdit, *name = new QLineEdit("VPN Connection"), *user = new QLineEdit, *secret = new QLineEdit, *group = new QLineEdit;
        address->setPlaceholderText("Example: vpn.contoso.com or 157.54.0.1");
        auto *kind = new QComboBox;
        // what is not installed is not offered
        for (const auto &[service, t] : {std::pair{"l2tp", "L2TP/IPsec"}, {"pptp", "Point to Point Tunneling Protocol (PPTP)"}, {"libreswan", "IPsec (IKEv2, Cisco)"}, {"openconnect", "Cisco AnyConnect and compatible"}})
            if (QFile::exists(QString("/usr/lib/NetworkManager/VPN/nm-%1-service.name").arg(service)))
                kind->addItem(t, QString(service));
        field(g, "&Internet address:", address), field(g, "D&estination name:", name), field(g, "&Type of VPN:", kind);
        field(g, "&User name:", user), field(g, "&Password:", secret);
        characters(g, secret);
        field(g, "Pre-shared &key:", group);
        auto *groupName = g->itemAtPosition(g->rowCount() - 1, 0)->widget();
        group->setEchoMode(QLineEdit::Password);
        v->addStretch(1);
        auto *next = addButton("C&reate", [=, this] {
            const auto k = kind->currentData().toString(), at = address->text().trimmed(), person = user->text().trimmed();
            QStringList data;
            if (k == "l2tp") {
                data << "gateway=" + at << "user=" + person;
                if (!group->text().isEmpty())
                    data << "ipsec-enabled=yes" << "ipsec-psk=0s" + group->text().toUtf8().toBase64();
            } else if (k == "pptp")
                data << "gateway=" + at << "user=" + person << "require-mppe=yes" << "refuse-eap=yes" << "refuse-pap=yes" << "refuse-chap=yes";
            else if (k == "libreswan") {
                data << "right=" + at << "leftusername=" + person;
                if (!group->text().isEmpty())
                    data << "authby=secret" << "pskinputmodes=save";
            } else
                data << "gateway=" + at << "protocol=anyconnect" << "authtype=password";
            QStringList args{"connection", "add", "type", "vpn", "vpn-type", k, "con-name", name->text().trimmed(), "ifname", "*", "connection.autoconnect", "no", "vpn.user-name", person, "vpn.data", data.join(", ")};
            QStringList secrets;
            if (!secret->text().isEmpty() && k != "openconnect")
                secrets << (k == "libreswan" ? "xauthpassword=" : "password=") + secret->text();
            if (k == "libreswan" && !group->text().isEmpty())
                secrets << "pskvalue=" + group->text();
            if (!secrets.isEmpty())
                args << "vpn.secrets" << secrets.join(", ");
            work("Creating " + name->text().trimmed() + "...", args, [this, n = name->text().trimmed()] {
                done("The connection is ready to use", "To connect to " + n + ", click the network sign near the clock, and then click the connection.");
            }, [this] { vpnAddress(); });
        }, true);
        cancelButton();
        const auto check = [=] {
            const auto k = kind->currentData().toString();
            const bool shared = k == "l2tp" || k == "libreswan";
            group->setVisible(shared), groupName->setVisible(shared);
            secret->setEnabled(k != "openconnect");
            next->setEnabled(!address->text().trimmed().isEmpty() && !name->text().trimmed().isEmpty() && kind->count());
        };
        connect(address, &QLineEdit::textChanged, next, check), connect(name, &QLineEdit::textChanged, next, check), connect(kind, &QComboBox::currentIndexChanged, next, check);
        check();
        address->setFocus();
    }

    // ---- the Internet provider asks for a name and a password
    void broadband()
    {
        auto *v = page("Type the information from your Internet service provider (ISP)", "Most routers do this by themselves. You only need it when a cable goes from this computer straight to the modem.");
        back([this] { options(); });
        auto *g = form(v);
        auto *user = new QLineEdit, *secret = new QLineEdit, *name = new QLineEdit("Broadband Connection");
        user->setPlaceholderText("Name your ISP gave you"), secret->setPlaceholderText("Password your ISP gave you");
        field(g, "&User name:", user), field(g, "&Password:", secret);
        characters(g, secret);
        field(g, "Connection &name:", name);
        auto *port = new QComboBox;
        for (const auto &r : Nmcli::rows("DEVICE,TYPE", {"device"}))
            if (r.size() > 1 && r[1] == "ethernet")
                port->addItem(r[0]);
        if (port->count() > 1)
            field(g, "Network &adapter:", port);
        else
            port->setParent(this), port->hide();
        auto *self = PropertySheet::check(v, "Connect automatically when Lin09 starts", true);
        if (!port->count())
            v->addWidget(label("This computer has no adapter for a network cable."));
        v->addStretch(1);
        auto *next = addButton("C&onnect", [=, this] {
            work("Connecting through " + name->text().trimmed() + "...", {"connection", "add", "type", "pppoe", "con-name", name->text().trimmed(), "ifname", "ppp0", "pppoe.parent", port->currentText(), "username", user->text().trimmed(), "password", secret->text(), "connection.autoconnect", self->isChecked() ? "yes" : "no"},
                 [this, n = name->text().trimmed()] {
                     work("Connecting through " + n + "...", {"--wait", "45", "connection", "up", "id", n}, [this] { done("You are connected to the Internet", {}); }, [this] { broadband(); });
                 }, [this] { broadband(); });
        }, true);
        cancelButton();
        const auto check = [=] { next->setEnabled(port->count() && !user->text().trimmed().isEmpty() && !name->text().trimmed().isEmpty()); };
        connect(user, &QLineEdit::textChanged, next, check), connect(name, &QLineEdit::textChanged, next, check);
        check();
        user->setFocus();
    }

    // ---- a hotspot
    void hotspot()
    {
        const auto active = Nmcli::rows("NAME,UUID,TYPE,DEVICE", {"connection", "show", "--active"});
        for (const auto &r : active)
            if (r.size() > 2 && r[2] == "802-11-wireless" && Nmcli::connection(r[1]).value("802-11-wireless.mode") == "ap") {
                auto *v = page("The hotspot of this computer is turned on");
                back([this] { options(); });
                auto *g = form(v);
                g->addWidget(label("Network name:"), 0, 0), g->addWidget(label(Nmcli::connection(r[1]).value("802-11-wireless.ssid")), 0, 1);
                auto *s = label(Nmcli::secret(r[1], "802-11-wireless-security.psk"));
                s->setTextInteractionFlags(Qt::TextSelectableByMouse);
                g->addWidget(label("Security key:"), 1, 0), g->addWidget(s, 1, 1);
                v->addStretch(1);
                addButton("&Turn off", [this, id = r[1]] { work("Turning the hotspot off...", {"connection", "down", "uuid", id}, [this] { done("The hotspot is turned off", {}); }, [this] { hotspot(); }); });
                addButton("Close", [this] { close(); }, true);
                return;
            }
        auto *v = page("Give your hotspot a name and choose security options", "Phones and other computers near you can use the Internet connection of this computer through a wireless network that it makes.");
        back([this] { options(); });
        auto *g = form(v);
        auto *name = new QLineEdit(QSysInfo::machineHostName()), *secret = new QLineEdit;
        static const char letters[] = "abcdefghjkmnpqrstuvwxyz23456789";
        QString random;
        for (int i = 0; i < 10; ++i)
            random += letters[QRandomGenerator::system()->bounded(int(sizeof letters) - 1)];
        secret->setText(random);
        field(g, "&Network name:", name), field(g, "Security &key:", secret);
        characters(g, secret)->setChecked(false);
        v->addSpacing(8);
        const bool device = output("nmcli", {"-t", "-f", "TYPE", "device"}).contains("wifi\n");
        v->addWidget(label(device ? "While the hotspot is on, the wireless adapter can't connect to another network. This computer needs a cable, a phone or mobile broadband for its own connection." : "This computer has no wireless network adapter, or it has no driver."));
        v->addStretch(1);
        auto *next = addButton("&Next", [=, this] {
            work("Setting up the " + name->text().trimmed() + " network...", {"--wait", "30", "device", "wifi", "hotspot", "con-name", "Hotspot", "ssid", name->text().trimmed(), "password", secret->text()}, [this, n = name->text().trimmed(), k = secret->text()] {
                done("The " + n + " network is ready to use", "Choose this network on the phone or the other computer.\n\nNetwork name:  " + n + "\nSecurity key:  " + k + "\n\nIt stays on until you turn it off here, or until you connect to another wireless network.");
            }, [this] { hotspot(); });
        }, true);
        cancelButton();
        const auto check = [=] { next->setEnabled(device && !name->text().trimmed().isEmpty() && secret->text().size() >= 8 && secret->text().size() <= 63); };
        connect(name, &QLineEdit::textChanged, next, check), connect(secret, &QLineEdit::textChanged, next, check);
        check();
        name->setFocus();
    }

    // ---- the work, and how it ended
    void work(const QString &what, const QStringList &args, std::function<void()> then, std::function<void()> again)
    {
        workPage(what, "This can take up to a minute.");
        setProgress(.9);
        cancelButton();
        runLater(this, "nmcli", args, [this, then, again](int code, const QString &out) {
            if (!code)
                return then();
            auto *v = page("The connection could not be made", Nmcli::plain(out));
            auto *repair = new CommandLink("Diagnose the problem", "Lin09 looks for the cause and repairs what it can.", nullptr, icon("lin09-troubleshoot"));
            connect(repair, &QAbstractButton::clicked, this, [this] { run("lin09-troubleshoot", {"internet"}), close(); });
            auto *retry = new CommandLink("Try again", "Go back and check what you entered.", nullptr, icon("view-refresh"));
            connect(retry, &QAbstractButton::clicked, this, [again] { again(); });
            v->addWidget(retry), v->addWidget(repair);
            v->addStretch(1);
            cancelButton();
            retry->setFocus();
        });
    }
    void done(const QString &title, const QString &text)
    {
        auto *v = page(title, text);
        v->addStretch(1);
        addButton("&Close", [this] { close(); }, true);
    }

    bool m_single = false;
};
}

int main(int argc, char **argv)
{
    App app(argc, argv, {"connect", "Set Up a Connection or Network", "Wireless networks, VPN, broadband connections and hotspots."});
    auto *w = new Connect; // it is deleted when it is closed
    w->start(app.arguments().value(1));
    w->show();
    return app.exec();
}
