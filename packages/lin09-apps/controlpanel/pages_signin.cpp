// SPDX-License-Identifier: GPL-2.0-or-later
// Sign-in Screen: signing in by itself, and the picture behind the names. lin09-accounts-helper writes /etc/plasmalogin.conf.
#include "pages.h"
#include "accounts.h"
#include "propertysheet.h"
#include <KConfigGroup>
#include <KSharedConfig>
#include <QBuffer>
#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QImageReader>
#include <QJsonObject>
#include <QPainter>
#include <QRadioButton>
#include <QStandardPaths>

using namespace Lin09;

namespace
{
const char Usual[] = "/usr/share/wallpapers/Lin09/contents/images/3840x2560.jpg";

/// A small screen with the picture on it
QPixmap preview(const QString &file, qreal ratio)
{
    const QSize size(256, 160);
    QImageReader r(file);
    r.setAutoTransform(true);
    if (const auto full = r.size(); full.isValid())
        r.setScaledSize(full.scaled(size * ratio, Qt::KeepAspectRatioByExpanding));
    const auto image = r.read();
    QPixmap pm(size * ratio);
    pm.setDevicePixelRatio(ratio);
    pm.fill(QColor(0x1d5a86));
    QPainter p(&pm);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    if (!image.isNull()) {
        const auto fit = QSizeF(image.size()).scaled(size, Qt::KeepAspectRatioByExpanding);
        p.drawImage(QRectF(QPointF((size.width() - fit.width()) / 2, (size.height() - fit.height()) / 2), fit), image);
    }
    // a picture of an account and the box for the password
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor(255, 255, 255, 190), 1.4));
    p.setBrush(QColor(255, 255, 255, 60));
    p.drawRoundedRect(QRectF(110, 50, 36, 36), 4, 4);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, 230));
    p.drawRoundedRect(QRectF(98, 100, 52, 8), 2, 2);
    p.setBrush(QColor(0x2f8fd0));
    p.drawEllipse(QRectF(153, 99, 10, 10));
    p.setPen(QColor(0, 0, 0, 150));
    p.setBrush(Qt::NoBrush);
    p.drawRect(QRectF(.5, .5, size.width() - 1, size.height() - 1));
    return pm;
}
/// The picture of the desktop; empty when it is a color
QString desktopPicture()
{
    auto file = desktopScript("const d = desktops()[0]; d.currentConfigGroup = ['Wallpaper', d.wallpaperPlugin, 'General']; print(d.readConfig('Image'))");
    file = file.startsWith("file:") ? QUrl(file).toLocalFile() : file;
    if (QFileInfo(file).isDir()) { // a package has the picture in several sizes
        const auto all = QDir(file + "/contents/images").entryInfoList(QDir::Files, QDir::Size);
        file = all.isEmpty() ? QString() : all[0].filePath();
    }
    return QFileInfo(file).isFile() ? file : QString();
}
}

