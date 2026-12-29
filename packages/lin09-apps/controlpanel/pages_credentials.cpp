// SPDX-License-Identifier: GPL-2.0-or-later
// Credential Manager: the passwords that programs keep in the vault of the user, which is KDE's wallet
#include "look.h"
#include "pages.h"
#include "system.h"
#include <KConfigGroup>
#include <KSharedConfig>
#include <KWallet>
#include <KZip>
#include <QApplication>
#include <QCheckBox>
#include <QDBusArgument>
#include <QDBusMessage>
#include <QDate>
#include <QDeadlineTimer>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileDialog>
#include <QFormLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QSpinBox>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QTimer>
#include <QVBoxLayout>

using namespace Lin09;
using KWallet::Wallet;

namespace
{
const QString remote = "Lin09 Remote Desktop", wireless = "Network Management", own = "Lin09 Credentials";

/// KWallet gives no answer while it asks the user for the password, so it is asked only once.
QString vaultName()
{
    static const auto name = Wallet::NetworkWallet();
    return name.isEmpty() ? QStringLiteral("kdewallet") : name;
}
QString vaultFolder() { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/kwalletd/"; }
/// Really locks it. KWallet's own closeWallet() only lets go of it, and the next program gets it without the password.
void lockVault()
{
    auto m = QDBusMessage::createMethodCall("org.freedesktop.secrets", "/org/freedesktop/secrets", "org.freedesktop.Secret.Service", "Lock");
    m << QVariant::fromValue(QList<QDBusObjectPath>{QDBusObjectPath("/org/freedesktop/secrets/collection/" + vaultName())});
    QDBusConnection::sessionBus().call(m, QDBus::Block, 5000);
}
bool vaultThere() { return QFileInfo::exists(vaultFolder() + vaultName() + ".kwl"); }

struct Field {
    QString name, key, value;
    bool secret;
};

struct Credential {
    enum Kind { Network, Wireless, Generic } kind;
    QString folder, key;
    Wallet::EntryType type;
    QString name, about;
    int login = 1; ///< the Passwords folder has more than one user in an entry: login, login-2...
};

QString numbered(const QString &key, int n) { return n > 1 ? key + '-' + QString::number(n) : key; }
bool isSecret(const QString &key)
{
    static const QRegularExpression words("pass|psk|secret|token|(?<!user)key|pin\\b", QRegularExpression::CaseInsensitiveOption);
    return key.contains(words);
}

/// "smb-server:-1-realm", as KDE's programs write it
struct Place {
    QString scheme, user, host, realm;
    int port = -1;
    static Place read(const QString &key)
    {
        static const QRegularExpression form("^([a-z][a-z0-9+.]*)-(?:([^@]*)@)?(.*?)(?::(-?\\d+))?(?:-(.*))?$");
        const auto m = form.match(key);
        if (!m.hasMatch())
            return {{}, {}, key, {}, -1};
        return {m.captured(1), m.captured(2), m.captured(3), m.captured(5), m.captured(4).isEmpty() ? -1 : m.captured(4).toInt()};
    }
    QString about() const
    {
        static const QHash<QString, QString> names{{"smb", "Shared folder"}, {"ftp", "FTP server"}, {"ftps", "FTP server"}, {"sftp", "SSH server"}, {"fish", "SSH server"}, {"webdav", "Web folder"}, {"webdavs", "Web folder"}, {"http", "Website"}, {"https", "Website"}};
        return names.value(scheme, "Server");
    }
    QString address() const { return scheme == "smb" ? "\\\\" + host : (scheme.isEmpty() ? QString() : scheme + "://") + host + (port > 0 ? ':' + QString::number(port) : QString()); }
};

/// The names of the connections that NetworkManager knows
QHash<QString, QString> connectionNames()
{
    QHash<QString, QString> names;
    const Bus nm{"org.freedesktop.NetworkManager", "/org/freedesktop/NetworkManager/Settings"};
    if (!nm.there())
        return names;
    for (const auto &p : qdbus_cast<QList<QDBusObjectPath>>(nm.get("org.freedesktop.NetworkManager.Settings", "Connections"))) {
        const auto r = Bus{nm.service, p.path()}.ask("org.freedesktop.NetworkManager.Settings.Connection", "GetSettings", {}, 2000);
        const auto c = qdbus_cast<QMap<QString, QVariantMap>>(r)["connection"];
        names[c["uuid"].toString()] = c["id"].toString();
    }
    return names;
}

/// Everything in the open vault
QList<Credential> readAll(Wallet *w)
{
    QList<Credential> all;
    QHash<QString, QString> connections;
    auto folders = w->folderList();
    folders.removeDuplicates(); // kwalletd6 names a folder again for each program that asked for it
    for (const auto &folder : std::as_const(folders)) {
        if (!w->setFolder(folder))
            continue;
        const auto keys = w->entryList();
        if (folder == wireless && !keys.isEmpty())
            connections = connectionNames();
        for (const auto &key : keys) {
            Credential c{Credential::Generic, folder, key, w->entryType(key), key, folder};
            if (folder == wireless) {
                c.kind = Credential::Wireless;
                const auto uuid = key.section(';', 0, 0).remove('{').remove('}'), setting = key.section(';', 1);
                c.name = connections.value(uuid, uuid);
                c.about = setting == "vpn" ? "VPN" : setting.startsWith("802-11") || setting == "802-1x" ? "Wireless network" : "Network connection";
            } else if (folder == remote) {
                c.kind = Credential::Network;
                c.about = "Remote Desktop";
            } else if (folder == Wallet::PasswordFolder() && c.type == Wallet::Map) {
                const auto place = Place::read(key);
                c.kind = Credential::Network;
                c.name = place.address(), c.about = place.about();
                QMap<QString, QString> m;
                w->readMap(key, m);
                for (int n = 2; m.contains(numbered("login", n)); ++n) {
                    c.login = n;
                    all << c;
                }
                c.login = 1;
            }
            all << c;
        }
    }
    std::sort(all.begin(), all.end(), [](const Credential &a, const Credential &b) { return a.name.localeAwareCompare(b.name) < 0; });
    return all;
}

/// What is in one credential
QList<Field> fields(Wallet *w, const Credential &c)
{
    w->setFolder(c.folder);
    if (c.type == Wallet::Password) {
        QString p;
        w->readPassword(c.key, p);
        return {{"Password:", {}, p, true}};
    }
    if (c.type != Wallet::Map)
        return {};
    QMap<QString, QString> m;
    w->readMap(c.key, m);
    if (c.folder == Wallet::PasswordFolder() && c.kind == Credential::Network) {
        const auto user = numbered("login", c.login), password = numbered("password", c.login);
        return {{"User name:", user, m[user], false}, {"Password:", password, m[password], true}};
    }
    static const QHash<QString, QString> names{{"user", "User name:"}, {"login", "User name:"}, {"username", "User name:"}, {"password", "Password:"}, {"psk", "Password:"}, {"identity", "User name:"}, {"address", "Address:"}};
    QList<Field> l;
    for (const auto &[key, value] : m.asKeyValueRange())
        if (!value.isEmpty() || !isSecret(key))
            l << Field{names.value(key, key + ':'), key, value, isSecret(key)};
    std::stable_sort(l.begin(), l.end(), [](const Field &a, const Field &b) { return a.secret < b.secret; });
    return l;
}

bool write(Wallet *w, const Credential &c, const QList<Field> &l)
{
    w->setFolder(c.folder);
    if (c.type == Wallet::Password)
        return w->writePassword(c.key, l.value(0).value) == 0;
    QMap<QString, QString> m;
    w->readMap(c.key, m);
    for (const auto &f : l)
        m[f.key] = f.value;
    return w->writeMap(c.key, m) == 0;
}

bool remove(Wallet *w, const Credential &c)
{
    w->setFolder(c.folder);
    QMap<QString, QString> m;
    if (c.folder != Wallet::PasswordFolder() || c.kind != Credential::Network || w->readMap(c.key, m) != 0 || !m.contains("login-2"))
        return w->removeEntry(c.key) == 0;
    // others stay in the entry, and their numbers must have no gap
    int n = c.login;
    for (; m.contains(numbered("login", n + 1)); ++n)
        for (const QString k : {"login", "password"})
            m[numbered(k, n)] = m.value(numbered(k, n + 1));
    m.remove(numbered("login", n)), m.remove(numbered("password", n));
    return w->writeMap(c.key, m) == 0;
}

// ---- small windows

QLineEdit *secretLine()
{
    auto *l = new QLineEdit;
    l->setEchoMode(QLineEdit::Password);
    return l;
}

QCheckBox *showBox(const QList<QLineEdit *> &lines)
{
    auto *box = new QCheckBox("Show characters");
    QObject::connect(box, &QCheckBox::toggled, box, [lines](bool on) {
        for (auto *l : lines)
            l->setEchoMode(on ? QLineEdit::Normal : QLineEdit::Password);
    });
    return box;
}

QFormLayout *form(Dialog &d)
{
    auto *f = new QFormLayout;
    f->setLabelAlignment(Qt::AlignLeft);
    f->setHorizontalSpacing(18), f->setVerticalSpacing(9);
    d.body()->addLayout(f);
    d.setMinimumWidth(500);
    return f;
}

/// true when something was changed
bool edit(QWidget *parent, Wallet *w, const Credential &c)
{
    auto l = fields(w, c);
    Dialog d(parent, "Edit Credential");
    d.setInstruction("Edit the saved logon information");
    d.body()->addWidget(label("Make sure that the user name and password that you type can be used to access the location."));
    d.body()->addSpacing(8);
    auto *f = form(d);
    f->addRow(c.kind == Credential::Network ? "Internet or network address:" : "Name:", label(c.name.toHtmlEscaped()));
    QList<QLineEdit *> lines, secrets;
    for (const auto &x : l) {
        auto *line = x.secret ? secretLine() : new QLineEdit;
        line->setText(x.value);
        f->addRow(x.name, line);
        lines << line;
        if (x.secret)
            secrets << line;
    }
    if (!secrets.isEmpty())
        f->addRow(QString(), showBox(secrets));
    if (!lines.isEmpty())
        lines.last()->setFocus(), lines.last()->selectAll();
    d.addButton("Save", true), d.addButton("Cancel");
    if (d.choose() != 0 || !w->isOpen())
        return false;
    bool changed = false;
    for (int i = 0; i < l.size(); ++i)
        changed |= l[i].value != lines[i]->text(), l[i].value = lines[i]->text();
    if (changed && !write(w, c, l))
        error(parent, "Credential Manager", "This credential could not be saved");
    return changed;
}

/// true when there is a new one
bool add(QWidget *parent, Wallet *w, bool network)
{
    Dialog d(parent, network ? "Add a Network Credential" : "Add a Generic Credential");
    d.setInstruction(network ? "Type the address of the computer and your logon information" : "Type a name and your logon information");
    d.body()->addWidget(label(network ? "Lin09 then opens the shared folders of this computer, or its screen, without asking you." : "Nothing uses this credential by itself. It is a safe place to keep it."));
    d.body()->addSpacing(8);
    auto *f = form(d);
    auto *address = new QLineEdit, *user = new QLineEdit, *password = secretLine();
    if (network)
        address->setPlaceholderText("server, or 192.168.1.20");
    f->addRow(network ? "Internet or network address:" : "Name:", address);
    f->addRow("User name:", user), f->addRow("Password:", password), f->addRow(QString(), showBox({password}));
    auto *folders = new QCheckBox("Shared folders"), *screen = new QCheckBox("Remote Desktop");
    folders->setChecked(true), screen->setChecked(true);
    if (network) {
        f->addRow("Use it for:", folders), f->addRow(QString(), screen);
        user->setPlaceholderText("DOMAIN\\user, or user");
    }
    auto *ok = d.addButton("OK", true);
    d.addButton("Cancel");
    const auto check = [=] { ok->setEnabled(!address->text().trimmed().isEmpty() && !user->text().isEmpty() && (!network || folders->isChecked() || screen->isChecked())); };
    for (auto *l : {address, user})
        QObject::connect(l, &QLineEdit::textChanged, &d, check);
    for (auto *b : {folders, screen})
        QObject::connect(b, &QCheckBox::toggled, &d, check);
    check();
    address->setFocus();
    if (d.choose() != 0 || !w->isOpen())
        return false;
    auto to = address->text().trimmed();
    const auto put = [&](const QString &folder, const QString &key, const QMap<QString, QString> &m) {
        if (!w->hasFolder(folder))
            w->createFolder(folder);
        return w->setFolder(folder) && w->writeMap(key, m) == 0;
    };
    bool good = true;
    if (network) {
        to.replace('\\', '/').remove(QRegularExpression("^(smb:)?/+")).remove(QRegularExpression("/.*"));
        if (folders->isChecked())
            good &= put(Wallet::PasswordFolder(), "smb-" + to.toLower() + ":-1", {{"login", user->text()}, {"password", password->text()}}); // as KDE's password server names it
        if (screen->isChecked())
            good &= put(remote, to.toLower(), {{"user", user->text()}, {"password", password->text()}});
    } else
        good = put(own, to, {{"user", user->text()}, {"password", password->text()}});
    if (!good)
        error(parent, "Credential Manager", "This credential could not be saved");
    return good;
}

// ---- parts of the page

/// The name of a credential. A click unfolds what is in it.
class Row : public QWidget
{
public:
    Row(const Credential &c, std::function<QWidget *()> body) : m_c(c), m_make(std::move(body)), m_hover(new Hover(this))
    {
        m_v = new QVBoxLayout(this);
        m_v->setContentsMargins(0, high, 0, 0);
        m_v->setSpacing(0);
        setFocusPolicy(Qt::TabFocus);
        setAccessibleName(c.name);
        setCursor(Qt::PointingHandCursor);
        QSizePolicy p(QSizePolicy::Preferred, QSizePolicy::Fixed);
        p.setHeightForWidth(true);
        setSizePolicy(p);
    }
    bool isOpen() const { return m_body; }
    void toggle()
    {
        if (m_body)
            m_body->hide(), m_body->deleteLater(), m_body = nullptr;
        else {
            m_body = m_make();
            m_body->setCursor(Qt::ArrowCursor);
            m_v->addWidget(m_body);
        }
        updateGeometry();
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const bool dark = isDark(this);
        const QRectF r = QRectF(rect()).adjusted(.5, .5, -.5, -.5);
        const qreal h = m_body ? 1 : m_hover->value();
        if (h > 0) {
            p.setOpacity(h);
            p.setPen(dark ? QColor(0x4b6078) : QColor(0xb8d6f3));
            QLinearGradient g(0, 0, 0, high);
            g.setColorAt(0, dark ? QColor(0x2f3b49) : QColor(0xfafcfe)), g.setColorAt(1, dark ? QColor(0x28333f) : QColor(0xebf4fd));
            p.setBrush(g);
            p.drawRoundedRect(r, 2.5, 2.5);
            p.setOpacity(1);
        }
        p.setPen(blue());
        const auto fm = p.fontMetrics();
        const int right = fm.horizontalAdvance(m_c.about) + 46;
        p.drawText(QRect(12, 0, width() - right - 24, high), Qt::AlignVCenter, fm.elidedText(m_c.name, Qt::ElideRight, width() - right - 24));
        p.setPen(palette().color(QPalette::Text));
        p.drawText(QRect(0, 0, width() - 38, high), Qt::AlignVCenter | Qt::AlignRight, m_c.about);
        paintFold(&p, {width() - 19., high / 2.}, m_body, dark);
        if (hasFocus() && testAttribute(Qt::WA_KeyboardFocusChange)) {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(palette().color(QPalette::Text), 1, Qt::DotLine));
            p.drawRect(QRectF(3.5, 3.5, width() - 7, high - 7));
        }
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::LeftButton && e->position().y() < high)
            toggle();
    }
    void keyPressEvent(QKeyEvent *e) override
    {
        if (e->key() == Qt::Key_Space || e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter)
            return toggle();
        QWidget::keyPressEvent(e);
    }

private:
    static constexpr int high = 30;
    Credential m_c;
    std::function<QWidget *()> m_make;
    Hover *m_hover;
    QVBoxLayout *m_v;
    QWidget *m_body = nullptr;
};

