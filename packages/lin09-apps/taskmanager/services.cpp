// SPDX-License-Identifier: GPL-2.0-or-later
#include "services.h"
#include "dialogs.h"
#include "system.h"
#include "widgets.h"
#include <QComboBox>
#include <QFormLayout>
#include <QMenu>
#include <QPointer>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>

using namespace Lin09;

QString Service::startupText() const
{
    return startup.startsWith("enabled") || startup == "alias" ? "Automatic" : startup == "masked" ? "Disabled" : startup == "disabled" ? "Manual" : startup == "static" || startup == "indirect" || startup == "generated" ? "When needed" : startup == "transient" ? "Temporary" : startup;
}

static void loadHalf(QObject *context, bool own, std::function<void(const QList<Service> &)> then)
{
    const QStringList who = own ? QStringList{"--user"} : QStringList();
    // what is installed and what is loaded, by name; then all about them at once
    runLater(context, "sh", QStringList{"-c", "systemctl " + who.join(' ') + " list-unit-files --type=service --plain --no-legend; systemctl " + who.join(' ') + " list-units --type=service --all --plain --no-legend"}, [=](int, const QString &out) {
        QStringList names;
        for (const auto &l : out.split('\n'))
            if (const auto n = l.section(' ', 0, 0); n.endsWith(".service") && !n.endsWith("@.service"))
                names << n;
        names.removeDuplicates();
        if (names.isEmpty())
            return then({});
        runLater(context, "systemctl", who + QStringList{"show", "--property=Id,Description,ActiveState,SubState,LoadState,UnitFileState,MainPID,Slice,User,FragmentPath"} + names, [=](int, const QString &out) {
            QList<Service> l;
            QStringList seen;
            for (const auto &block : out.split("\n\n", Qt::SkipEmptyParts)) {
                QHash<QString, QString> h;
                for (const auto &line : block.split('\n'))
                    h[line.section('=', 0, 0)] = line.section('=', 1);
                if (h["LoadState"] == "not-found" || h["Id"].isEmpty() || seen.contains(h["Id"]))
                    continue;
                seen << h["Id"];
                Service s;
                s.id = h["Id"], s.active = h["ActiveState"], s.sub = h["SubState"], s.pid = h["MainPID"].toInt(), s.file = h["FragmentPath"];
                s.startup = h["LoadState"] == "masked" ? "masked" : h["UnitFileState"];
                s.text = h["Description"] == s.id ? s.name() : h["Description"];
                s.group = h["Slice"].isEmpty() ? QString() : h["Slice"].section(".slice", 0, 0).replace("\\x2d", "-");
                s.account = own ? qEnvironmentVariable("USER") : h["User"].isEmpty() ? "root" : h["User"];
                s.own = own;
                l << s;
            }
            then(l);
        });
    });
}
void loadServices(QObject *context, std::function<void(const QList<Service> &)> then)
{
    loadHalf(context, false, [=](const QList<Service> &all) { loadHalf(context, true, [=](const QList<Service> &own) { then(all + own); }); });
}

static void answer(QWidget *w, const Service &s, const QString &verb, const QString &why, const std::function<void()> &refresh)
{
    if (!why.isEmpty() && why != cancelled)
        QTimer::singleShot(0, w, [=] { error(w, "Services", QString("Lin09 could not %1 the service %2").arg(verb.toLower(), s.name()), why.toHtmlEscaped()); });
    QTimer::singleShot(300, w, refresh);
}

// ---------------------------------------------------------------- the tab

