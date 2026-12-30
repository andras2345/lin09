// SPDX-License-Identifier: GPL-2.0-or-later
#include "screenpicture.h"
#include "glass.h"
#include "look.h"
#include "pages.h"
#include "widgets.h"
#include <KApplicationTrader>
#include <KConfig>
#include <KConfigGroup>
#include <KDesktopFile>
#include <KFileItem>
#include <KIconColors>
#include <KIconLoader>
#include <KService>
#include <QCollator>
#include <QDir>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QStandardPaths>
#include <QTextLayout>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QVariantAnimation>
#include <Solid/Battery>
#include <Solid/Device>

using namespace Lin09;

static constexpr int Frame = 8, Title = 30, NavBar = 40, Radius = 7; // of a window, as in lin09-aero's window frames

/// What there is on the desktop and on the taskbar of this user
struct ScreenPicture::Desk {
    struct Item {
        QIcon icon;
        QString name;
        bool folder;
    };
    struct Gadget {
        QString kind, text;
        QRectF place;
        int face;
    };
    Background background;
    QList<Item> items;
    int iconSize = 48;
    QList<Gadget> gadgets;
    QSizeF screen; ///< that the places of the gadgets belong to
    QList<QIcon> pinned;
    int explorer = -1; ///< the place of the Explorer among them
    int bar = 40;
    bool barOnTop = false;
    QString language;
    QStringList signs;

    Desk();
};

static QIcon programIcon(QString launcher)
{
    launcher = launcher.section('?', 0, 0);
    KService::Ptr s;
    if (launcher == "preferred://browser")
        s = KApplicationTrader::preferredService("x-scheme-handler/https");
    else if (launcher == "preferred://filemanager")
        s = KApplicationTrader::preferredService("inode/directory");
    else if (launcher.startsWith("file:"))
        s = new KService(QUrl(launcher).toLocalFile());
    else
        s = KService::serviceByStorageId(launcher.section(':', 1));
    return s && s->isValid() ? icon(s->icon(), "application-x-executable") : QIcon();
}

