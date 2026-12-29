// SPDX-License-Identifier: GPL-2.0-or-later
// What the gadgets show: how busy the computer is, the pictures of a folder, and the headlines of news feeds
#pragma once
#include <QDateTime>
#include <QHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <qqmlregistration.h>

/// The use of the processor and of the memory in percent
class SystemLoad : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(qreal cpu MEMBER m_cpu NOTIFY changed)
    Q_PROPERTY(qreal memory MEMBER m_memory NOTIFY changed)
    Q_PROPERTY(bool running READ running WRITE setRunning NOTIFY runningChanged)
public:
    explicit SystemLoad(QObject *parent = nullptr);
    bool running() const { return m_timer.isActive(); }
    void setRunning(bool on);
Q_SIGNALS:
    void changed();
    void runningChanged();

private:
    void look();
    QTimer m_timer;
    qreal m_cpu = 0, m_memory = 0;
    quint64 m_busy = 0, m_all = 0;
};

/// The pictures in a folder; empty means the user's folder for pictures
class PictureFolder : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString folder MEMBER m_folder WRITE setFolder NOTIFY folderChanged)
    Q_PROPERTY(bool recursive MEMBER m_recursive WRITE setRecursive NOTIFY recursiveChanged)
    Q_PROPERTY(QList<QUrl> files MEMBER m_files NOTIFY filesChanged)
public:
    explicit PictureFolder(QObject *parent = nullptr);
    void setFolder(const QString &f);
    void setRecursive(bool on);
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void choose(QObject *window); ///< asks for a folder and then changes to it
Q_SIGNALS:
    void folderChanged();
    void recursiveChanged();
    void filesChanged();

private:
    QString m_folder;
    bool m_recursive = true;
    QList<QUrl> m_files;
    int m_turn = 0;
    QTimer m_later;
};

/// The newest headlines of some news feeds (RSS, RDF or Atom), as plain text
class FeedReader : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QStringList feeds MEMBER m_feeds WRITE setFeeds NOTIFY feedsChanged)
    Q_PROPERTY(int limit MEMBER m_limit WRITE setLimit NOTIFY limitChanged)
    Q_PROPERTY(QVariantList items READ items NOTIFY itemsChanged) ///< {title, link, date, source, text}, the newest first
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(bool failed MEMBER m_failed NOTIFY itemsChanged)   ///< of none of the feeds something came
public:
    explicit FeedReader(QObject *parent = nullptr);
    void setFeeds(const QStringList &l);
    void setLimit(int n);
    QVariantList items() const;
    bool loading() const { return !m_waiting.isEmpty(); }
    Q_INVOKABLE void refresh();
Q_SIGNALS:
    void feedsChanged();
    void limitChanged();
    void itemsChanged();
    void loadingChanged();

private:
    struct Headline {
        QString title, link, source, text;
        QDateTime date;
    };
    static QList<Headline> read(const QByteArray &data);
    QNetworkAccessManager m_net;
    QStringList m_feeds;
    QHash<QString, QList<Headline>> m_found;
    QList<QNetworkReply *> m_waiting;
    QTimer m_later;
    int m_limit = 40;
    bool m_failed = false;
};