/// "Generic Credentials" on a grey-blue strip, with a link at the right
class Strip : public QWidget
{
public:
    Strip(const QString &title, const QString &action, std::function<void()> f)
    {
        auto *h = new QHBoxLayout(this);
        h->setContentsMargins(12, 5, 12, 5);
        auto *t = label(title, 1, {}, false);
        QFont b = t->font();
        b.setBold(true);
        t->setFont(b);
        h->addWidget(t, 1);
        if (!action.isEmpty()) {
            auto *l = new Link(action, nullptr, std::move(f));
            l->wrap = false;
            h->addWidget(l);
        }
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const bool dark = isDark(this);
        QLinearGradient g(0, 0, 0, height());
        g.setColorAt(0, dark ? QColor(0x36414f) : QColor(0xf2f6fb)), g.setColorAt(1, dark ? QColor(0x2c3642) : QColor(0xe3ebf5));
        p.fillRect(rect(), g);
        p.setPen(dark ? QColor(0x4b5766) : QColor(0xd0dbe8));
        p.drawLine(0, height() - 1, width(), height() - 1);
    }
};

/// A password: dots, until the user wants to see it
class Secret : public QWidget
{
public:
    explicit Secret(const QString &value)
    {
        auto *h = new QHBoxLayout(this);
        h->setContentsMargins(0, 0, 0, 0);
        h->setSpacing(16);
        auto *text = label(QString(8, QChar(0x2022)), 1, {}, false);
        text->setTextFormat(Qt::PlainText);
        auto *link = new Link("Show");
        link->wrap = false;
        QObject::connect(link, &Link::clicked, this, [=] {
            const bool show = link->text() == "Show";
            text->setText(!show ? QString(8, QChar(0x2022)) : value.isEmpty() ? QStringLiteral("(no password)") : value);
            text->setTextInteractionFlags(show ? Qt::TextSelectableByMouse : Qt::NoTextInteraction);
            link->setText(show ? "Hide" : "Show");
            link->updateGeometry();
        });
        h->addWidget(text), h->addWidget(link), h->addStretch(1);
    }
};

