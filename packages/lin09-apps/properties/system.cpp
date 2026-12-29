// SPDX-License-Identifier: GPL-2.0-or-later
// "System Properties": the name of the computer, what happens at the start, environment variables, access from other computers
#include "firewall.h"
#include "sheets.h"
#include "system.h"
#include <KShell>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QGroupBox>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QListWidget>
#include <QNetworkInterface>
#include <QProcess>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QSpinBox>
#include <QTreeWidget>
#include <qt6keychain/keychain.h>

using namespace Lin09;

static const Bus hostname{"org.freedesktop.hostname1", "/org/freedesktop/hostname1"};
static const QString hostFace = "org.freedesktop.hostname1";
static constexpr char helper[] = "/usr/libexec/lin09-settings-helper";

/// Runs the helper as administrator. @p then gets what it printed; nothing happens when the password question was closed.
static void asAdmin(QWidget *w, const QStringList &args, std::function<void(const QString &)> then)
{
    runLater(w, "pkexec", QStringList{helper} + args, [w, then](int code, const QString &out) {
        if (code == 0)
            then(out);
        else if (code != 126)
            error(w, "System Properties", "The settings could not be changed", out.trimmed());
    });
}

/// A picture, a text and a button: what the groups of this window look like
static void entry(QVBoxLayout *in, const QString &title, const QIcon &picture, const QString &text, QPushButton *button)
{
    auto *b = PropertySheet::box(in, title);
    auto *h = new QHBoxLayout;
    if (!picture.isNull()) {
        auto *pic = new QLabel;
        pic->setPixmap(picture.pixmap(QSize(32, 32), qApp->devicePixelRatio()));
        h->addWidget(pic, 0, Qt::AlignTop), h->addSpacing(8);
    }
    h->addWidget(label(text), 1);
    b->addLayout(h);
    PropertySheet::row(b, {nullptr, button});
}

// ---------------------------------------------------------------- the name of the computer

static QString workgroup()
{
    QFile f("/etc/samba/smb.conf");
    static const QRegularExpression line("^\\s*workgroup\\s*=\\s*(\\S+)", QRegularExpression::MultilineOption);
    return f.open(QIODevice::ReadOnly) ? line.match(QString::fromUtf8(f.readAll())).captured(1) : QString();
}

static void rename(QWidget *window, QLabel *shown)
{
    Dialog d(window, "Computer Name Changes");
    d.body()->addWidget(label("You can change the name of this computer. Changes might affect access to network resources."));
    d.body()->addSpacing(10);
    auto *name = new QLineEdit(shown->text());
    name->selectAll();
    d.body()->addWidget(PropertySheet::caption("&Computer name:", name));
    d.body()->addWidget(name);
    d.body()->addWidget(label("Use letters, digits and hyphens."));
    auto *ok = d.addButton("OK", true);
    d.addButton("Cancel");
    static const QRegularExpression good("^[A-Za-z0-9]([A-Za-z0-9-]{0,61}[A-Za-z0-9])?$");
    QObject::connect(name, &QLineEdit::textChanged, ok, [ok](const QString &t) { ok->setEnabled(good.match(t).hasMatch()); });
    d.setMinimumWidth(360);
    name->setFocus();
    if (d.choose() != 0 || name->text() == shown->text())
        return;
    authorize(shown, hostFace + ".set-static-hostname", [=, wanted = name->text()](bool yes) {
        if (yes)
            hostname.later(shown, hostFace, "SetStaticHostname", {wanted, true}, [=](const QDBusMessage &r) {
                if (r.type() == QDBusMessage::ErrorMessage)
                    return error(window, "System Properties", "The name could not be changed", r.errorMessage());
                shown->setText(wanted);
                message(window, "Computer Name Changes", "This computer is called " + wanted + " now", "Programs that are open might show the old name until you restart the computer.");
            });
    });
}

