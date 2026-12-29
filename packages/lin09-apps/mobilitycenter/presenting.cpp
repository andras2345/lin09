// SPDX-License-Identifier: GPL-2.0-or-later
#include "presenting.h"
#include "dialogs.h"
#include "system.h"
#include "widgets.h"
#include <KStatusNotifierItem>
#include <QApplication>
#include <QCheckBox>
#include <QCoreApplication>
#include <QDBusConnectionInterface>
#include <QDBusReply>
#include <QHBoxLayout>
#include <QMenu>
#include <QProcess>
#include <QSlider>
#include <QUrl>
#include <QVBoxLayout>
#include <csignal>

using namespace Lin09;

namespace Presenting
{
const QString Name = "org.lin09.presentation";

Settings Settings::saved()
{
    const auto c = App::config("Presentation");
    Settings s;
    s.screen = c.readEntry("KeepScreenOn", s.screen), s.notices = c.readEntry("HoldNotices", s.notices);
    s.volume = c.readEntry("SetVolume", s.volume), s.level = c.readEntry("Volume", s.level), s.background = c.readEntry("PlainBackground", s.background);
    return s;
}
void Settings::save() const
{
    auto c = App::config("Presentation");
    c.writeEntry("KeepScreenOn", screen), c.writeEntry("HoldNotices", notices), c.writeEntry("SetVolume", volume), c.writeEntry("Volume", level), c.writeEntry("PlainBackground", background);
    c.syncNow();
}

bool now() { return QDBusConnection::sessionBus().interface()->isServiceRegistered(Name); }

void set(bool on)
{
    if (on == now())
        return;
    if (on) {
        QProcess::startDetached(QCoreApplication::applicationFilePath(), {"--presenting"});
        return;
    }
    const auto pid = QDBusConnection::sessionBus().interface()->servicePid(Name);
    if (pid.isValid() && pid.value() > 1)
        ::kill(pid_t(pid.value()), SIGTERM);
}

bool settings(QWidget *window)
{
    Dialog d(window, "Presentation Settings");
    auto s = Settings::saved();
    auto *is = new QCheckBox("I am currently giving a presentation");
    is->setChecked(now());
    d.body()->addWidget(is);
    d.body()->addSpacing(8);
    d.body()->addWidget(new Heading("When giving a presentation"));
    const auto box = [&](const QString &text, bool on) {
        auto *b = new QCheckBox(text);
        b->setChecked(on);
        d.body()->addWidget(b);
        return b;
    };
    auto *screen = box("Keep the screen on and the computer awake", s.screen);
    auto *notices = box("Hold back notices", s.notices);
    auto *background = box("Show the Lin09 background instead of mine", s.background);
    auto *volume = box("Set the volume to:", s.volume);
    auto *h = new QHBoxLayout;
    auto *level = new QSlider(Qt::Horizontal);
    level->setRange(0, 100);
    level->setValue(s.level);
    level->setEnabled(s.volume);
    h->addSpacing(22);
    h->addWidget(new QLabel("Low"));
    h->addWidget(level, 1);
    h->addWidget(new QLabel("High"));
    d.body()->addLayout(h);
    QObject::connect(volume, &QCheckBox::toggled, level, &QWidget::setEnabled);
    d.addButton("OK", true), d.addButton("Cancel");
    if (d.choose() != 0)
        return false;
    s.screen = screen->isChecked(), s.notices = notices->isChecked(), s.background = background->isChecked(), s.volume = volume->isChecked(), s.level = level->value();
    s.save();
    set(is->isChecked());
    return true;
}

static QString script(const QString &text)
{
    return QDBusReply<QString>(Bus{"org.kde.plasmashell", "/PlasmaShell", true}.call("org.kde.PlasmaShell", "evaluateScript", {text})).value();
}

int run(QApplication &app)
{
    if (!QDBusConnection::sessionBus().registerService(Name))
        return 0;
    app.setQuitOnLastWindowClosed(false);
    for (const int s : {SIGTERM, SIGINT, SIGHUP})
        std::signal(s, [](int) { QMetaObject::invokeMethod(qApp, &QCoreApplication::quit, Qt::QueuedConnection); });
    const auto s = Settings::saved();
    // these last as long as this program is on the bus
    if (s.screen)
        Bus{"org.kde.Solid.PowerManagement.PolicyAgent", "/org/kde/Solid/PowerManagement/PolicyAgent", true}
            .call("org.kde.Solid.PowerManagement.PolicyAgent", "AddInhibition", {uint(1 | 4), QString("org.lin09.mobilitycenter"), QString("Giving a presentation")}, 3000);
    if (s.notices)
        Bus{"org.freedesktop.Notifications", "/org/freedesktop/Notifications", true}.call("org.freedesktop.Notifications", "Inhibit", {QString("org.lin09.mobilitycenter"), QString("Giving a presentation"), QVariantMap()}, 3000);
    const auto sound = Volume::now();
    if (s.volume && sound.there)
        Volume::set(s.level);
    QString before;
    if (s.background) {
        before = script("const d = desktops()[0]; d.currentConfigGroup = ['Wallpaper', 'org.kde.image', 'General']; print(d.wallpaperPlugin + '\\n' + d.readConfig('Image'))").trimmed();
        script("for (const d of desktops()) { d.wallpaperPlugin = 'org.kde.image'; d.currentConfigGroup = ['Wallpaper', 'org.kde.image', 'General']; d.writeConfig('Image', '/usr/share/wallpapers/Lin09'); d.reloadConfig(); }");
    }
    KStatusNotifierItem tray(Name);
    tray.setTitle("Presentation Settings");
    tray.setIconByName("lin09-projector");
    tray.setToolTip("lin09-projector", "Presenting", "Click to end the presentation settings");
    tray.setStatus(KStatusNotifierItem::Active);
    tray.setStandardActionsEnabled(false);
    auto *menu = new QMenu;
    QObject::connect(menu->addAction("Stop presenting"), &QAction::triggered, &app, &QCoreApplication::quit);
    QObject::connect(menu->addAction("Mobility Center"), &QAction::triggered, &app, [] { QProcess::startDetached(QCoreApplication::applicationFilePath(), {}); });
    tray.setContextMenu(menu);
    QObject::connect(&tray, &KStatusNotifierItem::activateRequested, &app, &QCoreApplication::quit);
    const int code = app.exec();
    if (s.volume && sound.there)
        Volume::set(sound.percent);
    if (s.background && !before.isEmpty()) {
        auto image = before.section('\n', 1);
        const auto plugin = before.section('\n', 0, 0);
        image.replace('\\', "\\\\").replace('\'', "\\'");
        script(QString("for (const d of desktops()) { d.currentConfigGroup = ['Wallpaper', 'org.kde.image', 'General']; d.writeConfig('Image', '%1'); d.wallpaperPlugin = '%2'; d.reloadConfig(); }").arg(image, plugin));
    }
    return code;
}
}
