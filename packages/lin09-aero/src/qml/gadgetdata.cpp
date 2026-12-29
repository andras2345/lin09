// SPDX-License-Identifier: GPL-2.0-or-later
#include "gadgetdata.h"
#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileDialog>
#include <QNetworkReply>
#include <QPointer>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTextDocumentFragment>
#include <QThreadPool>
#include <QWindow>
#include <QXmlStreamReader>

using namespace Qt::StringLiterals;

SystemLoad::SystemLoad(QObject *parent) : QObject(parent)
{
    m_timer.setInterval(1000);
    connect(&m_timer, &QTimer::timeout, this, &SystemLoad::look);
}
void SystemLoad::setRunning(bool on)
{
    if (on == running())
        return;
    if (on) {
        m_all = 0;
        look();
        m_timer.start();
    } else
        m_timer.stop();
    Q_EMIT runningChanged();
}
void SystemLoad::look()
{
    if (QFile f(u"/proc/stat"_s); f.open(QFile::ReadOnly)) {
        const auto v = f.readLine().simplified().split(' ');
        quint64 all = 0;
        for (int i = 1; i < qMin<int>(9, v.size()); ++i)
            all += v[i].toULongLong();
        const quint64 busy = all - v.value(4).toULongLong() - v.value(5).toULongLong(); // without idle and waiting
        if (m_all && all > m_all)
            m_cpu = qBound(0., 100. * qreal(busy - qMin(busy, m_busy)) / qreal(all - m_all), 100.);
        m_all = all, m_busy = busy;
    }
    if (QFile f(u"/proc/meminfo"_s); f.open(QFile::ReadOnly)) {
        qreal total = 0, free = 0;
        for (const auto &line : f.read(400).split('\n')) {
            if (line.startsWith("MemTotal:"))
                total = line.mid(9).trimmed().split(' ')[0].toDouble();
            else if (line.startsWith("MemAvailable:"))
                free = line.mid(13).trimmed().split(' ')[0].toDouble();
        }
        m_memory = total > 0 ? 100 * (total - free) / total : 0;
    }
    Q_EMIT changed();
}

PictureFolder::PictureFolder(QObject *parent) : QObject(parent)
{
    m_later.setSingleShot(true);
    connect(&m_later, &QTimer::timeout, this, &PictureFolder::refresh);
    m_later.start(0);
}
void PictureFolder::setFolder(const QString &f)
{
    if (f == m_folder)
        return;
    m_folder = f;
    Q_EMIT folderChanged();
    m_later.start(0);
}
void PictureFolder::setRecursive(bool on)
{
    if (on == m_recursive)
        return;
    m_recursive = on;
    Q_EMIT recursiveChanged();
    m_later.start(0);
}
void PictureFolder::refresh()
{
    const auto folder = m_folder.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) : m_folder;
    // a big folder takes a while: another thread looks
    QThreadPool::globalInstance()->start([me = QPointer(this), folder, recursive = m_recursive, turn = ++m_turn] {
        QStringList found;
        QDirIterator i(folder, {u"*.jpg"_s, u"*.jpeg"_s, u"*.png"_s, u"*.webp"_s, u"*.bmp"_s, u"*.gif"_s, u"*.avif"_s, u"*.heic"_s, u"*.tif"_s, u"*.tiff"_s}, QDir::Files | QDir::Readable,
                       recursive ? QDirIterator::Subdirectories : QDirIterator::NoIteratorFlags);
        while (i.hasNext() && found.size() < 5000)
            found << i.next();
        found.sort(Qt::CaseInsensitive);
        QList<QUrl> urls;
        for (const auto &f : std::as_const(found))
            urls << QUrl::fromLocalFile(f);
        QMetaObject::invokeMethod(qApp, [me, turn, urls] {
            if (!me || me->m_turn != turn || me->m_files == urls)
                return;
            me->m_files = urls;
            Q_EMIT me->filesChanged();
        });
    });
}
void PictureFolder::choose(QObject *window)
{
    auto *d = new QFileDialog(nullptr, u"Choose a folder with pictures"_s, m_folder.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) : m_folder);
    d->setAttribute(Qt::WA_DeleteOnClose);
    d->setFileMode(QFileDialog::Directory);
    d->setOption(QFileDialog::ShowDirsOnly);
    if (auto *w = qobject_cast<QWindow *>(window); w && d->winId())
        d->windowHandle()->setTransientParent(w);
    connect(d, &QFileDialog::fileSelected, this, [this](const QString &f) { setFolder(QDir::cleanPath(f)); });
    d->open();
}

