// SPDX-License-Identifier: GPL-2.0-or-later
// Device Drivers: the drivers that somebody can choose for a device, in several versions and from several sources.
// Which ones there are, and how they get onto the computer, is the business of drivers/lin09-driver-helper.
#include "pages.h"
#include "statusbox.h"
#include "system.h"
#include <KNotification>
#include <QButtonGroup>
#include <QEventLoopLocker>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QProgressBar>
#include <QRadioButton>
#include <QTimer>

using namespace Lin09;

namespace
{
const QString helper = "/usr/libexec/lin09-driver-helper", logFile = "/var/log/lin09-driver.log";

/// What the helper tells about a change that goes on or has ended since the computer was started
QJsonObject progressNow()
{
    QFile f("/run/lin09-driver/state.json");
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}

bool isOver(const QJsonObject &state) { return state["step"] == "done" || state["step"] == "failed"; }

/// Tells that a change is over when nobody looks at the page. Its window can be closed: the program then goes on without one.
class Report : public QObject
{
public:
    static void begin(QWidget *page)
    {
        static QPointer<Report> one;
        if (!one)
            one = new Report;
        one->m_page = page;
    }

protected:
    void timerEvent(QTimerEvent *) override
    {
        const auto state = progressNow();
        m_quiet = Units::state("lin09-driver.service") == "active" ? 0 : m_quiet + 1;
        if (!isOver(state) && m_quiet < 4)
            return;
        killTimer(m_timer);
        if (!isOver(state) || (m_page && m_page->isVisible() && m_page->window()->isActiveWindow()))
            return deleteLater();
        const bool good = state["step"] == "done";
        auto *n = new KNotification(good ? "changed" : "failed", KNotification::Persistent);
        n->setComponentName("org.lin09.drivers");
        n->setIconName("lin09-chip");
        n->setTitle(good ? "The driver was changed" : "The driver could not be changed");
        n->setText(!good ? state["text"].toString().section('\n', 0, 0)
                         : !state["password"].toString().isEmpty() ? QStringLiteral("Before you restart the computer, click here. You need a password for Secure Boot.") : QStringLiteral("Restart the computer to use the new driver."));
        connect(n->addDefaultAction("Open"), &KNotificationAction::activated, this, [] { run("lin09-controlpanel", {"drivers"}); });
        connect(n, &KNotification::closed, this, [this] { QTimer::singleShot(10000, this, &QObject::deleteLater); }); // a click opens the window in this program
        n->sendEvent();
    }

private:
    Report() : QObject(qApp) { }
    QPointer<QWidget> m_page;
    QEventLoopLocker m_stay;
    int m_quiet = 0;
    const int m_timer = startTimer(1000);
};

class Drivers : public Sheet
{
public:
    explicit Drivers(Panel *panel)
        : Sheet(panel, "Choose the drivers for your devices",
                "Lin09 has open source drivers for almost all devices. The devices below also work with other drivers. Lin09 downloads them from the Internet, removes the old driver and installs the new one.")
    {
        tabs = false;
        left = {{"Device Manager", "devicemanager"}, {"Download sources", "update/3"}, {"Check for updates", "update?check"}, {"Fix problems with devices", "run:lin09-troubleshoot devices"}, {"Devices and drivers: frequently asked questions", "run:lin09-help devices"}};
        auto *h = static_cast<QHBoxLayout *>(foot()->layout());
        h->addStretch(1);
        m_apply = new QPushButton("Apply");
        m_apply->setMinimumWidth(90);
        m_apply->setIcon(icon("lin09-shield", "security-high"));
        h->addWidget(m_apply);
        connect(m_apply, &QPushButton::clicked, this, &Drivers::apply);
        m_timer = new QTimer(this);
        m_timer->setInterval(500);
        connect(m_timer, &QTimer::timeout, this, &Drivers::follow);
        refresh();
    }
    void refresh() override
    {
        if (m_timer->isActive())
            return;
        if (Units::state("lin09-driver.service") == "active")
            return start();
        wait("Looking for devices...");
        runLater(this, helper, {"list"}, [this](int, const QString &out) { show(QJsonDocument::fromJson(out.toUtf8()).array()); });
    }

private:
    struct Row {
        QString device, driver, name, text;
        QRadioButton *button;
        QLabel *about;
        bool now;
    };

    /// Only the bar, and what happens
    void wait(const QString &what)
    {
        clear();
        m_rows.clear();
        ++m_look;
        m_apply->setEnabled(false);
        addBar(what);
        stretch();
    }
    void addBar(const QString &what)
    {
        gap(8);
        m_what = text(what);
        m_bar = new QProgressBar;
        m_bar->setTextVisible(false);
        m_bar->setRange(0, 0);
        add(m_bar);
    }

