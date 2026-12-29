// SPDX-License-Identifier: GPL-2.0-or-later
// "Mouse Properties": buttons, pointers, pointer options, wheel, touchpad, hardware
#include "sheets.h"
#include "look.h"
#include "system.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QGroupBox>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QSlider>
#include <QSpinBox>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QtEndian>
#include <cmath>

using namespace Lin09;

// ---------------------------------------------------------------- the devices as KWin sees them

namespace
{
constexpr char deviceInterface[] = "org.kde.KWin.InputDevice";

struct Device {
    Bus bus;
    QVariantMap is;
    bool has(const char *key) const { return is.value(key).toBool(); }
};

QList<Device> devices(bool touchpads)
{
    const Bus all{"org.kde.KWin", "/org/kde/KWin/InputDevice", true};
    QList<Device> l;
    for (const auto &name : all.get("org.kde.KWin.InputDeviceManager", "devicesSysNames").toStringList()) {
        Device d{{"org.kde.KWin", "/org/kde/KWin/InputDevice/" + name, true}, {}};
        d.is = d.bus.all(deviceInterface);
        if (d.has("pointer") && d.has("touchpad") == touchpads)
            l << d;
    }
    return l;
}

/// What all mice (or touchpads) get, also those that are connected later
struct Rodents {
    bool touchpads;
    QList<Device> list = devices(touchpads);
    Settings later{"kcminputrc", QStringList{"Libinput", "Defaults", touchpads ? "Touchpad" : "Pointer"}};

    /// The first one that can do it tells how it is set
    QVariant get(const char *supported, const char *property, const char *key, const QVariant &usual) const
    {
        for (const auto &d : list)
            if (!supported || d.has(supported))
                return d.is.value(property);
        return later.group.readEntry(key, usual);
    }
    bool can(const char *supported) const
    {
        return list.isEmpty() ? !touchpads : std::any_of(list.begin(), list.end(), [&](const auto &d) { return d.has(supported); });
    }
    void set(const char *supported, const char *property, const char *key, const QVariant &value, const QVariant &saved = {})
    {
        for (const auto &d : list)
            if (!supported || d.has(supported))
                d.bus.set(deviceInterface, property, value);
        later.group.writeEntry(key, saved.isValid() ? saved : value, KConfig::Notify);
        later.group.config()->syncNow();
    }
};

// ---------------------------------------------------------------- pointers

struct Pointer {
    QList<QImage> frames;
    QList<int> times;
};
struct Scheme {
    QString id, name, folder;
    QStringList inherits;
};

QStringList iconFolders()
{
    auto l = QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, "icons", QStandardPaths::LocateDirectory);
    l.prepend(QDir::homePath() + "/.icons");
    return l;
}

QList<Scheme> schemes()
{
    QList<Scheme> l;
    for (const auto &top : iconFolders())
        for (const auto &d : QDir(top).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            if (!QFileInfo(d.filePath() + "/cursors").isDir() || std::any_of(l.begin(), l.end(), [&](const auto &s) { return s.id == d.fileName(); }))
                continue;
            const KConfig c(d.filePath() + "/index.theme", KConfig::SimpleConfig);
            const auto g = c.group("Icon Theme");
            if (!g.readEntry("Hidden", false))
                l << Scheme{d.fileName(), g.readEntry("Name", d.fileName()), d.filePath(), g.readEntry("Inherits", QStringList())};
        }
    // our own ones first
    std::stable_sort(l.begin(), l.end(), [](const auto &a, const auto &b) { return a.id.startsWith("lin09") > b.id.startsWith("lin09"); });
    return l;
}