static void namePage(PropertySheet *d)
{
    auto *v = d->page("Computer Name");
    auto *h = new QHBoxLayout;
    auto *pic = new QLabel;
    pic->setPixmap(icon("computer").pixmap(QSize(32, 32), qApp->devicePixelRatio()));
    h->addWidget(pic), h->addSpacing(8);
    h->addWidget(label("Lin09 uses the following information to identify your computer on the network."), 1);
    v->addLayout(h);
    v->addSpacing(12);
    const auto pretty = hostname.get(hostFace, "PrettyHostname").toString();
    auto *about = new QLineEdit(pretty);
    auto *g = new QGridLayout;
    g->setHorizontalSpacing(12), g->setVerticalSpacing(10);
    g->addWidget(PropertySheet::caption("Computer &description:", about), 0, 0);
    g->addWidget(about, 0, 1);
    g->addWidget(label("For example: \"Kitchen Computer\" or \"Mary's Computer\"."), 1, 1);
    auto *name = label(QSysInfo::machineHostName());
    g->addWidget(label("Full computer name:", 1, {}, false), 2, 0);
    g->addWidget(name, 2, 1);
    if (const auto w = workgroup(); !w.isEmpty())
        g->addWidget(label("Workgroup:"), 3, 0), g->addWidget(label(w), 3, 1);
    g->setColumnStretch(1, 1);
    v->addLayout(g);
    v->addSpacing(14);
    h = new QHBoxLayout;
    h->addWidget(label("To rename this computer, click Change."), 1);
    h->addWidget(PropertySheet::button("&Change...", [=] { rename(d, name); }, true));
    v->addLayout(h);
    v->addStretch(1);
    d->whenSaved([=] {
        authorize(about, hostFace + ".set-machine-info", [=](bool yes) {
            if (yes)
                hostname.later(about, hostFace, "SetPrettyHostname", {about->text().trimmed(), true}, [=](const QDBusMessage &r) {
                    if (r.type() == QDBusMessage::ErrorMessage)
                        error(d, "System Properties", "The description could not be changed", r.errorMessage());
                });
        });
        return true;
    });
}

// ---------------------------------------------------------------- the start of the computer

/// The list of operating systems belongs to the administrator, even for reading
static void startupAndRecovery(QWidget *window)
{
    asAdmin(window, {"boot-list"}, [window](const QString &out) {
        const auto now = QJsonDocument::fromJson(out.toUtf8()).object();
        const auto all = now["entries"].toArray();
        if (all.isEmpty())
            return error(window, "Startup and Recovery", "Lin09 can't change the start of this computer", "There is no list of operating systems. That is so while Lin09 runs from a USB stick or a DVD.");
        Dialog d(window, "Startup and Recovery");
        auto *b = PropertySheet::box(d.body(), "System startup");
        auto *os = new QComboBox;
        for (const auto &e : all)
            os->addItem(e.toObject()["name"].toString(), e.toObject()["id"].toString());
        os->setCurrentIndex(qMax(0, os->findData(now["chosen"].toString())));
        b->addWidget(PropertySheet::caption("Default operating &system:", os));
        b->addWidget(os);
        const int seconds = now["seconds"].toInt();
        auto *show = new QCheckBox("&Time to display list of operating systems:");
        show->setChecked(seconds > 0);
        auto *time = new QSpinBox;
        time->setRange(1, 999), time->setValue(seconds > 0 ? seconds : 30);
        time->setMinimumWidth(64);
        time->setEnabled(seconds > 0);
        QObject::connect(show, &QCheckBox::toggled, time, &QWidget::setEnabled);
        PropertySheet::row(b, {show, time, label("seconds", 1, {}, false), nullptr});
        b = PropertySheet::box(d.body(), "System failure");
        auto *log = PropertySheet::check(b, "&Write an event to the system log", true);
        log->setEnabled(false);
        auto *again = PropertySheet::check(b, "Automatically &restart", now["restart"].toBool());
        d.addButton("OK", true);
        d.addButton("Cancel");
        d.setMinimumWidth(400);
        if (d.choose() != 0)
            return;
        const auto id = os->currentData().toString(), wait = QString::number(show->isChecked() ? time->value() : 0);
        const bool list = id != now["chosen"].toString() || wait.toInt() != seconds, stop = again->isChecked() != now["restart"].toBool();
        const auto failure = [window, on = again->isChecked()] { asAdmin(window, {"restart-after-failure", on ? "yes" : "no"}, [](const QString &) {}); };
        if (list)
            asAdmin(window, {"boot-menu", wait, id}, [stop, failure](const QString &) {
                if (stop)
                    failure();
            });
        else if (stop)
            failure();
    });
}

// ---------------------------------------------------------------- environment variables

using Variables = QMap<QString, QString>;

