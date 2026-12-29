// SPDX-License-Identifier: GPL-2.0-or-later
// User Accounts: the own account, the accounts of other people, and the small pages that change one thing
#include "accounts.h"
#include "look.h"
#include "pages.h"
#include "system.h"
#include <QBuffer>
#include <QButtonGroup>
#include <QDir>
#include <QFileDialog>
#include <QImageReader>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLineEdit>
#include <QPainter>
#include <QProcess>
#include <QPushButton>
#include <QRadioButton>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QVBoxLayout>

using namespace Lin09;

void changeAccount(Sheet *page, const QJsonObject &request, std::function<void()> then)
{
    page->setEnabled(false);
    auto *p = new QProcess(qApp); // it goes on when somebody leaves the page
    QObject::connect(p, &QProcess::finished, p, &QObject::deleteLater);
    QObject::connect(p, &QProcess::finished, page, [page, p, then](int code) {
        page->setEnabled(true);
        if (code == 126 || code == 127) // "No"
            return;
        const auto answer = QJsonDocument::fromJson(p->readAllStandardOutput()).object();
        if (answer["done"].toBool())
            then();
        else
            error(page, "User Accounts", "The account could not be changed", answer["problem"].toString("The part of the Control Panel that changes accounts did not answer.").toHtmlEscaped());
    });
    p->start("pkexec", {"/usr/libexec/lin09-accounts-helper", request.contains("do") ? "manage" : "own-password"});
    p->write(QJsonDocument(request).toJson(QJsonDocument::Compact));
    p->closeWriteChannel();
}

namespace
{
const QString title = "User Accounts", pictures = "/usr/share/plasma/avatars/photos";

/// The pages in the order of catalog.cpp
enum Page { Own, All, One, New, Password, NoPassword, Picture, Name, Type, Delete, Control };

QString address(Page page, const Account &a = {})
{
    return "users/" + QString::number(page) + (a.login.isEmpty() || a.own() ? QString() : "?" + a.login);
}
/// Where the small pages lead back to
QString home(const Account &a) { return a.own() ? QStringLiteral("users") : address(One, a); }
QString owner(const Account &a) { return a.own() ? QStringLiteral("your") : a.name.toHtmlEscaped() + "'s"; }

void change(Sheet *page, const QJsonObject &request, std::function<void()> then) { changeAccount(page, request, std::move(then)); }

QStringList facts(const Account &a)
{
    QStringList l{a.kind()};
    if (a.password)
        l << "Password protected";
    return l;
}

/// The picture of an account with its name and kind
QWidget *card(const Account &a, int size = 48)
{
    auto *w = new QWidget;
    auto *h = new QHBoxLayout(w);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(10);
    auto *picture = new QLabel;
    picture->setPixmap(accountPicture(a, size, qApp->devicePixelRatio()));
    h->addWidget(picture, 0, Qt::AlignTop);
    auto *text = label("<b>" + a.name.toHtmlEscaped() + "</b><br>" + facts(a).join("<br>"), 1, {}, false);
    h->addWidget(text, 0, Qt::AlignTop);
    h->addStretch(1);
    return w;
}

/// One of the accounts to choose from
class AccountButton : public QAbstractButton
{
public:
    AccountButton(const Account &a, const QPixmap &picture) : m_facts(facts(a)), m_picture(picture), m_hover(new Hover(this, 140))
    {
        setText(a.name);
        setAccessibleDescription(m_facts.join(", "));
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::StrongFocus);
        setFixedSize(sizeHint());
    }
    QSize sizeHint() const override { return {300, 70}; }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        if (m_hover->value() > 0 || hasFocus() || isDown()) {
            p.setOpacity(isDown() || hasFocus() ? 1 : m_hover->value());
            Look::row(&p, rect(), isDown() || hasFocus(), true, true);
            p.setOpacity(1);
        }
        p.drawPixmap(10, 11, m_picture);
        const int x = 70, line = fontMetrics().height() + 1;
        int y = (height() - line * (1 + m_facts.size())) / 2;
        p.setPen(palette().color(QPalette::Text));
        p.drawText(QRect(x, y, width() - x - 6, line), Qt::AlignVCenter, fontMetrics().elidedText(text(), Qt::ElideRight, width() - x - 6));
        p.setPen(isDark(this) ? QColor(0xa9b6c6) : QColor(0x6d6d6d));
        for (const auto &fact : std::as_const(m_facts))
            p.drawText(QRect(x, y += line, width() - x - 6, line), Qt::AlignVCenter, fact);
    }
    void keyPressEvent(QKeyEvent *e) override
    {
        if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter)
            click();
        else
            QAbstractButton::keyPressEvent(e);
    }

