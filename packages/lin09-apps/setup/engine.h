// SPDX-License-Identifier: GPL-2.0-or-later
// The connection to the part of the setup that works on the drives as root (engine/__main__.py)
#pragma once
#include <QJsonObject>
#include <QObject>
#include <QQueue>
#include <functional>

class QProcess;

namespace Setup
{
class Engine : public QObject
{
    Q_OBJECT
public:
    using Answer = std::function<void(const QJsonObject &)>;
    explicit Engine(const QStringList &command, QObject *parent = nullptr);
    ~Engine() override;
    /// Sends {"do": what, ...}. @p done gets the last line, with "event" as "done", "problem" or "canceled";
    /// @p news gets the lines before it.
    void ask(const QString &what, const QJsonObject &values, const Answer &done, const Answer &news = {});
    void cancel();
    bool busy() const { return !m_waiting.isEmpty(); }

private:
    struct Request {
        QByteArray line;
        Answer done, news;
    };
    void start();
    void read();
    void send(const QByteArray &line);
    void lost(const QString &why);
    QStringList m_command;
    QProcess *m_process = nullptr;
    QQueue<Request> m_waiting;
};
}
