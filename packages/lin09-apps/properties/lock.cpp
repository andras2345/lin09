// SPDX-License-Identifier: GPL-2.0-or-later
// "Screen Lock Settings", in the place of "Screen Saver Settings": when the screen locks, and the picture that it shows then
#include "sheets.h"
#include "system.h"
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDir>
#include <QFileDialog>
#include <QGroupBox>
#include <QImageReader>
#include <QLineEdit>
#include <QPainter>
#include <QPainterPath>
#include <QProcess>
#include <QPushButton>
#include <QSpinBox>
#include <QUrl>
#include <memory>

using namespace Lin09;

namespace
{
const QString standard = "file:///usr/share/wallpapers/Lin09/";

/// What is behind the password field. A name of a plugin, and what that one needs
struct Back {
    enum Kind { Lin09Picture, OwnPicture, Slides, Color };
    int kind = Lin09Picture;
    QString picture, folder;
    int seconds = 60;
    QColor color = QColor(0x1d5a8e);
};
Settings part(const QString &plugin) { return Settings("kscreenlockerrc", QStringList{"Greeter", "Wallpaper", plugin, "General"}); }

Back read()
{
    Back b;
    const auto plugin = Settings("kscreenlockerrc", "Greeter").get("WallpaperPlugin", QString("org.kde.image"));
    const auto image = part("org.kde.image").get("Image", standard);
    if (image != standard)
        b.picture = image.startsWith("file:") ? QUrl(image).toLocalFile() : image;
    b.folder = part("org.kde.slideshow").get("SlidePaths", QStringList()).value(0);
    b.seconds = part("org.kde.slideshow").get("SlideInterval", 60);
    b.color = part("org.kde.color").get("Color", b.color);
    b.kind = plugin == "org.kde.slideshow" ? Back::Slides : plugin == "org.kde.color" ? Back::Color : b.picture.isEmpty() ? Back::Lin09Picture : Back::OwnPicture;
    return b;
}
void write(const Back &b)
{
    static const char *plugins[] = {"org.kde.image", "org.kde.image", "org.kde.slideshow", "org.kde.color"};
    Settings("kscreenlockerrc", "Greeter").set("WallpaperPlugin", QString(plugins[b.kind]));
    if (b.kind == Back::Lin09Picture || b.kind == Back::OwnPicture) {
        const auto url = b.kind == Back::Lin09Picture ? standard : QUrl::fromLocalFile(b.picture).toString();
        auto k = part("org.kde.image");
        k.set("Image", url), k.set("PreviewImage", url);
    } else if (b.kind == Back::Slides) {
        auto k = part("org.kde.slideshow");
        k.set("SlidePaths", QStringList{b.folder}), k.set("SlideInterval", b.seconds);
    } else {
        part("org.kde.color").set("Color", b.color);
    }
}

/// The file that shows how it looks: a wallpaper can be a folder with the same picture in several sizes
QString shown(const Back &b)
{
    QString p = b.kind == Back::Lin09Picture ? QUrl(standard).toLocalFile() : b.kind == Back::OwnPicture ? b.picture : b.folder;
    const QStringList kinds{"*.jpg", "*.jpeg", "*.png", "*.webp", "*.avif", "*.jxl"};
    if (QFileInfo(p).isDir()) {
        if (QFileInfo(p + "/contents/images").isDir())
            p += "/contents/images";
        const auto all = QDir(p).entryInfoList(kinds, QDir::Files, b.kind == Back::Slides ? QDir::Name : QDir::Size);
        return all.isEmpty() ? QString() : all.first().filePath();
    }
    return p;
}

/// A monitor with the picture on it
class Monitor : public QWidget
{
public:
    Monitor() { setFixedSize(220, 172); }
    void show(const Back &b)
    {
        m_color = b.kind == Back::Color ? b.color : QColor(Qt::black);
        m_picture = {};
        if (b.kind != Back::Color) {
            QImageReader r(shown(b));
            r.setAutoTransform(true);
            const QSize want = screen().size().toSize() * devicePixelRatio();
            if (const auto s = r.size(); s.isValid())
                r.setScaledSize(s.scaled(want, Qt::KeepAspectRatioByExpanding));
            m_picture = r.read();
        }
        update();
    }

protected:
    static QRectF screen() { return {17, 11, 186, 116}; }
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        const QRectF s = screen(), frame = s.adjusted(-8, -8, 8, 9);
        QPainterPath foot;
        foot.moveTo(96, 143), foot.lineTo(124, 143), foot.lineTo(128, 156), foot.lineTo(150, 162), foot.lineTo(70, 162), foot.lineTo(92, 156), foot.closeSubpath();
        QLinearGradient g(0, 143, 0, 162);
        g.setColorAt(0, QColor(0x6d7780)), g.setColorAt(1, QColor(0xb9c1c8));
        p.setPen(QColor(0x5a646d)), p.setBrush(g), p.drawPath(foot);
        QLinearGradient f(frame.topLeft(), frame.bottomRight());
        f.setColorAt(0, QColor(0xe9edf0)), f.setColorAt(.5, QColor(0xaab3bb)), f.setColorAt(1, QColor(0x7f8992));
        p.setBrush(f), p.drawRoundedRect(frame, 5, 5);
        p.setPen(QColor(0x30363c)), p.setBrush(m_color), p.drawRect(s);
        if (!m_picture.isNull()) {
            const QSizeF z = QSizeF(m_picture.size()).scaled(s.size(), Qt::KeepAspectRatioByExpanding);
            p.setClipRect(s);
            p.drawImage(QRectF(s.center() - QPointF(z.width() / 2, z.height() / 2), z), m_picture);
        }
        // the field for the password
        p.setClipping(false);
        p.setPen(QColor(255, 255, 255, 130)), p.setBrush(QColor(255, 255, 255, 60));
        p.drawRoundedRect(QRectF(s.center().x() - 13, s.center().y() - 26, 26, 26), 2, 2);
        p.setPen(QColor(0, 0, 0, 90)), p.setBrush(QColor(255, 255, 255, 225));
        p.drawRoundedRect(QRectF(s.center().x() - 27, s.center().y() + 8, 54, 7), 1, 1);
    }

private:
    QColor m_color;
    QImage m_picture;
};