/// Variables of the user are in small files that systemd reads at the sign-in; those of everybody are in /etc/environment
static QString userFile() { return QDir::homePath() + "/.config/environment.d/90-lin09.conf"; }
static Variables readVariables(const QStringList &files)
{
    Variables all;
    static const QRegularExpression line("^\\s*(?:export\\s+)?([A-Za-z_][A-Za-z0-9_]*)\\s*=(.*)$");
    for (const auto &name : files) {
        QFile f(name);
        if (!f.open(QIODevice::ReadOnly))
            continue;
        for (const auto &l : QString::fromUtf8(f.readAll()).split('\n'))
            if (const auto m = line.match(l); m.hasMatch()) {
                auto v = m.captured(2).trimmed();
                if (v.size() > 1 && (v[0] == '"' || v[0] == '\'') && v.back() == v[0])
                    v = v.mid(1, v.size() - 2).replace("\\\"", "\"").replace("\\\\", "\\");
                all[m.captured(1)] = v;
            }
    }
    return all;
}
static Variables userVariables()
{
    QStringList files;
    const QDir d(QFileInfo(userFile()).path());
    for (const auto &f : d.entryList({"*.conf"}, QDir::Files, QDir::Name))
        files << d.filePath(f);
    return readVariables(files);
}
static bool writeUserVariables(const Variables &now)
{
    QString text = "# Variables of \"Environment Variables\" in the System Properties\n";
    for (auto i = now.cbegin(); i != now.cend(); ++i)
        text += i.key() + "=\"" + QString(i.value()).replace("\\", "\\\\").replace("\"", "\\\"") + "\"\n";
    QDir().mkpath(QFileInfo(userFile()).path());
    // a variable of another file that was deleted here must not come back from there
    const QDir d(QFileInfo(userFile()).path());
    for (const auto &name : d.entryList({"*.conf"}, QDir::Files))
        if (d.filePath(name) != userFile()) {
            QFile f(d.filePath(name));
            if (!f.open(QIODevice::ReadOnly))
                continue;
            QStringList kept;
            const auto lines = QString::fromUtf8(f.readAll()).split('\n');
            for (const auto &l : lines)
                if (const auto key = l.section('=', 0, 0).trimmed(); !l.contains('=') || now.contains(key))
                    kept << l;
            f.close();
            if (kept != lines && f.open(QIODevice::WriteOnly))
                f.write(kept.join('\n').toUtf8());
        }
    QFile f(userFile());
    return f.open(QIODevice::WriteOnly) && f.write(text.toUtf8()) == text.toUtf8().size();
}