    // ------------------------------------------------ the devices and their drivers

    void show(const QJsonArray &devices)
    {
        const auto state = progressNow();
        clear();
        m_rows.clear();
        m_missing = 0;
        for (const auto &x : devices)
            tell(x.toObject(), state);
        if (state["step"] == "failed")
            box(StatusBox::Bad, "security-low", "The driver could not be changed", state["text"].toString().toHtmlEscaped().replace('\n', "<br>"), "Show details", [] { run("lin09-notepad", {logFile}); });
        for (const auto &x : devices)
            list(x.toObject());
        if (devices.isEmpty()) {
            text("Lin09 found no device that has other drivers to choose from. All devices of this computer use the drivers that belong to Lin09.");
            link("See all devices and their drivers", "devicemanager", icon("lin09-devicemanager"));
        } else if (m_missing) {
            addBar("Looking for the newest versions...");
            m_asked = devices.size();
            for (const auto &x : devices)
                readVersions(x.toObject()["id"].toString());
        }
        stretch();
        choose();
    }
    /// What has to be done before a driver works
    void tell(const QJsonObject &device, const QJsonObject &state)
    {
        const auto condition = device["condition"].toString(), password = state["password"].toString(), id = device["id"].toString(), now = device["now"].toString();
        if (condition == "restart" || (condition == "key" && !password.isEmpty())) {
            auto *b = box(StatusBox::Look, "security-medium", "Restart your computer to change the driver", now == "own" ? "Lin09 uses its own driver after the restart." : "The new driver starts to work after the restart.", {}, {});
            if (!password.isEmpty())
                b->body->addWidget(label("<b>Secure Boot is on, so the computer asks you whether it can trust this driver:</b><ol style=\"margin-left: 0px; -qt-list-indent: 1;\">"
                                         "<li>Write down this password: <b><span style=\"font-size: large;\">" + password + "</span></b></li>"
                                         "<li>Restart the computer. When the blue screen appears, press a key within 10 seconds.</li>"
                                         "<li>With the arrow keys and Enter, select <b>Enroll MOK</b>, then <b>Continue</b>, then <b>Yes</b>.</li>"
                                         "<li>Type the password and press Enter. Nothing appears while you type. Then select <b>Reboot</b>.</li></ol>"));
            if (id == "nvidia" && now != "own")
                b->body->addWidget(new Lin09::Link("What to do if the screen stays black after the restart", nullptr, [] { help("blackscreen"); }));
            addButton(b, "Restart now", [this] { Bus{"org.kde.Shutdown", "/Shutdown", true}.later(this, "org.kde.Shutdown", "logoutAndReboot", {}, [](const QDBusMessage &) {}); });
        } else if (condition == "key") {
            box(StatusBox::Look, "security-medium", "The computer does not trust the driver yet", "Secure Boot is on, and nobody answered the question on the blue screen at the start of the computer. Until then, Lin09 can't use the driver.", "Ask again at the next start",
                [this] { change({"key"}); }, true);
        } else if (condition == "build") {
            box(StatusBox::Bad, "security-low", "The driver is not ready for your version of Linux", "Lin09 has to build the driver again. This can take ten minutes.", "Build the driver", [this, id, now] { change({"set", id, now}); }, true);
        } else if (condition == "other") {
            box(StatusBox::Bad, "security-low", "The driver does not work with this device", "Choose another driver below.", {}, {});
        }
    }
    /// protects: the button asks for the password of an administrator
    StatusBox *box(StatusBox::Level level, const QString &pic, const QString &title, const QString &what, const QString &button, std::function<void()> f, bool protects = false)
    {
        auto *b = new StatusBox(level, icon(pic));
        b->body->addWidget(label(title, 1.28, blue()));
        b->body->addWidget(label(what));
        if (!button.isEmpty())
            addButton(b, button, std::move(f), protects);
        add(b);
        gap(6);
        return b;
    }
    void addButton(StatusBox *b, const QString &t, std::function<void()> f, bool protects = false)
    {
        auto *p = new QPushButton(t);
        p->setMinimumWidth(112);
        if (protects)
            p->setIcon(icon("lin09-shield", "security-high"));
        connect(p, &QPushButton::clicked, this, std::move(f));
        b->body->addStretch(1);
        b->body->addWidget(p, 0, Qt::AlignRight);
    }
    void list(const QJsonObject &device)
    {
        const auto drivers = device["drivers"].toArray();
        const auto now = device["now"].toString(), id = device["id"].toString();
        section(device["name"].toString());
        const bool best = std::any_of(drivers.begin(), drivers.end(), [&](const QJsonValue &d) { return d.toObject()["id"] == now && d.toObject()["best"].toBool(); });
        if (const auto note = device["note"].toString(); !note.isEmpty())
            text(note);
        else if (device["condition"].toString().isEmpty()) // else the box above says more
            text(now == "other" ? "This device uses a driver that is not in this list." : best ? "This device uses the recommended driver." : "This device does not use the recommended driver.");
        if (drivers.size() < 2)
            return;
        auto *group = new QButtonGroup(this);
        for (const auto &x : drivers) {
            const auto d = x.toObject();
            Row r{id, d["id"].toString(), d["name"].toString() + (d["best"].toBool() ? " (recommended)" : ""), d["text"].toString(), new QRadioButton, label(d["text"].toString(), 1, QColor(0x6d6d6d)), d["id"] == now};
            group->addButton(r.button);
            r.button->setChecked(r.now);
            add(r.button, 12);
            add(r.about, 32);
            connect(r.button, &QRadioButton::clicked, this, &Drivers::choose);
            if (const auto version = d["version"].toString(); !version.isEmpty() || !r.name.contains("%1"))
                fill(r, version);
            else
                fill(r, {}), r.button->setEnabled(false), ++m_missing;
            m_rows << r;
        }
        gap(6);
    }
    static void fill(const Row &r, const QString &version) { r.button->setText(version.isEmpty() ? QString(r.name).remove("%1 ") : r.name.arg(version)); }

