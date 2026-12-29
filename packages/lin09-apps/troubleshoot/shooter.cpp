// SPDX-License-Identifier: GPL-2.0-or-later
#include "shooter.h"
#include "dialogs.h"
#include "system.h"
#include "widgets.h"
#include <QCheckBox>
#include <QCloseEvent>
#include <QLocale>
#include <QPushButton>
#include <QScrollArea>
#include <QTimer>
#include <QVBoxLayout>

using namespace Lin09;

static void openLink(const QString &link)
{
    if (link.startsWith("run:")) {
        const auto words = link.mid(4).split(' ');
        run(words.first(), words.mid(1));
    } else {
        run("lin09-controlpanel", {link});
    }
}

Shooter::Shooter(const Troubleshooter &t) : Wizard(t.name, icon("lin09-troubleshoot")), m_t(t), m_checks(checksOf(t.id))
{
    m_report.id = t.id;
    welcome();
}

Shooter::Shooter(const Report &r) : Wizard(troubleshooter(r.id) ? troubleshooter(r.id)->name : "Troubleshooting", icon("lin09-troubleshoot")), m_report(r)
{
    if (const auto *t = troubleshooter(r.id))
        m_t = *t;
    details({});
}

void Shooter::closeEvent(QCloseEvent *e)
{
    if (m_running) { // a repair is not to be cut off without a word
        if (Lin09::ask(this, windowTitle(), "Do you want to stop the troubleshooter?", "It is still at work. What it has already repaired stays repaired.", {"Stop", "Continue"}, 1) != 0) {
            e->ignore();
            return;
        }
        m_running = false;
        delete m_context;
    }
    Wizard::closeEvent(e);
}

// ---------------------------------------------------------------- the first page

void Shooter::welcome()
{
    auto *v = page("Troubleshoot and help prevent computer problems");
    v->addSpacing(10);
    auto *row = new QHBoxLayout;
    row->setSpacing(12);
    auto *picture = new QLabel;
    picture->setPixmap(icon(m_t.icon, "lin09-troubleshoot").pixmap(QSize(32, 32), devicePixelRatio()));
    row->addWidget(picture, 0, Qt::AlignTop);
    row->addWidget(label("<b>" + m_t.name.toHtmlEscaped() + "</b><br>" + m_t.text.toHtmlEscaped()), 1);
    v->addLayout(row);
    v->addStretch(1);

    auto *more = new QWidget;
    auto *m = new QVBoxLayout(more);
    m->setContentsMargins(0, 0, 0, 0);
    auto *automatic = new QCheckBox("Apply repairs automatically");
    automatic->setChecked(m_automatic);
    connect(automatic, &QCheckBox::toggled, this, [this](bool on) { m_automatic = on; });
    m->addWidget(automatic);
    more->hide();
    auto *advanced = new Lin09::Link("Advanced", nullptr);
    connect(advanced, &QAbstractButton::clicked, this, [=] {
        advanced->hide();
        more->show();
        automatic->setFocus();
    });
    v->addWidget(advanced, 0, Qt::AlignLeft);
    v->addWidget(more);
    v->addSpacing(6);
    v->addWidget(label("Publisher: Lin09"));
    addFoot(new Lin09::Link("Read about this in Help and Support", nullptr, [this] { help(m_t.help); }));
    addButton("Next", [this] {
        m_report.when = QDateTime::currentDateTime();
        m_report.findings = QList<Finding>(m_checks.size());
        m_step = 0, m_steps = qMax(1, int(m_checks.size()));
        workPage("Detecting problems", "Starting...");
        addButton("Cancel", [this] { close(); });
        m_running = true;
        next(-1);
    }, true);
    addButton("Cancel", [this] { close(); });
}

// ---------------------------------------------------------------- the work

void Shooter::bar(qreal part)
{
    m_part = qMax(m_part, part);
    setProgress((m_step + m_part) / m_steps);
}

void Shooter::work(const Work &w, int seconds, std::function<void(const QString &, bool)> then)
{
    delete m_context; // the last one had its time
    m_context = new QObject(this);
    const int turn = ++m_turn;
    m_part = 0;
    const auto done = [=, this](const QString &answer, bool late) {
        if (turn != m_turn || !m_running)
            return;
        ++m_turn;
        // even the quickest check stays long enough to be read
        QTimer::singleShot(late ? 0 : 280, this, [=, this] {
            if (!m_running)
                return;
            ++m_step;
            bar(0);
            then(answer, late);
        });
    };
    QTimer::singleShot(seconds * 1000, m_context, [done] { done({}, true); });
    QTimer::singleShot(0, m_context, [=, this] { w(m_context, [done](const QString &a) { done(a, false); }, [=, this](qreal p) {
        if (turn == m_turn)
            bar(qBound(0., p, 1.));
    }); });
}

void Shooter::next(int i)
{
    do
        ++i;
    while (i < m_checks.size() && m_checks[i].offer); // these come after everything else
    if (i < m_checks.size())
        look(i);
    else
        resolve(0);
}