/// The files of Xcursor: a table of contents, then pictures in several sizes, one or more of each
Pointer readPointer(const QString &file, int size, QList<int> *sizes = nullptr)
{
    QFile f(file);
    Pointer r;
    if (!f.open(QIODevice::ReadOnly))
        return r;
    const auto all = f.readAll();
    const auto word = [&](qint64 at) { return at + 4 <= all.size() ? qFromLittleEndian<quint32>(all.constData() + at) : 0; };
    if (!all.startsWith("Xcur"))
        return r;
    QMap<int, QList<quint32>> places;
    for (quint32 i = 0, n = qMin<quint32>(word(12), 4096); i < n; ++i)
        if (const qint64 at = word(4) + 12 * i; word(at) == 0xfffd0002)
            places[word(at + 4)] << word(at + 8);
    if (sizes)
        *sizes = places.keys();
    if (places.isEmpty())
        return r;
    int best = places.firstKey();
    for (const int s : places.keys())
        if (qAbs(s - size) < qAbs(best - size))
            best = s;
    for (const quint32 at : places[best]) {
        const quint32 w = word(at + 16), h = word(at + 20);
        if (!w || !h || w > 512 || h > 512 || at + 36 + 4ll * w * h > all.size())
            continue;
        QImage i(w, h, QImage::Format_ARGB32_Premultiplied);
        for (quint32 y = 0; y < h; ++y)
            memcpy(i.scanLine(y), all.constData() + at + 36 + 4ll * y * w, 4ll * w);
        r.frames << i;
        r.times << qMax<int>(20, word(at + 32));
    }
    return r;
}

struct Role {
    const char *name;
    QStringList files;
};
const QList<Role> &roles()
{
    static const QList<Role> l{
        {"Normal Select", {"default", "left_ptr"}}, {"Help Select", {"help", "whats_this", "question_arrow"}}, {"Working In Background", {"progress", "left_ptr_watch"}},
        {"Busy", {"wait", "watch"}}, {"Precision Select", {"crosshair", "cross"}}, {"Text Select", {"text", "xterm", "ibeam"}}, {"Handwriting", {"pencil"}},
        {"Unavailable", {"not-allowed", "forbidden", "crossed_circle"}}, {"Vertical Resize", {"ns-resize", "size_ver", "sb_v_double_arrow"}}, {"Horizontal Resize", {"ew-resize", "size_hor", "sb_h_double_arrow"}},
        {"Diagonal Resize 1", {"nwse-resize", "size_fdiag"}}, {"Diagonal Resize 2", {"nesw-resize", "size_bdiag"}}, {"Move", {"move", "all-scroll", "fleur", "size_all"}},
        {"Alternate Select", {"up-arrow", "up_arrow", "center_ptr"}}, {"Link Select", {"pointer", "pointing_hand", "hand2"}},
    };
    return l;
}

QString pointerFile(const Scheme &s, const QStringList &names, int deep = 0)
{
    for (const auto &n : names)
        if (QFile::exists(s.folder + "/cursors/" + n))
            return s.folder + "/cursors/" + n;
    if (deep < 4)
        for (const auto &other : s.inherits)
            for (const auto &x : schemes())
                if (x.id == other)
                    return pointerFile(x, names, deep + 1);
    return {};
}

/// The name at the left, the pointer at the right
class PointerDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override { return {200, 34}; }
    void paint(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i) const override
    {
        const bool on = o.state & QStyle::State_Selected;
        if (on)
            p->fillRect(o.rect, Look::c(0x3399ff));
        p->setPen(on ? QColor(Qt::white) : o.palette.text().color());
        p->drawText(o.rect.adjusted(8, 0, -44, 0), Qt::AlignVCenter, i.data().toString());
        if (const auto x = i.data(Qt::UserRole).value<QImage>(); !x.isNull()) {
            const QSize s = x.size().scaled(QSize(28, 28).boundedTo(x.size()), Qt::KeepAspectRatio);
            p->setRenderHint(QPainter::SmoothPixmapTransform);
            p->drawImage(QRect(QPoint(o.rect.right() - 40, o.rect.center().y() - s.height() / 2 + 1), s), x);
        }
    }
};