bool slides(QWidget *window, Back *b)
{
    Dialog d(window, "Slide Show Settings");
    auto *folder = new QLineEdit(b->folder.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) : b->folder);
    folder->setReadOnly(true);
    d.body()->addWidget(PropertySheet::caption("Use pictures from:", folder));
    PropertySheet::row(d.body(), {folder, PropertySheet::button("&Browse...", [&] {
        if (const auto f = QFileDialog::getExistingDirectory(&d, "Browse for the pictures of the slide show", folder->text()); !f.isEmpty())
            folder->setText(f);
    })});
    auto *time = new QComboBox;
    for (const auto &[s, t] : {std::pair{10, "10 seconds"}, {30, "30 seconds"}, {60, "1 minute"}, {300, "5 minutes"}, {900, "15 minutes"}})
        time->addItem(t, s);
    time->setCurrentIndex(qMax(0, time->findData(b->seconds)));
    d.body()->addSpacing(8);
    PropertySheet::row(d.body(), {PropertySheet::caption("Change the picture &every:", time), time, nullptr});
    d.addButton("Save", true);
    d.addButton("Cancel");
    d.setMinimumWidth(400);
    if (d.choose() != 0)
        return false;
    b->folder = folder->text(), b->seconds = time->currentData().toInt();
    return true;
}

bool choose(QWidget *window, Back *b)
{
    if (b->kind == Back::Slides)
        return slides(window, b);
    if (b->kind == Back::Color) {
        const auto c = QColorDialog::getColor(b->color, window, "Color");
        if (c.isValid())
            b->color = c;
        return c.isValid();
    }
    const auto at = b->picture.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) : b->picture;
    const auto f = QFileDialog::getOpenFileName(window, "Choose a picture for the locked screen", at, "Pictures (*.jpg *.jpeg *.png *.webp *.avif *.jxl *.bmp);;All files (*)");
    if (!f.isEmpty())
        b->picture = f;
    return !f.isEmpty();
}
}

