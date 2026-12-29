// SPDX-License-Identifier: GPL-2.0-or-later
#include "engine.h"
#include <QJsonDocument>
#include <QProcess>
#include <QTimer>

namespace Setup
{
Engine::Engine(const QStringList &command, QObject *parent)
    : QObject(parent)
    , m_command(command)
{
}

Engine::~Engine()
{
    if (m_process) {
        m_process->disconnect(this);
        m_process->closeWriteChannel(); // the engine ends when nobody can ask any more
        m_process->waitForFinished(3000);
    }
}

void Engine::start()
{
    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    connect(m_process, &QProcess::readyReadStandardOutput, this, &Engine::read);
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            lost("The part of the setup that works on the drives can't be started.");
    });
    connect(m_process, &QProcess::finished, this, [this] {
        read();
        lost("The part of the setup that works on the drives has stopped.");
    });
    m_process->start(m_command.first(), m_command.mid(1));
}

void Engine::ask(const QString &what, const QJsonObject &values, const Answer &done, const Answer &news)
{
    QJsonObject request = values;
    request["do"] = what;
    m_waiting.enqueue({QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n', done, news});
    if (!m_process)
        start();
    if (m_waiting.size() == 1)
        send(m_waiting.head().line);
}

void Engine::cancel()
{
    send("{\"do\":\"cancel\"}\n");
}

void Engine::send(const QByteArray &line)
{
    if (m_process)
        m_process->write(line);
}

void Engine::read()
{
    while (m_process && m_process->canReadLine()) {
        const QJsonObject o = QJsonDocument::fromJson(m_process->readLine()).object();
        if (m_waiting.isEmpty() || o.isEmpty())
            continue;
        const QString event = o["event"].toString();
        if (event != "done" && event != "problem" && event != "canceled") {
            if (m_waiting.head().news)
                m_waiting.head().news(o);
            continue;
        }
        const Request r = m_waiting.dequeue();
        if (!m_waiting.isEmpty())
            send(m_waiting.head().line);
        // from the event loop, because the answer often opens a window
        QTimer::singleShot(0, this, [r, o] {
            if (r.done)
                r.done(o);
        });
    }
}

void Engine::lost(const QString &why)
{
    if (!m_process)
        return;
    m_process->disconnect(this);
    m_process->deleteLater();
    m_process = nullptr;
    const QQueue<Request> waiting = std::exchange(m_waiting, {});
    for (const Request &r : waiting) {
        QTimer::singleShot(0, this, [r, why] {
            if (r.done)
                r.done({{"event", "problem"}, {"text", why}});
        });
    }
}
}
