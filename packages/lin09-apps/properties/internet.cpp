// SPDX-License-Identifier: GPL-2.0-or-later
// "Internet Options": the proxy server, and which programs the Internet opens in. KDE's programs and Firefox keep the
// proxy server in places of their own, so both get it.
#include "sheets.h"
#include "system.h"
#include <KApplicationTrader>
#include <QCheckBox>
#include <QComboBox>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QGroupBox>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QSpinBox>
#include <QTreeWidget>
#include <QUrl>

using namespace Lin09;

namespace
{
struct Server {
    QString host;
    int port = 0;
    bool operator==(const Server &) const = default;
};
struct Proxy {
    enum Kind { None = 0, Manual = 1, Script = 2, Detect = 3 };
    int kind = None;
    QString script;
    Server web, secure, socks;
    QStringList except;
    bool local = true; ///< names without a dot are reached directly
    bool operator==(const Proxy &) const = default;
};

/// KDE writes "http://proxy.example.com 8080"
Server read(const QString &t)
{
    static const QRegularExpression form("^(?:[a-z0-9]+://)?([^\\s/:]+|\\[[^\\]]+\\])[\\s:]*(\\d*)");
    const auto m = form.match(t.trimmed());
    return {m.captured(1), m.captured(2).toInt()};
}
QString write(const Server &s, const QString &scheme) { return s.host.isEmpty() ? QString() : scheme + "://" + s.host + " " + QString::number(s.port); }

Proxy current()
{
    const Settings k("kioslaverc", "Proxy Settings");
    Proxy p;
    p.kind = qBound(0, k.get("ProxyType", 0), 3);
    p.script = k.get("Proxy Config Script", QString());
    p.web = read(k.get("httpProxy", QString())), p.secure = read(k.get("httpsProxy", QString())), p.socks = read(k.get("socksProxy", QString()));
    static const QRegularExpression comma("[,;\\s]+");
    p.except = k.get("NoProxyFor", QString()).split(comma, Qt::SkipEmptyParts);
    p.local = p.except.removeAll("<local>") || p.except.removeAll("localhost") || p.kind != Proxy::Manual;
    p.except.removeAll("127.0.0.1"), p.except.removeAll("::1");
    return p;
}

void gsettings(const QString &path, const QString &key, const QString &value) { output("gsettings", {"set", "org.gnome.system.proxy" + path, key, value}); }

void save(const Proxy &p)
{
    Settings k("kioslaverc", "Proxy Settings");
    k.set("ProxyType", p.kind);
    k.set("Proxy Config Script", p.script);
    k.set("httpProxy", write(p.web, "http")), k.set("httpsProxy", write(p.secure, "http")), k.set("socksProxy", write(p.socks, "socks"));
    const auto except = p.except + (p.local ? QStringList{"localhost", "127.0.0.1", "::1"} : QStringList());
    k.set("NoProxyFor", except.join(','));
    auto m = QDBusMessage::createSignal("/KIO/Scheduler", "org.kde.KIO.Scheduler", "reparseSlaveConfiguration");
    m << QString();
    QDBusConnection::sessionBus().send(m);

    static const char *modes[] = {"none", "manual", "auto", "auto"};
    gsettings({}, "autoconfig-url", p.kind == Proxy::Script ? p.script : QString());
    const auto one = [](const char *name, const Server &s) { gsettings("." + QString(name), "host", s.host), gsettings("." + QString(name), "port", QString::number(s.port)); };
    one("http", p.web), one("https", p.secure), one("socks", p.socks);
    QStringList quoted;
    for (const auto &e : except)
        quoted << "'" + QString(e).remove('\'') + "'";
    gsettings({}, "ignore-hosts", "[" + quoted.join(", ") + "]");
    gsettings({}, "mode", modes[p.kind]);
}

QSpinBox *portBox(int port)
{
    auto *b = new QSpinBox;
    b->setRange(0, 65535), b->setValue(port), b->setSpecialValueText(" "), b->setButtonSymbols(QAbstractSpinBox::NoButtons), b->setFixedWidth(58);
    return b;
}

void advanced(QWidget *window, Proxy *p)
{
    Dialog d(window, "Proxy Settings");
    auto *b = PropertySheet::box(d.body(), "Servers");
    auto *g = new QGridLayout;
    g->addWidget(label("Type"), 0, 0), g->addWidget(label("Proxy address to use"), 0, 1), g->addWidget(label("Port"), 0, 3);
    struct Row {
        const char *name;
        Server *server;
        QLineEdit *host = nullptr;
        QSpinBox *port = nullptr;
    } rows[] = {{"&HTTP:", &p->web}, {"&Secure:", &p->secure}, {"So&cks:", &p->socks}};
    int r = 1;
    for (auto &x : rows) {
        x.host = new QLineEdit(x.server->host), x.port = portBox(x.server->port);
        g->addWidget(PropertySheet::caption(x.name, x.host), r, 0), g->addWidget(x.host, r, 1), g->addWidget(label(":", 1, {}, false), r, 2), g->addWidget(x.port, r, 3);
        ++r;
    }
    g->setColumnStretch(1, 1);
    b->addLayout(g);
    auto *same = PropertySheet::check(b, "&Use the same proxy server for all protocols", p->web == p->secure && (p->socks.host.isEmpty() || p->socks == p->web));
    const auto follow = [&] {
        const bool on = same->isChecked();
        rows[1].host->setEnabled(!on), rows[1].port->setEnabled(!on), rows[2].host->setEnabled(!on), rows[2].port->setEnabled(!on);
        if (on)
            rows[1].host->setText(rows[0].host->text()), rows[1].port->setValue(rows[0].port->value()), rows[2].host->clear(), rows[2].port->setValue(0);
    };
    QObject::connect(same, &QCheckBox::toggled, &d, follow);
    QObject::connect(rows[0].host, &QLineEdit::textChanged, &d, follow);
    QObject::connect(rows[0].port, &QSpinBox::valueChanged, &d, follow);
    follow();
    b = PropertySheet::box(d.body(), "Exceptions");
    auto *no = new QPlainTextEdit(p->except.join("; "));
    no->setFixedHeight(56);
    b->addWidget(PropertySheet::caption("Do &not use proxy server for addresses ending with:", no));
    b->addWidget(no);
    b->addWidget(label("Use semicolons ( ; ) to separate entries."));
    d.addButton("OK", true);
    d.addButton("Cancel");
    d.setMinimumWidth(390);
    if (d.choose() != 0)
        return;
    for (auto &x : rows)
        *x.server = {x.host->text().trimmed(), x.port->value()};
    static const QRegularExpression comma("[,;\\s]+");
    p->except = no->toPlainText().split(comma, Qt::SkipEmptyParts);
}

void lanSettings(QWidget *window)
{
    const auto old = current();
    auto p = old;
    Dialog d(window, "Local Area Network (LAN) Settings");
    auto *b = PropertySheet::box(d.body(), "Automatic configuration");
    b->addWidget(label("Automatic configuration may override manual settings. To ensure the use of manual settings, disable automatic configuration."));
    auto *detect = PropertySheet::check(b, "&Automatically detect settings", p.kind == Proxy::Detect);
    auto *script = PropertySheet::check(b, "Use automatic configuration &script", p.kind == Proxy::Script);
    auto *address = new QLineEdit(p.script);
    PropertySheet::row(b, {PropertySheet::caption("Add&ress:", address), address}, 20);
    b = PropertySheet::box(d.body(), "Proxy server");
    auto *use = PropertySheet::check(b, "Use a pro&xy server for your LAN", p.kind == Proxy::Manual);
    auto *host = new QLineEdit(p.web.host);
    auto *port = portBox(p.web.port);
    auto *more = PropertySheet::button("Advan&ced", [&] {
        p.web = {host->text().trimmed(), port->value()};
        if (p.secure.host.isEmpty() && p.socks.host.isEmpty())
            p.secure = p.web;
        advanced(&d, &p);
        host->setText(p.web.host), port->setValue(p.web.port);
    });
    PropertySheet::row(b, {PropertySheet::caption("Addr&ess:", host), host, PropertySheet::caption("Por&t:", port), port, more}, 20);
    auto *bypass = PropertySheet::check(b, "&Bypass proxy server for local addresses", p.local, 20);
    auto *ok = d.addButton("OK", true);
    d.addButton("Cancel");
    const auto enable = [&] {
        address->setEnabled(script->isChecked());
        for (auto *w : std::initializer_list<QWidget *>{host, port, more, bypass})
            w->setEnabled(use->isChecked());
        ok->setEnabled((!script->isChecked() || !address->text().trimmed().isEmpty()) && (!use->isChecked() || !host->text().trimmed().isEmpty() || !p.socks.host.isEmpty()));
    };
    // only one of the three can count
    for (auto *x : {detect, script, use})
        QObject::connect(x, &QCheckBox::toggled, &d, [&, x](bool on) {
            if (on)
                for (auto *y : {detect, script, use})
                    if (y != x)
                        y->setChecked(false);
            enable();
        });
    QObject::connect(address, &QLineEdit::textChanged, &d, enable);
    QObject::connect(host, &QLineEdit::textChanged, &d, enable);
    enable();
    d.setMinimumWidth(420);
    if (d.choose() != 0)
        return;
    p.kind = detect->isChecked() ? Proxy::Detect : script->isChecked() ? Proxy::Script : use->isChecked() ? Proxy::Manual : Proxy::None;
    p.script = address->text().trimmed();
    if (!p.script.isEmpty() && !p.script.contains("://"))
        p.script.prepend("http://");
    const Server web{host->text().trimmed(), port->value()};
    if (p.secure == p.web || p.secure.host.isEmpty())
        p.secure = web;
    p.web = web;
    p.local = bypass->isChecked();
    if (!(p == old))
        save(p);
}

/// "Firefox is the default web browser"
void program(QVBoxLayout *in, const QString &title, const QString &kind, const QString &what)
{
    auto *b = PropertySheet::box(in, title);
    const auto s = KApplicationTrader::preferredService(kind);
    auto *h = new QHBoxLayout;
    auto *pic = new QLabel;
    pic->setPixmap(icon(s ? s->icon() : QString("lin09-internet"), "applications-internet").pixmap(QSize(32, 32), qApp->devicePixelRatio()));
    h->addWidget(pic), h->addSpacing(8);
    h->addWidget(label(s ? s->name() + " is the default " + what + "." : "There is no program for this yet."), 1);
    b->addLayout(h);
}
}

