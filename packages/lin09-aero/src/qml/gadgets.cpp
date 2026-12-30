// SPDX-License-Identifier: GPL-2.0-or-later
#include "gadgets.h"
#include "qwayland-plasma-shell.h"
#include <KConfigGroup>
#include <KIO/CommandLauncherJob>
#include <KPluginMetaData>
#include <KSharedConfig>
#include <Plasma/Applet>
#include <Plasma/Containment>
#include <Plasma/Corona>
#include <PlasmaQuick/AppletQuickItem>
#include <QAction>
#include <QActionGroup>
#include <QDBusConnection>
#include <QFileInfo>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPropertyAnimation>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScreen>
#include <QStandardPaths>
#include <QStyleHints>
#include <QTimer>
#include <QtGui/qpa/qplatformwindow_p.h>
#include <QtWaylandClient/QWaylandClientExtension>
#include <memory>

using namespace Qt::StringLiterals;

static KConfigGroup settings() { return KSharedConfig::openConfig(u"lin09shellrc"_s)->group(u"Desktop"_s); }
static Plasma::Applet *appletOf(const QQuickItem *box) { return box ? box->property("lin09Applet").value<Plasma::Applet *>() : nullptr; }
static QAction *own(Plasma::Applet *a, const QString &name)
{
    auto *x = a ? a->internalAction(name) : nullptr;
    return x && x->isEnabled() ? x : nullptr;
}

/// Lin09's own gadgets are a feature that can be turned off. They stay in the settings and come back with it.
static bool installed(const Plasma::Applet *a)
{
    const auto plugin = a->pluginMetaData().isValid() ? a->pluginMetaData().pluginId() : a->config().parent().readEntry("plugin");
    return !plugin.startsWith("org.lin09.gadget."_L1) || !QStandardPaths::locate(QStandardPaths::GenericDataLocation, u"plasma/plasmoids/"_s + plugin + u"/metadata.json"_s).isEmpty();
}

static void call(QQuickItem *box, const char *what)
{
    auto *layout = box->property("layout").value<QObject *>();
    if (!layout)
        return;
    if (!qstrcmp(what, "save"))
        QMetaObject::invokeMethod(layout, what);
    else // the type belongs to a plugin of KDE's
        QMetaObject::invokeMethod(layout, what, QGenericArgument("ItemContainer*", &box));
}

Gadgets *Gadgets::self()
{
    static auto *g = new Gadgets;
    return g;
}

Plasma::Corona *Gadgets::corona() const { return m_corona; }

void Gadgets::watch(Plasma::Corona *corona)
{
    if (!corona || m_corona)
        return;
    m_corona = corona;
    QDBusConnection::sessionBus().registerObject(u"/Gadgets"_s, this, QDBusConnection::ExportScriptableSlots);
    for (auto *c : corona->containments())
        desktop(c);
    connect(corona, &Plasma::Corona::containmentAdded, this, &Gadgets::desktop);
}

void Gadgets::desktop(Plasma::Containment *c)
{
    if (c->containmentType() != Plasma::Containment::Type::Desktop)
        return;
    for (auto *a : c->applets())
        ready(a, 60);
    connect(c, &Plasma::Containment::appletAdded, this, [this](Plasma::Applet *a) { ready(a, 60, true); });
}

void Gadgets::ready(QPointer<Plasma::Applet> a, int tries, bool fresh)
{
    if (!a || tries < 1)
        return;
    for (QQuickItem *i = PlasmaQuick::AppletQuickItem::itemForApplet(a); i; i = i->parentItem()) {
        if (!i->inherits("ItemContainer"))
            continue;
        if (!i->window())
            break;
        i->setProperty("lin09Applet", QVariant::fromValue(a.data()));
        m_boxes.removeAll(nullptr);
        m_boxes << i;
        i->window()->removeEventFilter(this);
        i->window()->installEventFilter(this);
        // close, options and grip
        if (auto *engine = qmlEngine(PlasmaQuick::AppletQuickItem::itemForApplet(a))) {
            QQmlComponent c(engine, "org.lin09.aero", "GadgetTools");
            if (auto *tools = qobject_cast<QQuickItem *>(c.create(engine->rootContext()))) {
                tools->setParent(i);
                tools->setParentItem(i);
                tools->setProperty("options", hasOptions(a));
                tools->setProperty("sizes", sizes(a).size() > 1);
                tools->setProperty("large", isLarge(i));
                tools->setObjectName("lin09Tools");
                connect(tools, SIGNAL(close()), a->internalAction(u"remove"_s), SLOT(trigger()));
                connect(tools, SIGNAL(configure()), this, SLOT(toolConfigure()));
                connect(tools, SIGNAL(resize()), this, SLOT(toolResize()));
            } else {
                qWarning() << c.errors();
            }
        }
        if (fresh)
            ownSize(i);
        refresh(i);
        return;
    }
    QTimer::singleShot(250, this, [this, a, tries, fresh] { ready(a, tries - 1, fresh); });
}

