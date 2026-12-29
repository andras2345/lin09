// SPDX-License-Identifier: GPL-2.0-or-later
#include "window.h"
#include "glass.h"
#include "look.h"
#include "qwayland-appmenu.h"
#include "qwayland-xdg-toplevel-tag-v1.h"
#include <KSharedConfig>
#include <KWindowEffects>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDialog>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTimer>
#include <QWindow>
#include <QtGui/qpa/qplatformwindow_p.h>
#include <QtWaylandClient/QWaylandClientExtension>

namespace Lin09
{
class AppMenuManager : public QWaylandClientExtensionTemplate<AppMenuManager>, public QtWayland::org_kde_kwin_appmenu_manager
{
public:
    AppMenuManager() : QWaylandClientExtensionTemplate<AppMenuManager>(1) { initialize(); }
    static AppMenuManager *self()
    {
        static AppMenuManager *m = QGuiApplication::platformName().startsWith("wayland") ? new AppMenuManager : nullptr;
        return m && m->isActive() ? m : nullptr;
    }
};

/// KWin maximizes every window that can be resized: with a double-click on the title, at the upper edge of the screen, with
/// the keyboard. Small windows get a name, and a rule for it (kwinrulesrc in lin09-desktop) forbids that.
class WindowNames : public QWaylandClientExtensionTemplate<WindowNames>, public QtWayland::xdg_toplevel_tag_manager_v1
{
public:
    WindowNames() : QWaylandClientExtensionTemplate<WindowNames>(1) { initialize(); }
    static void nameSmall(const QNativeInterface::Private::QWaylandWindow *w)
    {
        static auto *names = QGuiApplication::platformName().startsWith("wayland") ? new WindowNames : nullptr;
        if (auto *t = names && names->isActive() ? w->surfaceRole<::xdg_toplevel>() : nullptr)
            names->set_toplevel_tag(t, "lin09-small");
    }
};

/// Tells the window frame about the glass at the top, and gets the clicks on the buttons in the title bar.
class Window::Link : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.lin09.Window")
public:
    explicit Link(Window *w) : QObject(w), m_window(w)
    {
        static int count = 0;
        path = QString("/org/lin09/window/%1").arg(++count);
        QDBusConnection::sessionBus().registerObject(path, this, QDBusConnection::ExportScriptableSlots);
    }
    ~Link() override { drop(); }
    void drop()
    {
        if (m_menu)
            org_kde_kwin_appmenu_release(m_menu);
        m_menu = nullptr;
        m_sent.clear();
    }
    void attach()
    {
        if (!m_window->windowHandle() || m_attached == m_window->windowHandle())
            return;
        m_attached = m_window->windowHandle();
        m_attached->installEventFilter(this);
        if (auto w = m_attached->nativeInterface<QNativeInterface::Private::QWaylandWindow>()) {
            connect(w, &QNativeInterface::Private::QWaylandWindow::surfaceCreated, this, [this] { drop(); send(); m_window->updateBlur(); });
            connect(w, &QNativeInterface::Private::QWaylandWindow::surfaceDestroyed, this, &Link::drop);
            connect(w, &QNativeInterface::Private::QWaylandWindow::surfaceRoleCreated, this, [this, w] {
                if (closeOnly)
                    WindowNames::nameSmall(w);
            });
            if (closeOnly)
                WindowNames::nameSmall(w);
            if (w->surface())
                send();
        }
    }
    void send()
    {
        if (!m_window->m_bar && quick.isEmpty() && title && icon && !closeOnly && !back)
            return;
        auto w = m_attached ? m_attached->nativeInterface<QNativeInterface::Private::QWaylandWindow>() : nullptr;
        if (!w || !w->surface() || !AppMenuManager::self())
            return;
        QString a = QString("%1/g%2/t%3/i%4").arg(path).arg(m_window->m_bar && m_window->m_bar->isVisibleTo(m_window) ? m_window->m_bar->height() : 0).arg(title ? 1 : 0).arg(icon ? 1 : 0);
        if (closeOnly)
            a += "/c";
        if (back)
            a += back->isEnabled() ? "/b1" : "/b0";
        if (!quick.isEmpty()) {
            a += "/q";
            for (const auto &q : std::as_const(quick))
                a += q.second && q.second->isEnabled() ? q.first.toUpper() : q.first.toLower();
        }
        if (a == m_sent)
            return;
        if (!m_menu)
            m_menu = AppMenuManager::self()->create(w->surface());
        m_sent = a;
        org_kde_kwin_appmenu_set_address(m_menu, qPrintable(QDBusConnection::sessionBus().baseService()), qPrintable(a));
    }
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (e->type() == QEvent::PlatformSurface)
            QTimer::singleShot(0, this, [this] { m_attached = nullptr; attach(); });
        return QObject::eventFilter(o, e);
    }

    QString path;
    bool title = true, icon = true, closeOnly = false;
    QList<QPair<QChar, QPointer<QAction>>> quick;
    QPointer<QAction> back;

