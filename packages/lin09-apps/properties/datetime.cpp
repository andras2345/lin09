// SPDX-License-Identifier: GPL-2.0-or-later
// "Date and Time": the clock, two more clocks for other time zones, and the time of the Internet
#include "../firststart/clock.h"
#include "../firststart/zones.h"
#include "sheets.h"
#include "system.h"
#include <QCheckBox>
#include <QFile>
#include <QGroupBox>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPushButton>
#include <QRegularExpression>
#include <QTimeZone>
#include <QTimer>

using namespace Lin09;

static const Bus service{"org.freedesktop.timedate1", "/org/freedesktop/timedate1"};
static constexpr char interface[] = "org.freedesktop.timedate1";

/// Shows what went wrong, unless the user closed the question for the password
static void change(QWidget *window, const QString &method, const QVariantList &args, std::function<void()> then)
{
    service.later(window, interface, method, args, [=](const QDBusMessage &m) {
        const auto e = m.errorName();
        if (m.type() != QDBusMessage::ErrorMessage)
            then();
        else if (!e.contains("NotAuthorized") && !e.contains("AccessDenied") && !e.contains("AuthorizationRequired"))
            error(window, "Date and Time", "Lin09 could not change the clock", m.errorMessage());
    });
}

/// "Daylight Saving Time ends on Sunday, October 25, 2026 at 3:00 AM. The clock is set to go back 1 hour at that time."
static QString nextChange(const QTimeZone &zone)
{
    const auto now = QDateTime::currentDateTimeUtc();
    const auto next = zone.hasTransitions() ? zone.nextTransition(now) : QTimeZone::OffsetData();
    if (!next.atUtc.isValid() || now.daysTo(next.atUtc) > 366)
        return "This time zone does not observe Daylight Saving Time.";
    const int by = next.offsetFromUtc - zone.offsetFromUtc(now);
    if (!by)
        return {};
    const auto before = next.atUtc.addSecs(zone.offsetFromUtc(now)); // as the clock shows it when it changes
    const auto much = qAbs(by) == 3600 ? QStringLiteral("1 hour") : QStringLiteral("%1 minutes").arg(qAbs(by) / 60);
    return QStringLiteral("Daylight Saving Time %1 on %2 at %3. The clock is set to go %4 %5 at that time.")
        .arg(by > 0 ? "begins" : "ends", QLocale().toString(before.date(), QLocale::LongFormat), QLocale().toString(before.time(), QLocale::ShortFormat), by > 0 ? "forward" : "back", much);
}

static QTimeZone zoneNow()
{
    const QTimeZone z(service.get(interface, "Timezone").toString().toUtf8());
    return z.isValid() ? z : QTimeZone::systemTimeZone();
}
static QString zoneText(const QTimeZone &zone)
{
    const auto id = QString::fromUtf8(zone.id());
    for (const auto &z : Setup::zones())
        if (z.id == id)
            return z.text;
    return id == "UTC" || id == "Etc/UTC" ? QStringLiteral("(UTC) Coordinated Universal Time") : id;
}
static QString longTime(const QDateTime &t) { return QLocale().toString(t.time(), QLocale().timeFormat(QLocale::ShortFormat).replace("mm", "mm:ss")); }