ServicesPage::ServicesPage(QWidget *parent) : QWidget(parent)
{
    auto *v = new QVBoxLayout(this);
    m_table = new Table({{"Name", 132}, {"PID", 44, true}, {"Description", 150}, {"Status", 62}, {"Group", 70}}, 0, Qt::AscendingOrder);
    v->addWidget(m_table, 1);
    auto *open = new QPushButton("Services...");
    connect(open, &QPushButton::clicked, this, [] { run("lin09-taskmanager", {"--services"}); });
    v->addWidget(open, 0, Qt::AlignRight);
    connect(m_table, &Table::menuWanted, this, [this](const QPoint &at) {
        const auto s = m_all.value(m_table->current());
        QMenu m;
        const auto act = [this, s](const QString &verb) {
            Units::act(this, s.id, verb, s.own, [this, s, verb](const QString &why) { answer(this, s, verb, why, [this] { refresh(); }); });
        };
        const bool on = s.active == "active" || s.active == "activating";
        m.addAction("Start Service", [act] { act("Start"); })->setEnabled(!on && s.startup != "masked");
        m.addAction("Stop Service", [act] { act("Stop"); })->setEnabled(on);
        m.addAction("Restart Service", [act] { act("Restart"); })->setEnabled(on);
        m.addSeparator();
        m.addAction("Go to Process", [this, s] { Q_EMIT goToProcess(s.pid); })->setEnabled(s.pid > 0);
        m.exec(at);
    });
}
void ServicesPage::refresh()
{
    if (std::exchange(m_busy, true))
        return;
    loadServices(this, [this](const QList<Service> &l) {
        m_busy = false;
        m_all.clear();
        QList<Table::Row> rows;
        QMap<QString, QString> texts;
        for (const auto &s : l) {
            m_all[s.key()] = s;
            texts[s.id] = s.text;
            rows << Table::Row{s.key(), {{s.name()}, {s.pid ? QString::number(s.pid) : QString(), s.pid}, {s.text}, {s.status()}, {s.own ? "Your session" : s.group}}, icon("lin09-service", "applications-system")};
        }
        m_table->sync(rows);
        if (!m_wanted.isEmpty())
            m_table->choose(std::exchange(m_wanted, {}));
        Q_EMIT loaded(texts);
    });
}
void ServicesPage::choose(const QString &unit)
{
    m_wanted = m_all.contains("s/" + unit) || !m_all.contains("u/" + unit) ? "s/" + unit : "u/" + unit;
    m_table->choose(m_wanted);
    m_table->setFocus();
    refresh();
}

// ---------------------------------------------------------------- the window

ServicesWindow::ServicesWindow()
{
    setWindowTitle("Services");
    setWindowIcon(icon("lin09-service", "applications-system"));
    auto *w = new QWidget;
    setCentralWidget(w);
    auto *v = new QVBoxLayout(w);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);
    auto *bar = new CommandBar;
    const auto make = [this](const QString &text, const QKeySequence &key, const std::function<void()> &f) {
        auto *a = new QAction(text, this);
        a->setShortcut(key);
        connect(a, &QAction::triggered, this, f);
        addAction(a);
        return a;
    };
    m_start = make("Start", {}, [this] { act("Start"); });
    m_stop = make("Stop", {}, [this] { act("Stop"); });
    m_restart = make("Restart", {}, [this] { act("Restart"); });
    m_properties = make("Properties", QKeySequence("Alt+Return"), [this] { properties(); });
    for (auto *a : {m_start, m_stop, m_restart, m_properties})
        bar->add(a);
    bar->add(make("Refresh", QKeySequence("F5"), [this] { refresh(); }));
    bar->addStretch();
    auto *search = new SearchBox("Search Services");
    search->setFixedWidth(200);
    connect(search, &QLineEdit::textChanged, this, [this](const QString &t) {
        m_filter = t;
        refresh();
    });
    bar->addWidget(search);
    bar->addHelp("services");
    v->addWidget(bar);
    auto *h = new QHBoxLayout;
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(0);
    m_side = new QWidget;
    m_side->setFixedWidth(210);
    m_side->setAutoFillBackground(true);
    m_side->setBackgroundRole(QPalette::Base);
    new QVBoxLayout(m_side);
    h->addWidget(m_side);
    m_table = new Table({{"Name", 190}, {"Description", 250}, {"Status", 74}, {"Startup Type", 92}, {"Log On As", 90}}, 0, Qt::AscendingOrder);
    m_table->setFrameShape(QFrame::NoFrame);
    h->addWidget(m_table, 1);
    v->addLayout(h, 1);
    connect(m_table, &Table::changed, this, [this] { select(); });
    connect(m_table, &Table::opened, this, [this] { properties(); });
    connect(m_table, &Table::menuWanted, this, [this](const QPoint &at) {
        QMenu m;
        m.addActions({m_start, m_stop, m_restart});
        m.addSeparator();
        m.addAction(m_properties);
        m.exec(at);
    });
    setFrame(true, true);
    setStartSize({930, 600});
    select();
    refresh();
}

void ServicesWindow::refresh()
{
    if (std::exchange(m_busy, true)) {
        QTimer::singleShot(300, this, [this] { refresh(); }); // the search text may have changed
        return;
    }
    const auto show = [this] {
        QList<Table::Row> rows;
        for (const auto &s : m_all)
            if (m_filter.isEmpty() || s.name().contains(m_filter, Qt::CaseInsensitive) || s.text.contains(m_filter, Qt::CaseInsensitive))
                rows << Table::Row{s.key(), {{s.name()}, {s.text}, {s.active == "inactive" ? QString() : s.status()}, {s.startupText()}, {s.account}}, icon("lin09-service", "applications-system")};
        m_table->sync(rows);
        select();
    };
    show();
    loadServices(this, [this, show](const QList<Service> &l) {
        m_busy = false;
        m_all.clear();
        for (const auto &s : l)
            m_all[s.key()] = s;
        show();
    });
}