private:
    QStringList m_facts;
    QPixmap m_picture;
    Hover *m_hover;
};

/// Links under each other. The shield of those that ask for the password stands beside them.
class Links : public QWidget
{
public:
    explicit Links(Panel *panel) : m_panel(panel)
    {
        m_grid = new QGridLayout(this);
        m_grid->setContentsMargins(0, 0, 0, 0);
        m_grid->setHorizontalSpacing(6);
        m_grid->setVerticalSpacing(9);
        m_grid->setColumnMinimumWidth(0, 16);
        m_grid->setColumnStretch(1, 1);
    }
    void add(const QString &text, const QString &target, bool shield = false)
    {
        const int row = m_grid->rowCount();
        if (shield) {
            auto *sign = new QLabel;
            sign->setPixmap(icon("lin09-shield", "security-high").pixmap(QSize(16, 16), devicePixelRatio()));
            m_grid->addWidget(sign, row, 0, Qt::AlignVCenter);
        }
        auto *l = new Link(text, nullptr, [panel = m_panel, target] { panel->go(target); });
        l->wrap = false;
        m_grid->addWidget(l, row, 1, Qt::AlignLeft | Qt::AlignVCenter);
    }
    void gap() { m_grid->setRowMinimumHeight(m_grid->rowCount(), 8); }

private:
    Panel *m_panel;
    QGridLayout *m_grid;
};

// ---------------------------------------------------------------- the small pages

/// A question, the account, and what to fill in. Two buttons end it.
class Small : public Sheet
{
public:
    Small(Panel *panel, const QString &heading, const Account &a) : Sheet(panel, heading), account(a)
    {
        pane = false;
        body()->setContentsMargins(40, 22, 40, 20);
        if (!a.login.isEmpty())
            add(card(a)), gap(8);
    }
    /// Something at the left edge of the column, not wider than it wants to be
    void put(QWidget *w, int indent = 58, int width = 0)
    {
        auto *h = new QHBoxLayout;
        h->setContentsMargins(indent, 0, 0, 0);
        h->addWidget(w, width ? 100 : 0);
        h->addStretch(1);
        if (width)
            w->setMaximumWidth(width);
        add(h);
    }
    QLineEdit *field(const QString &name, bool secret)
    {
        auto *f = new QLineEdit;
        f->setPlaceholderText(name);
        f->setAccessibleName(name);
        f->setFixedWidth(260);
        if (secret)
            f->setEchoMode(QLineEdit::Password);
        connect(f, &QLineEdit::returnPressed, this, [this] { m_ok->click(); });
        put(f);
        if (!m_first)
            m_first = f;
        return f;
    }
    void note(const QString &html)
    {
        auto *l = label(html);
        connect(l, &QLabel::linkActivated, this, [](const QString &topic) { help(topic); });
        put(l, 58, 560);
    }
    /// The button that does it, and the way back
    QPushButton *buttons(const QString &text, std::function<void()> f, const QString &back = {})
    {
        gap(10);
        auto *h = new QHBoxLayout;
        h->setContentsMargins(58, 0, 0, 0);
        m_ok = new QPushButton(text);
        auto *cancel = new QPushButton("Cancel");
        m_ok->setMinimumWidth(110), cancel->setMinimumWidth(84);
        m_ok->setDefault(true);
        h->addStretch(1), h->addWidget(m_ok), h->addWidget(cancel);
        auto *row = new QWidget;
        row->setFixedWidth(618);
        row->setLayout(h);
        put(row, 0);
        stretch();
        connect(m_ok, &QPushButton::clicked, this, f);
        connect(cancel, &QPushButton::clicked, this, [this, back] { m_panel->go(back.isEmpty() ? home(account) : back); });
        if (m_first)
            setFocusProxy(m_first);
        return m_ok;
    }
    void refuse(const QString &what, const QString &why, QLineEdit *f)
    {
        error(this, title, what, why);
        f->setFocus();
        f->selectAll();
    }
    void done() { m_panel->go(home(account)); }
    Panel *panel() const { return m_panel; }
    const Account account;

private:
    QPushButton *m_ok = nullptr;
    QLineEdit *m_first = nullptr;
};