/// "Date and Time Settings"
static void setClock(QWidget *parent, std::function<void()> then)
{
    auto *d = new PropertySheet(parent, "Date and Time Settings", icon("lin09-datetime"));
    d->tabs()->hide();
    d->setAttribute(Qt::WA_DeleteOnClose);
    auto *v = d->body();
    v->setContentsMargins(12, 10, 12, 4);
    v->addWidget(label("Set the date and time:"));
    auto *g = new QGridLayout;
    g->setHorizontalSpacing(34);
    auto *date = label("&Date:", 1, {}, false), *time = label("&Time:", 1, {}, false);
    auto *calendar = new Setup::Calendar;
    auto *clock = new Setup::Clock;
    auto *field = new Setup::TimeField;
    field->setDisplayFormat(QLocale().timeFormat(QLocale::ShortFormat).replace("mm", "mm:ss"));
    field->setMinimumWidth(104);
    date->setBuddy(calendar), time->setBuddy(field);
    g->addWidget(date, 0, 0), g->addWidget(time, 0, 1);
    g->addWidget(calendar, 1, 0, 2, 1, Qt::AlignTop), g->addWidget(clock, 1, 1), g->addWidget(field, 2, 1, Qt::AlignHCenter);
    v->addSpacing(6);
    v->addLayout(g);
    v->addSpacing(10);
    v->addWidget(new Link("Change calendar settings", nullptr, [] { run("lin09-properties", {"region"}); }), 0, Qt::AlignLeft);
    const auto by = std::make_shared<qint64>(0); // how far the new time is from the clock
    const auto now = [by] { return QDateTime::currentDateTime().addSecs(*by); };
    const auto tick = [=] {
        clock->setTime(now().time());
        calendar->setDate(now().date());
        if (!field->hasFocus())
            field->setTime(now().time());
    };
    QObject::connect(calendar, &Setup::Calendar::picked, d, [=](const QDate &day) { *by += now().secsTo(QDateTime(day, now().time())), tick(); });
    QObject::connect(field, &QTimeEdit::userTimeChanged, d, [=](const QTime &t) { *by += now().time().secsTo(t), tick(); });
    auto *timer = new QTimer(d);
    QObject::connect(timer, &QTimer::timeout, d, tick);
    timer->start(250);
    tick();
    for (auto *b : d->findChildren<QPushButton *>())
        if (b->text() == "&Apply")
            b->hide();
    QObject::connect(d, &QDialog::accepted, parent, [=] {
        if (!*by)
            return;
        const auto set = [=] { change(parent, "SetTime", {now().toMSecsSinceEpoch() * 1000, false, true}, then); };
        // the clock can only be set by hand while the Internet does not set it
        service.get(interface, "NTP").toBool() ? change(parent, "SetNTP", {false, true}, set) : set();
    });
    d->setWindowModality(Qt::WindowModal);
    d->show();
}

static void setZone(QWidget *parent, std::function<void()> then)
{
    Dialog d(parent, "Time Zone Settings");
    d.setWindowIcon(icon("lin09-datetime"));
    d.body()->addWidget(label("Set the time zone:"));
    d.body()->addSpacing(4);
    auto *t = label("&Time zone:");
    auto *box = new Setup::ZoneBox;
    t->setBuddy(box);
    box->setMinimumWidth(400);
    d.body()->addWidget(t);
    d.body()->addWidget(box);
    const auto was = QString::fromUtf8(zoneNow().id());
    box->setCurrentIndex(box->findData(was));
    auto *info = label({}), *time = label({});
    d.body()->addWidget(info);
    d.body()->addSpacing(4);
    d.body()->addWidget(time);
    const auto show = [=] {
        const QTimeZone z(box->currentData().toString().toUtf8());
        if (!z.isValid())
            return;
        const auto now = QDateTime::currentDateTimeUtc().toTimeZone(z);
        info->setText(nextChange(z));
        time->setText("Current date and time: &nbsp;&nbsp;" + QLocale().toString(now.date(), QLocale::LongFormat) + ", " + QLocale().toString(now.time(), QLocale::ShortFormat));
    };
    show();
    QObject::connect(box, &QComboBox::currentIndexChanged, &d, show);
    d.addButton("OK", true);
    d.addButton("Cancel");
    if (d.choose() == 0 && box->currentData().toString() != was)
        change(parent, "SetTimezone", {box->currentData().toString(), true}, then);
}

/// The server in /etc/chrony.conf
static QString server()
{
    QFile f("/etc/chrony.conf");
    static const QRegularExpression line("^(?:pool|server)\\s+(\\S+)", QRegularExpression::MultilineOption);
    return f.open(QIODevice::ReadOnly) ? line.match(QString::fromUtf8(f.readAll())).captured(1) : QString();
}