void Shooter::look(int i)
{
    const auto &c = m_checks[i];
    setProgress(qreal(m_step) / m_steps, c.doing + "...");
    work(c.look, c.seconds, [=, this](const QString &found, bool late) {
        const auto &c = m_checks[i];
        auto &f = m_report.findings[i];
        f = {c.problem, late ? QStringLiteral("There was no answer.") : found, late ? Finding::Unknown : found.isEmpty() ? Finding::Fine : Finding::Detected, c.advice, c.link, c.linkText};
        if (!c.essential || f.state != Finding::Detected)
            return next(i);
        if (c.fix) // the next checks need it
            return repair(i, true);
        // nothing after it can be looked at
        m_step = m_steps;
        resolve(m_checks.size());
    });
}

/// Asks first where that is needed
void Shooter::repair(int i, bool goOn)
{
    const auto &c = m_checks[i];
    const auto after = [=, this](bool solved) {
        if (!goOn)
            return resolve(i + 1);
        if (!solved && m_checks[i].essential)
            return resolve(m_checks.size());
        workPage("Detecting problems", "Looking for more problems...");
        addButton("Cancel", [this] { close(); });
        setProgress(qreal(m_step) / m_steps);
        next(i);
    };
    const auto go = [=, this] {
        const auto &c = m_checks[i];
        if (!goOn)
            m_step = 0, m_steps = c.offer ? 1 : 2;
        const int before = m_step, all = m_steps;
        m_step = 0, m_steps = c.offer ? 1 : 2; // the bar shows this repair, and the look afterwards
        workPage("Resolving problems", c.fixing + "...");
        addButton("Cancel", [this] { close(); });
        m_running = true;
        work(c.fix, qMax(c.seconds, 180), [=, this](const QString &error, bool late) {
            const auto &c = m_checks[i];
            auto &f = m_report.findings[i];
            const auto end = [=, this](bool solved) {
                m_step = before, m_steps = all;
                after(solved);
            };
            m_changed = true;
            if (c.offer) {
                f.state = error.isEmpty() && !late ? Finding::Fixed : Finding::NotFixed;
                f.detail = error == cancelled ? QStringLiteral("You did not allow the change.") : error;
                return end(true);
            }
            if (!error.isEmpty() || late) {
                f.state = Finding::NotFixed;
                f.detail += (f.detail.isEmpty() ? QString() : QStringLiteral("\n")) + (late ? QStringLiteral("The repair took too long.") : error == cancelled ? QStringLiteral("You did not allow the change.") : error);
                return end(false);
            }
            setProgress(.5, "Checking whether the problem is solved...");
            work(c.look, c.seconds, [=, this](const QString &found, bool late) {
                auto &f = m_report.findings[i];
                const bool solved = found.isEmpty() && !late;
                f.state = solved ? Finding::Fixed : Finding::NotFixed;
                if (!solved && !late)
                    f.detail = found;
                end(solved);
            });
        });
    };
    if (c.question.isEmpty() && m_automatic)
        return go();
    ask(i, [=, this](bool yes) {
        if (yes)
            return go();
        if (m_checks[i].offer)
            m_report.findings[i].state = Finding::Fine; // it was only an idea
        after(false);
    });
}

void Shooter::ask(int i, std::function<void(bool)> then)
{
    const auto &c = m_checks[i];
    m_running = false; // closing the window now breaks nothing off
    auto *v = page(c.problem, c.offer ? c.question : m_report.findings[i].detail.toHtmlEscaped().replace('\n', "<br>"));
    if (!c.offer && !c.question.isEmpty())
        v->addWidget(label(c.question));
    v->addSpacing(10);
    const auto choice = [&](const QString &title, const QString &text, const QIcon &sign, bool yes) {
        auto *l = new CommandLink(title, text, nullptr, sign);
        connect(l, &QAbstractButton::clicked, this, [=, this] {
            m_running = true;
            then(yes);
        });
        v->addWidget(l);
        return l;
    };
    auto *first = choice(c.offer ? "Yes, do this" : "Apply this fix", c.offer ? QString() : c.fixing, c.admin ? icon("lin09-shield") : QIcon(), true);
    choice(c.offer ? "No, skip this" : "Skip this fix", c.offer ? QString() : QStringLiteral("Continue troubleshooting without it"), {}, false);
    v->addStretch(1);
    addButton("Cancel", [this] { close(); });
    first->setFocus();
}

void Shooter::resolve(int i)
{
    const auto needsWork = [this](int i) {
        const auto &c = m_checks[i];
        if (c.offer) // when no problem was found, this may still help
            return m_report.findings[i].problem.isEmpty() && !problems();
        return c.fix && !c.essential && m_report.findings[i].state == Finding::Detected;
    };
    while (i < m_checks.size() && !needsWork(i))
        ++i;
    if (i >= m_checks.size())
        return result();
    const auto &c = m_checks[i];
    if (c.offer)
        m_report.findings[i] = {c.problem, {}, Finding::Detected, c.advice, c.link, c.linkText};
    repair(i, false);
}