/// The kinds of accounts with their explanations; the first is the standard user
QButtonGroup *kinds(Small *s, bool administrator)
{
    auto *group = new QButtonGroup(s);
    for (const auto &[id, name, text] : {std::tuple{0, "Standard user", "Standard account users can use most software and change settings that do not affect other users or the security of the computer."},
                                         {1, "Administrator", "Administrators have complete access to the computer and can make any desired changes. Depending on the notification settings, administrators type their password before a change that affects other users."}}) {
        auto *b = new QRadioButton(name);
        QFont f = b->font();
        f.setBold(true);
        b->setFont(f);
        b->setChecked(administrator == (id == 1));
        group->addButton(b, id);
        s->put(b);
        s->put(label(text), 76, 540);
        s->gap(6);
    }
    s->note("We recommend that you protect every account with a strong password.<br><br><a href=\"users\">Why is a standard account recommended?</a>");
    return group;
}

class PasswordPage : public Small
{
public:
    PasswordPage(Panel *panel, const Account &a) : Small(panel, (a.password ? "Change " : "Create a password for ") + owner(a) + (a.password ? " password" : " account"), a)
    {
        if (!a.own() && a.password)
            note("You are changing the password for " + a.name.toHtmlEscaped() + ". The vault with the saved passwords of " + a.name.toHtmlEscaped() + " keeps the old one, and asks for it once."), gap(6);
        if (a.own() && a.password)
            m_old = field("Current password", true), gap(6);
        m_new = field("New password", true);
        m_again = field("Confirm new password", true);
        gap(4);
        note("If your password contains capital letters, they must be typed the same way every time you log on.");
        gap(6);
        m_hint = field("Type a password hint", false);
        m_hint->setMaxLength(200);
        note("The password hint will be visible to everyone who uses this computer.<br><a href=\"users\">What is a password hint?</a>");
        buttons(a.password ? "Change password" : "Create password", [this] { save(); });
    }

private:
    void save()
    {
        if (m_new->text().isEmpty())
            return refuse("Type a new password", "To use the account without a password, choose \"Remove " + QString(account.own() ? "your" : "the") + " password\" on the page before.", m_new);
        if (m_new->text() != m_again->text()) {
            m_again->clear();
            return refuse("The passwords you typed do not match", "Please retype the new password in both boxes.", m_new);
        }
        QJsonObject request{{"password", m_new->text()}, {"hint", m_hint->text()}};
        if (account.own())
            request["old"] = m_old ? m_old->text() : QString();
        else
            request["do"] = "password", request["login"] = account.login;
        change(this, request, [this] {
            if (account.own())
                offerVaultPassword(panel());
            done();
        });
    }
    QLineEdit *m_old = nullptr, *m_new, *m_again, *m_hint;
};