static void internetTime(QWidget *parent, std::function<void()> then)
{
    Dialog d(parent, "Internet Time Settings");
    d.setWindowIcon(icon("lin09-datetime"));
    d.body()->addWidget(label("Configure Internet time settings:"));
    auto *on = PropertySheet::check(d.body(), "&Synchronize with an Internet time server", service.get(interface, "NTP").toBool());
    auto *box = new QComboBox;
    const auto was = server();
    box->addItems({"2.fedora.pool.ntp.org", "pool.ntp.org", "time.cloudflare.com", "time.google.com", "ptbtime1.ptb.de", "time.nist.gov"});
    if (!was.isEmpty() && box->findText(was) < 0)
        box->insertItem(0, was);
    typeInto(box, false);
    box->setCurrentText(was);
    box->setMinimumWidth(230);
    auto *state = label({});
    auto *update = PropertySheet::button("&Update now", {});
    auto *name = label("S&erver:", 1, {}, false);
    name->setBuddy(box);
    PropertySheet::row(d.body(), {name, box, update, nullptr}, 20);
    d.body()->addWidget(state);
    const auto told = [=] {
        // chrony tells the last time in its own way: "Ref time (UTC)  : Tue Dec 29 12:58:41 2026"
        const auto out = output("chronyc", {"-n", "tracking"});
        const auto ref = QLocale::c().toDateTime(out.section("Ref time (UTC)", 1).section('\n', 0, 0).section(':', 1).simplified(), "ddd MMM d HH:mm:ss yyyy");
        const auto t = QDateTime(ref.date(), ref.time(), QTimeZone::UTC).toLocalTime();
        state->setText(!on->isChecked()          ? QStringLiteral("The clock of this computer goes by itself.")
                       : ref.isValid() && ref.date().year() > 2000 ? "The clock was successfully synchronized with " + (server().isEmpty() ? QStringLiteral("the server") : server()) + " on " + QLocale().toString(t.date(), QLocale::ShortFormat) + " at " + QLocale().toString(t.time(), QLocale::ShortFormat) + "."
                                                 : QStringLiteral("The clock has not been synchronized since this computer started."));
    };
    told();
    const auto use = [=] {
        box->setEnabled(on->isChecked()), update->setEnabled(on->isChecked());
    };
    use();
    QObject::connect(on, &QCheckBox::toggled, &d, use);
    static const QRegularExpression good("^[A-Za-z0-9.:-]{1,253}$");
    QObject::connect(update, &QPushButton::clicked, &d, [=, &d] {
        const auto name = box->currentText().trimmed();
        if (!good.match(name).hasMatch())
            return error(&d, "Internet Time Settings", "'" + name + "' is not the name of a server", "Type a name such as pool.ntp.org.");
        update->setEnabled(false);
        state->setText("Please wait while Lin09 synchronizes with " + name + "...");
        runLater(update, "pkexec", {"/usr/libexec/lin09-settings-helper", "time-sync", name}, [=](int code, const QString &out) {
            update->setEnabled(true);
            if (code == 126 || code == 127)
                return told();
            code ? state->setText("An error occurred while Lin09 was synchronizing with " + name + ". " + out.section('\n', -1)) : told();
        });
    });
    d.addButton("OK", true);
    d.addButton("Cancel");
    if (d.choose() != 0)
        return;
    const auto name2 = box->currentText().trimmed();
    const bool wanted = on->isChecked();
    const auto turn = [=] { service.get(interface, "NTP").toBool() == wanted ? then() : change(parent, "SetNTP", {wanted, true}, then); };
    if (wanted && name2 != was && good.match(name2).hasMatch())
        return runLater(parent, "pkexec", {"/usr/libexec/lin09-settings-helper", "time-server", name2}, [=](int code, const QString &out) {
            if (code && code != 126 && code != 127)
                error(parent, "Date and Time", "Lin09 could not change the server", out.section('\n', -1));
            else if (!code)
                turn();
        });
    turn();
}