bool Gadgets::shown() { return !settings().readEntry("HideGadgets", false); }
void Gadgets::show(bool on)
{
    auto g = settings();
    g.writeEntry("HideGadgets", !on);
    g.syncNow();
    for (const auto &b : m_boxes)
        refresh(b);
}

void Gadgets::refresh(QQuickItem *box) const
{
    auto *a = appletOf(box);
    if (!a)
        return;
    box->setVisible(shown() && installed(a));
    const bool on = box == m_hovered || box == m_moving;
    auto *fade = box->findChild<QPropertyAnimation *>("lin09Fade", Qt::FindDirectChildrenOnly);
    if (!fade) {
        fade = new QPropertyAnimation(box, "opacity", box);
        fade->setObjectName("lin09Fade");
    }
    fade->stop();
    fade->setDuration(on ? 120 : 300);
    fade->setEndValue(on ? 1. : a->config().readEntry("Lin09Opacity", 100) / 100.);
    fade->start();
    if (auto *t = box->findChild<QQuickItem *>("lin09Tools", Qt::FindDirectChildrenOnly))
        t->setProperty("shown", on);
}

void Gadgets::menu(QMenu *m, Plasma::Applet *a)
{
    QPointer<QQuickItem> box;
    for (const auto &b : m_boxes)
        if (appletOf(b) == a)
            box = b;
    for (auto *x : a->contextualActions())
        if (x)
            m->addAction(x);
    m->addSeparator();
    if (!QStandardPaths::findExecutable(u"lin09-gadgets"_s).isEmpty())
        m->addAction(QIcon::fromTheme(u"lin09-gadgets"_s), u"Add gadgets..."_s, m, [] { (new KIO::CommandLauncherJob(u"lin09-gadgets"_s, QStringList()))->start(); });
    m->addSeparator();
    m->addAction(u"Move"_s, m, [this, box] {
        if (box)
            QTimer::singleShot(50, box, [this, box] { take(box, box->window()->mapFromGlobal(QCursor::pos()), true); });
    });
    auto *see = new QMenu(u"Opacity"_s, m);
    m->addMenu(see);
    connect(see, &QMenu::aboutToShow, m, [m, see] {
        if (see->winId() && m->windowHandle())
            see->windowHandle()->setTransientParent(m->windowHandle());
    });
    auto *all = new QActionGroup(see);
    for (const int n : {20, 40, 60, 80, 100}) {
        auto *x = see->addAction(QString::number(n) + '%', m, [this, a, box, n] {
            a->config().writeEntry("Lin09Opacity", n);
            Q_EMIT a->configNeedsSaving();
            m_hovered = nullptr;
            refresh(box);
        });
        x->setCheckable(true);
        x->setChecked(n == a->config().readEntry("Lin09Opacity", 100));
        all->addAction(x);
    }
    if (box && sizes(a).size() > 1) {
        auto *size = new QMenu(u"Size"_s, m);
        m->addMenu(size);
        connect(size, &QMenu::aboutToShow, m, [m, size] {
            if (size->winId() && m->windowHandle())
                size->windowHandle()->setTransientParent(m->windowHandle());
        });
        auto *both = new QActionGroup(size);
        for (const bool large : {false, true}) {
            auto *x = both->addAction(size->addAction(large ? u"Large"_s : u"Small"_s, m, [this, box, large] {
                if (box && isLarge(box) != large)
                    resize(box);
            }));
            x->setCheckable(true);
            x->setChecked(isLarge(box) == large);
        }
    }
    m->addSeparator();
    if (hasOptions(a))
        m->addAction(u"Options"_s, a, [this, a] { configure(a); });
    if (auto *x = own(a, u"remove"_s))
        m->addAction(u"Close gadget"_s, x, &QAction::trigger);
}