static void environmentVariables(QWidget *window)
{
    Dialog d(window, "Environment Variables");
    struct Part {
        QTreeWidget *list;
        Variables old, now;
    };
    Part parts[2];
    parts[0].old = userVariables();
    parts[1].old = readVariables({"/etc/environment"});
    const QString titles[] = {"User variables for " + QString::fromLocal8Bit(qgetenv("USER")), "System variables"};
    for (int k = 0; k < 2; ++k) {
        auto &p = parts[k];
        p.now = p.old;
        auto *b = PropertySheet::box(d.body(), titles[k]);
        p.list = new QTreeWidget;
        p.list->setHeaderLabels({"Variable", "Value"});
        p.list->setRootIsDecorated(false);
        p.list->setFixedHeight(118);
        p.list->header()->resizeSection(0, 130);
        b->addWidget(p.list);
        const auto fill = [&p](const QString &select = {}) {
            p.list->clear();
            for (auto i = p.now.cbegin(); i != p.now.cend(); ++i) {
                auto *x = new QTreeWidgetItem(p.list, {i.key(), i.value()});
                if (i.key() == select)
                    p.list->setCurrentItem(x);
            }
        };
        const auto edit = [&d, &p, k, fill](const QString &name) {
            Dialog e(&d, QString(name.isEmpty() ? "New %1 Variable" : "Edit %1 Variable").arg(k ? "System" : "User"));
            auto *n = new QLineEdit(name), *v = new QLineEdit(p.now.value(name));
            auto *g = new QGridLayout;
            g->addWidget(PropertySheet::caption("Variable &name:", n), 0, 0), g->addWidget(n, 0, 1);
            g->addWidget(PropertySheet::caption("Variable &value:", v), 1, 0), g->addWidget(v, 1, 1);
            e.body()->addLayout(g);
            auto *ok = e.addButton("OK", true);
            e.addButton("Cancel");
            static const QRegularExpression good("^[A-Za-z_][A-Za-z0-9_]{0,99}$");
            const auto check = [=] { ok->setEnabled(good.match(n->text()).hasMatch()); };
            QObject::connect(n, &QLineEdit::textChanged, &e, check);
            check();
            e.setMinimumWidth(370);
            if (e.choose() != 0)
                return;
            p.now.remove(name);
            p.now[n->text()] = v->text();
            fill(n->text());
        };
        auto *change = new QPushButton("Edit..."), *add = new QPushButton("New..."), *remove = new QPushButton("Delete");
        const auto buttons = [=, &p] { change->setEnabled(p.list->currentItem()), remove->setEnabled(p.list->currentItem()); };
        QObject::connect(p.list, &QTreeWidget::currentItemChanged, &d, buttons);
        QObject::connect(add, &QPushButton::clicked, &d, [edit] { edit({}); });
        QObject::connect(change, &QPushButton::clicked, &d, [edit, &p] { edit(p.list->currentItem()->text(0)); });
        QObject::connect(p.list, &QTreeWidget::itemActivated, &d, [edit](QTreeWidgetItem *i) { edit(i->text(0)); });
        QObject::connect(remove, &QPushButton::clicked, &d, [&p, fill] { p.now.remove(p.list->currentItem()->text(0)), fill(); });
        PropertySheet::row(b, {nullptr, add, change, remove});
        fill();
        buttons();
    }
    d.body()->addWidget(label("New values count for everything that starts after you sign in again."));
    d.addButton("OK", true);
    d.addButton("Cancel");
    d.setMinimumWidth(410);
    if (d.choose() != 0)
        return;
    if (auto &p = parts[0]; p.now != p.old) {
        if (!writeUserVariables(p.now))
            return error(window, "Environment Variables", "The variables could not be saved", "Lin09 can't write to " + userFile());
        // programs that systemd starts from now on see them already
        for (auto i = p.old.cbegin(); i != p.old.cend(); ++i)
            if (!p.now.contains(i.key()))
                QProcess::startDetached("systemctl", {"--user", "unset-environment", i.key()});
        for (auto i = p.now.cbegin(); i != p.now.cend(); ++i)
            if (p.old.value(i.key()) != i.value())
                QProcess::startDetached("systemctl", {"--user", "set-environment", i.key() + "=" + i.value()});
    }
    if (auto &p = parts[1]; p.now != p.old) {
        QStringList args{"variables"};
        for (auto i = p.old.cbegin(); i != p.old.cend(); ++i)
            if (!p.now.contains(i.key()))
                args << i.key();
        for (auto i = p.now.cbegin(); i != p.now.cend(); ++i)
            if (!p.old.contains(i.key()) || p.old[i.key()] != i.value())
                args << i.key() + "=" + i.value();
        asAdmin(window, args, [](const QString &) {});
    }
}

// ---------------------------------------------------------------- access from other computers

static const QString server = "app-org.kde.krdpserver.service", vault = "KRDP";

static void own(const QString &method, const QVariantList &args, const QString &path = "/org/freedesktop/systemd1", const QString &face = "org.freedesktop.systemd1.Manager")
{
    auto m = QDBusMessage::createMethodCall("org.freedesktop.systemd1", path, face, method);
    m.setArguments(args);
    QDBusConnection::sessionBus().call(m, QDBus::Block, 8000);
}

/// The certificate that makes the connection secret, once for each user
static bool certificate(Settings &k)
{
    if (QFile::exists(k.get("Certificate", QString())) && QFile::exists(k.get("CertificateKey", QString())))
        return true;
    const auto dir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/krdpserver";
    QDir().mkpath(dir);
    const auto crt = dir + "/krdp.crt", key = dir + "/krdp.key";
    output("openssl", {"req", "-nodes", "-new", "-x509", "-newkey", "rsa:3072", "-keyout", key, "-out", crt, "-days", "3650", "-subj", "/CN=" + QSysInfo::machineHostName()}, 20000);
    QFile::setPermissions(key, QFile::ReadOwner | QFile::WriteOwner);
    k.set("Certificate", crt), k.set("CertificateKey", key);
    return QFile::exists(crt) && QFile::exists(key);
}