public Q_SLOTS:
    Q_SCRIPTABLE void Quick(const QString &letter)
    {
        if (letter == "b" && back)
            QTimer::singleShot(0, back, &QAction::trigger);
        for (const auto &q : std::as_const(quick))
            if (q.second && letter.size() == 1 && q.first == letter[0].toLower())
                QTimer::singleShot(0, q.second, &QAction::trigger);
    }

private:
    Window *m_window;
    QPointer<QWindow> m_attached;
    ::org_kde_kwin_appmenu *m_menu = nullptr;
    QString m_sent;
};

/// On Wayland Qt proposes only a folder for "Print to File" and then complains that it is no file name. This adds the name
/// of the document: the dialog's property "document", or the title of the window behind it.
static void namePrintFile(QWidget *dialog)
{
    auto *edit = dialog->findChild<QLineEdit *>("filename");
    if (!edit || !edit->text().endsWith('/'))
        return;
    QString name = dialog->property("document").toString();
    for (auto *w = dialog->parentWidget(); w && name.isEmpty(); w = w->parentWidget())
        if (w->isWindow())
            name = w->windowTitle().section(" - ", 0, -2);
    static const QRegularExpression unsaved("^\\*"), suffix("\\.[a-z][a-z0-9]{0,4}$", QRegularExpression::CaseInsensitiveOption);
    name = name.remove(unsaved).remove(suffix).replace('/', '-').trimmed();
    edit->setText(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + '/' + (name.isEmpty() ? "Document" : name) + ".pdf");
}

/// Small windows have only the Close button, as in Windows.
class DialogFrames : public QObject
{
public:
    using QObject::QObject;
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (e->type() == QEvent::Show && o->isWidgetType() && static_cast<QWidget *>(o)->isWindow() && qobject_cast<QDialog *>(o) && !o->property("lin09frame").toBool()) {
            o->setProperty("lin09frame", true);
            if (o->inherits("QPrintDialog"))
                namePrintFile(static_cast<QWidget *>(o));
            if (QWindow *h = static_cast<QWidget *>(o)->windowHandle())
                if (auto w = h->nativeInterface<QNativeInterface::Private::QWaylandWindow>()) {
                    connect(w, &QNativeInterface::Private::QWaylandWindow::surfaceCreated, o, [this, o, w] { send(o, w); });
                    connect(w, &QNativeInterface::Private::QWaylandWindow::surfaceRoleCreated, o, [w] { WindowNames::nameSmall(w); });
                    WindowNames::nameSmall(w);
                    send(o, w);
                }
        }
        return false;
    }

private:
    void send(QObject *o, QNativeInterface::Private::QWaylandWindow *w)
    {
        if (!w->surface() || !AppMenuManager::self())
            return;
        auto *m = AppMenuManager::self()->create(w->surface());
        const auto path = QStringLiteral("/org/lin09/window/0/g0/t1/i%1/c").arg(o->property("lin09icon").toBool() || !o->inherits("Lin09::Dialog") ? 1 : 0);
        org_kde_kwin_appmenu_set_address(m, qPrintable(QDBusConnection::sessionBus().baseService()), qPrintable(path));
        connect(w, &QNativeInterface::Private::QWaylandWindow::surfaceDestroyed, m_context.data(), [m] { org_kde_kwin_appmenu_release(m); }, Qt::SingleShotConnection);
    }
    QScopedPointer<QObject> m_context{new QObject};
};
QObject *dialogFrames(QObject *parent) { return new DialogFrames(parent); }

GlassBar::GlassBar(QWidget *parent) : QWidget(parent)
{
    setAttribute(Qt::WA_NoSystemBackground);
    connect(Glass::self(), &Glass::changed, this, qOverload<>(&QWidget::update));
}

void GlassBar::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setCompositionMode(QPainter::CompositionMode_Source);
    p.fillRect(rect(), Qt::transparent);
    p.setCompositionMode(QPainter::CompositionMode_SourceOver);
    const QWidget *w = window();
    const bool max = w->isMaximized() || w->isFullScreen();
    const QPointF o = mapTo(w, QPoint());
    const qreal side = max ? 0 : 8, top = w->isFullScreen() ? 0 : max ? 23 : 30; // as in the window frame
    QPainterPath path;
    path.addRect(rect());
    paintGlass(&p, path, QRectF(-o.x() - side, -o.y() - top, w->width() + 2 * side, w->height() + top + side), w->isActiveWindow());
    if (edge) {
        p.fillRect(QRectF(0, height() - 2, width(), 1), QColor(255, 255, 255, 110));
        p.fillRect(QRectF(0, height() - 1, width(), 1), QColor(20, 48, 84, w->isActiveWindow() ? 150 : 95));
    }
}