// ---------------------------------------------------------------- sizes and places

QList<QSizeF> Gadgets::sizes(Plasma::Applet *a)
{
    QList<QSizeF> l;
    for (const auto &s : a->pluginMetaData().value(u"X-Lin09-Sizes").split(u';', Qt::SkipEmptyParts))
        l << QSizeF(s.section(u'x', 0, 0).toDouble(), s.section(u'x', 1).toDouble());
    return l;
}
bool Gadgets::isLarge(QQuickItem *box)
{
    const auto l = sizes(appletOf(box));
    const auto area = [](const QSizeF &s) { return s.width() * s.height(); };
    return l.size() > 1 && area(box->size()) > (area(l[0]) + area(l[1])) / 2;
}
void Gadgets::resize(QQuickItem *box)
{
    const auto l = sizes(appletOf(box));
    if (l.size() < 2 || !box->parentItem())
        return;
    const auto to = l[isLarge(box) ? 0 : 1];
    // the edge at the nearer side of the screen stays
    const bool right = box->x() + box->width() / 2 > box->parentItem()->width() / 2;
    put(box, QRectF({right ? box->x() + box->width() - to.width() : box->x(), box->y()}, to));
}
void Gadgets::ownSize(QQuickItem *box)
{
    const auto l = sizes(appletOf(box));
    const auto near = [box](const QSizeF &s) { return qAbs(s.width() - box->width()) <= 16 && qAbs(s.height() - box->height()) <= 16; };
    if (!l.isEmpty() && box->parentItem() && std::none_of(l.cbegin(), l.cend(), near))
        put(box, QRectF(box->position() + QPointF(24, 24) - QPointF(l[0].width(), l[0].height()) / 2, l[0]));
}

void Gadgets::put(QQuickItem *box, QRectF place)
{
    const auto area = box->parentItem()->size();
    place.moveTo(qBound(0., place.x(), qMax(0., area.width() - place.width())), qBound(0., place.y(), qMax(0., area.height() - place.height())));
    // KDE's layout would squeeze it into the gap between its neighbours
    const auto moves = makeRoom(box, place);
    if (!moves)
        place = freePlace(place.size(), box);
    for (auto *b : QList<QQuickItem *>{box} + (moves ? moves->keys() : QList<QQuickItem *>()))
        call(b, "releaseSpace");
    box->setPosition(place.topLeft());
    box->setSize(place.size());
    call(box, "positionItem");
    if (moves)
        for (const auto [b, y] : moves->asKeyValueRange()) {
            b->setY(y);
            call(b, "positionItem");
        }
    call(box, "save");
    if (auto *t = box->findChild<QQuickItem *>("lin09Tools", Qt::FindDirectChildrenOnly))
        t->setProperty("large", isLarge(box));
}

std::optional<QMap<QQuickItem *, qreal>> Gadgets::makeRoom(QQuickItem *box, const QRectF &place) const
{
    static constexpr qreal gap = 10;
    QList<QQuickItem *> below;
    for (const auto &b : m_boxes) {
        if (!b || b == box || b->parentItem() != box->parentItem() || b->x() >= place.right() || b->x() + b->width() <= place.x())
            continue;
        if (b->y() > box->y() + box->height() / 2)
            below << b;
        else if (b->y() + b->height() > place.y())
            return {};
    }
    std::sort(below.begin(), below.end(), [](const auto *a, const auto *b) { return a->y() < b->y(); });
    QMap<QQuickItem *, qreal> moves;
    qreal y = place.bottom() + gap;
    for (auto *b : std::as_const(below)) {
        if (b->y() >= y)
            break;
        moves[b] = y;
        y += b->height() + gap;
    }
    if (y - gap > box->parentItem()->height())
        return {};
    return moves;
}
void Gadgets::toolResize()
{
    if (auto *tools = qobject_cast<QQuickItem *>(sender()))
        resize(tools->parentItem());
}

