// SPDX-License-Identifier: GPL-2.0-or-later
#include "firststart.h"
#include "dialogs.h"
#include "system.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTimer>

namespace Setup
{
FirstStart::FirstStart(const QStringList &helper)
    : m_helper(helper)
    , m_stage(new Stage("Set Up Lin09"))
{
    m_stage->showFullScreen();
    m_pane = new Pane(Pane::First, "Set Up Lin09", {760, 626}, m_stage);
    m_pane->closable = false;
    m_pane->add(m_name = new NamePage(&m_answers));
    m_pane->add(m_password = new PasswordPage(&m_answers));
    m_pane->add(m_updates = new UpdatesPage(&m_answers));
    m_pane->add(m_time = new TimePage(&m_answers));
    m_pane->add(m_wireless = new WirelessPage);
    m_pane->add(m_location = new LocationPage(&m_answers));

    connect(m_name, &Page::next, this, [this] {
        if (m_name->confirm())
            show(m_password);
    });
    connect(m_password, &Page::next, this, [this] {
        if (m_password->confirm())
            show(m_updates);
    });
    connect(m_updates, &Page::next, this, [this] { show(m_time); });
    connect(m_time, &Page::next, this, &FirstStart::afterTime);
    connect(m_wireless, &Page::next, this, &FirstStart::afterNetwork);
    connect(m_location, &Page::next, this, &FirstStart::save);
    connect(m_password, &Page::back, this, [this] { show(m_name); });
    connect(m_updates, &Page::back, this, [this] { show(m_password); });
    connect(m_time, &Page::back, this, [this] { show(m_updates); });
    connect(m_wireless, &Page::back, this, [this] { show(m_time); });
    connect(m_location, &Page::back, this, [this] { show(m_time); });
}

void FirstStart::show()
{
    show(m_name);
}

void FirstStart::show(Page *page)
{
    m_stage->setPane(m_pane);
    m_pane->show(page);
}

void FirstStart::afterTime()
{
    if (WirelessPage::needed())
        show(m_wireless);
    else
        afterNetwork();
}

void FirstStart::afterNetwork()
{
    m_answers.location.clear();
    if (LocationPage::needed())
        show(m_location);
    else
        save();
}

void FirstStart::save()
{
    m_stage->setText("Lin09 is finalizing your settings");
    const QJsonObject o{{"name", m_answers.name}, {"login", m_answers.login}, {"computer", m_answers.computer}, {"password", m_answers.password}, {"hint", m_answers.hint}, {"updates", m_answers.updates},
                        {"zone", m_answers.zone}, {"daylight", m_answers.daylight}, {"clock", m_answers.clock}, {"location", m_answers.location}};
    auto *p = Lin09::processOf(this);
    p->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    connect(p, &QProcess::errorOccurred, this, [this, p](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            p->deleteLater();
            failed("The program that makes the account can't be started.");
        }
    });
    connect(p, &QProcess::finished, this, [this, p](int code) {
        p->deleteLater();
        const QJsonObject answer = QJsonDocument::fromJson(p->readAllStandardOutput()).object();
        if (code != 0 || answer["event"].toString() != "done") {
            failed(answer["text"].toString("The program that makes the account has stopped."));
            return;
        }
        m_answers.password.clear();
        m_stage->setText("Preparing your desktop");
        QTimer::singleShot(3000, this, [this] { Q_EMIT finished(0); });
    });
    p->start(m_helper.first(), m_helper.mid(1));
    p->write(QJsonDocument(o).toJson(QJsonDocument::Compact) + '\n');
    p->closeWriteChannel();
}

void FirstStart::failed(const QString &why)
{
    show(m_name);
    error(m_pane, "Set Up Lin09", "Your settings could not be saved", why + "\n\nCheck the pages and try again.");
}
}