static void selectUsers(QWidget *window, QStringList *users, QHash<QString, QString> *passwords)
{
    Dialog d(window, "Remote Desktop Users");
    d.body()->addWidget(label("The people listed below can connect to this computer with a name and a password of their own. They see your desktop."));
    auto *l = new QListWidget;
    l->setFixedHeight(130);
    l->addItems(*users);
    d.body()->addWidget(l);
    d.body()->addWidget(label("You always have access with the name and password of your account."));
    auto *add = new QPushButton("A&dd..."), *remove = new QPushButton("&Remove");
    remove->setEnabled(false);
    PropertySheet::row(d.body(), {add, remove, nullptr});
    QHash<QString, QString> made;
    QObject::connect(l, &QListWidget::currentRowChanged, remove, [remove](int r) { remove->setEnabled(r >= 0); });
    QObject::connect(remove, &QPushButton::clicked, l, [l] { delete l->currentItem(); });
    QObject::connect(add, &QPushButton::clicked, l, [&] {
        Dialog e(&d, "Add a User");
        auto *n = new QLineEdit, *p = new QLineEdit, *q = new QLineEdit;
        p->setEchoMode(QLineEdit::Password), q->setEchoMode(QLineEdit::Password);
        auto *g = new QGridLayout;
        g->addWidget(PropertySheet::caption("User &name:", n), 0, 0), g->addWidget(n, 0, 1);
        g->addWidget(PropertySheet::caption("&Password:", p), 1, 0), g->addWidget(p, 1, 1);
        g->addWidget(PropertySheet::caption("&Confirm password:", q), 2, 0), g->addWidget(q, 2, 1);
        e.body()->addLayout(g);
        auto *ok = e.addButton("OK", true);
        e.addButton("Cancel");
        const auto check = [=] { ok->setEnabled(!n->text().trimmed().isEmpty() && !p->text().isEmpty() && p->text() == q->text() && l->findItems(n->text().trimmed(), Qt::MatchExactly).isEmpty()); };
        for (auto *x : {n, p, q})
            QObject::connect(x, &QLineEdit::textChanged, &e, check);
        check();
        e.setMinimumWidth(340);
        if (e.choose() == 0)
            l->addItem(n->text().trimmed()), made[n->text().trimmed()] = p->text();
    });
    d.addButton("OK", true);
    d.addButton("Cancel");
    d.setMinimumWidth(380);
    if (d.choose() != 0)
        return;
    users->clear();
    for (int i = 0; i < l->count(); ++i)
        *users << l->item(i)->text();
    passwords->insert(made);
}