    void readVersions(const QString &device)
    {
        runLater(this, helper, {"versions", device}, [this, device, look = m_look](int, const QString &out) {
            if (look != m_look)
                return; // the page shows something else by now
            const auto found = QJsonDocument::fromJson(out.toUtf8()).object();
            for (const auto &r : std::as_const(m_rows)) {
                if (r.device != device || !r.name.contains("%1") || r.now)
                    continue;
                const auto version = found[r.driver].toString();
                fill(r, version);
                r.button->setEnabled(!version.isEmpty());
                if (version.isEmpty())
                    r.about->setText("The source of this driver can't be reached, or it has no driver for this version of Lin09.");
            }
            if (--m_asked)
                return;
            m_what->hide();
            m_bar->hide();
        });
    }
    const Row *wanted() const
    {
        const auto r = std::find_if(m_rows.begin(), m_rows.end(), [](const Row &r) { return r.button->isChecked() && !r.now; });
        return r == m_rows.end() ? nullptr : &*r;
    }
    void choose() { m_apply->setEnabled(wanted()); }

    // ------------------------------------------------ the change

    void apply()
    {
        if (const auto *r = wanted())
            change({"set", r->device, r->driver});
    }
    void change(const QStringList &command)
    {
        m_apply->setEnabled(false);
        const auto deaf = [this](bool yes) { body()->parentWidget()->setAttribute(Qt::WA_TransparentForMouseEvents, yes); };
        deaf(true); // the answer is about what is selected now
        runLater(this, "pkexec", QStringList{helper} + command, [this, deaf](int code, const QString &out) {
            deaf(false);
            if (!code)
                return start();
            choose();
            if (code != 126 && code != 127) // no password was given
                error(m_panel, "Device Drivers", "The driver could not be changed", out);
        });
    }
    void start()
    {
        if (!isOver(progressNow()))
            Report::begin(this);
        wait("Starting...");
        m_quiet = 0;
        m_timer->start();
        follow();
    }
    void follow()
    {
        const auto state = progressNow();
        // a service that has ended without a word was stopped from outside
        m_quiet = Units::state("lin09-driver.service") == "active" ? 0 : m_quiet + 1;
        if (isOver(state) || m_quiet > 6) {
            m_timer->stop();
            return refresh();
        }
        const auto value = state["value"].toDouble(-1);
        m_what->setText(state["text"].toString() + "<br>You can close this window and go on with your work. Don't turn off the computer.");
        m_bar->setRange(0, value < 0 ? 0 : 1000);
        m_bar->setValue(qRound(value * 1000));
    }

    QList<Row> m_rows;
    int m_missing = 0; ///< rows that wait for their version
    int m_asked = 0;   ///< devices whose versions are not known yet
    int m_look = 0;    ///< counts how often the page was made again
    int m_quiet = 0;
    QTimer *m_timer;
    QPushButton *m_apply;
    QLabel *m_what = nullptr;
    QProgressBar *m_bar = nullptr;
};
}

PageView *driversPage(Panel *panel, const QString &) { return new Drivers(panel); }
