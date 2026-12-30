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
        if (UpdateSettings::mode() == UpdateSettings::Never)
            return m_end.start();
        m_u->check(due() && !costs());
    }

private:
    /// Time for a search on the Internet
    bool due() const
    {
        const auto last = m_u->checked();
        return !last.isValid() || last.secsTo(QDateTime::currentDateTime()) > UpdateSettings::days() * 86400ll - 3600;
    }
    /// No big downloads where every megabyte costs money
    static bool costs()
    {
        const int metered = Bus{"org.freedesktop.NetworkManager", "/org/freedesktop/NetworkManager"}.get("org.freedesktop.NetworkManager", "Metered").toInt();
        return metered == 1 || metered == 3;
    }
    void look()
    {
        const auto mode = UpdateSettings::mode();
        const auto left = m_u->leftOut();
        switch (m_u->state()) {
        case Updater::Available: {
            const int out = std::count_if(left.cbegin(), left.cend(), [](const Update *u) { return u->important(); });
            const int n = m_u->count(true) - out, o = m_u->count(false) - (left.size() - out);
            if (!n && !out) // optional ones are only listed in the Control Panel
                return hide();
            if (!n) // the next search on the Internet gives them a new chance
                return showLeft(left);
            const bool ready = m_u->prepared();
            if (mode == UpdateSettings::Automatic && (ready || !costs()))
                return m_u->install();
            if (mode == UpdateSettings::Download && !ready && !costs())
                return m_u->prepare();
            show(ready ? "New updates are ready to install" : "New updates are available", QString("%1 important%2 update%3 for your computer.").arg(n).arg(o ? QString(" and %1 optional").arg(o) : QString(), n + o == 1 ? "" : "s") + missing(left), "update-high",
                 "Click to install them.");
            tellLeft(left);
            break;
        }
        case Updater::Restart:
            show("Restart your computer to finish installing updates", "Lin09 installs them while it restarts." + missing(left), "update-medium", "Lin09 installs them while it restarts.");
            tellLeft(left);
            break;
        case Updater::Failed:
            left.isEmpty() ? hide() : showLeft(left);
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
    /// There is little room for words in the taskbar, so missing security updates are named alone
    static QString shortTitle(QList<Update *> left)
    {
        const auto normal = [](const Update *u) { return u->kind != Update::Security; };
        if (!std::all_of(left.cbegin(), left.cend(), normal))
            left.removeIf(normal);
        return Updater::leftOutTitle(left);
    }
    /// One more sentence for the tip of the icon
    static QString missing(const QList<Update *> &left) { return left.isEmpty() ? QString() : " " + shortTitle(left) + "."; }
    /// Nothing else is there but updates that could not be downloaded
    void showLeft(const QList<Update *> &left)
    {
        show(shortTitle(left), "Lin09 tries again at the next check for updates.", left.first()->kind == Update::Security ? "security-low" : "security-medium");
        tellLeft(left);
    }
    /// Says once which updates are missing and why
    void tellLeft(const QList<Update *> &left)
    {
        if (!m_u->leftOutIsNew())
            return;
        QStringList l;
        for (const auto *u : left.first(qMin<qsizetype>(left.size(), 2)))
            l << u->title() + ": " + u->left;
        if (left.size() > 2)
            l << QString("Click to see all %1.").arg(left.size());
        tell("missing", shortTitle(left), l.join("\n"), left.first()->important() ? "update?important" : "update?optional", "security-low");
    }
    void show(const QString &title, const QString &text, const QString &picture, const QString &notice = {})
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
        // a missing security update is not hidden behind the arrow
        const auto left = m_u->leftOut();
        const bool urgent = !left.isEmpty() && left.first()->kind == Update::Security;
        m_tray->setAttentionIconByName(urgent ? "security-low" : QString());
        m_tray->setStatus(urgent ? KStatusNotifierItem::NeedsAttention : KStatusNotifierItem::Active);
        if (fresh && !notice.isEmpty())
            tell("available", title, notice, "update", "security-medium");
        // the Control Panel may install them meanwhile
        if (!m_poll) {
            m_poll = new QTimer(this);
            m_poll->setInterval(20000);
            connect(m_poll, &QTimer::timeout, this, [this] {
                auto c = KSharedConfig::openConfig("lin09-updaterc", KConfig::SimpleConfig);
                c->reparseConfiguration();
                const auto state = m_u->state();
                if (const int n = c->group("State").readEntry("Important", 0); n != m_u->count(true) && state != Updater::Checking && state != Updater::Working)
                    m_u->check(false);
                else if ((state == Updater::Available || state == Updater::Failed) && UpdateSettings::mode() != UpdateSettings::Never && due() && !costs())
                    m_u->check(true); // the icon can stay for days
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