void ServicesWindow::select()
{
    const auto s = m_all.value(m_table->current());
    const bool any = !s.id.isEmpty(), on = s.active == "active" || s.active == "activating";
    m_start->setEnabled(any && !on && s.startup != "masked"), m_stop->setEnabled(on), m_restart->setEnabled(on), m_properties->setEnabled(any);
    auto *old = m_side->layout();
    while (auto *i = old->takeAt(0)) {
        if (i->widget())
            i->widget()->hide(), i->widget()->deleteLater(); // a menu may be open before it is really gone
        delete i;
    }
    auto *v = static_cast<QVBoxLayout *>(old);
    v->setContentsMargins(12, 10, 10, 10);
    v->setSpacing(4);
    if (!any)
        v->addWidget(label(m_all.isEmpty() ? "Please wait while the services are listed." : "Select an item to view its description."));
    else {
        v->addWidget(label(s.name(), 1.1, {}, true));
        v->addSpacing(8);
        const auto link = [&](const QString &verb) { v->addWidget(new Lin09::Link(verb + " the service", nullptr, [this, verb] { act(verb); })); };
        if (on)
            link("Stop"), link("Restart");
        else if (s.startup != "masked")
            link("Start");
        v->addSpacing(8);
        auto *l = label("Description:\n" + s.text);
        l->setTextFormat(Qt::PlainText);
        v->addWidget(l);
    }
    v->addStretch(1);
}

void ServicesWindow::act(const QString &verb)
{
    const auto s = m_all.value(m_table->current());
    if (s.id.isEmpty())
        return;
    if (verb != "Start" && QStringList{"plasmalogin.service", "dbus-broker.service", "systemd-logind.service", "plasma-kwin_wayland.service", "plasma-plasmashell.service"}.contains(s.id)
        && ask(this, "Services", "Do you want to " + verb.toLower() + " " + s.name() + "?", "Your session needs this service. Open programs may close and unsaved work may be lost.", {verb, "Cancel"}, 1, icon("dialog-warning")) != 0)
        return;
    Units::act(this, s.id, verb, s.own, [this, s, verb](const QString &why) { answer(this, s, verb, why, [this] { refresh(); }); });
}

void ServicesWindow::properties()
{
    const auto s = m_all.value(m_table->current());
    if (s.id.isEmpty())
        return;
    Dialog d(this, s.name() + " Properties");
    d.setMinimumWidth(430);
    auto *f = new QFormLayout;
    f->setVerticalSpacing(8);
    const auto line = [&](const QString &name, const QString &value) {
        auto *l = label(value);
        l->setTextFormat(Qt::PlainText);
        l->setTextInteractionFlags(Qt::TextSelectableByMouse);
        f->addRow(name, l);
    };
    line("Service name:", s.name());
    line("Description:", s.text);
    line("File:", s.file.isEmpty() ? "None" : s.file);
    line("Log on as:", s.account);
    auto *type = new QComboBox;
    type->addItems({"Automatic", "Manual", "Disabled"});
    const auto now = s.startupText();
    if (now == "When needed" || now == "Temporary" || s.file.isEmpty()) { // nothing to switch
        type->insertItem(0, now);
        type->setCurrentIndex(0);
        type->setEnabled(now == "When needed");
    } else
        type->setCurrentText(now);
    const auto before = type->currentText();
    f->addRow("Startup type:", type);
    line("Service status:", s.status());
    d.body()->addLayout(f);
    auto *row = new QHBoxLayout;
    const bool on = s.active == "active" || s.active == "activating";
    for (const auto &[verb, can] : {std::pair("Start", !on && s.startup != "masked"), {"Stop", on}, {"Restart", on}}) {
        auto *b = new QPushButton(verb);
        b->setEnabled(can);
        b->setAutoDefault(false);
        connect(b, &QPushButton::clicked, &d, [this, &d, verb] {
            d.reject();
            act(verb);
        });
        row->addWidget(b);
    }
    row->addStretch(1);
    d.body()->addLayout(row);
    d.addButton("OK", true);
    d.addButton("Cancel");
    if (d.choose() != 0 || type->currentText() == before)
        return;
    const auto to = type->currentText() == "Automatic" ? Units::Startup::Automatic : type->currentText() == "Disabled" ? Units::Startup::Disabled : Units::Startup::Manual;
    Units::setStartup(this, s.id, to, s.own, [this, s](const QString &why) { answer(this, s, "change", why, [this] { refresh(); }); });
}