QDialog *internetOptions()
{
    auto *d = new PropertySheet(nullptr, "Internet Options", icon("lin09-internet", "applications-internet"));
    d->setFixedWidth(420);
    auto *v = d->page("Connections");
    auto *h = new QHBoxLayout;
    auto *pic = new QLabel;
    pic->setPixmap(icon("lin09-connections", "network-wired").pixmap(QSize(32, 32), qApp->devicePixelRatio()));
    h->addWidget(pic), h->addSpacing(8);
    h->addWidget(label("To set up an Internet connection, click Setup."), 1);
    h->addWidget(PropertySheet::button("Set&up", [] { run("lin09-connect"); }));
    v->addLayout(h);
    v->addSpacing(10);
    auto *b = PropertySheet::box(v, "Networks and Virtual Private Networks");
    b->addWidget(label("Choose Settings to see all connections of this computer and to change them."));
    PropertySheet::row(b, {nullptr, PropertySheet::button("&Settings", [] { run("lin09-controlpanel", {"connections"}); })});
    b = PropertySheet::box(v, "Local Area Network (LAN) settings");
    b->addWidget(label("LAN settings tell programs which proxy server they should use. Most networks at home have none."));
    PropertySheet::row(b, {nullptr, PropertySheet::button("&LAN settings", [d] { lanSettings(d); })});
    v->addStretch(1);

    v = d->page("Programs");
    program(v, "Web browser", "x-scheme-handler/https", "web browser");
    program(v, "E-mail", "x-scheme-handler/mailto", "e-mail program");
    b = PropertySheet::box(v, "Internet programs");
    b->addWidget(label("Choose the programs you want to use for other Internet services, such as links to phone numbers."));
    PropertySheet::row(b, {nullptr, PropertySheet::button("Set &programs", [] { run("lin09-controlpanel", {"defaults"}); })});
    b = PropertySheet::box(v, "Settings of the web browser");
    b->addWidget(label("The home page, the history and the privacy settings belong to the web browser. You find them in its own settings."));
    PropertySheet::row(b, {nullptr, PropertySheet::button("&Open the web browser", [] {
        if (const auto s = KApplicationTrader::preferredService("x-scheme-handler/https"))
            launch(s->entryPath());
    })});
    v->addStretch(1);
    d->onlyClose();
    return d;
}