/// Reads the vault when it is open, and again when a program changes something in it
class CredentialsPage : public Sheet
{
public:
    explicit CredentialsPage(Panel *panel) : Sheet(panel, "Store credentials for automatic logon", "Use Credential Manager to store credentials, such as user names and passwords, in a vault, so you can easily log on to computers and networks.")
    {
        tabs = false;
        left = {{"Vault options", "credentials/1"}};
        m_later.setSingleShot(true);
        m_later.setInterval(400);
        connect(&m_later, &QTimer::timeout, this, [this] { fill(); });
        m_on = Wallet::isEnabled();
        if (m_on && vaultThere())
            openVault();
        fill();
    }
    ~CredentialsPage() override { delete m_vault; }

private:
    void openVault()
    {
        delete m_vault;
        m_waiting = true;
        m_vault = Wallet::openWallet(vaultName(), m_panel->winId(), Wallet::Asynchronous);
        if (!m_vault) {
            m_waiting = false;
            return;
        }
        connect(m_vault, &Wallet::walletOpened, this, [this] { m_waiting = false, m_later.start(0); });
        connect(m_vault, &Wallet::walletClosed, this, [this] { m_later.start(); });
        connect(m_vault, &Wallet::folderListUpdated, this, [this] { m_later.start(); });
        connect(m_vault, &Wallet::folderUpdated, this, [this] { m_later.start(); });
    }
    void changed() { m_changed.start(), m_later.start(0); }