QRectF Gadgets::freePlace(const QSizeF &size, const QQuickItem *except) const
{
    QQuickItem *area = nullptr;
    for (const auto &b : m_boxes)
        if (b && b->isVisible() && b->parentItem())
            area = b->parentItem();
    const auto screen = area ? area->size() : QSizeF(qApp->primaryScreen()->availableSize());
    // columns from the right side to the left, each from top to bottom
    for (qreal x = screen.width() - size.width() - 18; x >= 0; x -= size.width() + 18)
        for (qreal y = 16; y + size.height() <= screen.height(); y += 10) {
            const QRectF place(QPointF(x, y), size);
            if (std::none_of(m_boxes.cbegin(), m_boxes.cend(), [&](const auto &b) { return b && b != except && b->parentItem() == area && QRectF(b->position(), b->size()).adjusted(-9, -9, 9, 9).intersects(place); }))
                return place;
        }
    return {QPointF(qMax(0., (screen.width() - size.width()) / 2), qMax(0., (screen.height() - size.height()) / 2)), size};
}
bool Gadgets::Add(const QString &plugin)
{
    if (!m_corona)
        return false;
    show(true);
    for (auto *c : m_corona->containments()) {
        if (c->containmentType() != Plasma::Containment::Type::Desktop || c->screen() != 0)
            continue;
        const KPluginMetaData about(KPluginMetaData::fromJsonFile(QStandardPaths::locate(QStandardPaths::GenericDataLocation, u"plasma/plasmoids/"_s + plugin + u"/metadata.json"_s)));
        const auto first = about.value(u"X-Lin09-Sizes").section(u';', 0, 0);
        const QSizeF size = first.isEmpty() ? QSizeF(210, 210) : QSizeF(first.section(u'x', 0, 0).toDouble(), first.section(u'x', 1).toDouble());
        return c->createApplet(plugin, {}, freePlace(size)) != nullptr;
    }
    return false;
}
void Gadgets::Remove(const QString &plugin)
{
    if (!m_corona)
        return;
    for (auto *c : m_corona->containments())
        for (auto *a : c->applets())
            if (a->pluginMetaData().pluginId() == plugin)
                a->destroy();
}
void Gadgets::Check()
{
    bool again = false;
    for (const auto &b : m_boxes) {
        refresh(b);
        const auto *a = appletOf(b);
        again |= a && !a->pluginMetaData().isValid() && installed(a); // its files were missing at the start
    }
    if (again)
        (new KIO::CommandLauncherJob(u"systemctl"_s, {u"--user"_s, u"restart"_s, u"plasma-plasmashell.service"_s}))->start();
}

// ---------------------------------------------------------------- options

namespace
{
/// A window can't choose its place on Wayland. The desktop may, with KDE's extension.
class Places : public QWaylandClientExtensionTemplate<Places>, public QtWayland::org_kde_plasma_shell
{
public:
    Places() : QWaylandClientExtensionTemplate<Places>(8) { initialize(); }
    static void put(QWindow *window, const QPoint &at)
    {
        static auto *shell = qGuiApp->platformName().startsWith("wayland"_L1) ? new Places : nullptr;
        auto *w = shell && shell->isActive() ? window->nativeInterface<QNativeInterface::Private::QWaylandWindow>() : nullptr;
        if (!w)
            return;
        const auto tell = [w, at] {
            auto *s = shell->get_surface(w->surface());
            org_kde_plasma_surface_set_position(s, at.x(), at.y());
            org_kde_plasma_surface_set_skip_taskbar(s, 1);
            org_kde_plasma_surface_set_skip_switcher(s, 1);
            QObject::connect(w, &QNativeInterface::Private::QWaylandWindow::surfaceDestroyed, w, [s] { org_kde_plasma_surface_destroy(s); }, Qt::SingleShotConnection);
        };
        QObject::connect(w, &QNativeInterface::Private::QWaylandWindow::surfaceCreated, w, tell);
        if (w->surface())
            tell();
    }
};

/// A file of a gadget: from its folder, or from inside its plugin
QUrl fileOf(Plasma::Applet *a, const QString &inFolder, const QString &inPlugin = {})
{
    const auto about = a->pluginMetaData();
    if (const QString f = u":/qt/qml/plasma/applet/"_s + about.pluginId().replace(u'.', u'/') + u'/' + inPlugin; !inPlugin.isEmpty() && QFile::exists(f))
        return QUrl(u"qrc"_s + f);
    const QString f = QFileInfo(about.fileName()).path() + u"/contents/"_s + inFolder;
    return QFile::exists(f) ? QUrl::fromLocalFile(f) : QUrl();
}
QUrl ownOptions(Plasma::Applet *a) { return fileOf(a, u"ui/options.qml"_s); }
}

