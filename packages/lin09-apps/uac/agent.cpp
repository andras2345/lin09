// SPDX-License-Identifier: GPL-2.0-or-later
#include "agent.h"
#include "admin.h"
#include <QDir>
#include <QGuiApplication>
#include <QScreen>
#include <QTimer>
#include <QWindow>

using namespace Lin09;
using PolkitQt1::Agent::Session;

Agent::Agent(QObject *parent) : Listener(parent) {}

bool Agent::Question::alive() const
{
    const auto pid = details.value("polkit.caller-pid");
    return pid.isEmpty() || QDir("/proc/" + pid).exists();
}

void Agent::initiateAuthentication(const QString &action, const QString &message, const QString &iconName, const PolkitQt1::Details &details, const QString &cookie, const PolkitQt1::Identity::List &identities, PolkitQt1::Agent::AsyncResult *result)
{
    Question q{action, message, iconName, cookie, {}, identities, result};
    const auto keys = details.keys();
    for (const auto &key : keys)
        q.details[key] = details.lookup(key);
    m_questions << q;
    if (m_questions.size() == 1)
        next();
}

void Agent::show(const QString &program)
{
    Question q;
    q.action = "org.freedesktop.policykit.exec";
    q.message = "Authentication is needed to run `" + program + "' as the super user";
    q.details = {{"program", program}, {"command_line", program}};
    const auto all = accounts();
    for (const auto &a : all)
        if (a.administrator)
            q.identities << PolkitQt1::UnixUserIdentity(a.login);
    m_questions << q;
    next();
}

void Agent::next()
{
    if (m_questions.isEmpty())
        return;
    const auto &q = m_questions[0];
    // those who may allow it, the user of this desktop first
    QList<Account> people;
    const auto all = accounts();
    for (const auto &a : all)
        if (std::any_of(q.identities.begin(), q.identities.end(), [&](const PolkitQt1::Identity &i) { return i.toString() == "unix-user:" + a.login; }))
            a.own() ? people.prepend(a) : people.append(a);
    if (people.isEmpty())
        for (const auto &i : q.identities) // an account of the system, such as root
            if (Account a; i.toString().startsWith("unix-user:"))
                a.login = a.name = i.toString().section(':', 1), people << a;
    if (people.isEmpty())
        return end("There is no administrator on this computer who could allow this.");
    if (people[0].own())
        people = {people[0]};

    m_prompt = new Prompt(programOf(q.action, q.details, q.icon), q.message, q.action, people);
    connect(m_prompt, &Prompt::yes, this, &Agent::answer);
    connect(m_prompt, &Prompt::no, this, [this] { end("The user said No."); });
    connect(m_prompt, &Prompt::settingsWanted, this, [this] {
        end("The user said No.");
        run("lin09-controlpanel", {"users/10"});
    });
    if (notifyLevel() == Notify::Undimmed) {
        // an ordinary window in front of the others
        auto *w = m_prompt.data();
        w->setWindowTitle("User Account Control");
        w->setWindowFlags(Qt::Dialog | Qt::WindowTitleHint | Qt::WindowCloseButtonHint | Qt::WindowStaysOnTopHint);
        w->installEventFilter(this);
        m_windows << w;
        w->show();
        w->activateWindow();
        playSound("dialog-warning-auth");
    } else {
        auto *shade = new Shade(m_prompt);
        connect(shade, &Shade::closed, this, [this] { end("The user said No."); });
        m_windows << shade;
        shade->appear();
        // The desktop decides which screen gets the window. The other ones become dark a moment later.
        QTimer::singleShot(150, shade, [this, shade] {
            const auto screens = QGuiApplication::screens();
            for (auto *s : screens)
                if (s != shade->windowHandle()->screen()) {
                    auto *other = new Shade(nullptr, s);
                    m_windows << other;
                    other->appear();
                }
        });
    }
}

void Agent::answer(const QString &login, const QString &password)
{
    if (m_session) { // one more question of the same sign-in
        m_prompt->setBusy(true);
        return m_session->setResponse(password);
    }
    m_error.clear();
    m_prompt->setBusy(true);
    const auto &q = m_questions[0];
    if (!q.result)
        return password == "wrong" ? m_prompt->refuse("The password is incorrect.") : end();
    m_session = new Session(PolkitQt1::Identity::fromString("unix-user:" + login), q.cookie, q.result, this);
    connect(m_session, &Session::request, this, [this, password, used = false](const QString &question, bool visible) mutable {
        if (std::exchange(used, true))
            m_prompt->ask(question, visible);
        else
            m_session->setResponse(password);
    });
    connect(m_session, &Session::showInfo, this, [this](const QString &text) { m_prompt->tell(text); });
    connect(m_session, &Session::showError, this, [this](const QString &text) { m_error = text; });
    connect(m_session, &Session::completed, this, [this](bool allowed) {
        auto *session = m_session.data();
        m_session = nullptr;
        session->deleteLater();
        if (allowed)
            end();
        else if (m_prompt)
            m_prompt->refuse(m_error.isEmpty() ? QStringLiteral("The password is incorrect.") : m_error);
    });
    m_session->initiate();
}

void Agent::end(const QString &problem)
{
    if (m_questions.isEmpty())
        return;
    if (m_session) {
        m_session->disconnect(this);
        m_session->cancel();
        m_session->deleteLater();
        m_session = nullptr;
    }
    for (auto *w : std::as_const(m_windows))
        w->removeEventFilter(this), w->hide(), w->deleteLater();
    m_windows.clear();
    const auto q = m_questions.takeFirst();
    if (!q.result) // it was only shown
        return QCoreApplication::exit();
    if (!problem.isEmpty())
        q.result->setError(problem);
    q.result->setCompleted();
    QTimer::singleShot(0, this, &Agent::next);
}

bool Agent::eventFilter(QObject *o, QEvent *e)
{
    if (o != m_prompt || e->type() != QEvent::Close)
        return Listener::eventFilter(o, e);
    e->ignore();
    end("The user said No.");
    return true;
}

void Agent::cancelAuthentication()
{
    // The one who asked has gone. polkit does not say which one that was.
    for (int i = m_questions.size() - 1; i > 0; --i)
        if (!m_questions[i].alive()) {
            m_questions[i].result->setCompleted();
            m_questions.removeAt(i);
            return;
        }
    end("The program does not wait for the answer any more.");
}