static void remotePage(PropertySheet *d)
{
    auto *v = d->page("Remote");
    auto *b = PropertySheet::box(v, "Remote Desktop");
    b->addWidget(label("Click an option, and then specify who can connect, if needed."));
    b->addSpacing(4);
    const bool there = !QStandardPaths::findExecutable("krdpserver").isEmpty();
    const Settings k("krdpserverrc", "General");
    const auto state = output("systemctl", {"--user", "is-active", server}).trimmed();
    const bool on = there && (state == "active" || k.get("Autostart", false));
    auto *no = PropertySheet::radio(b, "&Don't allow connections to this computer", !on);
    auto *yes = PropertySheet::radio(b, "&Allow connections from other computers", on);
    yes->setEnabled(there);
    QStringList addresses;
    for (const auto &i : QNetworkInterface::allInterfaces())
        if (i.flags().testFlag(QNetworkInterface::IsRunning) && !i.flags().testFlag(QNetworkInterface::IsLoopBack))
            for (const auto &a : i.addressEntries())
                if (a.ip().protocol() == QAbstractSocket::IPv4Protocol && a.ip().isPrivateUse())
                    addresses << a.ip().toString();
    auto *where = label("Other computers connect to: " + QSysInfo::machineHostName() + (addresses.isEmpty() ? QString() : " or " + addresses.join(" or ")));
    where->setTextInteractionFlags(Qt::TextSelectableByMouse);
    auto *h = new QHBoxLayout;
    h->addSpacing(20), h->addWidget(where, 1);
    b->addLayout(h);
    auto users = std::make_shared<QStringList>(k.get("Users", QStringList()));
    auto passwords = std::make_shared<QHash<QString, QString>>();
    auto *help = new Link("Help me choose", nullptr, [] { QProcess::startDetached("lin09-help", {"remotedesktop"}); });
    help->wrap = false;
    auto *select = PropertySheet::button("&Select Users...", [=] {
        const auto old = *users;
        selectUsers(d, users.get(), passwords.get());
        if (*users != old || !passwords->isEmpty())
            d->setChanged(yes);
    });
    select->setEnabled(on);
    QObject::connect(yes, &QRadioButton::toggled, select, &QWidget::setEnabled);
    PropertySheet::row(b, {help, nullptr, select});
    b = PropertySheet::box(v, "Picture");
    auto *quality = PropertySheet::slider(b, "&Quality:", "Faster", "Sharper", 0, 10, k.get("Quality", 75) / 10);
    auto *adapt = PropertySheet::check(b, "Use a &lower quality when the connection is slow", k.get("AdaptiveQuality", true));
    if (!there)
        v->addWidget(label("The program for this, krdp, is not installed on this computer."));
    v->addStretch(1);
    d->whenSaved([=] {
        Settings s("krdpserverrc", "General");
        const bool allow = yes->isChecked();
        s.set("Quality", qMax(5, quality->value() * 10));
        s.set("AdaptiveQuality", adapt->isChecked());
        for (const auto &u : s.get("Users", QStringList()))
            if (!users->contains(u)) {
                auto *job = new QKeychain::DeletePasswordJob(vault, qApp);
                job->setKey(u), job->start();
            }
        for (auto i = passwords->cbegin(); i != passwords->cend(); ++i) {
            auto *job = new QKeychain::WritePasswordJob(vault, qApp);
            job->setKey(i.key()), job->setTextData(i.value()), job->start();
        }
        passwords->clear();
        s.set("Users", *users);
        s.set("SystemUserEnabled", true);
        s.set("Autostart", allow);
        if (allow && !certificate(s))
            return error(d, "System Properties", "Remote Desktop can't be turned on", "The certificate for secret connections could not be made."), false;
        const QString unit = "/org/freedesktop/systemd1/unit/" + QString(server).replace("-", "_2d").replace(".", "_2e");
        if (allow) {
            own("EnableUnitFiles", {QStringList{server}, false, true});
            // the server may show the desktop without a question each time
            auto m = QDBusMessage::createMethodCall("org.freedesktop.impl.portal.PermissionStore", "/org/freedesktop/impl/portal/PermissionStore", "org.freedesktop.impl.portal.PermissionStore", "SetPermission");
            m.setArguments({QString("kde-authorized"), true, QString("remote-desktop"), QString("org.kde.krdpserver"), QStringList{"yes"}});
            QDBusConnection::sessionBus().call(m, QDBus::Block, 5000);
        } else {
            own("DisableUnitFiles", {QStringList{server}, false});
        }
        own(allow ? "RestartUnit" : "StopUnit", {server, QString("replace")});
        if (allow != Firewall::passes("rdp"))
            Firewall::letThrough(d, "rdp", allow, [d](const QString &e) {
                if (!e.isEmpty() && e != cancelled)
                    error(d, "System Properties", "The firewall could not be changed", e);
            });
        return true;
    });
    Q_UNUSED(no)
}

// ----------------------------------------------------------------

QDialog *systemProperties()
{
    auto *d = new PropertySheet(nullptr, "System Properties", icon("lin09-system", "computer"));
    d->setFixedWidth(430);
    namePage(d);

    auto *v = d->page("Hardware");
    entry(v, "Device Manager", icon("lin09-devicemanager", "computer"), "The Device Manager lists all the hardware devices installed on your computer. Use the Device Manager to see which driver a device uses.",
          PropertySheet::button("&Device Manager", [] { run("lin09-controlpanel", {"devicemanager"}); }));
    entry(v, "Drivers", icon("lin09-update"), "Drivers are a part of Lin09. New drivers and new firmware for your devices come with Lin09 Update.", PropertySheet::button("&Lin09 Update", [] { run("lin09-controlpanel", {"update"}); }));
    v->addStretch(1);

    v = d->page("Advanced");
    v->addWidget(label("You must be an administrator to make most of these changes."));
    v->addSpacing(4);
    entry(v, "Performance", {}, "Visual effects and virtual memory", PropertySheet::button("&Settings...", [d] { performanceOptions(d)->show(); }));
    entry(v, "Signing In", {}, "Programs that start when you sign in, and windows that open again", PropertySheet::button("S&ettings...", [] { run("lin09-controlpanel", {"startup"}); }));
    entry(v, "Startup and Recovery", {}, "System startup and system failure", PropertySheet::button("Se&ttings...", [d] { startupAndRecovery(d); }, true));
    v->addSpacing(4);
    PropertySheet::row(v, {nullptr, PropertySheet::button("E&nvironment Variables...", [d] { environmentVariables(d); })});
    v->addStretch(1);

    remotePage(d);
    return d;
}