PageView *signInPage(Panel *panel, const QString &)
{
    auto *s = new Sheet(panel, "Change the sign-in screen", "These settings are for everyone who uses this computer.");
    s->pane = false;
    s->body()->setContentsMargins(60, 22, 60, 14);
    const auto [save, cancel] = saveAndCancel(s);
    const auto changed = [save = save] { save->setEnabled(true); };
    const auto config = KSharedConfig::openConfig("/etc/plasmalogin.conf", KConfig::SimpleConfig);
    config->reparseConfiguration();
    const auto now = config->group("Autologin").readEntry("User");

    s->section("When the computer starts");
    auto *v = new QVBoxLayout;
    v->setContentsMargins(12, 2, 0, 4);
    v->setSpacing(4);
    auto *ask = PropertySheet::radio(v, "Ask for the name and the password (recommended)", now.isEmpty());
    auto *self = PropertySheet::radio(v, "Sign in automatically", !now.isEmpty());
    auto *who = new QComboBox;
    for (const auto &a : accounts())
        who->addItem(QIcon(accountPicture(a, 24, qApp->devicePixelRatio())), a.name, a.login);
    who->setIconSize({24, 24});
    who->setCurrentIndex(qMax(0, who->findData(now.isEmpty() ? account().login : now)));
    auto *again = new QCheckBox("Also right after signing out");
    again->setChecked(config->group("Autologin").readEntry("Relogin", false));
    PropertySheet::row(v, {label("As:", 1, {}, false), who, nullptr}, 20);
    PropertySheet::row(v, {again, nullptr}, 20);
    auto *why = label("Anyone who turns this computer on can then see and change the files of this account. The password is still needed after the screen was locked, and to change the system.");
    why->setIndent(20);
    v->addWidget(why);
    const auto enable = [=] { who->setEnabled(self->isChecked()), again->setEnabled(self->isChecked()); };
    enable();
    for (auto *r : {ask, self})
        QObject::connect(r, &QRadioButton::clicked, s, [=] { enable(), changed(); });
    QObject::connect(who, &QComboBox::activated, s, changed);
    QObject::connect(again, &QCheckBox::clicked, s, changed);
    s->add(v);

    s->section("Picture behind the sign-in screen");
    const auto set = QUrl(config->group("Greeter").group("Wallpaper").group("org.kde.image").group("General").readEntry("Image")).toLocalFile();
    const auto file = std::make_shared<QString>(QFile::exists(set) ? set : QString(Usual));
    const auto first = *file;
    auto *h = new QHBoxLayout;
    h->setContentsMargins(12, 4, 0, 4);
    h->setSpacing(16);
    auto *screen = new QLabel;
    const auto show = [screen, file] { screen->setPixmap(preview(*file, qApp->devicePixelRatio())); };
    show();
    h->addWidget(screen);
    auto *b = new QVBoxLayout;
    b->setSpacing(8);
    const auto take = [=](const QString &f) { *file = f, show(), changed(); };
    b->addWidget(PropertySheet::button("&Browse...", [=] {
        const auto f = QFileDialog::getOpenFileName(s, "Choose a picture", QStandardPaths::writableLocation(QStandardPaths::PicturesLocation), "Pictures (*.jpg *.jpeg *.png *.webp *.bmp *.avif *.heic *.jxl)");
        if (f.isEmpty())
            return;
        QImageReader(f).canRead() ? take(f) : error(s, "Sign-in Screen", "This file is not a picture that Lin09 can read", f);
    }));
    auto *own = PropertySheet::button("Use my &desktop background", [=] { take(desktopPicture()); });
    own->setEnabled(!desktopPicture().isEmpty());
    b->addWidget(own);
    b->addWidget(PropertySheet::button("&Restore default", [=] { take(Usual); }));
    b->addStretch(1);
    h->addLayout(b), h->addStretch(1);
    s->add(h);
    s->stretch();

    QObject::connect(cancel, &QPushButton::clicked, s, [panel] { panel->go("cat:users"); });
    QObject::connect(save, &QPushButton::clicked, s, [=] {
        QJsonObject r{{"do", "signin"}, {"login", self->isChecked() ? who->currentData().toString() : QString()}, {"again", again->isChecked()}};
        if (*file == QLatin1String(Usual))
            r["picture"] = "";
        else if (*file != first) {
            // the sign-in screen can't look into the folders of users: it gets a copy that is not larger than a screen
            QImageReader read(*file);
            read.setAutoTransform(true);
            if (const auto full = read.size(); full.isValid() && (full.width() > 3840 || full.height() > 3840))
                read.setScaledSize(full.scaled(3840, 3840, Qt::KeepAspectRatio));
            QByteArray data;
            QBuffer buffer(&data);
            buffer.open(QIODevice::WriteOnly);
            const auto image = read.read();
            if (image.isNull() || !image.convertToFormat(QImage::Format_RGB32).save(&buffer, "JPG", 90))
                return error(s, "Sign-in Screen", "The picture can't be read", read.errorString());
            r["picture"] = QString::fromLatin1(data.toBase64());
        }
        changeAccount(s, r, [panel] { panel->go("cat:users"); });
    });
    return s;
}
