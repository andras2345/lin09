// SPDX-License-Identifier: GPL-2.0-or-later
#include "passwords.h"
#include "look.h"
#include <QAbstractButton>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QDialog>
#include <QElapsedTimer>
#include <QFormLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QTextDocumentFragment>
#include <QTimer>

using namespace Look;

namespace
{
constexpr int Width = 430, Picture = 32, Left = 14, Right = 16, Gap = 12; ///< of the white part

QString s_trouble; ///< why the last answer was no good, for the window that asks again

/// The last answer, without its password
struct {
    QString place, user;
    QElapsedTimer age;
} s_last;

/// The grey strip with the buttons
class Strip : public QWidget
{
protected:
    void paintEvent(QPaintEvent *) override
    {
        dark = palette().color(QPalette::Window).lightness() < 110;
        QPainter p(this);
        p.fillRect(rect(), c(0xf0f0f0));
        p.fillRect(0, 0, width(), 1, c(0xdfdfdf));
    }
};

/// The key in the user's own files is locked with a passphrase
bool forKey(const QString &sentence)
{
    static const QRegularExpression key("^Passphrase( for private key)?:? *$");
    return key.match(sentence).hasMatch();
}

/// What the password is for: \\server\share, or the address in the line under KDE's sentence. Empty for any other question.
QString placeIn(const QString &sentence, const QString &line)
{
    static const QRegularExpression share("^Please enter authentication information for:\nServer = (.+)\nShare = (.+)$");
    static const QRegularExpression server("^<qt>Please enter authentication information for <b>(.+)</b></qt>$");
    if (const auto m = share.match(sentence); m.hasMatch())
        return "\\\\" + m.captured(1) + '\\' + m.captured(2);
    if (const auto m = server.match(sentence); m.hasMatch())
        return "\\\\" + m.captured(1);
    static const QStringList known{"Please enter your username and password.", "Please enter your password.", "You need to supply a username and a password to access this site."};
    return known.contains(sentence) || forKey(sentence) ? QTextDocumentFragment::fromHtml(line).toPlainText() : QString();
}

/// KDE's reason, without its question "Do you want to retry?" in the last line
QString inOurWords(const QString &text)
{
    const auto t = text.left(text.lastIndexOf('\n')).trimmed();
    if (t == "Incorrect username or password")
        return "The user name or password is incorrect.";
    if (t == "Incorrect or invalid passphrase")
        return "The passphrase is incorrect.";
    static const QString said = "Server replied:\n";
    if (const auto i = t.indexOf(said); i >= 0)
        return "The user name or password is incorrect. The server says: " + t.mid(i + said.size()).simplified();
    return t;
}

void askForPassword(QDialog *d)
{
    auto *key = d->findChild<QLabel *>("pixmapLabel"), *text = d->findChild<QLabel *>("prompt");
    auto *fields = d->findChild<QWidget *>("credentialsGroup");
    auto *form = d->findChild<QFormLayout *>("formLayout");
    auto *several = d->findChild<QComboBox *>(); // when names are known already
    auto *user = several ? several->lineEdit() : d->findChild<QLineEdit *>("userEdit");
    auto *password = d->findChild<QLineEdit *>("passwordlineedit");
    auto *keep = d->findChild<QCheckBox *>("keepCheckBox");
    auto *guest = d->findChild<QRadioButton *>("anonymousRadioButton"), *named = d->findChild<QRadioButton *>("usePasswordButton");
    auto *buttons = d->findChild<QDialogButtonBox *>("buttonBox");
    if (!key || !text || !fields || !form || !user || !password || !keep || !guest || !named || !buttons)
        return; // KDE changed its window: then it stays as it is
    if (d->property("lin09").toBool())
        return; // shown once more
    d->setProperty("lin09", true);

    // --- words
    int row = 0;
    const auto line = [&]() -> QLabel * { // a site, for example
        for (; row < form->rowCount(); ++row)
            if (auto *i = form->itemAt(row, QFormLayout::FieldRole))
                if (auto *l = qobject_cast<QLabel *>(i->widget()))
                    return l;
        return nullptr;
    }();
    const auto sentence = text->text().trimmed();
    const auto place = placeIn(sentence, line ? line->text() : QString());
    const bool passphrase = forKey(sentence);
    // a server can ask what it wants, for a code from a phone for example. When the answer may be read, KDE takes the user name's field for it
    const bool question = place.isEmpty() && (sentence.endsWith(':') || sentence.endsWith('?')), open = question && d->windowTitle().startsWith("SFTP Login") && user->isVisibleTo(d);
    auto title = d->windowTitle().remove(QRegularExpression("^SFTP Login( - )?"));
    if (!place.isEmpty()) {
        title = passphrase ? "Enter your passphrase" : "Enter network password";
        auto shown = place;
        if (user->isVisibleTo(d)) // the name has its field
            shown.replace(QRegularExpression("(?<=//)[^@/]*@"), {});
        const auto ask = [&](const char *space) { return (passphrase ? "Enter the passphrase of your key to connect to:" : "Enter your password to connect to:") + (space + shown); };
        const bool fits = text->fontMetrics().horizontalAdvance(ask(" ")) < Width - Left - Picture - Gap - Right;
        shown.replace('\\', QString("\\\u200b")); // a long one can go on in the next line there
        text->setTextFormat(Qt::PlainText);
        text->setText(ask(fits ? " " : "\n"));
        if (line)
            form->setRowVisible(row, false);
    } else if (title.isEmpty() || title == "Authentication Dialog")
        title = "Enter your credentials";
    d->setWindowTitle("Lin09 Security");
    const auto rename = [d](const char *label, const char *name) {
        if (auto *l = d->findChild<QLabel *>(label))
            l->setText(name);
    };
    rename("userNameLabel", open ? "Answer:" : "User name:"), rename("domainLabel", "Domain:");
    rename("passwordLabel", passphrase ? "Passphrase:" : question && !user->isVisibleTo(d) ? "Answer:" : "Password:");
    for (int i = 0; open && i < form->rowCount(); ++i)
        if (auto *l = form->itemAt(i, QFormLayout::LabelRole); l && l->widget() && l->widget()->objectName() == "passwordLabel")
            form->setRowVisible(i, false);
    if (question && line && !form->labelForField(line))
        form->setWidget(row, QFormLayout::LabelRole, new QLabel("Site:"));
    keep->setText("&Remember my credentials");
    guest->setText("Sign in as a &guest, without a password");
    named->setText("Sign in with a &user name:");
    if (auto *help = d->findChild<QPushButton *>("userEditContextHelpButton"); help && help->isVisibleTo(d)) { // for Windows shares
        help->hide();
        user->setToolTip("If the computer belongs to a domain, type domain\\user name.");
    }

    auto trouble = std::exchange(s_trouble, {});
    // Windows shares only ask again when the answer was wrong, and don't say why
    if (trouble.isEmpty() && s_last.age.isValid() && s_last.age.elapsed() < 30000 && !place.isEmpty() && place == s_last.place && !user->text().isEmpty() && user->text() == s_last.user && password->text().isEmpty())
        trouble = "The user name or password is incorrect, or this user has no access.";
    QObject::connect(d, &QDialog::accepted, d, [place, user = QPointer(user)] {
        s_last.place = place;
        s_last.user = user ? user->text() : QString();
        s_last.age.start();
    });

    // --- no signs in the fields, as in the other windows of Lin09
    user->setClearButtonEnabled(false), password->setClearButtonEnabled(false);
    if (auto *eye = password->findChild<QAction *>("visibilityAction")) {
        const auto hide = [eye] { eye->setVisible(false); };
        hide();
        QObject::connect(eye, &QAction::changed, eye, hide);
    }

    // --- white with a grey strip, like all questions of Lin09
    QPointer<QWidget> focus = d->focusWidget();
    delete d->layout();
    d->setMinimumSize(0, 0);
    auto *all = new QVBoxLayout(d);
    all->setContentsMargins(0, 0, 0, 0);
    all->setSpacing(0);
    all->setSizeConstraint(QLayout::SetFixedSize);
    auto *white = new QWidget(d);
    white->setBackgroundRole(QPalette::Base);
    white->setAutoFillBackground(true);
    white->setFixedWidth(Width);
    auto *across = new QHBoxLayout(white);
    across->setContentsMargins(Left, 14, Right, 16);
    across->setSpacing(Gap);
    key->setPixmap(QIcon::fromTheme("dialog-password").pixmap(QSize(Picture, Picture), d->devicePixelRatio()));
    across->addWidget(key, 0, Qt::AlignTop);
    auto *body = new QVBoxLayout;
    body->setSpacing(9);
    across->addLayout(body, 1);
    auto *heading = new QLabel(title);
    heading->setTextFormat(Qt::PlainText);
    heading->setWordWrap(true);
    auto font = d->font();
    font.setPointSizeF(font.pointSizeF() * 1.22);
    heading->setFont(font);
    auto pal = heading->palette();
    pal.setColor(QPalette::Text, d->palette().color(QPalette::Window).lightness() < 110 ? QColor(0x9cc8ff) : QColor(0x003399));
    heading->setPalette(pal);
    body->addWidget(heading);
    text->setMinimumHeight(0);
    body->addWidget(text);
    body->addSpacing(3);
    body->addWidget(guest), body->addWidget(named);
    if (auto *beside = d->findChild<QHBoxLayout *>("horizontalLayout"); beside && several) { // KDE puts the list a line too high
        form->removeWidget(several);
        beside->insertWidget(0, several);
    }
    form->setContentsMargins(0, 0, 0, 0);
    form->setVerticalSpacing(8);
    body->addWidget(fields);
    if (!trouble.isEmpty()) {
        auto *why = new QHBoxLayout;
        why->setSpacing(6);
        auto *cross = new QLabel, *reason = new QLabel(trouble);
        cross->setPixmap(QIcon::fromTheme("dialog-error").pixmap(QSize(16, 16), d->devicePixelRatio()));
        reason->setTextFormat(Qt::PlainText);
        reason->setWordWrap(true);
        why->addWidget(cross, 0, Qt::AlignTop), why->addWidget(reason, 1);
        body->addLayout(why);
        reason->setObjectName("reason");
    }
    if (auto *error = d->findChild<QWidget *>("errorMessage"))
        body->addWidget(error);
    all->addWidget(white);
    auto *strip = new Strip;
    auto *foot = new QHBoxLayout(strip);
    foot->setContentsMargins(14, 10, 12, 10);
    foot->addWidget(buttons);
    for (auto *b : buttons->buttons())
        b->setMinimumWidth(84);
    all->addWidget(strip);
    white->show(), strip->show();
    all->activate();
    if (focus)
        focus->setFocus();
}

/// "Incorrect username or password. Do you want to retry?" needs no window: the next one says it, and has a button to cancel
void askAgain(QDialog *d)
{
    QAbstractButton *retry = nullptr;
    if (auto *box = d->findChild<QDialogButtonBox *>())
        for (auto *b : box->buttons())
            if (box->buttonRole(b) != QDialogButtonBox::RejectRole)
                retry = b;
    QString text;
    for (const auto *l : d->findChildren<QLabel *>())
        if (l->text().contains('\n'))
            text = inOurWords(l->text());
    if (!retry || text.isEmpty())
        return;
    d->setAttribute(Qt::WA_DontShowOnScreen);
    QTimer::singleShot(0, retry, [retry, text] {
        s_trouble = text;
        retry->click();
    });
}
}

bool Passwords::here()
{
    static const bool yes = QCoreApplication::applicationName() == QLatin1String("kiod6");
    return yes;
}

void Passwords::dress(QWidget *w)
{
    auto *d = qobject_cast<QDialog *>(w);
    if (!d)
        return;
    if (d->inherits("KPasswordDialog"))
        askForPassword(d);
    else if (d->inherits("KMessageDialog") && d->objectName() == "warningOKCancel")
        askAgain(d);
}