/// The pointer that is selected in the list; those that move do so here too
class PointerPreview : public QFrame
{
public:
    PointerPreview()
    {
        setFixedSize(76, 76);
        m_timer.setSingleShot(true);
        QObject::connect(&m_timer, &QTimer::timeout, this, [this] { step(); });
    }
    void show(const Pointer &p)
    {
        m_pointer = p;
        m_at = -1;
        step();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), palette().base());
        p.setPen(Look::c(0xa0a0a0));
        p.drawLine(0, 0, width() - 1, 0), p.drawLine(0, 0, 0, height() - 1);
        p.setPen(Look::c(0xe3e3e3));
        p.drawLine(width() - 1, 0, width() - 1, height() - 1), p.drawLine(0, height() - 1, width() - 1, height() - 1);
        if (m_at >= 0 && m_at < m_pointer.frames.size()) {
            const auto &i = m_pointer.frames[m_at];
            const QSize s = i.width() > 70 || i.height() > 70 ? i.size().scaled(70, 70, Qt::KeepAspectRatio) : i.size();
            p.drawImage(QRect(QPoint((width() - s.width()) / 2, (height() - s.height()) / 2), s), i);
        }
    }

private:
    void step()
    {
        if (m_pointer.frames.isEmpty())
            return update();
        m_at = (m_at + 1) % m_pointer.frames.size();
        update();
        if (m_pointer.frames.size() > 1)
            m_timer.start(m_pointer.times[m_at]);
    }
    Pointer m_pointer;
    QTimer m_timer;
    int m_at = -1;
};

/// A folder that opens and closes with a double-click in the time that is set
class DoubleClickTest : public QWidget
{
public:
    std::function<int()> time;
    DoubleClickTest() { setFixedSize(64, 64), setToolTip("Double-click here"); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        icon(m_open ? "folder-open" : "folder").paint(&p, rect().adjusted(8, 8, -8, -8));
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() != Qt::LeftButton)
            return;
        if (m_last && qint64(e->timestamp()) - m_last <= time())
            m_open = !m_open, m_last = 0, update();
        else
            m_last = e->timestamp();
    }

private:
    bool m_open = false;
    qint64 m_last = 0;
};

QWidget *picture(const QString &name, int size = 32, const QString &other = {})
{
    auto *l = new QLabel;
    l->setPixmap(icon(name, other).pixmap(QSize(size, size), qApp->devicePixelRatio()));
    l->setAlignment(Qt::AlignTop | Qt::AlignHCenter);
    l->setFixedWidth(size + 10);
    return l;
}
}

