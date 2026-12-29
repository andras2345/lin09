// SPDX-License-Identifier: GPL-2.0-or-later
// "Performance Options": how much the desktop moves and shines, and the memory beyond the memory
#include "sheets.h"
#include "system.h"
#include <QCheckBox>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QFile>
#include <QGroupBox>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QTreeWidget>

using namespace Lin09;

namespace
{
/// One line of "Visual Effects". All of them are on in a new Lin09.
struct Effect {
    const char *text;
    std::function<bool()> get;
    std::function<void(bool)> set;
};

void kwin(const char *path, const char *face, const char *method, const QVariantList &args = {})
{
    auto m = QDBusMessage::createMethodCall("org.kde.KWin", path, face, method);
    m.setArguments(args);
    QDBusConnection::sessionBus().call(m, QDBus::NoBlock);
}

/// Effects and scripts of the window manager
Effect part(const char *text, const QString &name, bool script = false)
{
    return {text, [name] { return Settings("kwinrc", "Plugins").get(qPrintable(name + "Enabled"), true); }, [name, script](bool on) {
        Settings("kwinrc", "Plugins").set(qPrintable(name + "Enabled"), on);
        if (script)
            kwin("/KWin", "org.kde.KWin", "reconfigure");
        else
            kwin("/Effects", "org.kde.kwin.Effects", on ? "loadEffect" : "unloadEffect", {name});
    }};
}
Effect value(const char *text, const char *file, const char *group, const char *key, bool usual, bool inverse = false)
{
    return {text, [=] { return Settings(file, group).get(key, usual) != inverse; }, [=](bool on) { Settings(file, group).set(key, on != inverse); }};
}

const QList<Effect> &effects()
{
    static const QList<Effect> all{
        {"Animate controls and elements inside windows", [] { return Settings("kdeglobals", "KDE").get("AnimationDurationFactor", 1.) > 0; }, [](bool on) {
            Settings g("kdeglobals", "KDE"), w("kwinrc", "KDE");
            if (on)
                g.reset("AnimationDurationFactor"), w.reset("AnimationDurationFactor");
            else // the windows themselves have switches of their own
                g.set("AnimationDurationFactor", 0.), w.set("AnimationDurationFactor", 1.);
            kwin("/KWin", "org.kde.KWin", "reconfigure");
        }},
        part("Animate windows when minimizing and maximizing", "lin09-motion"),
        part("Enable Aero Peek", "lin09-peek"),
        value("Enable transparent glass", "lin09glassrc", "Glass", "Transparency", true),
        part("Fade or slide menus and ToolTips into view", "fadingpopups"),
        part("Minimize other windows when you shake a window", "lin09-shake", true),
        value("Show a loading circle beside the pointer", "klaunchrc", "FeedbackStyle", "BusyCursor", true),
        value("Show shadows under windows", "lin09glassrc", "Glass", "Shadows", true),
        value("Show thumbnails instead of icons", "lin09-explorerrc", "General", "NoThumbs", false, true),
        {"Smooth edges of screen fonts", [] { return Settings("kdeglobals", "General").get("XftAntialias", true); }, [](bool on) {
            Settings("kdeglobals", "General").set("XftAntialias", on);
            QDBusConnection::sessionBus().send(QDBusMessage::createSignal("/KDEPlatformTheme", "org.kde.KDEPlatformTheme", "refreshFonts"));
        }},
        value("Smooth-scroll list boxes", "kdeglobals", "KDE", "SmoothScroll", true),
    };
    return all;
}

QString megabytes(qint64 kb) { return QString::number(kb / 1024) + " MB"; }

/// Kilobytes in all swap areas
qint64 swapSize(bool *compressed)
{
    QFile f("/proc/swaps");
    qint64 all = 0;
    if (f.open(QIODevice::ReadOnly))
        for (const auto &l : QString::fromUtf8(f.readAll()).split('\n').mid(1))
            if (const auto w = l.simplified().split(' '); w.size() > 2) {
                all += w[2].toLongLong();
                *compressed |= w[0].contains("zram");
            }
    return all;
}

void virtualMemory(QWidget *window)
{
    Dialog d(window, "Virtual Memory");
    d.body()->addWidget(label("When the memory gets full, Lin09 compresses what is used least and keeps it in a part of the memory. That is much faster than a paging file on a drive."));
    d.body()->addSpacing(6);
    const KConfig file("/etc/systemd/zram-generator.conf.d/lin09-zram.conf", KConfig::SimpleConfig);
    const int size = file.group("zram0").readEntry("zram-size", 0);
    const bool own = QFile::exists("/etc/systemd/zram-generator.conf.d/lin09-zram.conf");
    auto *b = PropertySheet::box(d.body(), "Compressed memory");
    auto *usual = PropertySheet::radio(b, "&Automatically manage the size", !own);
    auto *custom = PropertySheet::radio(b, "&Custom size:", own && size > 0);
    auto *mb = new QSpinBox;
    mb->setRange(256, 262144), mb->setSingleStep(256), mb->setSuffix(" MB"), mb->setValue(size > 0 ? size : 4096);
    mb->setMinimumWidth(110), mb->setEnabled(custom->isChecked());
    PropertySheet::row(b, {mb, nullptr}, 20);
    auto *none = PropertySheet::radio(b, "&No compressed memory", own && size == 0);
    QObject::connect(custom, &QRadioButton::toggled, mb, &QWidget::setEnabled);
    bool compressed = false;
    d.body()->addWidget(label("Currently allocated: " + megabytes(swapSize(&compressed)) + ". A change counts after the next start of the computer."));
    d.addButton("OK", true);
    d.addButton("Cancel");
    d.setMinimumWidth(380);
    if (d.choose() != 0)
        return;
    const auto was = !own ? QString("auto") : size > 0 ? QString::number(size) : QString("none"), now = usual->isChecked() ? QString("auto") : none->isChecked() ? QString("none") : QString::number(mb->value());
    if (was != now)
        runLater(window, "pkexec", {"/usr/libexec/lin09-settings-helper", "memory", now}, [window](int code, const QString &out) {
            if (code == 0)
                message(window, "Performance Options", "The change counts after a restart", "Lin09 uses the new size of the virtual memory after you restart the computer.");
            else if (code != 126)
                error(window, "Performance Options", "The settings could not be changed", out.trimmed());
        });
}

void visualEffects(PropertySheet *d)
{
    auto *v = d->page("Visual Effects");
    v->addWidget(label("Select the settings you want to use for the appearance and performance of Lin09 on this computer."));
    v->addSpacing(6);
    auto *usual = PropertySheet::radio(v, "&Let Lin09 choose what's best for my computer", false);
    auto *best = PropertySheet::radio(v, "Adjust for best &appearance", false);
    auto *fast = PropertySheet::radio(v, "Adjust for best &performance", false);
    auto *custom = PropertySheet::radio(v, "&Custom:", false);
    auto *l = new QListWidget;
    l->setSelectionMode(QAbstractItemView::NoSelection);
    l->setMinimumHeight(226);
    l->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    v->addWidget(l, 1);
    int on = 0;
    for (const auto &e : effects()) {
        auto *i = new QListWidgetItem(e.text, l);
        const bool x = e.get();
        i->setCheckState(x ? Qt::Checked : Qt::Unchecked);
        on += x;
    }
    (on == l->count() ? usual : on == 0 ? fast : custom)->setChecked(true);
    const auto all = [=](Qt::CheckState s) {
        QSignalBlocker b(l);
        for (int i = 0; i < l->count(); ++i)
            l->item(i)->setCheckState(s);
        l->viewport()->update();
    };
    QObject::connect(usual, &QRadioButton::clicked, l, [all] { all(Qt::Checked); });
    QObject::connect(best, &QRadioButton::clicked, l, [all] { all(Qt::Checked); });
    QObject::connect(fast, &QRadioButton::clicked, l, [all] { all(Qt::Unchecked); });
    QObject::connect(l, &QListWidget::itemChanged, custom, [custom] { custom->setChecked(true); });
    d->whenSaved([l] {
        for (int i = 0; i < l->count(); ++i)
            if (const bool x = l->item(i)->checkState() == Qt::Checked; effects()[i].get() != x)
                effects()[i].set(x);
        return true;
    });
}
}