ScreenPicture::Desk::Desk() : background(backgroundNow())
{
    const auto o = QJsonDocument::fromJson(desktopScript(R"(
        const read = (w, k, usual = '') => String(w.readConfig(k, usual)), d = desktops().find(d => d.screen == 0) ?? desktops()[0], s = screenGeometry(d.screen);
        d.currentConfigGroup = ['General'];
        const gadgets = d.widgets().filter(w => w.type.startsWith('org.lin09.gadget.')).map(w => {
            w.currentConfigGroup = ['General'];
            const g = w.geometry;
            return {kind: w.type.slice(17), x: g.x, y: g.y, w: g.width, h: g.height, face: Number(read(w, 'face', 0)), text: read(w, 'place', 'Budapest')};
        });
        let bar = {};
        for (const p of panels())
            for (const w of p.widgets())
                if (w.type == 'org.lin09.taskbar') {
                    w.currentConfigGroup = ['General'];
                    bar = {height: p.height, top: p.location == 'top', launchers: read(w, 'launchers', 'applications:org.lin09.explorer.desktop,preferred://browser,applications:org.lin09.mediaplayer.desktop')};
                }
        print(JSON.stringify({w: s.width, h: s.height, size: Number(read(d, 'iconSize', 2)), icons: read(d, 'filterMode', 0) == '0', gadgets, bar})))").toUtf8())
                       .object();
    screen = {o["w"].toDouble(1366), o["h"].toDouble(768)};
    static const int sizes[] = {22, 32, 48, 64, 96, 128, 256};
    iconSize = sizes[qBound(0, o["size"].toInt(2), 6)];
    if (!KConfig("lin09shellrc", KConfig::SimpleConfig).group("Desktop").readEntry("HideGadgets", false))
        for (const auto &v : o["gadgets"].toArray()) {
            const auto g = v.toObject();
            const auto kind = g["kind"].toString();
            if (!QStandardPaths::locate(QStandardPaths::GenericDataLocation, "plasma/plasmoids/org.lin09.gadget." + kind + "/metadata.json").isEmpty()) // they can be turned off
                gadgets << Gadget{kind, g["text"].toString(), {g["x"].toDouble(), g["y"].toDouble(), g["w"].toDouble(), g["h"].toDouble()}, g["face"].toInt()};
        }
    const auto b = o["bar"].toObject();
    bar = qBound(24, b["height"].toInt(40), 80);
    barOnTop = b["top"].toBool();
    for (const auto &l : b["launchers"].toString().split(',', Qt::SkipEmptyParts)) {
        const auto i = programIcon(l);
        if (i.isNull())
            continue;
        if (l.contains("org.lin09.explorer.desktop"))
            explorer = pinned.size();
        pinned << i;
    }
    if (explorer < 0) // its window is open in the picture
        explorer = pinned.size(), pinned << icon("org.lin09.explorer");

    if (o["icons"].toBool(true)) {
        const QDir dir(QStandardPaths::writableLocation(QStandardPaths::DesktopLocation));
        for (const auto &name : dir.entryList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name).mid(0, 200)) {
            const auto path = dir.filePath(name);
            const KFileItem f(QUrl::fromLocalFile(path));
            if (KDesktopFile::isDesktopFile(path)) {
                const KDesktopFile d(path);
                items << Item{icon(f.iconName(), "unknown"), d.readName(), d.hasLinkType()};
            } else
                items << Item{icon(f.iconName(), "unknown"), f.text(), f.isDir()};
        }
        QCollator by;
        by.setNumericMode(true);
        by.setCaseSensitivity(Qt::CaseInsensitive);
        std::stable_sort(items.begin(), items.end(), [&by](const Item &a, const Item &b) { return a.folder != b.folder ? a.folder : by.compare(a.name, b.name) < 0; });
    }

    if (const auto l = KConfig("kxkbrc").group("Layout").readEntry("LayoutList", QStringList()); l.size() > 1)
        language = l[0] == "us" || l[0] == "gb" ? QStringLiteral("EN") : l[0].left(2).toUpper();
    signs << "lin09-tray-arrow" << "notifications";
    for (const auto &d : Solid::Device::listFromType(Solid::DeviceInterface::Battery))
        if (const auto *a = d.as<Solid::Battery>(); a && a->type() == Solid::Battery::PrimaryBattery && a->isPowerSupply()) {
            signs << QString("battery-%1").arg(qBound(0, qRound(a->chargePercent() / 10.) * 10, 100), 3, 10, QChar('0')) + (a->chargeState() == Solid::Battery::Discharging ? "" : "-charging");
            break;
        }
    bool radio = false;
    for (const auto &n : QDir("/sys/class/net").entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        if (QFile up("/sys/class/net/" + n + "/operstate"); QFile::exists("/sys/class/net/" + n + "/wireless") && up.open(QFile::ReadOnly) && up.readAll().trimmed() == "up")
            radio = true;
    signs << (radio ? "network-wireless-100" : "network-wired-activated") << "audio-volume-high";
}

// ---------------------------------------------------------------- the parts of the screen, in points of the screen

namespace
{
QFont letters(int px = 12)
{
    auto f = QApplication::font();
    f.setPixelSize(px);
    return f;
}
QColor ink(qreal a) { return QColor::fromRgbF(8 / 255., 32 / 255., 66 / 255., a); }
QColor white(qreal a) { return QColor(255, 255, 255, qRound(a * 255)); }
QBrush down(const QRectF &r, const QGradientStops &s)
{
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    g.setStops(s);
    return g;
}

/// White text with a dark edge below it, as on the taskbar
void raised(QPainter *p, const QRectF &r, int flags, const QString &t)
{
    p->setPen(QColor(0, 10, 30, 178));
    p->drawText(r.translated(0, 1), flags, t);
    p->setPen(Qt::white);
    p->drawText(r, flags, t);
}

/// What the user has on the desktop, in columns from the top left like Plasma's folder view
template<typename Items>
void paintIcons(QPainter *p, const QRectF &area, const Items &items, int size)
{
    constexpr int unit = 18, space = 4; // Kirigami's gridUnit and smallSpacing
    const auto cell = [](int least, qreal room) { const int n = qMax(1, int(room / least)); return least + qMax(0, int(room - n * least) / n); };
    const int w = cell(size + 2 * unit + 2 * space, area.width()), h = cell(size + 2 * unit + 3 * space, area.height()), rows = qMax(1, int(area.height() / h));
    p->setFont(letters());
    const QFontMetricsF fm(p->font());
    for (int i = 0; i < items.size(); ++i) {
        const QRectF r(area.x() + i / rows * w, area.y() + i % rows * h, w, h);
        if (r.right() > area.right() + 1)
            break;
        items[i].icon.paint(p, QRect(qRound(r.center().x() - size / 2.), r.y() + 2 * space, size, size));
        // two lines at most
        QTextLayout l(items[i].name, p->font());
        QTextOption o(Qt::AlignHCenter);
        o.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        l.setTextOption(o);
        l.beginLayout();
        qreal y = 0;
        for (int k = 0; k < 2; ++k) {
            auto line = l.createLine();
            if (!line.isValid())
                break;
            line.setLineWidth(w - 2 * space);
            line.setPosition({0, y});
            y += fm.height();
        }
        l.endLayout();
        const QPointF at(r.x() + space, r.y() + size + 3 * space);
        for (const auto &[dx, dy, a] : {std::tuple{0., 1., 110}, {1., 1., 110}, {1., 2., 60}, {-1., 1., 40}}) {
            p->setPen(QColor(0, 0, 0, a));
            l.draw(p, at + QPointF(dx, dy));
        }
        p->setPen(Qt::white);
        l.draw(p, at);
    }
}

/// The clock gadget with its night dial, see ClockFace.qml
void paintClock(QPainter *p, const QRectF &r)
{
    p->save();
    p->translate(r.center());
    const qreal u = qMin(r.width(), r.height()) / 120;
    p->scale(u, u);
    p->setPen(Qt::NoPen);
    const auto disc = [p](qreal radius, const QBrush &b) { p->setBrush(b), p->drawEllipse(QPointF(), radius, radius); };
    const auto ring = [](qreal r, const QGradientStops &s) {
        QLinearGradient g(-r * .5, -r, r * .5, r);
        g.setStops(s);
        return g;
    };
    for (int i = 0; i < 4; ++i)
        disc(59.6 - i * .8, QColor(0, 10, 30, int((.07 + i * .05) * 255)));
    disc(56.5, ring(57, {{0, QColor(0xffffff)}, {.35, QColor(0xc3ccd8)}, {.6, QColor(0x8d99a8)}, {1, QColor(0xdfe5ed)}}));
    disc(52.8, ring(53, {{0, QColor(0x5d6877)}, {1, QColor(0xeef2f7)}}));
    QRadialGradient dial({0, -10}, 66, {0, -34}, 4);
    dial.setStops({{0, QColor(0x55617a)}, {.55, QColor(0x1d2533)}, {1, QColor(0x070a10)}});
    disc(50.5, dial);
    p->setBrush(Qt::NoBrush);
    for (int i = 0; i < 60; ++i) {
        p->save();
        p->rotate(i * 6);
        p->setPen(i % 15 == 0 ? QPen(Qt::white, 2.2) : i % 5 == 0 ? QPen(white(.85), 1.4) : QPen(white(.35), .8));
        p->drawLine(QPointF(0, -47.5), QPointF(0, i % 15 == 0 ? -39.5 : i % 5 == 0 ? -42 : -45.5));
        p->restore();
    }
    p->setPen(Qt::NoPen);
    const auto now = QTime::currentTime();
    const auto hand = [p](qreal turn, qreal wide, qreal length, qreal tail, const QColor &c) {
        for (const bool shadow : {true, false}) {
            p->save();
            if (shadow)
                p->translate(.7, 1.3);
            p->rotate(turn);
            p->setBrush(shadow ? QColor(0, 0, 0, 64) : c);
            p->drawRoundedRect(QRectF(-wide, -length, 2 * wide, length + tail), wide * .6, wide * .6);
            p->restore();
        }
    };
    hand((now.hour() % 12 + now.minute() / 60.) * 30, 2, 27.5, 3, Qt::white);
    hand((now.minute() + now.second() / 60.) * 6, 1.3, 40, 3, Qt::white);
    hand(now.second() * 6, .55, 42, 9, QColor(0xff5a3c));
    p->setPen(QPen(QColor(0x7f8388), .8));
    disc(3.4, QColor(0xd8dee8));
    // the glass over it
    QPainterPath light({-48.5, -10});
    light.quadTo(0, -30, 48.5, -10);
    light.arcTo(QRectF(-49.5, -49.5, 99, 99), 11.5, 157);
    light.closeSubpath();
    p->fillPath(light, down(QRectF(0, -50, 1, 46), {{0, white(.4)}, {1, white(.06)}}));
    p->restore();
}

/// The weather gadget on a fine day
void paintWeather(QPainter *p, const QRectF &r, const QString &place)
{
    p->setBrush(Qt::NoBrush);
    p->setPen(QPen(ink(.16), 3));
    p->drawRoundedRect(r.adjusted(1, 1, -1, -1), 9, 9);
    const QRectF sky = r.adjusted(3, 3, -3, -3);
    p->setPen(QPen(white(.75), 1));
    p->setBrush(down(sky, {{0, QColor(0x2f, 0x7f, 0xd0, 216)}, {1, QColor(0x9f, 0xd6, 0xf8, 200)}}));
    p->drawRoundedRect(sky.adjusted(.5, .5, -.5, -.5), 7, 7);
    const QRectF gloss(sky.x() + 1, sky.y() + 1, sky.width() - 2, qMin(40., sky.height() / 2));
    p->setPen(Qt::NoPen);
    p->setBrush(down(gloss, {{0, white(.42)}, {1, white(.05)}}));
    p->drawRoundedRect(gloss, 6, 6);
    icon("lin09-gadget-weather").paint(p, QRect(r.right() - 53, r.y() + 8, 42, 42));
    auto f = letters();
    f.setWeight(QFont::DemiBold);
    p->setFont(f);
    raised(p, QRectF(r.x() + 13, r.bottom() - 41, r.width() - 26, 17), Qt::AlignVCenter, place);
}

/// The round Start button, see Orb.qml
void paintStart(QPainter *p, const QPointF &middle, qreal size)
{
    p->save();
    p->translate(middle);
    p->setPen(Qt::NoPen);
    const qreal r = size / 2;
    const auto disc = [p](qreal radius, const QBrush &b) { p->setBrush(b), p->drawEllipse(QPointF(), radius, radius); };
    disc(r - .3, white(.42));
    disc(r - 1.3, QColor(0x0b2f66));
    QRadialGradient ball({0, r * .1}, r * 1.05, {0, r * .55}, r * .1);
    ball.setStops({{0, QColor(0x58b4f0)}, {.38, QColor(0x2272c4)}, {.8, QColor(0x103f90)}, {1, QColor(0x0b2c6c)}});
    disc(r - 2.2, ball);
    p->save();
    QPainterPath inner;
    inner.addEllipse(QPointF(), r - 2.2, r - 2.2);
    p->setClipPath(inner, Qt::IntersectClip);
    QRadialGradient below({0, r * .92}, r * .95);
    below.setStops({{0, QColor(170, 242, 255, 242)}, {.5, QColor(90, 200, 250, 102)}, {1, QColor(90, 190, 250, 0)}});
    p->fillRect(QRectF(-r, -r, size, size), below);
    p->setBrush(down(QRectF(0, -r + 2, 1, r - 2), {{0, white(.72)}, {.75, white(.2)}, {1, white(.1)}}));
    p->drawEllipse(QRectF(-r * .8, -r * 1.02, r * 1.6, r * 1.05));
    p->restore();
    p->scale(size * .66 / 100, size * .66 / 100);
    QPainterPath leaf({0, -6});
    leaf.cubicTo(-20, -16, -20, -38, 0, -52);
    leaf.cubicTo(20, -38, 20, -16, 0, -6);
    for (const auto &[light, strong] : {std::pair{0xe2f6ff, 0x7cc8ff}, {0xd4f7a8, 0x62c028}, {0xffe3a0, 0xff9420}}) {
        p->fillPath(leaf, down(QRectF(0, -50, 1, 46), {{0, QColor(light)}, {1, QColor(strong)}}));
        p->rotate(120);
    }
    disc(6.5, Qt::white);
    p->restore();
}

/// The contents of an Explorer window that shows the libraries, made of the parts that the Explorer itself is made of
class Libraries
{
public:
    explicit Libraries(const QSize &size) : m_size(size)
    {
        m_bar.setFixedSize(size.width(), NavBar);
        auto *h = new QHBoxLayout(&m_bar);
        h->setContentsMargins(4, 2, 6, 6);
        h->setSpacing(0);
        auto *back = new OrbButton(true), *forward = new OrbButton(false);
        forward->setEnabled(false);
        auto *pages = new QToolButton;
        pages->setObjectName("glass");
        pages->setAutoRaise(true);
        pages->setArrowType(Qt::DownArrow);
        pages->setFixedSize(16, 24);
        auto *address = new AddressBar;
        address->setCrumbs(icon("folder-library"), {{"Libraries", {}}});
        auto *search = new SearchBox("Search Libraries");
        search->setMaximumWidth(260);
        search->setFixedHeight(address->sizeHint().height());
        h->addWidget(back), h->addSpacing(1), h->addWidget(forward), h->addWidget(pages), h->addSpacing(4), h->addWidget(address, 5), h->addSpacing(8), h->addWidget(search, 2);
        m_commands.setFixedWidth(size.width());
        m_commands.addMenu("Organize", new QMenu(&m_commands));
        m_commands.add(new QAction(icon("folder-open"), "Open", &m_commands));
        m_commands.add(new QAction("New library", &m_commands));
        m_commands.addStretch();
        m_commands.addHelp("files");
        m_details.setFixedWidth(size.width());
        m_details.show(icon("folder-documents").pixmap(QSize(48, 48), 3), "Documents", "Library", {{"Includes", "1 location"}});
        for (QWidget *w : std::initializer_list<QWidget *>{&m_bar, &m_commands, &m_details})
            w->setAttribute(Qt::WA_DontShowOnScreen);
    }
    void paint(QPainter *p, const QRect &r)
    {
        m_bar.render(p, r.topLeft(), {}, QWidget::DrawChildren);
        p->setClipRect(r);
        const auto q = m_bar.palette();
        const QRect files = r.adjusted(0, NavBar + m_commands.height(), 0, -m_details.height());
        p->fillRect(files, q.color(QPalette::Base));
        m_commands.render(p, {r.x(), r.y() + NavBar}, {}, QWidget::DrawWindowBackground | QWidget::DrawChildren);
        m_details.render(p, {r.x(), files.bottom() + 1}, {}, QWidget::DrawWindowBackground | QWidget::DrawChildren);
        Look::dark = isDark(&m_bar);
        p->setClipRect(files);
        p->setFont(letters());
        const int line = QFontMetrics(p->font()).height();
        paintPlaces(p, files, line);
        constexpr int pane = 188;
        p->fillRect(files.x() + pane, files.y(), 1, files.height(), Look::c(0xe3e9f0));
        paintLibraries(p, files.adjusted(pane + 1, 0, 0, 0), line);
        p->setClipping(false);
    }

private:
    static void paintPlaces(QPainter *p, const QRect &r, int line)
    {
        static const struct {
            int level;
            const char *name, *icon;
        } places[] = {{0, "Favorites", "bookmarks"}, {1, "Desktop", "user-desktop"}, {1, "Downloads", "folder-download"}, {1, "Recent Places", "document-open-recent"}, {-1, "", ""},
                      {0, "Libraries", "folder-library"}, {1, "Documents", "folder-documents"}, {1, "Music", "folder-music"}, {1, "Pictures", "folder-pictures"}, {1, "Videos", "folder-videos"}, {-1, "", ""},
                      {0, "Computer", "computer"}, {1, "Local Disk (/)", "drive-harddisk"}, {-1, "", ""}, {0, "Network", "network-workgroup"}};
        const int h = qMax(22, line + 5);
        int y = r.y() + 13;
        for (const auto &i : places) {
            if (i.level < 0) {
                y += 13;
                continue;
            }
            if (i.level == 0 && i.icon == QLatin1String("folder-library"))
                Look::row(p, QRectF(r.x() + 2, y, 183, h), true, false, false);
            const int x = r.x() + 20 + i.level * 12;
            icon(i.icon, "folder").paint(p, QRect(x, y + (h - 1) / 2 - 7, 16, 16));
            p->setPen(Look::c(0x000000));
            p->drawText(QRect(x + 21, y, r.right() - x - 21, h), Qt::AlignVCenter | Qt::AlignLeft, i.name);
            y += h;
        }
    }
    static void paintLibraries(QPainter *p, const QRect &r, int line)
    {
        const int columns = qMax(1, (r.width() - 12) / 250), w = qBound(200, (r.width() - 12) / columns, 340), h = qMax(60, 3 * line + 8);
        int n = 0;
        for (const auto &[name, pic] : {std::pair{"Documents", "folder-documents"}, {"Music", "folder-music"}, {"Pictures", "folder-pictures"}, {"Videos", "folder-videos"}}) {
            const QRect cell(r.x() + 6 + n % columns * w, r.y() + 6 + n / columns * h, w, h);
            if (n++ == 0)
                Look::row(p, QRectF(cell.adjusted(1, 1, -1, -1)), true, false, true);
            const QRect i(cell.x() + 6, cell.center().y() - 23, 48, 48);
            icon(pic, "folder").paint(p, i);
            QRect t(i.right() + 8, cell.center().y() - line + 1, cell.right() - i.right() - 14, line);
            p->setPen(Look::c(0x000000));
            p->drawText(t, Qt::AlignVCenter | Qt::AlignLeft, name);
            p->setPen(Look::c(0x6d6d6d));
            p->drawText(t.translated(0, line + 1), Qt::AlignVCenter | Qt::AlignLeft, "Library");
        }
    }
    QSize m_size;
    QWidget m_bar;
    CommandBar m_commands;
    DetailsPane m_details;
};

/// The glass of the taskbar, see the kind "taskbar" in glassitem.cpp
void paintBar(QPainter *p, const QRectF &r)
{
    const auto *g = Lin09::Glass::self();
    const QColor c = g->tint(true);
    p->fillRect(r, ink(qBound(0., (qGray(c.rgb()) / 255. - .70) / .28, 1.) * .42));
    p->fillRect(r, QColor::fromRgbF(c.redF() * .50, c.greenF() * .56, c.blueF() * .66, g->transparent() ? qMin(1., c.alphaF() * .98 + .04) : 1));
    p->fillRect(r, down(r, {{0, white(.36)}, {.06, white(.27)}, {.48, white(.10)}, {.5, QColor(0, 0, 0, 24)}, {1, white(.05)}}));
    QLinearGradient streaks(r.topLeft(), r.topLeft() + QPointF(420 * .88, 420 * .47));
    streaks.setSpread(QGradient::RepeatSpread);
    streaks.setStops({{0, white(0)}, {.2, white(0)}, {.3, white(.07)}, {.4, white(0)}, {1, white(0)}});
    p->fillRect(r, streaks);
    p->fillRect(QRectF(r.x(), r.y(), r.width(), 1), ink(.85));
    p->fillRect(QRectF(r.x(), r.y() + 1, r.width(), 1), white(.55));
}
}

// ---------------------------------------------------------------- the picture

ScreenPicture::ScreenPicture(QWidget *parent) : QWidget(parent), m_change(new QVariantAnimation(this)), m_lens(new QVariantAnimation(this)), m_rest(new QTimer(this))
{
    auto s = QSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    s.setHeightForWidth(true);
    setSizePolicy(s);
    setMouseTracking(true);
    setAccessibleName("Preview");
    m_change->setDuration(260);
    m_change->setStartValue(0.), m_change->setEndValue(1.);
    m_lens->setDuration(140);
    m_lens->setStartValue(0.), m_lens->setEndValue(1.);
    for (auto *a : {m_change, m_lens})
        connect(a, &QVariantAnimation::valueChanged, this, qOverload<>(&QWidget::update));
    m_rest->setSingleShot(true);
    m_rest->setInterval(5000);
    connect(m_rest, &QTimer::timeout, this, [this] { lensAt({-1, -1}); });
    connect(Glass::self(), &Glass::changed, this, [this] { forget(), update(); });
}
ScreenPicture::~ScreenPicture() = default;

QRect ScreenPicture::fitted(int width) const
{
    return {QPoint(), QSizeF(m_pixels).scaled(qMin(width, 640), 380, Qt::KeepAspectRatio).toSize()};
}

void ScreenPicture::setDisplay(const QSize &pixels, bool main)
{
    if (pixels == m_pixels && main == m_main)
        return;
    m_pixels = pixels, m_main = main;
    m_wall = {};
    forget();
    updateGeometry();
    update();
}

void ScreenPicture::setScale(qreal scale)
{
    if (qFuzzyCompare(scale, m_scale))
        return;
    m_before = m_scale > 0 && isVisible() ? small(m_scale) : QPixmap();
    m_scale = scale;
    setAccessibleDescription(QString("Your screen with everything at %1 percent").arg(qRound(scale * 100)));
    m_change->stop();
    if (!m_before.isNull())
        m_change->start();
    if (!rect().contains(mapFromGlobal(QCursor::pos())))
        lensAt({-1, -1});
    update();
}

void ScreenPicture::prepare(const QList<qreal> &scales)
{
    m_wanted = scales;
    QTimer::singleShot(300, this, &ScreenPicture::prepareNext);
}
void ScreenPicture::prepareNext()
{
    if (m_wanted.isEmpty())
        return;
    small(m_wanted.takeFirst());
    QTimer::singleShot(30, this, &ScreenPicture::prepareNext);
}

void ScreenPicture::forget()
{
    m_small.clear();
    m_whole = {};
}

QImage ScreenPicture::whole(qreal scale)
{
    if (!m_whole.isNull() && qFuzzyCompare(m_large, scale))
        return m_whole;
    if (!m_desk)
        m_desk = std::make_unique<Desk>();
    const auto &d = *m_desk;
    const bool sized = d.background.position == 3 || d.background.position == 6;
    if (m_wall.size() != m_pixels || (sized && !qFuzzyCompare(m_wallScale, scale))) {
        m_wall = backgroundPicture(d.background, m_pixels, scale);
        m_wallScale = scale;
        // what glass shows of it: soft, and with stronger colors
        m_soft = m_wall.scaled((m_pixels / 26).expandedTo({8, 8}), Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB32);
        for (int y = 0; y < m_soft.height(); ++y)
            for (auto *c = reinterpret_cast<QRgb *>(m_soft.scanLine(y)), *end = c + m_soft.width(); c != end; ++c) {
                const int g = qGray(*c);
                const auto more = [g](int v) { return qBound(0, g + (v - g) * 16 / 10, 255); };
                *c = qRgb(more(qRed(*c)), more(qGreen(*c)), more(qBlue(*c)));
            }
    }
    QImage out = m_wall;
    out.setDevicePixelRatio(scale);
    QPainter p(&out);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    const QRectF screen(QPointF(), QSizeF(m_pixels) / scale);
    const auto soft = [&](const QRectF &r, qreal radius) {
        if (!Glass::self()->transparent())
            return;
        QPainterPath shape;
        shape.addRoundedRect(r, radius, radius);
        p.save();
        p.setClipPath(shape);
        p.drawImage(screen, m_soft);
        p.restore();
    };
    QRectF bar, area = screen;
    if (m_main) {
        bar = QRectF(0, d.barOnTop ? 0 : screen.height() - d.bar, screen.width(), d.bar);
        area.setTop(d.barOnTop ? bar.bottom() : 0), area.setBottom(d.barOnTop ? screen.bottom() : bar.top());
        paintIcons(&p, area, d.items, d.iconSize);
        for (const auto &g : d.gadgets) {
            // they keep their distance from the nearest side
            QRectF r = g.place;
            if (r.center().x() > d.screen.width() / 2)
                r.moveLeft(r.x() + screen.width() - d.screen.width());
            if (r.center().y() > d.screen.height() / 2)
                r.moveTop(r.y() + screen.height() - d.screen.height());
            r.moveTopLeft({qBound(area.left(), r.x(), qMax(area.left(), area.right() - r.width())), qBound(area.top(), r.y(), qMax(area.top(), area.bottom() - r.height()))});
            if (g.kind == "clock" && g.face == 0)
                paintClock(&p, r);
            else if (g.kind == "weather")
                paintWeather(&p, r, g.text);
            else
                icon("lin09-gadget-" + g.kind, "lin09-gadgets").paint(&p, r.toRect());
        }
    }

    // the window: as large as Explorer windows often are, in the middle
    const QSize contents = QSizeF(qMin(780., area.width() - 130), qMin(520., area.height() - 70)).toSize();
    QRect frame(QPoint(), contents + QSize(2 * Frame, Title + Frame));
    frame.moveCenter(area.center().toPoint());
    const QRect client(frame.topLeft() + QPoint(Frame, Title), contents);
    if (Glass::self()->shadows())
        paintShadow(&p, frame, Radius);
    soft(frame, Radius);
    FrameOptions o;
    o.radius = Radius;
    o.pixel = 1 / scale;
    o.glassTop = NavBar;
    paintFrame(&p, frame, client, o);
    QPainterPath top;
    top.addRect(client.x(), client.y(), client.width(), NavBar);
    paintGlass(&p, top, frame, true);
    p.fillRect(QRectF(client.x(), client.y() + NavBar - 2, client.width(), 1), white(.43));
    p.fillRect(QRectF(client.x(), client.y() + NavBar - 1, client.width(), 1), QColor(20, 48, 84, 150));
    Libraries(contents).paint(&p, client);
    qreal x = frame.right() + 1 - Radius;
    for (const auto &[type, w] : {std::pair{CaptionButton::Close, 48}, {CaptionButton::Maximize, 27}, {CaptionButton::Minimize, 29}}) {
        CaptionButtonState s;
        s.first = type == CaptionButton::Minimize, s.last = type == CaptionButton::Close;
        x -= w;
        paintCaptionButton(&p, QRectF(x, frame.y() + 1 / scale, w, 20), type, s);
    }

    if (m_main) {
        soft(bar, 0);
        paintBar(&p, bar);
        const qreal h = bar.height();
        paintStart(&p, {27, bar.center().y()}, qMin(h - 1, 39.));
        const int slot = h < 36 ? 46 : 62, pic = qMin(32., h - 8);
        for (int i = 0; i < d.pinned.size(); ++i) {
            const QRectF b(54 + i * slot + 1, bar.y() + 2, slot - 2, h - 3);
            if (i == d.explorer) {
                p.setPen(QPen(QColor(5, 23, 51, 158), 1));
                p.setBrush(Qt::NoBrush);
                p.drawRoundedRect(b.adjusted(.5, .5, -.5, -.5), 3, 3);
                p.setPen(QPen(white(.85), 1));
                p.setBrush(down(b, {{0, white(.62)}, {.48, white(.32)}, {.52, white(.18)}, {1, white(.46)}}));
                p.drawRoundedRect(b.adjusted(1.5, 1.5, -1.5, -1.5), 2, 2);
            }
            d.pinned[i].paint(&p, QRect(qRound(b.center().x() - pic / 2.), qRound(b.center().y() - pic / 2.), pic, pic));
        }
        // from the right: the strip "Show desktop", the clock and the signs
        const QRectF strip(bar.right() - 15, bar.y() + 2, 15, h - 2);
        p.fillRect(strip, down(strip, {{0, white(.3)}, {.48, white(.12)}, {.52, white(.05)}, {1, white(.18)}}));
        p.fillRect(QRectF(strip.x(), strip.y(), 1, strip.height()), QColor(5, 23, 51, 178));
        p.fillRect(QRectF(strip.x() + 1, strip.y(), 1, strip.height()), white(.5));
        p.setFont(letters());
        const auto now = QDateTime::currentDateTime();
        const QString time = QLocale().toString(now.time(), QLocale::ShortFormat), text = h < 36 ? time : time + '\n' + dateText(now.date());
        const qreal wide = qMax(66., QFontMetricsF(p.font()).size(0, text).width() + 14);
        raised(&p, QRectF(strip.x() - wide, bar.y(), wide, h), Qt::AlignCenter, text);
        qreal at = strip.x() - wide;
        for (int i = d.signs.size() - 1; i >= 0; --i) {
            at -= 24;
            p.drawPixmap(QPointF(at + 4, bar.y() + (h - 16) / 2), KIconLoader::global()->loadScaledIcon(d.signs[i], KIconLoader::Panel, scale, QSize(16, 16), KIconLoader::DefaultState, {}, nullptr, true, KIconColors(QColor(Qt::white))));
        }
        if (!d.language.isEmpty())
            raised(&p, QRectF(at - 26, bar.y(), 26, h), Qt::AlignCenter, d.language);
    }
    p.end();
    out.setDevicePixelRatio(1);
    m_large = scale;
    return m_whole = out;
}

QPixmap ScreenPicture::small(qreal scale)
{
    const int key = qRound(scale * 100);
    const QSize size = fitted(width()).size() * devicePixelRatio();
    auto &x = m_small[key];
    if (x.size() != size) {
        x = QPixmap::fromImage(whole(scale).scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
        x.setDevicePixelRatio(devicePixelRatio());
    }
    return x;
}

void ScreenPicture::paintEvent(QPaintEvent *)
{
    if (m_scale <= 0)
        return;
    QPainter p(this);
    const QRect r = fitted(width());
    const qreal turn = m_change->state() == QAbstractAnimation::Running ? m_change->currentValue().toReal() : 1;
    if (turn < 1)
        p.drawPixmap(r.topLeft(), m_before);
    p.setOpacity(turn);
    p.drawPixmap(r.topLeft(), small(m_scale));
    p.setOpacity(1);
    p.setPen(QColor(0, 0, 0, 120));
    p.drawRect(QRectF(r).adjusted(.5, .5, -.5, -.5));
    const qreal lens = m_lens->currentValue().toReal();
    if (lens <= 0)
        return;
    // the lens stays inside the picture, the place it shows is the one under the pointer
    const QSizeF size(qMin(260., r.width() * .7), qMin(150., r.height() * .6));
    QRectF l(m_at - QPointF(size.width() / 2, size.height() / 2), size);
    l.moveLeft(qBound(r.left() + 4., l.x(), r.right() - 4 - l.width()));
    l.moveTop(qBound(r.top() + 4., l.y(), r.bottom() - 4 - l.height()));
    l = QRectF(l.topLeft().toPoint(), l.size().toSize());
    const QImage &all = whole(m_scale);
    const QSizeF part = l.size() * devicePixelRatio();
    const QPointF place(m_at.x() / r.width() * all.width(), m_at.y() / r.height() * all.height());
    QRectF from(place - QPointF(part.width() / 2, part.height() / 2), part);
    from.moveLeft(qBound(0., from.x(), qMax(0., all.width() - from.width())));
    from.moveTop(qBound(0., from.y(), qMax(0., all.height() - from.height())));
    from.moveTopLeft(from.topLeft().toPoint());
    p.setRenderHint(QPainter::Antialiasing);
    p.setOpacity(lens);
    p.setPen(Qt::NoPen);
    for (int i = 5; i > 0; --i) {
        p.setBrush(QColor(0, 0, 0, 14));
        p.drawRoundedRect(l.adjusted(-2 - i, -1 - i, 2 + i, 3 + i), 4 + i, 4 + i);
    }
    p.setBrush(Qt::white);
    p.setPen(QPen(QColor(20, 40, 70, 200), 1));
    p.drawRoundedRect(l.adjusted(-2.5, -2.5, 2.5, 2.5), 3, 3);
    p.drawImage(l, all, from);
}

void ScreenPicture::resizeEvent(QResizeEvent *)
{
    m_small.clear();
    m_before = {};
    m_change->stop();
}

void ScreenPicture::lensAt(const QPointF &at)
{
    const bool on = fitted(width()).contains(at.toPoint());
    if (on)
        m_at = at;
    m_rest->stop();
    m_lens->setDirection(on ? QAbstractAnimation::Forward : QAbstractAnimation::Backward);
    if (m_lens->state() != QAbstractAnimation::Running && m_lens->currentValue().toReal() != (on ? 1. : 0.))
        m_lens->start();
    update();
}
void ScreenPicture::enterEvent(QEnterEvent *e) { lensAt(e->position()); }
void ScreenPicture::mouseMoveEvent(QMouseEvent *e) { lensAt(e->position()); }
void ScreenPicture::mousePressEvent(QMouseEvent *e) { lensAt(e->position()); }
void ScreenPicture::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->pointerType() == QPointingDevice::PointerType::Finger) // it was in the way, and it does not tell when it goes away
        m_rest->start();
}
void ScreenPicture::leaveEvent(QEvent *) { lensAt({-1, -1}); }

void ScreenPicture::changeEvent(QEvent *e)
{
    if (e->type() == QEvent::PaletteChange || e->type() == QEvent::FontChange || e->type() == QEvent::DevicePixelRatioChange)
        forget(), update();
    QWidget::changeEvent(e);
}