    void fill()
    {
        // the credentials that the user has unfolded stay so
        QSet<QString> open;
        for (auto *r : std::as_const(m_rows))
            if (r->isOpen())
                open << r->accessibleName();
        clear();
        m_rows.clear();
        gap(4);
        const bool there = vaultThere(), on = m_on, usable = m_vault && m_vault->isOpen();
        auto *head = new QWidget;
        auto *g = new QGridLayout(head);
        g->setContentsMargins(4, 0, 0, 0);
        g->setHorizontalSpacing(14), g->setVerticalSpacing(3);
        g->setColumnStretch(1, 1);
        auto *safe = new QLabel;
        safe->setPixmap(icon("kwalletmanager").pixmap(QSize(48, 48), devicePixelRatio()));
        g->addWidget(safe, 0, 0, 3, 1, Qt::AlignTop);
        g->addWidget(label("Lin09 Vault", 1.12, blue()), 0, 1);
        g->addWidget(label(!on ? "Turned off" : !there ? "Not made yet" : usable ? "Default vault location" : m_waiting ? "Opening..." : "Locked"), 1, 1);
        auto *links = new Flow(true);
        if (on && there) {
            links->add(new Link("Back up vault", nullptr, [this] { backUp(); }));
            if (usable)
                links->add(new Link("Lock vault", nullptr, [this] { lockVault(), m_later.start(); }));
        }
        if (on)
            links->add(new Link("Restore vault", nullptr, [this] { restore(); }));
        g->addWidget(links, 2, 1);
        add(head);
        gap(10);
        if (!on) {
            text("The vault is turned off, so programs cannot save passwords.");
            link("Turn it on in Vault options", "credentials/1");
        } else if (!there) {
            text("Lin09 makes the vault when you sign in with your password. You can also make it now.");
            auto *b = new QPushButton("Make a vault...");
            b->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
            connect(b, &QPushButton::clicked, this, [this] { makeNew(); });
            add(b);
        } else if (!usable && !m_waiting) {
            text("The vault is locked. Its password is usually the one that you sign in with.");
            auto *b = new QPushButton("Unlock...");
            b->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
            connect(b, &QPushButton::clicked, this, [this] { openVault(), fill(); });
            add(b);
        } else if (usable) {
            const auto all = readAll(m_vault);
            const struct {
                Credential::Kind kind;
                const char *title, *none, *action;
            } parts[] = {{Credential::Network, "Network Credentials", "No network credentials.", "Add a network credential"},
                         {Credential::Wireless, "Wireless and Other Networks", "No passwords of networks.", ""},
                         {Credential::Generic, "Generic Credentials", "No generic credentials.", "Add a generic credential"}};
            for (const auto &part : parts) {
                add(new Strip(part.title, part.action, [this, kind = part.kind] {
                    if (::add(m_panel, m_vault, kind == Credential::Network))
                        changed();
                }));
                bool any = false;
                for (const auto &c : all) {
                    if (c.kind != part.kind)
                        continue;
                    any = true;
                    auto *row = new Row(c, [this, c] { return details(c); });
                    add(row);
                    m_rows << row;
                    if (open.contains(c.name))
                        row->toggle();
                }
                if (!any)
                    add(label(part.none), 12);
                gap(8);
            }
        }
        gap(4);
        auto *more = new Flow(true);
        more->add(label("Firefox keeps the passwords of websites itself.", 1, {}, false));
        more->add(new Link("Show the passwords in Firefox", nullptr, [] { run("firefox", {"about:logins"}); }));
        add(more);
        stretch();
    }