bool Gadgets::hasOptions(Plasma::Applet *a) { return !ownOptions(a).isEmpty() || !fileOf(a, u"config/config.qml"_s, u"config.qml"_s).isEmpty(); }
void Gadgets::toolConfigure()
{
    if (auto *tools = qobject_cast<QQuickItem *>(sender()))
        if (auto *a = appletOf(tools->parentItem()))
            configure(a);
}

void Gadgets::configure(Plasma::Applet *a)
{
    auto *item = PlasmaQuick::AppletQuickItem::itemForApplet(a);
    auto *engine = item ? qmlEngine(item) : nullptr;
    if (!engine || !item->window())
        return;
    if (m_options)
        m_options->close();
    // what the pages of a gadget use, such as "Plasmoid", comes from its context
    QQmlComponent c(engine, "org.lin09.aero", "GadgetOptions");
    const QVariantMap about{{u"name"_s, a->title()}, {u"options"_s, ownOptions(a)}, {u"model"_s, fileOf(a, u"config/config.qml"_s, u"config.qml"_s)}};
    std::unique_ptr<QObject> made(c.createWithInitialProperties(about, qmlContext(item)));
    auto *w = qobject_cast<QQuickWindow *>(made.get());
    if (!w) {
        qWarning() << c.errors();
        if (auto *o = own(a, u"configure"_s))
            o->trigger();
        return;
    }
    made.release();
    m_options = w;
    w->setScreen(item->window()->screen());
    connect(a, &QObject::destroyed, w, &QWindow::close);
    connect(w, &QWindow::visibleChanged, w, [w](bool on) {
        if (!on)
            w->deleteLater();
    });
    // beside the gadget, where there is room
    const auto area = w->screen()->availableGeometry();
    const auto from = item->window()->mapToGlobal(item->mapToScene({0, 0})), to = item->window()->mapToGlobal(item->mapToScene({item->width(), 0}));
    const qreal left = from.x() - w->width() - 10;
    const QPoint at(int(left >= area.left() + 4 ? left : qMin(to.x() + 30, qreal(area.right() - w->width() - 4))), int(qBound(qreal(area.top() + 8), from.y(), qMax(qreal(area.top() + 8), qreal(area.bottom() - w->height() - 8)))));
    w->create();
    Places::put(w, at);
    w->show();
    w->requestActivate();
}

// ---------------------------------------------------------------- the pointer

/// The gadget at a place in the window, together with the buttons at its side
QQuickItem *Gadgets::at(QQuickWindow *w, const QPointF &p) const
{
    for (const auto &b : m_boxes) {
        if (!b || b->window() != w || !b->isVisible())
            continue;
        if (b->contains(b->mapFromScene(p)))
            return b;
        if (auto *t = b->findChild<QQuickItem *>("lin09Tools", Qt::FindDirectChildrenOnly); t && t->contains(t->mapFromScene(p)))
            return b;
    }
    return nullptr;
}

void Gadgets::hover(QQuickItem *box)
{
    if (box == m_hovered)
        return;
    const QPointer<QQuickItem> before = std::exchange(m_hovered, box);
    refresh(before);
    refresh(box);
}

/// Something at this place needs the pointer's way itself: a text, a list or a slider
static bool needsDrag(QQuickItem *box, const QPointF &scene)
{
    for (QQuickItem *i = box; i;) {
        if (i->inherits("QQuickFlickable") && i->property("contentHeight").toReal() > i->height() + 1)
            return true;
        for (const char *n : {"QQuickTextEdit", "QQuickTextInput", "QQuickSlider", "QQuickRangeSlider", "QQuickScrollBar", "QQuickDial"})
            if (i->inherits(n) && i->isEnabled())
                return true;
        const auto p = i->mapFromScene(scene);
        i = i->childAt(p.x(), p.y());
    }
    return false;
}