class PicturePage : public Small
{
public:
    PicturePage(Panel *panel, const Account &a) : Small(panel, "Choose a new picture for " + owner(a) + " account", a)
    {
        put(label("The picture you choose will appear on the Welcome screen and on the Start menu."), 0, 618);
        m_gallery = new Gallery({72, 72}, {86, 86});
        m_gallery->setFrameShape(QFrame::StyledPanel);
        m_gallery->setFixedWidth(618);
        const auto files = QDir(pictures).entryInfoList({"*.png", "*.jpg"}, QDir::Files, QDir::Name);
        for (const auto &file : files) {
            auto *i = new QListWidgetItem(QIcon(accountPicture(file.filePath(), 72, devicePixelRatio())), {}, m_gallery);
            i->setData(Qt::UserRole, file.filePath());
            i->setData(Qt::AccessibleTextRole, file.completeBaseName());
            i->setToolTip(file.completeBaseName());
        }
        put(m_gallery, 0);
        gap(4);
        action("Browse for more pictures...", [this] {
            const auto file = QFileDialog::getOpenFileName(this, "Open", QStandardPaths::writableLocation(QStandardPaths::PicturesLocation), "Pictures (*.png *.jpg *.jpeg *.bmp *.gif *.webp *.svg);;All files (*)");
            if (!file.isEmpty())
                save(file);
        }, icon("folder-pictures"));
        auto *ok = buttons("Change Picture", [this] {
            if (const auto *i = m_gallery->currentItem())
                save(i->data(Qt::UserRole).toString());
        });
        ok->setEnabled(false);
        connect(m_gallery, &QListWidget::currentItemChanged, ok, [ok](const QListWidgetItem *i) { ok->setEnabled(i); });
        connect(m_gallery, &QListWidget::itemActivated, ok, &QPushButton::click);
        setFocusProxy(m_gallery);
    }

private:
    void save(const QString &file)
    {
        // The accounts service takes only small files. So everybody gets the same size.
        QImageReader reader(file);
        reader.setAutoTransform(true);
        const auto whole = reader.read();
        if (whole.isNull())
            return error(this, title, "The picture could not be opened", (file + "<br>" + reader.errorString()).toHtmlEscaped());
        const int side = qMin(whole.width(), whole.height());
        const auto small = whole.copy((whole.width() - side) / 2, (whole.height() - side) / 2, side, side).scaled(256, 256, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        QByteArray data;
        QBuffer buffer(&data);
        buffer.open(QIODevice::WriteOnly);
        small.save(&buffer, "PNG");
        if (!account.own())
            return change(this, {{"do", "picture"}, {"login", account.login}, {"picture", QString::fromLatin1(data.toBase64())}}, [this] { done(); });
        // programs of KDE look for this one, the sign-in screen for the copy of the accounts service
        const auto mine = QDir::homePath() + "/.face.icon";
        QFile::remove(mine);
        QFile f(mine);
        if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size())
            return error(this, title, "The picture could not be saved", f.errorString().toHtmlEscaped());
        f.close();
        const auto answer = Bus{"org.freedesktop.Accounts", "/org/freedesktop/Accounts/User" + QString::number(account.uid)}.call("org.freedesktop.Accounts.User", "SetIconFile", {mine});
        if (answer.type() == QDBusMessage::ErrorMessage)
            return error(this, title, "The sign-in screen does not get the new picture", answer.errorMessage().toHtmlEscaped());
        done();
    }
    Gallery *m_gallery;
};
}

// ---------------------------------------------------------------- the pages

PageView *usersPage(Panel *panel, const QString &login)
{
    const auto a = account(login);
    auto *s = new Sheet(panel, a.own() ? QStringLiteral("Make changes to your user account") : "Make changes to " + owner(a) + " account");
    s->tabs = false;
    s->pane = a.own();
    s->left = {{"Manage your credentials", "credentials"}, {"Sign in automatically", "signin"}, {"Online accounts", "kcm:kcm_kaccounts"}, {"Lock this computer after a while", "lock"}, {"Choose what happens at sign-in", "startup/1"}};
    auto *h = new QHBoxLayout;
    auto *links = new Links(panel);
    const bool other = !a.own();
    const QString whose = other ? "the" : "your";
    if (other)
        links->add("Change the account name", address(Name, a), true);
    links->add(a.password ? "Change " + whose + " password" : other ? "Create a password" : "Create a password for your account", address(Password, a), other);
    if (a.password)
        links->add("Remove " + whose + " password", address(NoPassword, a), other);
    links->add("Change " + whose + " picture", address(Picture, a), other);
    if (!other)
        links->add("Change your account name", address(Name, a), true);
    links->add("Change " + whose + " account type", address(Type, a), true);
    if (other)
        links->add("Delete the account", address(Delete, a), true);
    links->gap();
    links->add("Manage another account", address(All), true);
    if (!other)
        links->add("Change User Account Control settings", address(Control), true);
    h->addWidget(links, 1, Qt::AlignTop);
    auto *c = card(a, 64);
    c->setMinimumWidth(250);
    h->addWidget(c, 0, Qt::AlignTop);
    s->add(h);
    s->stretch();
    return s;
}