    QWidget *details(const Credential &c)
    {
        auto *w = new QWidget;
        auto *g = new QGridLayout(w);
        g->setContentsMargins(24, 4, 14, 10);
        g->setHorizontalSpacing(18), g->setVerticalSpacing(5);
        g->setColumnStretch(1, 1);
        int row = 0;
        const auto line = [&](const QString &name, QWidget *value) {
            g->addWidget(label(name, 1, {}, false), row, 0, Qt::AlignTop);
            g->addWidget(value, row++, 1);
        };
        const auto plain = [](const QString &t) {
            auto *l = label(t);
            l->setTextFormat(Qt::PlainText);
            l->setTextInteractionFlags(Qt::TextSelectableByMouse);
            return l;
        };
        line(c.kind == Credential::Network ? "Internet or network address:" : "Name:", plain(c.name));
        const auto l = fields(m_vault, c);
        for (const auto &f : l)
            line(f.name, f.secret ? static_cast<QWidget *>(new Secret(f.value)) : plain(f.value));
        if (l.isEmpty()) {
            QByteArray data;
            m_vault->readEntry(c.key, data);
            line("Content:", plain(QString("Data of a program, %1 bytes").arg(data.size())));
        }
        auto *links = new Flow(true);
        if (!l.isEmpty())
            links->add(new Link("Edit", nullptr, [this, c] {
                if (edit(m_panel, m_vault, c))
                    changed();
            }));
        links->add(new Link("Remove from vault", nullptr, [this, c] {
            if (ask(m_panel, "Credential Manager", "Delete this credential?", "Are you sure you want to permanently delete \"" + c.name.toHtmlEscaped() + "\" from the vault? The program that uses it will ask you again.", {"Yes", "No"}, 1, icon("dialog-warning")) != 0 || !m_vault->isOpen())
                return;
            if (!remove(m_vault, c))
                error(m_panel, "Credential Manager", "This credential could not be deleted");
            changed();
        }));
        g->addWidget(links, row, 0, 1, 2);
        return w;
    }