QDialog *mouseProperties()
{
    auto *d = new PropertySheet(nullptr, "Mouse Properties", icon("input-mouse"));
    auto mice = std::make_shared<Rodents>(Rodents{false});
    auto pads = std::make_shared<Rodents>(Rodents{true});
    const Settings kde("kdeglobals", "KDE");

    // ---- Buttons
    QCheckBox *left, *middle;
    QSlider *speed;
    auto *v = d->page("Buttons");
    auto *b = PropertySheet::box(v, "Button configuration");
    auto *h = new QHBoxLayout;
    auto *texts = new QVBoxLayout;
    texts->setSpacing(6);
    left = PropertySheet::check(texts, "&Switch primary and secondary buttons", mice->get("supportsLeftHanded", "leftHanded", "LeftHanded", false).toBool());
    texts->addWidget(label("Select this check box to make the button on the right the one you use for primary functions such as selecting and dragging."));
    h->addLayout(texts, 1);
    h->addWidget(picture("input-mouse", 72), 0, Qt::AlignTop);
    b->addLayout(h);
    b = PropertySheet::box(v, "Double-click speed");
    h = new QHBoxLayout;
    texts = new QVBoxLayout;
    texts->addWidget(label("Double-click the folder to test your setting. If the folder does not open or close, try using a slower setting."));
    speed = PropertySheet::slider(texts, "Spee&d:", "Slow", "Fast", 0, 10, qBound(0, qRound((900 - kde.get("DoubleClickInterval", 400)) / 70.0), 10));
    h->addLayout(texts, 1);
    auto *test = new DoubleClickTest;
    test->time = [speed] { return 900 - speed->value() * 70; };
    h->addWidget(test);
    b->addLayout(h);
    b = PropertySheet::box(v, "Middle button");
    middle = PropertySheet::check(b, "&Both buttons together work like the middle button", mice->get("supportsMiddleEmulation", "middleEmulation", "MiddleButtonEmulation", false).toBool());
    middle->setEnabled(mice->can("supportsMiddleEmulation"));
    b->addWidget(label("For a mouse without a wheel. The middle button closes the window of a taskbar picture and opens links in new tabs."));
    v->addStretch(1);
    d->whenSaved([=] {
        mice->set("supportsLeftHanded", "leftHanded", "LeftHanded", left->isChecked());
        pads->set("supportsLeftHanded", "leftHanded", "LeftHanded", left->isChecked());
        mice->set("supportsMiddleEmulation", "middleEmulation", "MiddleButtonEmulation", middle->isChecked());
        Settings("kdeglobals", "KDE").set("DoubleClickInterval", 900 - speed->value() * 70);
        return true;
    });

    // ---- Pointers
    const auto all = schemes();
    auto *scheme = new QComboBox, *size = new QComboBox;
    auto *list = new QListWidget;
    auto *preview = new PointerPreview;
    const Settings now("kcminputrc", "Mouse");
    v = d->page("Pointers");
    h = new QHBoxLayout;
    auto *left2 = new QVBoxLayout;
    h->addLayout(left2, 1);
    h->addSpacing(4);
    h->addWidget(preview, 0, Qt::AlignTop | Qt::AlignHCenter);
    b = PropertySheet::box(left2, "Scheme");
    for (const auto &s : all)
        scheme->addItem(s.name + (s.id == "lin09-aero" ? " (system scheme)" : ""));
    b->addWidget(scheme);
    PropertySheet::row(b, {PropertySheet::caption("Si&ze:", size), size, nullptr});
    v->addLayout(h);
    v->addWidget(label("Pointers:"));
    list->setItemDelegate(new PointerDelegate(list));
    list->setProperty("quiet", true);
    v->addWidget(list, 1);
    const auto fill = [=](bool sizes) {
        const auto s = all.value(scheme->currentIndex());
        const int row = qMax(0, list->currentRow());
        const int wanted = size->count() ? size->currentData().toInt() : now.get("cursorSize", 24);
        if (sizes) {
            QList<int> there;
            readPointer(pointerFile(s, roles()[0].files), 24, &there);
            d->quietly([&] {
                size->clear();
                static const char *names[] = {"Normal", "Large", "Extra large"};
                for (int i = 0; i < there.size(); ++i)
                    size->addItem(there.size() <= 3 ? QStringLiteral("%1 (%2)").arg(names[i]).arg(there[i]) : QString::number(there[i]), there[i]);
                size->setCurrentIndex(qMax(0, there.indexOf(wanted)));
            });
        }
        list->clear();
        for (const auto &r : roles()) {
            const auto file = pointerFile(s, r.files);
            const auto p = readPointer(file, 24);
            auto *i = new QListWidgetItem(r.name, list);
            i->setData(Qt::UserRole, p.frames.value(0));
            i->setData(Qt::UserRole + 1, file);
        }
        list->setCurrentRow(row);
    };
    QObject::connect(list, &QListWidget::currentItemChanged, preview, [=](QListWidgetItem *i) {
        if (i)
            preview->show(readPointer(i->data(Qt::UserRole + 1).toString(), size->currentData().toInt()));
    });
    QObject::connect(scheme, &QComboBox::currentIndexChanged, d, [fill] { fill(true); });
    QObject::connect(size, &QComboBox::currentIndexChanged, d, [=] {
        if (auto *i = list->currentItem())
            preview->show(readPointer(i->data(Qt::UserRole + 1).toString(), size->currentData().toInt()));
    });
    const auto id = now.get("cursorTheme", QStringLiteral("lin09-aero"));
    for (int i = 0; i < all.size(); ++i)
        if (all[i].id == id)
            scheme->setCurrentIndex(i);
    fill(true);
    d->whenSaved([=] {
        runLater(d, "plasma-apply-cursortheme", {all.value(scheme->currentIndex()).id, "--size", size->currentData().toString()});
        return true;
    });

    // ---- Pointer Options
    const Settings plugins("kwinrc", "Plugins");
    QSlider *motion;
    QCheckBox *precision, *hide, *locate, *shake;
    v = d->page("Pointer Options");
    b = PropertySheet::box(v, "Motion");
    h = new QHBoxLayout;
    h->addWidget(picture("lin09-pointer-speed", 32, "input-mouse"), 0, Qt::AlignTop);
    texts = new QVBoxLayout;
    auto *above = PropertySheet::caption("Sele&ct a pointer speed:", nullptr);
    texts->addWidget(above);
    motion = PropertySheet::slider(texts, {}, "Slow", "Fast", -10, 10, qRound(mice->get("supportsPointerAcceleration", "pointerAcceleration", "PointerAcceleration", 0.0).toDouble() * 10));
    above->setBuddy(motion);
    motion->setTickInterval(2);
    precision = PropertySheet::check(texts, "&Enhance pointer precision", !mice->get("supportsPointerAccelerationProfileFlat", "pointerAccelerationProfileFlat", "", false).toBool());
    precision->setToolTip("A quick movement goes farther than a slow one over the same distance");
    precision->setEnabled(mice->can("supportsPointerAccelerationProfileFlat"));
    h->addLayout(texts, 1);
    b->addLayout(h);
    b = PropertySheet::box(v, "Visibility");
    hide = PropertySheet::check(b, "&Hide pointer while typing", plugins.get("hidecursorEnabled", false));
    locate = PropertySheet::check(b, "&Show location of pointer while I hold the CTRL key", plugins.get("trackmouseEnabled", false));
    shake = PropertySheet::check(b, "Make the pointer &larger when I shake it", plugins.get("shakecursorEnabled", true));
    v->addStretch(1);
    d->whenSaved([=] {
        const double a = motion->value() / 10.0;
        const auto text = QString::number(a, 'f', 3);
        mice->set("supportsPointerAcceleration", "pointerAcceleration", "PointerAcceleration", a, text);
        const bool on = precision->isChecked();
        const char *name = on ? "pointerAccelerationProfileAdaptive" : "pointerAccelerationProfileFlat";
        mice->set(on ? "supportsPointerAccelerationProfileAdaptive" : "supportsPointerAccelerationProfileFlat", name, "PointerAccelerationProfile", true, on ? 2 : 1);
        Settings p("kwinrc", "Plugins");
        p.set("hidecursorEnabled", hide->isChecked());
        p.set("shakecursorEnabled", shake->isChecked());
        Settings t("kwinrc", "Effect-trackmouse");
        t.set("Control", true), t.set("Meta", false), t.set("Alt", false), t.set("Shift", false);
        p.set("trackmouseEnabled", locate->isChecked());
        const Bus kwin{"org.kde.KWin", "/Effects", true};
        for (const auto &[box, effect] : {std::pair{hide, "hidecursor"}, {shake, "shakecursor"}, {locate, "trackmouse"}}) {
            kwin.ask("org.kde.kwin.Effects", box->isChecked() ? "loadEffect" : "unloadEffect", {effect});
            if (box->isChecked())
                kwin.ask("org.kde.kwin.Effects", "reconfigureEffect", {effect});
        }
        return true;
    });

    // ---- Wheel
    QSpinBox *lines = new QSpinBox;
    QCheckBox *reverse;
    v = d->page("Wheel");
    b = PropertySheet::box(v, "Vertical Scrolling");
    h = new QHBoxLayout;
    h->addWidget(picture("lin09-wheel", 32, "input-mouse"), 0, Qt::AlignTop);
    texts = new QVBoxLayout;
    texts->addWidget(PropertySheet::caption("Roll the wheel one notch to scroll the following &number of lines at a time:", lines, true));
    lines->setRange(1, 30);
    lines->setValue(kde.get("WheelScrollLines", 3));
    PropertySheet::row(texts, {lines, nullptr}, 20);
    h->addLayout(texts, 1);
    b->addLayout(h);
    b = PropertySheet::box(v, "Direction");
    reverse = PropertySheet::check(b, "&Move the page with the wheel, as with a finger on a touch screen", mice->get("supportsNaturalScroll", "naturalScroll", "NaturalScroll", false).toBool());
    reverse->setEnabled(mice->can("supportsNaturalScroll"));
    b->addWidget(label("When this is selected, rolling the wheel toward you shows what is above."));
    v->addStretch(1);
    d->whenSaved([=] {
        Settings("kdeglobals", "KDE").set("WheelScrollLines", lines->value());
        mice->set("supportsNaturalScroll", "naturalScroll", "NaturalScroll", reverse->isChecked());
        return true;
    });

    // ---- Touchpad
    if (!pads->list.isEmpty()) {
        QCheckBox *on, *tap, *typing, *mouse, *natural;
        QRadioButton *two, *edge, *areas, *fingers;
        QSlider *padSpeed;
        const auto is = [&](const char *property) { return pads->list.first().is.value(property); };
        v = d->page("Touchpad");
        on = PropertySheet::check(v, "&Use the touchpad", is("enabled").toBool());
        mouse = PropertySheet::check(v, "Turn it off while a &mouse is connected", is("disableEventsOnExternalMouse").toBool(), 20);
        typing = PropertySheet::check(v, "Turn it off while I am t&yping", is("disableWhileTyping").toBool(), 20);
        padSpeed = PropertySheet::slider(v, "Pointer &speed:", "Slow", "Fast", -10, 10, qRound(is("pointerAcceleration").toDouble() * 10));
        padSpeed->setTickInterval(2);
        b = PropertySheet::box(v, "Clicking");
        tap = PropertySheet::check(b, "&Tap to click", is("tapToClick").toBool());
        tap->setToolTip("One finger for the left button, two for the right one, three for the middle one");
        areas = PropertySheet::radio(b, "The lower &right corner is the right button", is("clickMethodAreas").toBool());
        fingers = PropertySheet::radio(b, "A press with two &fingers is the right button", is("clickMethodClickfinger").toBool());
        areas->setEnabled(pads->can("supportsClickMethodAreas")), fingers->setEnabled(pads->can("supportsClickMethodClickfinger"));
        b = PropertySheet::box(v, "Scrolling");
        two = PropertySheet::radio(b, "With t&wo fingers", is("scrollTwoFinger").toBool());
        edge = PropertySheet::radio(b, "At the right &edge", is("scrollEdge").toBool());
        two->setEnabled(pads->can("supportsScrollTwoFinger")), edge->setEnabled(pads->can("supportsScrollEdge"));
        natural = PropertySheet::check(b, "The page follows the fi&ngers", is("naturalScroll").toBool());
        for (QWidget *w : {static_cast<QWidget *>(mouse), static_cast<QWidget *>(typing), static_cast<QWidget *>(padSpeed), static_cast<QWidget *>(tap)}) {
            w->setEnabled(on->isChecked());
            QObject::connect(on, &QCheckBox::toggled, w, &QWidget::setEnabled);
        }
        v->addStretch(1);
        d->whenSaved([=] {
            pads->set("supportsDisableEvents", "enabled", "Enabled", on->isChecked());
            pads->set("supportsPointerAcceleration", "pointerAcceleration", "PointerAcceleration", padSpeed->value() / 10.0, QString::number(padSpeed->value() / 10.0, 'f', 3));
            pads->set("tapFingerCount", "tapToClick", "TapToClick", tap->isChecked());
            pads->set("supportsDisableWhileTyping", "disableWhileTyping", "DisableWhileTyping", typing->isChecked());
            pads->set("supportsDisableEventsOnExternalMouse", "disableEventsOnExternalMouse", "DisableEventsOnExternalMouse", mouse->isChecked());
            pads->set("supportsNaturalScroll", "naturalScroll", "NaturalScroll", natural->isChecked());
            two->isChecked() ? pads->set("supportsScrollTwoFinger", "scrollTwoFinger", "ScrollMethod", true, 1) : pads->set("supportsScrollEdge", "scrollEdge", "ScrollMethod", true, 2);
            areas->isChecked() ? pads->set("supportsClickMethodAreas", "clickMethodAreas", "ClickMethod", true, 1) : pads->set("supportsClickMethodClickfinger", "clickMethodClickfinger", "ClickMethod", true, 2);
            return true;
        });
    }

    d->addPage("Hardware", hardwarePage({"mouse", "touchpad"}));
    d->resize(440, 510);
    return d;
}