PageView *accountsPage(Panel *panel, const QString &)
{
    auto *s = new Sheet(panel, "Choose the account you would like to change");
    s->pane = false;
    s->body()->setContentsMargins(40, 22, 40, 20);
    auto *frame = new QFrame;
    frame->setObjectName("accounts");
    frame->setStyleSheet(QString("QFrame#accounts { border: 1px solid %1; }").arg(Look::c(0xd9d9d9).name()));
    auto *flow = new Flow;
    auto *v = new QVBoxLayout(frame);
    v->setContentsMargins(10, 10, 10, 10);
    v->addWidget(flow);
    for (const auto &a : accounts()) {
        auto *b = new AccountButton(a, accountPicture(a, 48, panel->devicePixelRatio()));
        QObject::connect(b, &QAbstractButton::clicked, panel, [panel, a] { panel->go(a.own() ? QStringLiteral("users") : address(One, a)); });
        flow->add(b);
    }
    s->add(frame);
    s->gap(4);
    s->link("Create a new account", address(New), icon("lin09-shield", "security-high"));
    s->action("What is a user account?", [] { help("users"); });
    s->gap(14);
    s->section("Additional things you can do");
    s->link("Sign in automatically when the computer starts", "signin");
    s->link("Go to the main User Accounts page", "users");
    s->stretch();
    return s;
}

PageView *accountPage(Panel *panel, const QString &login)
{
    const auto a = account(login);
    return login.isEmpty() || a.login.isEmpty() ? accountsPage(panel, {}) : usersPage(panel, login);
}

PageView *newAccountPage(Panel *panel, const QString &)
{
    auto *s = new Small(panel, "Name the account and choose an account type", {});
    s->note("This name will appear on the Welcome screen and on the Start menu.");
    auto *name = s->field("New account name", false);
    name->setMaxLength(60);
    auto *folder = label({}, .92, Qt::gray, false);
    folder->setTextFormat(Qt::PlainText);
    s->put(folder);
    s->gap(8);
    auto *kind = kinds(s, false);
    auto *ok = s->buttons("Create Account", [=] {
        if (const auto problem = nameProblem(name->text()); !problem.isEmpty())
            return s->refuse("The name can't be used", problem, name);
        change(s, {{"do", "create"}, {"name", name->text().simplified()}, {"login", loginName(name->text().simplified())}, {"administrator", kind->checkedId() == 1}}, [panel] { panel->go(address(All)); });
    }, address(All));
    const auto look = [=] {
        const auto text = name->text().simplified();
        ok->setEnabled(!text.isEmpty());
        folder->setText(text.isEmpty() ? QString(" ") : QString("The personal folder gets the name \"%1\".").arg(loginName(text)));
    };
    QObject::connect(name, &QLineEdit::textChanged, s, look);
    look();
    return s;
}

PageView *accountPasswordPage(Panel *panel, const QString &login) { return new PasswordPage(panel, account(login)); }
PageView *accountPicturePage(Panel *panel, const QString &login) { return new PicturePage(panel, account(login)); }

PageView *accountNoPasswordPage(Panel *panel, const QString &login)
{
    const auto a = account(login);
    auto *s = new Small(panel, "Are you sure you want to remove " + owner(a) + " password?", a);
    s->note(a.own() ? QStringLiteral("If you remove your password, anyone can sign in to your account and change your settings. An administrator without a password can also change the computer with one click.")
                    : "If you remove this password, anyone can sign in to the account of " + a.name.toHtmlEscaped() + " and change its settings.");
    s->gap(4);
    auto *old = a.own() ? s->field("Current password", true) : nullptr;
    s->buttons("Remove Password", [=] {
        QJsonObject request{{"password", ""}};
        if (old)
            request["old"] = old->text();
        else
            request["do"] = "password", request["login"] = a.login;
        change(s, request, [=] {
            if (a.own())
                offerVaultPassword(panel);
            s->done();
        });
    });
    return s;
}