    void makeNew()
    {
        Dialog d(m_panel, "Make a Vault");
        d.setInstruction("Choose a password for the vault");
        d.body()->addWidget(label("If you type the password that you sign in with, the vault opens by itself when you sign in."));
        d.body()->addSpacing(8);
        auto *f = form(d);
        auto *one = secretLine(), *two = secretLine();
        f->addRow("Password:", one), f->addRow("Confirm password:", two);
        auto *ok = d.addButton("OK", true);
        d.addButton("Cancel");
        ok->setEnabled(false);
        for (auto *l : {one, two})
            connect(l, &QLineEdit::textChanged, &d, [=] { ok->setEnabled(!one->text().isEmpty() && one->text() == two->text()); });
        one->setFocus();
        if (d.choose() != 0)
            return;
        // It becomes the vault service itself, so it must live longer than this window.
        QProcess p;
        p.setProgram("/usr/libexec/lin09/lin09-vault");
        p.setArguments({"--new"});
        QTemporaryFile file; // only this user can read it, and it lies in memory
        file.setFileTemplate(QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + "/lin09-vault-XXXXXX");
        if (!file.open())
            return error(m_panel, "Credential Manager", "The vault could not be made", file.errorString());
        file.write(one->text().toUtf8());
        file.flush();
        p.setStandardInputFile(file.fileName());
        if (!p.startDetached())
            return error(m_panel, "Credential Manager", "The vault could not be made", p.errorString());
        // The file goes away when the vault is there.
        const auto until = QDeadlineTimer(8000);
        QEventLoop loop;
        QTimer t;
        connect(&t, &QTimer::timeout, &loop, [&] {
            if (vaultThere() || until.hasExpired())
                loop.quit();
        });
        t.start(100);
        loop.exec();
        openVault(), fill();
    }