FeedReader::FeedReader(QObject *parent) : QObject(parent)
{
    m_net.setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);
    m_later.setSingleShot(true);
    connect(&m_later, &QTimer::timeout, this, &FeedReader::refresh);
}
void FeedReader::setFeeds(const QStringList &l)
{
    if (l == m_feeds)
        return;
    m_feeds = l;
    m_found.clear();
    Q_EMIT feedsChanged();
    Q_EMIT itemsChanged();
    m_later.start(0);
}
void FeedReader::setLimit(int n)
{
    if (n == m_limit)
        return;
    m_limit = n;
    Q_EMIT limitChanged();
    Q_EMIT itemsChanged();
}
QVariantList FeedReader::items() const
{
    QList<Headline> all;
    for (const auto &l : m_found)
        all << l;
    std::stable_sort(all.begin(), all.end(), [](const Headline &a, const Headline &b) { return a.date > b.date; });
    QVariantList l;
    for (const auto &h : std::as_const(all)) {
        if (l.size() >= m_limit)
            break;
        l << QVariantMap{{u"title"_s, h.title}, {u"link"_s, h.link}, {u"source"_s, h.source}, {u"text"_s, h.text}, {u"date"_s, h.date}};
    }
    return l;
}
void FeedReader::refresh()
{
    for (auto *r : std::exchange(m_waiting, {}))
        r->abort();
    for (const auto &feed : std::as_const(m_feeds)) {
        const QUrl url(feed);
        if (url.scheme() != "https"_L1 && url.scheme() != "http"_L1)
            continue;
        QNetworkRequest q(url);
        q.setTransferTimeout(20000);
        q.setHeader(QNetworkRequest::UserAgentHeader, u"Mozilla/5.0 (X11; Linux) Lin09-Headlines/1.0"_s);
        auto *r = m_net.get(q);
        m_waiting << r;
        connect(r, &QNetworkReply::downloadProgress, r, [r](qint64 got) {
            if (got > 8 << 20) // no feed is that long
                r->abort();
        });
        connect(r, &QNetworkReply::finished, this, [this, r, feed] {
            r->deleteLater();
            if (!m_waiting.removeOne(r))
                return;
            if (r->error() == QNetworkReply::NoError)
                if (const auto l = read(r->readAll()); !l.isEmpty())
                    m_found[feed] = l;
            if (m_waiting.isEmpty()) {
                m_failed = m_found.isEmpty();
                Q_EMIT loadingChanged();
            }
            Q_EMIT itemsChanged();
        });
    }
    m_failed = m_waiting.isEmpty() && !m_feeds.isEmpty();
    Q_EMIT loadingChanged();
}
QList<FeedReader::Headline> FeedReader::read(const QByteArray &data)
{
    const auto plain = [](const QString &html, int longest) {
        auto s = QTextDocumentFragment::fromHtml(html.left(20000)).toPlainText().remove(QChar::ObjectReplacementCharacter).simplified();
        return s.size() > longest ? s.left(longest).section(' ', 0, -2) + u"…"_s : s;
    };
    const auto when = [](const QString &s) {
        auto d = QDateTime::fromString(s, Qt::ISODate);
        if (!d.isValid()) {
            static const QRegularExpression zone(u" (GMT|UTC|UT|Z)$"_s);
            d = QDateTime::fromString(QString(s).replace(zone, u" +0000"_s), Qt::RFC2822Date);
        }
        return d.toLocalTime();
    };
    QList<Headline> l;
    Headline h;
    QString source;
    bool inside = false;
    QXmlStreamReader x(data);
    while (!x.atEnd()) {
        x.readNext();
        const auto name = x.name();
        if (x.isEndElement() && inside && (name == "item"_L1 || name == "entry"_L1)) {
            inside = false;
            h.source = source;
            if (!h.title.isEmpty())
                l << h;
            continue;
        }
        if (!x.isStartElement() || x.prefix() == "media"_L1 || x.prefix() == "itunes"_L1)
            continue;
        const auto text = [&x] { return x.readElementText(QXmlStreamReader::IncludeChildElements).trimmed(); };
        if (name == "item"_L1 || name == "entry"_L1)
            inside = true, h = {};
        else if (name == "title"_L1) {
            auto &t = inside ? h.title : source;
            const auto s = plain(text(), 300);
            if (t.isEmpty())
                t = s;
        } else if (!inside)
            continue;
        else if (name == "link"_L1) {
            const auto a = x.attributes();
            const auto rel = a.value("rel"_L1);
            const auto to = a.hasAttribute("href"_L1) ? (rel.isEmpty() || rel == "alternate"_L1 ? a.value("href"_L1).toString() : QString()) : text();
            if (const QUrl u(to); h.link.isEmpty() && (u.scheme() == "https"_L1 || u.scheme() == "http"_L1))
                h.link = u.toString();
        } else if (name == "pubDate"_L1 || name == "date"_L1 || name == "published"_L1 || name == "updated"_L1) {
            const auto d = when(text());
            if (!h.date.isValid())
                h.date = d;
        } else if (name == "description"_L1 || name == "summary"_L1 || name == "encoded"_L1 || name == "content"_L1) {
            const auto s = plain(text(), 700);
            if (h.text.isEmpty())
                h.text = s;
        }
    }
    return l;
}
#include "moc_gadgetdata.cpp"