PageView *accountNamePage(Panel *panel, const QString &login)
{
    const auto a = account(login);
    auto *s = new Small(panel, "Type a new account name" + (a.own() ? QString() : " for " + a.name.toHtmlEscaped() + "'s account"), a);
    auto *name = s->field("New account name", false);
    name->setMaxLength(60);
    s->note("This name will appear on the Welcome screen and on the Start menu. The personal folder keeps its name, \"" + a.login.toHtmlEscaped() + "\".");
    auto *ok = s->buttons("Change Name", [=] {
        if (const auto problem = nameProblem(name->text()); !problem.isEmpty())
            return s->refuse("The name can't be used", problem, name);
        change(s, {{"do", "rename"}, {"login", a.login}, {"name", name->text().simplified()}}, [s] { s->done(); });
    });
    ok->setEnabled(false);
    QObject::connect(name, &QLineEdit::textChanged, ok, [ok](const QString &t) { ok->setEnabled(!t.simplified().isEmpty()); });
    return s;
}

PageView *accountTypePage(Panel *panel, const QString &login)
{
    const auto a = account(login);
    auto *s = new Small(panel, "Choose a new account type" + (a.own() ? QString() : " for " + a.name.toHtmlEscaped()), a);
    auto *kind = kinds(s, a.administrator);
    int administrators = 0;
    for (const auto &x : accounts())
        administrators += x.administrator;
    if (a.administrator && administrators == 1) {
        kind->button(0)->setEnabled(false);
        s->gap(6);
        s->note("This is the only administrator of the computer, so it must stay one. Before you change this account, make another account an administrator.");
    }
    auto *ok = s->buttons("Change Account Type", [=] { change(s, {{"do", "type"}, {"login", a.login}, {"administrator", kind->checkedId() == 1}}, [s] { s->done(); }); });
    ok->setEnabled(false);
    QObject::connect(kind, &QButtonGroup::idToggled, ok, [=] { ok->setEnabled((kind->checkedId() == 1) != a.administrator); });
    return s;
}

PageView *deleteAccountPage(Panel *panel, const QString &args)
{
    const auto a = account(args.section(' ', 0, 0));
    if (args.isEmpty() || a.login.isEmpty() || a.own())
        return accountsPage(panel, {});
    const auto name = a.name.toHtmlEscaped(), step = args.section(' ', 1, 1);
    if (step.isEmpty()) {
        auto *s = new Small(panel, "Do you want to keep " + name + "'s files?", a);
        s->note("Before you delete the account of " + name + ", Lin09 can save the contents of its Desktop, Documents, Downloads, Music, Pictures and Videos folders in a new folder called \"" + name
                + "\" on your desktop. The settings and saved passwords of " + name + " can't be kept.");
        auto *ok = s->buttons("Delete Files", [=] { panel->go(address(Delete, a) + " files"); });
        auto *keep = new QPushButton("Keep Files");
        keep->setMinimumWidth(110);
        QObject::connect(keep, &QPushButton::clicked, s, [=] { panel->go(address(Delete, a) + " keep"); });
        static_cast<QHBoxLayout *>(ok->parentWidget()->layout())->insertWidget(2, keep);
        s->setFocusProxy(keep);
        return s;
    }
    const bool keep = step == "keep";
    auto *s = new Small(panel, "Are you sure you want to delete " + name + "'s account?", a);
    s->note(keep ? "Lin09 will save the files of " + name + " in a new folder called \"" + name + "\" on your desktop, and then delete the account." : "Lin09 will delete all of " + name + "'s files, and then delete the account. The files can't be brought back.");
    s->buttons("Delete Account", [=] {
        change(s, {{"do", "delete"}, {"login", a.login}, {"keep", keep}, {"to", QStandardPaths::writableLocation(QStandardPaths::DesktopLocation)}}, [panel] { panel->go(address(All)); });
    });
    return s;
}