    void backUp()
    {
        const auto to = QFileDialog::getSaveFileName(m_panel, "Back Up Vault", QDir::homePath() + "/Lin09 Vault " + QDate::currentDate().toString(Qt::ISODate) + ".lin09vault", "Backup of a vault (*.lin09vault)");
        if (to.isEmpty())
            return;
        // the vault service writes a change to the file after five seconds
        if (m_changed.isValid() && m_changed.elapsed() < 6000) {
            QApplication::setOverrideCursor(Qt::BusyCursor);
            QEventLoop loop;
            QTimer::singleShot(6000 - m_changed.elapsed(), &loop, &QEventLoop::quit);
            loop.exec(QEventLoop::ExcludeUserInputEvents);
            QApplication::restoreOverrideCursor();
        }
        KZip zip(to);
        bool good = zip.open(QIODevice::WriteOnly);
        for (const QString end : {".kwl", ".salt", "_attributes.json"})
            if (const auto file = vaultFolder() + vaultName() + end; good && QFileInfo::exists(file))
                good = zip.addLocalFile(file, "vault" + end);
        good = zip.close() && good;
        QFile::setPermissions(to, QFile::ReadOwner | QFile::WriteOwner);
        if (!good)
            return error(m_panel, "Credential Manager", "The vault could not be backed up", zip.errorString());
        message(m_panel, "Credential Manager", "The backup was successful", "Keep the file in a safe place. It is encrypted: to open it, you need the password that the vault has now.");
    }

    void restore()
    {
        const auto from = QFileDialog::getOpenFileName(m_panel, "Restore Vault", QDir::homePath(), "Backup of a vault (*.lin09vault)");
        if (from.isEmpty())
            return;
        KZip zip(from);
        const auto *root = zip.open(QIODevice::ReadOnly) ? zip.directory() : nullptr;
        const auto part = [root](const QString &end) {
            const auto *f = root ? root->file("vault" + end) : nullptr;
            return f && f->size() < (64 << 20) ? f->data() : QByteArray();
        };
        const auto vault = part(".kwl"), salt = part(".salt");
        if (!vault.startsWith("KWALLET\n\r") || salt.isEmpty())
            return error(m_panel, "Credential Manager", "This file is not a backup of a vault");
        if (vaultThere()
            && ask(m_panel, "Credential Manager", "Replace the vault with the backup?", "The restored credentials replace all credentials that are in the vault now. Credentials that you saved after the backup are lost.", {"Restore", "Cancel"}, 1, icon("dialog-warning")) != 0)
            return;
        delete m_vault;
        lockVault();
        QDir().mkpath(vaultFolder());
        // The old files stay beside the new ones until the next time, in case something goes wrong.
        QString wrong;
        const QHash<QString, QByteArray> files{{".kwl", vault}, {".salt", salt}, {"_attributes.json", part("_attributes.json")}};
        for (const auto &[end, data] : files.asKeyValueRange()) {
            const auto name = vaultFolder() + vaultName() + end;
            QFile::remove(name + ".before-restore");
            QFile::rename(name, name + ".before-restore");
            QFile f(name);
            if (!data.isEmpty() && (!f.open(QFile::WriteOnly | QFile::NewOnly, QFile::ReadOwner | QFile::WriteOwner) || f.write(data) != data.size()))
                wrong = f.errorString();
        }
        if (!wrong.isEmpty())
            error(m_panel, "Credential Manager", "The vault could not be restored", wrong);
        openVault(), fill();
    }

    QPointer<Wallet> m_vault;
    QList<Row *> m_rows;
    QTimer m_later;
    QElapsedTimer m_changed;
    bool m_on = true, m_waiting = false;
};
}

