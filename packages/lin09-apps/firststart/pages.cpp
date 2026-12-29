// SPDX-License-Identifier: GPL-2.0-or-later
// Name, password, updates and place
#include "accounts.h"
#include "dialogs.h"
#include "firststart.h"
#include <KColorScheme>
#include <KSharedConfig>
#include <QApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QRegularExpression>
#include <QRegularExpressionValidator>
#include <QToolButton>
#include <QVBoxLayout>

namespace Setup
{
constexpr int FieldWidth = 300;
static const QString Title = "Set Up Lin09";

/// A text with links to topics of the help
static QLabel *text(QWidget *page, const QString &html, bool wrap = true)
{
    QLabel *l = label(html, 1, {}, wrap);
    l->setOpenExternalLinks(false);
    QObject::connect(l, &QLabel::linkActivated, page, [page](const QString &topic) { showTopic(page, topic); });
    return l;
}

static void addField(QVBoxLayout *to, QLabel *name, QLineEdit *field)
{
    name->setBuddy(field);
    field->setFixedWidth(FieldWidth);
    to->addWidget(name);
    to->addWidget(field);
}

// Name

/// The round button at the lower left, for people who see, hear or move differently
static QToolButton *accessButton()
{
    auto *b = new QToolButton;
    b->setIcon(icon("preferences-desktop-accessibility"));
    b->setIconSize({28, 28});
    b->setAutoRaise(true);
    b->setToolTip("Ease of access");
    b->setAccessibleName("Ease of access");
    b->setPopupMode(QToolButton::InstantPopup);
    b->setStyleSheet("QToolButton::menu-indicator { image: none; }");
    auto *menu = new QMenu(b);
    menu->addAction(icon("preferences-desktop-text-to-speech"), "Read the screen aloud (Narrator)", b, [] { run("orca", {"--replace"}); });
    menu->addAction(icon("lin09-screenkeyboard"), "Type without the keyboard (On-Screen Keyboard)", b, [] {
        QDBusConnection::sessionBus().send(QDBusMessage::createMethodCall("org.kde.KWin", "/VirtualKeyboard", "org.kde.kwin.VirtualKeyboard", "forceActivate"));
    });
    QAction *contrast = menu->addAction(icon("preferences-desktop-color"), "See more contrast in colors (High Contrast)");
    contrast->setCheckable(true);
    QObject::connect(contrast, &QAction::toggled, b, [normal = qApp->palette()](bool on) {
        qApp->setPalette(on ? KColorScheme::createApplicationPalette(KSharedConfig::openConfig("/usr/share/color-schemes/Lin09ContrastBlack.colors", KConfig::SimpleConfig)) : normal);
    });
    b->setMenu(menu);
    return b;
}

NamePage::NamePage(Answers *answers)
    : Page({})
    , m_answers(answers)
    , m_name(new QLineEdit)
    , m_computer(new QLineEdit)
    , m_folder(label({}, .92, Qt::gray, false))
{
    canGoBack = false;
    m_name->setMaxLength(60);
    m_computer->setMaxLength(63);
    m_computer->setText("PC");
    m_folder->setTextFormat(Qt::PlainText);
    body()->setContentsMargins(12, 24, 14, 8);
    body()->addSpacing(40);
    body()->addWidget(new Logo(false), 0, Qt::AlignHCenter);
    body()->addSpacing(12);
    body()->addWidget(text(this, "Choose a user name for your <a href=\"users\">account</a> and name your computer to distinguish it on the network.", false), 0, Qt::AlignHCenter);
    body()->addSpacing(8);
    auto *fields = new QVBoxLayout;
    fields->setSpacing(4);
    addField(fields, label("Type a user &name (for example, John):", 1, {}, false), m_name);
    fields->addWidget(m_folder);
    fields->addSpacing(6);
    addField(fields, label("&Type a computer name:", 1, {}, false), m_computer);
    body()->addLayout(fields);
    body()->setAlignment(fields, Qt::AlignHCenter);
    body()->addStretch(1);
    auto *last = new QHBoxLayout;
    last->addWidget(accessButton());
    last->addStretch(1);
    last->addWidget(label("Lin09 is free software. It comes without any warranty.", 1, {}, false), 0, Qt::AlignBottom);
    body()->addLayout(last);
    addButton("&Next", true);
    connect(m_computer, &QLineEdit::textEdited, this, [this](const QString &t) {
        m_ownComputer = !t.isEmpty();
        change();
    });
    connect(m_name, &QLineEdit::textChanged, this, &NamePage::change);
    change();
}

void NamePage::shown()
{
    m_name->setFocus();
}

void NamePage::change()
{
    const QString name = m_name->text().simplified();
    if (!m_ownComputer) {
        static const QRegularExpression others("[^A-Za-z0-9-]");
        const QString own = plainLetters(name).section(' ', 0, 0).remove(others).left(40);
        m_computer->setText(own.isEmpty() ? QString("PC") : own + "-PC");
    }
    m_folder->setText(name.isEmpty() ? QString(" ") : QString("Your personal folder gets the name \"%1\".").arg(loginName(name)));
    nextButton()->setEnabled(!name.isEmpty() && !m_computer->text().isEmpty());
}

bool NamePage::confirm()
{
    static const QRegularExpression rule("^[A-Za-z0-9]([A-Za-z0-9-]*[A-Za-z0-9])?$");
    const QString name = m_name->text().simplified(), computer = m_computer->text().trimmed();
    if (const auto problem = nameProblem(name); !problem.isEmpty()) {
        error(this, Title, "The user name is not valid", problem);
        m_name->setFocus();
        return false;
    }
    if (!rule.match(computer).hasMatch() || computer.contains(QRegularExpression("^[0-9]+$"))) {
        error(this, Title, "The computer name is not valid", "Use only the letters A to Z, digits and hyphens. The name can't be only digits, and can't begin or end with a hyphen.");
        m_computer->setFocus();
        m_computer->selectAll();
        return false;
    }
    m_answers->name = name;
    m_answers->login = loginName(name);
    m_answers->computer = computer;
    return true;
}

// Password

PasswordPage::PasswordPage(Answers *answers)
    : Page("Set a password for your account")
    , m_answers(answers)
    , m_password(new QLineEdit)
    , m_again(new QLineEdit)
    , m_hint(new QLineEdit)
{
    m_password->setEchoMode(QLineEdit::Password);
    m_again->setEchoMode(QLineEdit::Password);
    m_hint->setMaxLength(200);
    body()->addWidget(label("Creating a password is a smart security precaution that helps protect your user account from unwanted users. Be sure to remember your password or keep it in a safe place."));
    body()->addSpacing(10);
    auto *fields = new QVBoxLayout;
    fields->setSpacing(4);
    addField(fields, label("Type a &password (recommended):", 1, {}, false), m_password);
    fields->addSpacing(8);
    addField(fields, label("&Retype your password:", 1, {}, false), m_again);
    fields->addSpacing(8);
    addField(fields, label("Type a password &hint:", 1, {}, false), m_hint);
    body()->addLayout(fields);
    body()->addSpacing(6);
    body()->addWidget(label("Choose a word or phrase that helps you remember your password.<br>If you forget your password, Lin09 will show you your hint."));
    body()->addStretch(1);
    addButton("&Next", true);
}

void PasswordPage::shown()
{
    m_password->setFocus();
}

bool PasswordPage::confirm()
{
    const QString password = m_password->text(), hint = m_hint->text().simplified();
    if (password != m_again->text()) {
        error(this, Title, "The passwords you typed do not match", "Please retype the password in both boxes.");
        m_again->clear();
        m_password->setFocus();
        m_password->selectAll();
        return false;
    }
    if (!password.isEmpty() && hint.contains(password, Qt::CaseInsensitive)) {
        error(this, Title, "The hint can't contain your password", "Everybody who sits at this computer can read the hint.");
        m_hint->setFocus();
        m_hint->selectAll();
        return false;
    }
    if (password.isEmpty()
        && ask(this, Title, "Do you want to continue without a password?", "Everybody who can sit at this computer can then open your files and change its settings. You can set a password later in the Control Panel.",
               {"Continue without a password", "Cancel"}, 1, icon("dialog-warning"))
            != 0)
        return false;
    m_answers->password = password;
    m_answers->hint = password.isEmpty() ? QString() : hint;
    return true;
}

// Updates

UpdatesPage::UpdatesPage(Answers *answers)
    : Page("Help protect your computer and improve Lin09 automatically")
{
    hasFooter = false;
    const struct {
        const char *icon, *title, *text, *mode;
        int size;
    } ways[] = {{"security-high", "&Use recommended settings", "Install important and recommended updates automatically, for Lin09 and for its programs.", "automatic", 60},
                {"security-high", "&Install important updates only", "Only install security updates and other important updates automatically.", "important", 44},
                {"security-low", "&Ask me later", "Until you decide, your computer might be vulnerable to security threats.", "ask", 44}};
    for (const auto &way : ways) {
        auto *c = new Choice(icon(way.icon), way.title, way.text, nullptr, 60);
        c->pictureSize = way.size;
        c->titleColor = blue();
        connect(c, &QAbstractButton::clicked, this, [this, answers, mode = QString(way.mode)] {
            answers->updates = mode;
            Q_EMIT next();
        });
        body()->addWidget(c);
        if (!m_first)
            m_first = c;
    }
    body()->addSpacing(14);
    auto *more = new Link("&Learn more about each option", nullptr, [this] { showTopic(this, "updates"); });
    more->mnemonic = true;
    body()->addWidget(more, 0, Qt::AlignLeft);
    body()->addWidget(label("The updates come from the servers of Fedora and from Lin09's own page. No information about you is sent to the makers of Lin09. To change these settings later, open Lin09 Update in the Control Panel."));
    body()->addStretch(1);
}

void UpdatesPage::shown()
{
    m_first->setFocus();
}

// Place

LocationPage::LocationPage(Answers *answers)
    : Page("Select your computer's current location")
{
    hasFooter = false;
    body()->addWidget(label("This computer is connected to a network. Lin09 will automatically apply the correct network settings based on the network's location."));
    body()->addSpacing(8);
    const struct {
        const char *icon, *title, *text, *zone;
    } places[] = {
        {"lin09-network-home", "&Home network", "If all the computers on this network are at your home, and you recognize them, this is a trusted home network. Don't choose this for public places such as coffee shops or airports.", "home"},
        {"lin09-network-work", "&Work network", "If all the computers on this network are at your workplace, and you recognize them, this is a trusted work network. Don't choose this for public places such as coffee shops or airports.", "work"},
        {"lin09-network-public", "&Public network", "If you don't recognize all the computers on the network (for example, you're in a coffee shop or airport, or you have mobile broadband), this is a public network and is not trusted.", "public"}};
    for (const auto &place : places) {
        auto *c = new Choice(icon(place.icon), place.title, place.text, nullptr, 60);
        c->titleColor = blue();
        connect(c, &QAbstractButton::clicked, this, [this, answers, zone = QString(place.zone)] {
            answers->location = zone;
            Q_EMIT next();
        });
        body()->addWidget(c);
        m_public = c;
    }
    body()->addSpacing(8);
    body()->addWidget(label("If you aren't sure, select Public network."));
    body()->addStretch(1);
}

void LocationPage::shown()
{
    m_public->setFocus();
}
}