QDialog *performanceOptions(QWidget *parent)
{
    auto *d = new PropertySheet(parent, "Performance Options", icon("lin09-system", "computer"));
    d->setAttribute(Qt::WA_DeleteOnClose);
    d->setFixedWidth(410);
    visualEffects(d);

    auto *v = d->page("Advanced");
    auto *b = PropertySheet::box(v, "Virtual memory");
    b->addWidget(label("Virtual memory gives programs more room than the computer has memory. Lin09 uses it when the memory gets full."));
    b->addSpacing(8);
    bool compressed = false;
    const auto size = swapSize(&compressed);
    PropertySheet::row(b, {label(compressed ? "Total size, compressed in the memory:" : "Total size on all drives:", 1, {}, false), nullptr, label(size ? megabytes(size) : "None", 1, {}, false)});
    PropertySheet::row(b, {nullptr, PropertySheet::button("&Change...", [d] { virtualMemory(d); }, true)});
    b = PropertySheet::box(v, "Power plan");
    b->addWidget(label("The power plan decides whether the processor works as fast as it can or saves energy."));
    PropertySheet::row(b, {nullptr, PropertySheet::button("&Power Options", [] { run("lin09-controlpanel", {"power"}); })});
    v->addStretch(1);

    v = d->page("Data Execution Prevention");
    auto *h = new QHBoxLayout;
    auto *pic = new QLabel;
    pic->setPixmap(icon("lin09-shield", "security-high").pixmap(QSize(32, 32), qApp->devicePixelRatio()));
    h->addWidget(pic, 0, Qt::AlignTop), h->addSpacing(8);
    h->addWidget(label("Data Execution Prevention (DEP) helps protect against damage from viruses and other security threats."), 1);
    v->addLayout(h);
    v->addSpacing(12);
    v->addWidget(label("DEP is turned on for all programs and services. A part of the memory that holds data can't be run as a program."));
    v->addSpacing(8);
    QFile cpu("/proc/cpuinfo");
    const bool nx = cpu.open(QIODevice::ReadOnly) && cpu.readAll().contains(" nx ");
    v->addWidget(label(nx ? "Your computer's processor supports hardware-based DEP." : "Your computer's processor does not support hardware-based DEP."));
    v->addSpacing(8);
    const bool guarded = firstLine("/sys/fs/selinux/enforce") == "1";
    v->addWidget(label(guarded ? "Security policies (SELinux) are turned on too. They keep each service of Lin09 to the files that belong to it." : "Security policies (SELinux) are turned off."));
    v->addStretch(1);
    return d;
}