/// KDE's handles for moving and sizing come up after a long press. Only fingers need them.
static void handlesAfterHold(QQuickItem *box, bool on)
{
    box->setProperty("editModeCondition", on ? 2 : 1); // ItemContainer::AfterPressAndHold or Manual
}

void Gadgets::take(QQuickItem *box, const QPointF &from, bool stick)
{
    m_moving = box;
    m_from = from;
    m_start = box->position();
    m_stick = stick;
    if (auto *g = box->window()->mouseGrabberItem())
        g->ungrabMouse();
    call(box, "releaseSpace");
    box->setZ(box->z() + 1);
    box->window()->requestActivate(); // for the arrow keys
    qApp->setOverrideCursor(Qt::SizeAllCursor);
    refresh(box);
}

void Gadgets::drag(const QPointF &to)
{
    auto *area = m_moving->parentItem();
    const auto way = area->mapFromScene(to) - area->mapFromScene(m_from);
    m_moving->setPosition({qBound(0., m_start.x() + way.x(), qMax(0., area->width() - m_moving->width())), qBound(0., m_start.y() + way.y(), qMax(0., area->height() - m_moving->height()))});
}

void Gadgets::drop(bool back)
{
    qApp->restoreOverrideCursor();
    if (!m_moving)
        return;
    QQuickItem *box = m_moving;
    if (back)
        box->setPosition(m_start);
    box->setZ(box->z() - 1);
    call(box, "positionItem");
    call(box, "save");
    m_moving = nullptr;
    refresh(box);
}

bool Gadgets::eventFilter(QObject *o, QEvent *e)
{
    auto *w = qobject_cast<QQuickWindow *>(o);
    if (!w || !m_corona || m_corona->isEditMode())
        return false;
    switch (e->type()) {
    case QEvent::MouseMove: {
        const auto *m = static_cast<QMouseEvent *>(e);
        if (!m_moving && m_pressed && m->buttons() == Qt::LeftButton && (m->position() - m_from).manhattanLength() >= qApp->styleHints()->startDragDistance())
            take(m_pressed, m_from, false);
        if (m_moving) {
            drag(m->position());
            return true;
        }
        if (!m->buttons())
            hover(at(w, m->position()));
        return false;
    }
    case QEvent::Enter:
        if (!m_moving)
            hover(at(w, static_cast<QEnterEvent *>(e)->position()));
        return false;
    case QEvent::Leave:
        if (!m_moving)
            hover(nullptr);
        return false;
    case QEvent::MouseButtonPress: {
        const auto *m = static_cast<QMouseEvent *>(e);
        if (m_moving) { // the click that ends "Move"
            drop(m->button() == Qt::RightButton);
            return true;
        }
        auto *box = m->button() == Qt::LeftButton ? at(w, m->position()) : nullptr;
        if (box)
            handlesAfterHold(box, false);
        m_pressed = box && !box->property("editMode").toBool() && !needsDrag(box, m->position()) ? box : nullptr;
        m_from = m->position();
        return false;
    }
    case QEvent::TouchBegin:
        if (auto *box = at(w, static_cast<QTouchEvent *>(e)->points().constFirst().position()))
            handlesAfterHold(box, true);
        return false;
    case QEvent::MouseButtonRelease:
        m_pressed = nullptr;
        if (m_moving && !m_stick)
            drop(); // the release goes on, so that nothing stays pressed
        return false;
    case QEvent::KeyPress: {
        if (!m_moving)
            return false;
        const auto *k = static_cast<QKeyEvent *>(e);
        const int step = k->modifiers() & Qt::ShiftModifier ? 1 : 10;
        const auto by = [this](int x, int y) {
            m_start += QPointF(x, y);
            m_moving->setPosition(m_moving->position() + QPointF(x, y));
        };
        switch (k->key()) {
        case Qt::Key_Left: by(-step, 0); break;
        case Qt::Key_Right: by(step, 0); break;
        case Qt::Key_Up: by(0, -step); break;
        case Qt::Key_Down: by(0, step); break;
        case Qt::Key_Escape: drop(true); break;
        case Qt::Key_Return:
        case Qt::Key_Enter: drop(); break;
        }
        return true;
    }
    default:
        return false;
    }
}
#include "moc_gadgets.cpp"