// ---------------------------------------------------------------- the last page

int Shooter::problems() const { return m_report.findings.size() - m_report.count(Finding::Fine) - m_report.count(Finding::Unknown); }

/// The list with the signs at the right
void Shooter::findings(QVBoxLayout *v, bool all)
{
    auto *list = new QWidget;
    auto *l = new QVBoxLayout(list);
    l->setContentsMargins(0, 0, 8, 0);
    l->setSpacing(10);
    const auto color = isDark(this) ? QStringLiteral("#a8a8a8") : QStringLiteral("#666666");
    for (const auto &f : m_report.findings) {
        if (f.problem.isEmpty() || (!all && (f.state == Finding::Fine || f.state == Finding::Unknown)))
            continue;
        auto *row = new QHBoxLayout;
        row->setSpacing(8);
        auto *texts = new QVBoxLayout;
        texts->setSpacing(2);
        const bool open = f.state == Finding::NotFixed || f.state == Finding::Detected;
        texts->addWidget(label(f.state == Finding::Fine ? f.problem.toHtmlEscaped() : "<b>" + f.problem.toHtmlEscaped() + "</b>"));
        if (!f.detail.isEmpty())
            texts->addWidget(label("<span style=\"color:" + color + "\">" + f.detail.toHtmlEscaped().replace('\n', "<br>") + "</span>"));
        if (open && !f.advice.isEmpty())
            texts->addWidget(label(f.advice.toHtmlEscaped()));
        if (open && !f.link.isEmpty()) {
            auto *link = new Lin09::Link(f.linkText, nullptr, [to = f.link] { openLink(to); });
            texts->addWidget(link, 0, Qt::AlignLeft);
        }
        row->addLayout(texts, 1);
        auto *state = label(stateText(f.state));
        state->setWordWrap(false);
        row->addWidget(state, 0, Qt::AlignTop);
        auto *sign = new QLabel;
        sign->setPixmap(icon(stateIcon(f.state)).pixmap(QSize(16, 16), devicePixelRatio()));
        row->addWidget(sign, 0, Qt::AlignTop);
        l->addLayout(row);
    }
    l->addStretch(1);
    auto *area = new QScrollArea;
    area->setFrameShape(QFrame::NoFrame);
    area->setWidgetResizable(true);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    area->setWidget(list);
    area->viewport()->setAutoFillBackground(false); // the page is white below it
    list->setAutoFillBackground(false);
    v->addWidget(area, 1);
}

void Shooter::result()
{
    if (m_running) {
        m_running = false;
        delete m_context;
        m_report.save();
    }
    const int found = problems(), left = m_report.count(Finding::NotFixed) + m_report.count(Finding::Detected), unknown = m_report.count(Finding::Unknown);
    if (!found) {
        auto *v = page("Troubleshooting couldn't identify the problem", unknown ? QStringLiteral("Everything that could be checked works. %1 could not be checked.").arg(plural(unknown, "part")) : QStringLiteral("Everything that was checked works."));
        v->addSpacing(8);
        auto *more = new CommandLink("Explore additional options", "Help, other troubleshooters, and people who can help");
        connect(more, &QAbstractButton::clicked, this, [this] {
            run("lin09-controlpanel", {"troubleshooting"});
            close();
        });
        v->addWidget(more);
        auto *end = new CommandLink("Close the troubleshooter", {});
        connect(end, &QAbstractButton::clicked, this, [this] { close(); });
        v->addWidget(end);
        v->addStretch(1);
    } else {
        const int fixed = m_report.count(Finding::Fixed);
        auto *v = page("Troubleshooting has completed", !left ? QStringLiteral("The troubleshooter made some changes to your system. Try the task that you were trying to do before.")
                                                    : fixed ? QStringLiteral("The troubleshooter made some changes to your system. Not everything could be repaired.")
                                                            : QStringLiteral("The troubleshooter found something that it can't repair by itself."));
        v->addSpacing(4);
        v->addWidget(label("Problems found", 1, blue()));
        findings(v, false);
    }
    addFoot(new Lin09::Link("View detailed information", nullptr, [this] { details([this] { result(); }); }));
    if (left) {
        addButton("Explore additional options", [this] {
            run("lin09-controlpanel", {"troubleshooting"});
            close();
        });
    }
    addButton("Close", [this] { close(); }, true);
}

void Shooter::details(std::function<void()> back)
{
    auto *v = page("Troubleshooting report", "<b>" + windowTitle().toHtmlEscaped() + "</b><br>" + QLocale().toString(m_report.when, QLocale::ShortFormat));
    v->addSpacing(4);
    findings(v, true);
    if (back) {
        setBack(back);
        addButton("Back", back);
    }
    addButton("Close", [this] { close(); }, true);
}