QDialog *dateAndTime()
{
    auto *d = new PropertySheet(nullptr, "Date and Time", icon("lin09-datetime"));
    // ---- Date and Time
    auto *v = d->page("Date and Time");
    auto *h = new QHBoxLayout;
    h->setSpacing(20);
    auto *clock = new Setup::Clock;
    h->addWidget(clock, 0, Qt::AlignTop);
    auto *facts = new QVBoxLayout;
    auto *date = label({}, 1, {}, false), *time = label({}, 1, {}, false);
    facts->setSpacing(2);
    facts->addSpacing(16);
    facts->addWidget(label("Date:", 1, {}, false)), facts->addWidget(date);
    facts->addSpacing(14);
    facts->addWidget(label("Time:", 1, {}, false)), facts->addWidget(time);
    facts->addStretch(1);
    h->addLayout(facts, 1);
    v->addLayout(h);
    auto *zone = label({}), *next = label({});
    const auto show = [=] {
        const auto z = zoneNow();
        zone->setText(zoneText(z));
        next->setText(nextChange(z));
    };
    PropertySheet::row(v, {nullptr, PropertySheet::button("Change &date and time...", [=] { setClock(d, show); }, true)});
    auto *line = new Heading("Time zone");
    v->addWidget(line);
    v->addWidget(zone);
    PropertySheet::row(v, {nullptr, PropertySheet::button("Change time &zone...", [=] { setZone(d, show); })});
    v->addWidget(next);
    v->addStretch(1);
    v->addWidget(new Link("How do I set the clock and time zone?", nullptr, [] { help("clock"); }), 0, Qt::AlignLeft);
    show();
    auto *timer = new QTimer(d);
    const auto tick = [=] {
        const auto t = QDateTime::currentDateTimeUtc().toTimeZone(QTimeZone::systemTimeZone());
        clock->setTime(t.time());
        date->setText(QLocale().toString(t.date(), QLocale::LongFormat));
        time->setText(longTime(t));
    };
    QObject::connect(timer, &QTimer::timeout, d, tick);
    timer->start(250);
    tick();

    // ---- Additional Clocks
    struct More {
        QGroupBox *on;
        Setup::ZoneBox *zone;
        QLineEdit *name;
    };
    const auto more = std::make_shared<QList<More>>();
    v = d->page("Additional Clocks");
    v->addWidget(label("Additional clocks can display the time in other time zones. You can view them by clicking on or hovering over the taskbar clock."));
    const auto now = QJsonDocument::fromJson(Bus{"org.kde.plasmashell", "/PlasmaShell", true}
                                                 .ask("org.kde.PlasmaShell", "evaluateScript", {"for (const p of panels()) for (const w of p.widgets('org.lin09.clock')) { w.currentConfigGroup = ['General']; print(w.readConfig('clocks')); break; }"}, 6000)
                                                 .toString()
                                                 .trimmed()
                                                 .toUtf8())
                         .array();
    for (int i = 0; i < 2; ++i) {
        const auto was = now[i].toObject();
        More m;
        auto *b = PropertySheet::box(v, i ? "Show t&his clock" : "&Show this clock", &m.on);
        m.on->setCheckable(true);
        m.on->setChecked(was["on"].toBool());
        b->addWidget(label("Select time zone:"));
        b->addWidget(m.zone = new Setup::ZoneBox);
        m.zone->setMaximumWidth(400);
        m.zone->setCurrentIndex(qMax(0, m.zone->findData(was["zone"].toString(QString::fromUtf8(QTimeZone::systemTimeZoneId())))));
        b->addWidget(label("Enter display name:"));
        b->addWidget(m.name = new QLineEdit(was["name"].toString(QStringLiteral("Clock %1").arg(i + 1))));
        m.name->setMaximumWidth(220);
        *more << m;
    }
    v->addStretch(1);
    d->whenSaved([=] {
        QJsonArray a;
        for (const auto &m : *more)
            a << QJsonObject{{"on", m.on->isChecked()}, {"zone", m.zone->currentData().toString()}, {"name", m.name->text().trimmed()}};
        const auto text = QString::fromUtf8(QJsonDocument(QJsonArray{QString::fromUtf8(QJsonDocument(a).toJson(QJsonDocument::Compact))}).toJson(QJsonDocument::Compact));
        Bus{"org.kde.plasmashell", "/PlasmaShell", true}.ask("org.kde.PlasmaShell", "evaluateScript", {"for (const p of panels()) for (const w of p.widgets('org.lin09.clock')) { w.currentConfigGroup = ['General']; w.writeConfig('clocks', " + text + "[0]); }"}, 6000);
        return true;
    });

    // ---- Internet Time
    v = d->page("Internet Time");
    auto *with = label({}), *when = label({});
    v->addSpacing(8);
    v->addWidget(with);
    v->addSpacing(26);
    v->addWidget(when);
    v->addSpacing(26);
    const auto told = [=] {
        const bool on = service.get(interface, "NTP").toBool();
        with->setText(on ? "This computer is set to automatically synchronize with '" + server() + "'." : QStringLiteral("This computer is not set to automatically synchronize on a scheduled basis."));
        when->setText(!on ? QString() : service.get(interface, "NTPSynchronized").toBool() ? QStringLiteral("The clock is right: it was synchronized since this computer started.") : QStringLiteral("The clock has not been synchronized since this computer started."));
    };
    told();
    PropertySheet::row(v, {nullptr, PropertySheet::button("&Change settings...", [=] { internetTime(d, told); }, true)});
    v->addStretch(1);
    v->addWidget(new Link("What is Internet time synchronization?", nullptr, [] { help("clock"); }), 0, Qt::AlignLeft);
    d->resize(462, 482);
    return d;
}