QDialog *screenLock()
{
    auto *d = new PropertySheet(nullptr, "Screen Lock Settings", icon("lin09-lock", "system-lock-screen"));
    d->setFixedWidth(430);
    auto *v = d->page("Screen Lock");
    const auto now = std::make_shared<Back>(read());
    auto *monitor = new Monitor;
    v->addWidget(monitor, 0, Qt::AlignHCenter);
    monitor->show(*now);

    const Settings k("kscreenlockerrc", "Daemon");
    auto *b = PropertySheet::box(v, "Locked screen");
    auto *what = new QComboBox;
    what->addItems({"Lin09", "A picture", "Slide show", "One color"});
    what->setCurrentIndex(now->kind);
    auto *more = new QPushButton("Se&ttings..."), *preview = new QPushButton("Pre&view");
    more->setEnabled(now->kind != Back::Lin09Picture);
    PropertySheet::row(b, {what, more, preview, nullptr});
    b->addSpacing(4);
    auto *minutes = new QSpinBox;
    minutes->setRange(1, 999), minutes->setValue(qMax(1, qRound(k.get("Timeout", 5.))));
    minutes->setMinimumWidth(62);
    auto *lock = new QCheckBox("&Lock the screen after");
    lock->setChecked(k.get("Autolock", true));
    minutes->setEnabled(lock->isChecked());
    QObject::connect(lock, &QCheckBox::toggled, minutes, &QWidget::setEnabled);
    PropertySheet::row(b, {lock, minutes, label("minutes without use", 1, {}, false), nullptr});
    auto *wake = PropertySheet::check(b, "Lock the screen when the computer &wakes from sleep", k.get("LockOnResume", true));
    auto *ask = PropertySheet::check(b, "On resume, ask for the &password", k.get("RequirePassword", true));
    auto *grace = new QSpinBox;
    grace->setRange(0, 300), grace->setValue(k.get("LockGrace", 5)), grace->setMinimumWidth(62);
    grace->setEnabled(ask->isChecked());
    QObject::connect(ask, &QCheckBox::toggled, grace, &QWidget::setEnabled);
    PropertySheet::row(b, {PropertySheet::caption("But not during the &first", grace), grace, label("seconds", 1, {}, false), nullptr}, 20);

    const auto changed = [=](const Back &x) { *now = x, monitor->show(x), d->setChanged(what); };
    QObject::connect(what, &QComboBox::activated, d, [=](int i) {
        auto x = *now;
        x.kind = i;
        // a picture or a folder has to be chosen first
        if (((i == Back::OwnPicture && x.picture.isEmpty()) || (i == Back::Slides && x.folder.isEmpty())) && !choose(d, &x)) {
            d->quietly([&] { what->setCurrentIndex(now->kind); });
            return;
        }
        more->setEnabled(i != Back::Lin09Picture);
        changed(x);
    });
    QObject::connect(more, &QPushButton::clicked, d, [=] {
        if (auto x = *now; choose(d, &x))
            changed(x);
    });
    QObject::connect(preview, &QPushButton::clicked, d, [=] {
        // the real screen reads the settings, so they are saved for the look and then taken back
        const std::shared_ptr<void> back(nullptr, [was = read()](void *) { write(was); });
        write(*now);
        d->setEnabled(false);
        runLater(d, "/usr/libexec/kscreenlocker_greet", {"--testing", "--shell", "org.lin09.screens"}, [d, preview, back](int, const QString &) {
            d->setEnabled(true);
            preview->setFocus();
        });
    });

    b = PropertySheet::box(v, "Power management");
    b->addWidget(label("Save energy or maximize performance by adjusting when the display turns off and other power settings."));
    auto *power = new Link("Change power settings", nullptr, [] { run("lin09-controlpanel", {"power"}); });
    power->wrap = false;
    b->addWidget(power, 0, Qt::AlignLeft);
    v->addStretch(1);
    d->whenSaved([=] {
        write(*now);
        Settings s("kscreenlockerrc", "Daemon");
        s.set("Autolock", lock->isChecked());
        s.set("Timeout", double(minutes->value()));
        s.set("LockOnResume", wake->isChecked());
        s.set("RequirePassword", ask->isChecked());
        s.set("LockGrace", grace->value());
        QDBusConnection::sessionBus().call(QDBusMessage::createMethodCall("org.kde.screensaver", "/ScreenSaver", "org.kde.screensaver", "configure"), QDBus::NoBlock);
        return true;
    });
    return d;
}