void GlassBar::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && window()->windowHandle())
        window()->windowHandle()->startSystemMove();
}

void GlassBar::mouseDoubleClickEvent(QMouseEvent *e)
{
    if (auto *w = qobject_cast<Window *>(window()); e->button() == Qt::LeftButton && !(w && w->closeOnly()))
        window()->isMaximized() ? window()->showNormal() : window()->showMaximized();
}

Window::Window(QWidget *parent) : QMainWindow(parent), m_link(new Link(this))
{
    setAttribute(Qt::WA_DeleteOnClose);
}
Window::~Window() = default;

void Window::setGlassBar(GlassBar *bar)
{
    setAttribute(Qt::WA_TranslucentBackground);
    m_bar = bar;
    setMenuWidget(bar);
}

void Window::setFrame(bool title, bool icon)
{
    m_link->title = title;
    m_link->icon = icon;
    updateHints();
}

bool Window::closeOnly() const { return m_link->closeOnly; }

void Window::setCloseOnly()
{
    m_link->closeOnly = true;
    updateHints();
}

void Window::setBack(QAction *action)
{
    m_link->back = action;
    connect(action, &QAction::enabledChanged, this, &Window::updateHints);
    updateHints();
}

void Window::addQuick(QChar letter, QAction *action)
{
    m_link->quick.append({letter, action});
    connect(action, &QAction::enabledChanged, this, &Window::updateHints);
    updateHints();
}

void Window::updateHints() { m_link->send(); }

void Window::updateBlur()
{
    if (!m_bar || !windowHandle())
        return;
    KWindowEffects::enableBlurBehind(windowHandle(), m_bar->isVisibleTo(this) && Glass::self()->transparent(), QRegion(m_bar->geometry()));
}

void Window::setStartSize(const QSize &size)
{
    KConfigGroup c = App::config("Window");
    const QSize avail = screen()->availableSize() - QSize(20, 44);
    resize(c.readEntry("Size", size).boundedTo(avail));
    if (c.readEntry("Maximized", false))
        setWindowState(windowState() | Qt::WindowMaximized);
    setProperty("lin09size", true);
}

void Window::closeEvent(QCloseEvent *e)
{
    QMainWindow::closeEvent(e);
    if (e->isAccepted() && property("lin09size").toBool()) {
        KConfigGroup c = App::config("Window");
        c.writeEntry("Maximized", isMaximized());
        if (!isMaximized() && !isFullScreen())
            c.writeEntry("Size", size());
        c.config()->syncNow();
    }
}

void Window::toggleFullScreen() { setWindowState(windowState() ^ Qt::WindowFullScreen); }

bool turnPage(QWidget *window, QKeyEvent *e)
{
    if (!(e->modifiers() & Qt::ControlModifier) || (e->key() != Qt::Key_Tab && e->key() != Qt::Key_Backtab))
        return false;
    for (auto *tabs : window->findChildren<QTabWidget *>())
        if (tabs->isVisible() && !tabs->isAncestorOf(window->focusWidget())) {
            QCoreApplication::sendEvent(tabs, e);
            return true;
        }
    return false;
}

void Window::keyPressEvent(QKeyEvent *e)
{
    if (!turnPage(this, e))
        QMainWindow::keyPressEvent(e);
}

bool Window::event(QEvent *e)
{
    const bool r = QMainWindow::event(e);
    switch (e->type()) {
    case QEvent::WinIdChange:
    case QEvent::Polish: m_link->attach(); break;
    case QEvent::WindowActivate:
    case QEvent::WindowDeactivate:
    case QEvent::WindowStateChange:
        if (m_bar)
            m_bar->update();
        updateHints();
        break;
    case QEvent::LayoutRequest:
        updateHints();
        updateBlur();
        break;
    default: break;
    }
    return r;
}

void Window::paintEvent(QPaintEvent *e)
{
    if (!testAttribute(Qt::WA_TranslucentBackground))
        return QMainWindow::paintEvent(e);
    QPainter p(this);
    p.setCompositionMode(QPainter::CompositionMode_Source);
    const int top = m_bar && m_bar->isVisibleTo(this) ? m_bar->geometry().bottom() + 1 : 0;
    p.fillRect(rect().adjusted(0, top, 0, 0), palette().window());
}

void Window::resizeEvent(QResizeEvent *e)
{
    QMainWindow::resizeEvent(e);
    updateHints();
    updateBlur();
}

void Window::showEvent(QShowEvent *e)
{
    m_link->attach();
    QMainWindow::showEvent(e);
    updateHints();
    updateBlur();
}
}
#include "window.moc"