void offerVaultPassword(QWidget *window)
{
    if (vaultThere()
        && ask(window, "User Accounts", "Give the password vault the new password too?", "Programs keep saved passwords in a vault that opens with the password you sign in with. Until it gets the new password, it asks you for the old one.", {"Change", "Not now"}, 0, icon("kwalletmanager")) == 0)
        Wallet::changePassword(vaultName(), window->winId());
}

PageView *credentialsPage(Panel *panel, const QString &) { return new CredentialsPage(panel); }

PageView *credentialsOptionsPage(Panel *panel, const QString &)
{
    auto *s = new Sheet(panel, "Vault options", "Programs keep passwords in the vault, for example those of wireless networks and shared folders. It is encrypted with the password that you sign in with, and opens when you sign in.");
    s->pane = false;
    const auto config = KSharedConfig::openConfig("kwalletrc", KConfig::NoGlobals)->group("Wallet");
    s->section("Vault");
    auto *on = new QCheckBox("Let programs save passwords in the vault");
    on->setChecked(config.readEntry("Enabled", true));
    s->add(on);
    auto *idle = new QCheckBox("Lock the vault when it was not used for");
    idle->setChecked(config.readEntry("Close When Idle", false));
    auto *minutes = new QSpinBox;
    minutes->setRange(1, 600);
    minutes->setSuffix(" min");
    minutes->setValue(config.readEntry("Idle Timeout", 10));
    auto *h = new QHBoxLayout;
    h->setSpacing(10);
    h->addWidget(idle), h->addWidget(minutes), h->addStretch(1);
    auto *line = new QWidget;
    h->setContentsMargins(0, 0, 0, 0);
    line->setLayout(h);
    s->add(line);
    s->add(label("The next program that needs a password then asks you for the one of the vault. A change here applies from your next sign-in."), 24);
    s->section("Password");
    s->text("If you changed the password that you sign in with, give the vault the new one too. Then it opens by itself again.");
    auto *change = new QPushButton("Change the vault's password...");
    change->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    QObject::connect(change, &QPushButton::clicked, s, [panel] { Wallet::changePassword(vaultName(), panel->winId()); });
    s->add(change);
    s->section("Start again");
    s->text("If you don't know the password of the vault any more, you can delete the vault. Lin09 makes a new, empty one.");
    auto *drop = new QPushButton("Delete the vault...");
    drop->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    const auto there = [=] { change->setEnabled(vaultThere() && on->isChecked()), drop->setEnabled(vaultThere() && on->isChecked()); };
    QObject::connect(drop, &QPushButton::clicked, s, [=] {
        if (ask(panel, "Credential Manager", "Delete the vault and all passwords in it?", "The passwords cannot be brought back. Programs and networks will ask you for them again.", {"Delete", "Cancel"}, 1, icon("dialog-warning")) != 0)
            return;
        if (Wallet::deleteWallet(vaultName()) != 0)
            error(panel, "Credential Manager", "The vault could not be deleted");
        else
            for (const QString end : {".kwl", ".salt", "_attributes.json"})
                QFile::remove(vaultFolder() + vaultName() + end + ".before-restore");
        panel->go("credentials");
    });
    s->add(drop);
    s->stretch();
    const auto look = [=] { idle->setEnabled(on->isChecked()), minutes->setEnabled(on->isChecked() && idle->isChecked()), there(); };
    for (auto *b : {on, idle})
        QObject::connect(b, &QCheckBox::toggled, s, look);
    look();
    auto *foot = static_cast<QHBoxLayout *>(s->foot()->layout());
    foot->addStretch(1);
    auto *ok = new QPushButton("OK"), *cancel = new QPushButton("Cancel");
    for (auto *b : {ok, cancel})
        b->setMinimumWidth(84), foot->addWidget(b);
    QObject::connect(cancel, &QPushButton::clicked, s, [panel] { panel->go("credentials"); });
    QObject::connect(ok, &QPushButton::clicked, s, [=] {
        auto c = KSharedConfig::openConfig("kwalletrc", KConfig::NoGlobals)->group("Wallet");
        c.writeEntry("Enabled", on->isChecked());
        c.writeEntry("Close When Idle", idle->isChecked());
        c.writeEntry("Idle Timeout", minutes->value());
        c.config()->syncNow();
        QDBusConnection::sessionBus().call(QDBusMessage::createMethodCall("org.kde.kwalletd6", "/modules/kwalletd6", "org.kde.KWallet", "reconfigure"), QDBus::Block, 2000);
        panel->go("credentials");
    });
    return s;
}
