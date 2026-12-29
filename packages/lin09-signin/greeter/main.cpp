// SPDX-License-Identifier: GPL-2.0-or-later
// The sign-in screen. The wallpaper behind it belongs to a program of its own.
#include "greeter.h"
#include <KScreenDpms/Dpms>
#include <LayerShellQt/Window>
#include <QCommandLineParser>
#include <QEvent>
#include <QGuiApplication>
#include <QQmlEngine>
#include <QQuickView>
#include <QScreen>
#include <QTimer>
#include <chrono>

using namespace std::chrono_literals;

// The screens go dark when nobody has touched the computer for a while. The next key or movement wakes them.
class Watch : public QObject
{
public:
    explicit Watch(QObject *parent)
        : QObject(parent)
    {
        m_timer.setInterval(5min);
        m_timer.setSingleShot(true);
        connect(&m_timer, &QTimer::timeout, this, [this] {
            if (m_dpms.isSupported())
                m_dpms.switchMode(KScreen::Dpms::Off);
        });
        m_timer.start();
        qApp->installEventFilter(this);
    }
    bool eventFilter(QObject *, QEvent *e) override
    {
        switch (e->type()) {
        case QEvent::KeyPress:
        case QEvent::MouseMove:
        case QEvent::MouseButtonPress:
        case QEvent::Wheel:
        case QEvent::TouchBegin:
            m_timer.start();
            break;
        default:
            break;
        }
        return false;
    }

private:
    QTimer m_timer;
    KScreen::Dpms m_dpms;
};

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    QCommandLineParser parser;
    parser.setApplicationDescription("The sign-in screen of Lin09");
    parser.addHelpOption();
    parser.addOption({"test", "Show the screen without signing in. The password is \"lin09\"."});
    parser.process(app);
    const bool test = parser.isSet("test");

    Greeter greeter(test);
    Watch watch(&app);
    QQmlEngine engine;
    qmlRegisterSingletonInstance("org.lin09.greeter", 1, 0, "Greeter", &greeter);

    // The questions are on the main screen. The other screens only have the wallpaper.
    QQuickView *view = nullptr;
    const auto open = [&](QScreen *screen) {
        if (view)
            view->deleteLater();
        view = nullptr;
        if (!screen || screen->geometry().isNull())
            return;
        view = new QQuickView(&engine, nullptr);
        view->setColor(Qt::transparent);
        view->setScreen(screen);
        view->setGeometry(screen->geometry());
        view->setResizeMode(QQuickView::SizeRootObjectToView);
        if (auto *layer = LayerShellQt::Window::get(view)) {
            layer->setScope("plasma-login-greeter");
            layer->setLayer(LayerShellQt::Window::LayerTop);
            layer->setAnchors({LayerShellQt::Window::AnchorTop, LayerShellQt::Window::AnchorBottom, LayerShellQt::Window::AnchorLeft, LayerShellQt::Window::AnchorRight});
            layer->setExclusiveZone(-1);
            layer->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityExclusive);
            layer->setScreen(screen);
        }
        view->setSource(QUrl("qrc:/Main.qml"));
        if (view->status() == QQuickView::Error)
            QTimer::singleShot(0, &app, [] { qApp->exit(1); });     // Plasma's own sign-in screen opens instead
        view->show();
    };
    QObject::connect(&app, &QGuiApplication::primaryScreenChanged, &app, open);
    open(app.primaryScreen());
    return app.exec();
}
