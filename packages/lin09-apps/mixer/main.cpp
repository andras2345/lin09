// SPDX-License-Identifier: GPL-2.0-or-later
// Volume Mixer: the volume of the loudspeakers and of each program
#include "app.h"
#include "window.h"
#include <KApplicationTrader>
#include <QMenu>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWidget>
#include <QTimer>

using namespace Lin09;

/// What Mixer.qml needs from the desktop
class Helper : public QObject
{
    Q_OBJECT
public:
    explicit Helper(QWidget *window) : QObject(window), m_window(window) {}
    Q_INVOKABLE void settings(const QString &page) { run("lin09-controlpanel", {page}); }
    Q_INVOKABLE void play() { playSound("audio-volume-change"); }
    /// Name and picture of the program that a stream belongs to
    Q_INVOKABLE QVariantMap program(const QVariantMap &stream, const QString &name, const QString &picture)
    {
        const auto id = stream["application.id"].toString(), binary = stream["application.process.binary"].toString();
        const auto key = id + '|' + binary + '|' + name;
        if (const auto known = m_known.constFind(key); known != m_known.constEnd())
            return *known;
        const auto same = [](const QString &a, const QString &b) { return !a.isEmpty() && a.compare(b, Qt::CaseInsensitive) == 0; };
        const auto found = KApplicationTrader::query([&](const KService::Ptr &s) {
            return !s->noDisplay() && (same(id, s->desktopEntryName()) || same(binary, s->exec().section(' ', 0, 0).section('/', -1)) || same(name, s->name()) || same(name, s->desktopEntryName()));
        });
        QVariantMap about{{"name", name}, {"icon", picture.isEmpty() ? binary : picture}};
        if (!found.isEmpty())
            about = {{"name", found[0]->name()}, {"icon", found[0]->icon()}};
        return *m_known.insert(key, about);
    }
    /// A menu of devices; the number of the one that was picked, or -1
    Q_INVOKABLE int choose(const QStringList &all, int now, qreal x, qreal y)
    {
        QMenu menu(m_window);
        for (const auto &text : all) {
            auto *a = menu.addAction(QString(text).replace('&', "&&"));
            a->setCheckable(true);
            a->setChecked(menu.actions().size() - 1 == now);
        }
        auto *a = menu.exec(m_window->mapToGlobal(QPoint(int(x), int(y))));
        return a ? int(menu.actions().indexOf(a)) : -1;
    }

private:
    QWidget *m_window;
    QHash<QString, QVariantMap> m_known;
};

class Mixer : public Window
{
    Q_OBJECT
public:
    Mixer()
    {
        setCloseOnly();
        auto *view = new QQuickWidget;
        view->rootContext()->setContextProperty("helper", new Helper(view));
        view->setResizeMode(QQuickWidget::SizeRootObjectToView);
        view->setClearColor(palette().color(QPalette::Base));
        view->setSource(QUrl("qrc:/mixer/Mixer.qml"));
        setCentralWidget(view);
        if (auto *page = view->rootObject()) {
            const auto name = [this, page] {
                const auto device = page->property("deviceName").toString();
                setWindowTitle(device.isEmpty() ? "Volume Mixer" : "Volume Mixer - " + device);
            };
            const auto size = [this, page] { setFixedSize(int(page->implicitWidth()), int(page->implicitHeight())); };
            connect(page, SIGNAL(deviceNameChanged()), this, SLOT(rename()));
            connect(page, &QQuickItem::implicitWidthChanged, this, size);
            m_rename = name;
            name();
            size();
        }
    }

protected:
    void resizeEvent(QResizeEvent *e) override
    {
        Window::resizeEvent(e);
        // the desktop may still answer with the size from before a program was added
        if (size() != minimumSize())
            QTimer::singleShot(30, this, [this] { resize(minimumSize()); });
    }

private Q_SLOTS:
    void rename() { m_rename(); }

private:
    std::function<void()> m_rename;
};

int main(int argc, char **argv)
{
    App app(argc, argv, {"mixer", "Volume Mixer", "Sets the volume of the speakers and of each program.", true});
    auto *w = new Mixer;
    QObject::connect(&app, &App::started, w, [w] { w->showNormal(), w->raise(), w->activateWindow(); });
    QTimer::singleShot(200, w, &QWidget::show); // until then the programs are known
    return app.exec();
}
#include "main.moc"
