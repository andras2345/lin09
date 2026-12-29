// SPDX-License-Identifier: GPL-2.0-or-later
// polkit asks this program when somebody has to allow a change
#pragma once
#include "prompt.h"
#include <PolkitQt1/Agent/Listener>
#include <PolkitQt1/Agent/Session>
#include <PolkitQt1/Details>
#include <QPointer>

class Agent : public PolkitQt1::Agent::Listener
{
    Q_OBJECT
public:
    explicit Agent(QObject *parent = nullptr);
    void show(const QString &program); ///< for looking at the window: the question of nobody

public Q_SLOTS:
    void initiateAuthentication(const QString &action, const QString &message, const QString &iconName, const PolkitQt1::Details &details, const QString &cookie,
                                const PolkitQt1::Identity::List &identities, PolkitQt1::Agent::AsyncResult *result) override;
    bool initiateAuthenticationFinish() override { return true; }
    void cancelAuthentication() override;

protected:
    bool eventFilter(QObject *o, QEvent *e) override; ///< the window without the dark desktop gets closed

private:
    struct Question {
        QString action, message, icon, cookie;
        QHash<QString, QString> details;
        PolkitQt1::Identity::List identities;
        PolkitQt1::Agent::AsyncResult *result = nullptr;
        bool alive() const; ///< the program still waits for the answer
    };
    void next();
    void answer(const QString &login, const QString &password);
    void end(const QString &problem = {}); ///< without a problem the change is allowed
    QList<Question> m_questions; ///< the first is the one on the screen
    QPointer<PolkitQt1::Agent::Session> m_session;
    QPointer<Prompt> m_prompt;
    QList<QWidget *> m_windows;
    QString m_error;
};
