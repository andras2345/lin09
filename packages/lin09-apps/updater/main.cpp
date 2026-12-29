// SPDX-License-Identifier: GPL-2.0-or-later
// Looks for updates now and then, and tells about them in the taskbar.
// A timer starts it. It ends when there is nothing to tell, so it needs no memory most of the time.
#include "app.h"
#include "system.h"
#include "updater.h"
#include <KNotification>
#include <KSharedConfig>
#include <KStatusNotifierItem>
#include <QMenu>
#include <QTimer>

using namespace Lin09;

class Watch : public QObject
{
    Q_OBJECT
public:
    Watch() : m_u(Updater::self())
    {
        connect(m_u, &Updater::changed, this, &Watch::look);
        m_end.setSingleShot(true);
        m_end.setInterval(4000);
        connect(&m_end, &QTimer::timeout, qApp, &QCoreApplication::quit);
    }
    void run()
    {
        m_end.stop();
        m_u->lastResult([this](bool ok, int n, const QString &error) {
            if (ok)
                tell("installed", "Updates were installed", QString("Lin09 has installed %1 update%2. Click to see what is new.").arg(n).arg(n == 1 ? "" : "s"), "update/2", "security-high");
            else
                tell("failed", "Some updates were not installed", error.isEmpty() ? QStringLiteral("Click to see what went wrong.") : error, "update/2", "security-low");
        });
        const auto last = m_u->checked();
        const bool due = !last.isValid() || last.secsTo(QDateTime::currentDateTime()) > UpdateSettings::days() * 86400ll - 3600;
        if (UpdateSettings::mode() == UpdateSettings::Never)
            return m_end.start();
        // no big downloads where every megabyte costs money
        const int metered = Bus{"org.freedesktop.NetworkManager", "/org/freedesktop/NetworkManager"}.get("org.freedesktop.NetworkManager", "Metered").toInt();
        m_costs = metered == 1 || metered == 3;
        m_u->check(due && !m_costs);
    }

private:
    void look()
    {
        const auto mode = UpdateSettings::mode();
        switch (m_u->state()) {
        case Updater::Available: {
            const int n = m_u->count(true), o = m_u->count(false);
            if (!n) // optional ones are only listed in the Control Panel
                return hide();
            if (!m_costs && !m_u->prepared() && (mode == UpdateSettings::Automatic || mode == UpdateSettings::Download))
                return mode == UpdateSettings::Automatic ? m_u->install() : m_u->prepare();
            if (mode == UpdateSettings::Automatic && m_u->prepared())
                return m_u->install();
            const bool ready = m_u->prepared();
            show(ready ? "New updates are ready to install" : "New updates are available", QString("%1 important%2 update%3 for your computer").arg(n).arg(o ? QString(" and %1 optional").arg(o) : QString(), n + o == 1 ? "" : "s"), "update-high",
                 "Click to install them.");
            break;
        }
        case Updater::Restart:
            show("Restart your computer to finish installing updates", "Lin09 installs them while it restarts.", "update-medium", "Lin09 installs them while it restarts.");
            break;
        case Updater::Working:
            m_end.stop();
            break;
        case Updater::Checking:
            break;
        default:
            hide();
        }
    }
    void show(const QString &title, const QString &text, const QString &picture, const QString &notice)
    {
        m_end.stop();
        const bool fresh = !m_tray || m_tray->toolTipTitle() != title;
        if (!m_tray) {
            m_tray = new KStatusNotifierItem("lin09-update", this);
            m_tray->setCategory(KStatusNotifierItem::SystemServices);
            m_tray->setTitle("Lin09 Update");
            m_tray->setStandardActionsEnabled(false);
            auto *m = new QMenu;
            m->addAction("Open Lin09 Update", this, [this] { open("update"); });
            m->addAction("View update history", this, [this] { open("update/2"); });
            m->addAction("Change settings", this, [this] { open("update/1"); });
            m_tray->setContextMenu(m);
            connect(m_tray, &KStatusNotifierItem::activateRequested, this, [this] { open("update"); });
        }
        m_tray->setIconByName(picture);
        m_tray->setToolTip(picture, title, text);
        m_tray->setStatus(KStatusNotifierItem::Active);
        if (fresh)
            tell("available", title, notice, "update", "security-medium");
        // the Control Panel may install them meanwhile
        if (!m_poll) {
            m_poll = new QTimer(this);
            m_poll->setInterval(20000);
            connect(m_poll, &QTimer::timeout, this, [this] {
                auto c = KSharedConfig::openConfig("lin09-updaterc", KConfig::SimpleConfig);
                c->reparseConfiguration();
                if (const int n = c->group("State").readEntry("Important", 0); n != m_u->count(true) && m_u->state() != Updater::Checking && m_u->state() != Updater::Working)
                    m_u->check(false);
            });
        }
        m_poll->start();
    }
    void hide()
    {
        delete m_tray;
        m_end.start();
    }
    void open(const QString &page) { Lin09::run("lin09-controlpanel", {page}); }
    void tell(const QString &event, const QString &title, const QString &text, const QString &page, const QString &picture)
    {
        if (!UpdateSettings::flag("Notices"))
            return;
        auto *n = new KNotification(event);
        n->setComponentName("org.lin09.update");
        n->setTitle(title);
        n->setText(text);
        n->setIconName(picture);
        connect(n->addDefaultAction("Open"), &KNotificationAction::activated, this, [this, page] { open(page); });
        n->sendEvent();
    }
    Updater *m_u;
    QPointer<KStatusNotifierItem> m_tray;
    QTimer m_end, *m_poll = nullptr;
    bool m_costs = false;
};

int main(int argc, char **argv)
{
    App app(argc, argv, {"update", "Lin09 Update", "Looks for updates and tells about them.", true});
    QApplication::setQuitOnLastWindowClosed(false);
    Watch w;
    w.run();
    QObject::connect(&app, &App::started, &w, &Watch::run);
    return app.exec();
}
#include "main.moc"
