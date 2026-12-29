// SPDX-License-Identifier: GPL-2.0-or-later
#include "accounts.h"
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QPainter>
#include <QRegularExpression>
#include <algorithm>
#include <grp.h>
#include <memory>
#include <pwd.h>
#include <unicode/translit.h>
#include <unistd.h>

namespace Lin09
{
bool Account::own() const
{
    return uid == getuid();
}

QString Account::picture() const
{
    // the picture in the folder of somebody else can't be read; the accounts service keeps a copy for everybody
    for (const QString &file : {home + "/.face.icon", "/var/lib/AccountsService/icons/" + login})
        if (QFileInfo(file).isReadable())
            return file;
    return {};
}

/// The names of the accounts without a password; lin09-signin writes them down for the sign-in screen
static QStringList withoutPassword()
{
    QFile f("/run/lin09/no-password");
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).split('\n', Qt::SkipEmptyParts) : QStringList();
}

QList<Account> accounts()
{
    // the numbers that accounts of people have
    uint lowest = 1000, highest = 60000;
    if (QFile f("/etc/login.defs"); f.open(QIODevice::ReadOnly)) {
        const auto text = QString::fromUtf8(f.readAll());
        const auto number = [&](const QString &key, uint other) {
            const auto m = QRegularExpression("^" + key + "\\s+(\\d+)", QRegularExpression::MultilineOption).match(text);
            return m.hasMatch() ? m.captured(1).toUInt() : other;
        };
        lowest = number("UID_MIN", lowest), highest = number("UID_MAX", highest);
    }
    QStringList administrators;
    gid_t wheel = 0;
    if (const auto *g = getgrnam("wheel")) {
        wheel = g->gr_gid;
        for (char **m = g->gr_mem; *m; ++m)
            administrators << QString::fromLocal8Bit(*m);
    }
    const auto open = withoutPassword();
    QList<Account> all;
    setpwent();
    while (const passwd *p = getpwent()) {
        const auto shell = QString::fromLocal8Bit(p->pw_shell);
        if (p->pw_uid < lowest || p->pw_uid > highest || shell.endsWith("/nologin") || shell.endsWith("/false"))
            continue;
        Account a;
        a.uid = p->pw_uid;
        a.login = QString::fromLocal8Bit(p->pw_name);
        a.name = QString::fromUtf8(p->pw_gecos).section(',', 0, 0);
        if (a.name.isEmpty())
            a.name = a.login;
        a.home = QString::fromLocal8Bit(p->pw_dir);
        a.administrator = p->pw_gid == wheel || administrators.contains(a.login);
        a.password = !open.contains(a.login);
        all << a;
    }
    endpwent();
    std::sort(all.begin(), all.end(), [](const Account &a, const Account &b) { return a.name.localeAwareCompare(b.name) < 0; });
    return all;
}

Account account(const QString &login)
{
    const auto all = accounts();
    for (const auto &a : all)
        if (login.isEmpty() ? a.own() : a.login == login)
            return a;
    Account none;
    if (login.isEmpty()) { // an account of the system, such as the one of the live desktop
        none.uid = getuid();
        if (const auto *p = getpwuid(none.uid)) {
            none.login = QString::fromLocal8Bit(p->pw_name);
            none.name = QString::fromUtf8(p->pw_gecos).section(',', 0, 0);
            none.home = QString::fromLocal8Bit(p->pw_dir);
        }
        if (none.name.isEmpty())
            none.name = none.login;
    }
    return none;
}

static QPixmap framed(const QString &file, const QString &letter, int size, qreal ratio)
{
    QPixmap shown(QSize(size, size) * ratio);
    shown.setDevicePixelRatio(ratio);
    shown.fill(Qt::transparent);
    QPainter p(&shown);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    QLinearGradient g(0, 0, 0, size);
    g.setColorAt(0, QColor(0xf4f9fd)), g.setColorAt(.5, QColor(0xbfd6ea)), g.setColorAt(1, QColor(0xe3eef7));
    p.setPen(QPen(QColor(0x6d8aa6), 1));
    p.setBrush(g);
    const qreal round = qMax(2., size / 13.);
    p.drawRoundedRect(QRectF(.5, .5, size - 1, size - 1), round, round);
    const int frame = qMax(3, qRound(size * .1));
    const QRect inside(frame, frame, size - 2 * frame, size - 2 * frame);
    QImageReader reader(file);
    reader.setAutoTransform(true);
    const QImage picture = file.isEmpty() ? QImage() : reader.read();
    if (picture.isNull() && letter.isEmpty()) {
        icon("user-identity").paint(&p, inside);
        return shown;
    }
    if (picture.isNull()) {
        QLinearGradient tile(inside.topLeft(), inside.bottomLeft());
        tile.setColorAt(0, QColor(0xffb347)), tile.setColorAt(1, QColor(0xe2560c));
        p.fillRect(inside, tile);
        auto font = p.font();
        font.setPixelSize(qRound(inside.height() * .62));
        font.setWeight(size < 40 ? QFont::Normal : QFont::Light);
        p.setFont(font);
        p.setPen(Qt::white);
        p.drawText(inside, Qt::AlignCenter, letter);
    } else {
        const int side = qMin(picture.width(), picture.height());
        const QImage part = picture.copy((picture.width() - side) / 2, (picture.height() - side) / 2, side, side).scaled(inside.size() * ratio, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        p.drawImage(inside, part);
    }
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(0, 20, 50, 90), 1));
    p.drawRect(QRectF(inside).adjusted(-.5, -.5, .5, .5));
    return shown;
}
QPixmap accountPicture(const QString &file, int size, qreal ratio) { return framed(file, {}, size, ratio); }
QPixmap accountPicture(const Account &a, int size, qreal ratio) { return framed(a.picture(), a.name.left(1).toUpper(), size, ratio); }

QString plainLetters(const QString &text)
{
    UErrorCode status = U_ZERO_ERROR;
    static const std::unique_ptr<icu::Transliterator> t(icu::Transliterator::createInstance("Any-Latin; Latin-ASCII", UTRANS_FORWARD, status));
    if (!t)
        return text;
    icu::UnicodeString s(reinterpret_cast<const char16_t *>(text.utf16()), text.size());
    t->transliterate(s);
    return QString::fromUtf16(s.getBuffer(), s.length());
}

QString loginName(const QString &name)
{
    static const QRegularExpression others("[^a-z0-9_-]"), begin("^[^a-z]+");
    QString login = plainLetters(name).toLower().remove(others).remove(begin).left(30);
    if (login.isEmpty())
        login = "user";
    // names such as "root" or "games" belong to the system
    const auto taken = [](const QString &n) { return getpwnam(n.toUtf8().constData()) || getgrnam(n.toUtf8().constData()); };
    if (!taken(login))
        return login;
    int i = 1;
    while (taken(login + QString::number(i)))
        i++;
    return login + QString::number(i);
}

QString nameProblem(const QString &name)
{
    static const QRegularExpression bad("[:,=]|\\p{Cc}");
    if (name.simplified().isEmpty())
        return "Type a name for the account.";
    if (name.contains(bad))
        return "A user name can't have these characters:  : , =";
    return {};
}
}
