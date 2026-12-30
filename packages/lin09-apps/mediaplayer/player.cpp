// SPDX-License-Identifier: GPL-2.0-or-later
#include "player.h"
#include "app.h"
#include <QAudioBufferOutput>
#include <QAudioDevice>
#include <QAudioOutput>
#include <QFileInfo>
#include <QMediaDevices>
#include <QTimer>

using namespace Lin09;

Player *Player::self()
{
    static auto *p = new Player;
    return p;
}

Player::Player() : QObject(qApp), m_media(new QMediaPlayer(this)), m_out(new QAudioOutput(this))
{
    const auto g = App::config("Player");
    m_volume = qBound(0, g.readEntry("Volume", 80), 100);
    m_shuffle = g.readEntry("Shuffle", false), m_repeat = g.readEntry("Repeat", false);
    m_media->setAudioOutput(m_out);
    m_media->setPitchCompensation(true);
    applyVolume();
    // headphones were plugged in: go on there
    auto *devices = new QMediaDevices(this);
    connect(devices, &QMediaDevices::audioOutputsChanged, this, [this] { m_out->setDevice(QMediaDevices::defaultAudioOutput()); });
    connect(m_media, &QMediaPlayer::playbackStateChanged, this, &Player::stateChanged);
    connect(m_media, &QMediaPlayer::hasVideoChanged, this, &Player::currentChanged);
    connect(m_media, &QMediaPlayer::durationChanged, this, [this](qint64 ms) {
        if (m_at >= 0 && m_at < m_list.size() && ms > 0 && m_list[m_at].seconds != qRound(ms / 1000.0)) {
            m_list[m_at].seconds = qRound(ms / 1000.0);
            Q_EMIT listChanged();
        }
        Q_EMIT positionChanged(m_media->position());
    });
    connect(m_media, &QMediaPlayer::positionChanged, this, [this](qint64 ms) {
        if (!m_counted && ms > qMin<qint64>(30000, duration() / 2) && duration() > 0) // heard, not only skipped over
            m_counted = true, Library::self()->countPlay(current().file);
        Q_EMIT positionChanged(ms);
    });
    connect(m_media, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus s) {
        if (s == QMediaPlayer::LoadedMedia || s == QMediaPlayer::BufferedMedia) {
            m_errors = 0;
            if (m_startAt)
                m_media->setPosition(std::exchange(m_startAt, 0));
        } else if (s == QMediaPlayer::EndOfMedia)
            QTimer::singleShot(0, this, &Player::ended);
    });
    connect(m_media, &QMediaPlayer::errorOccurred, this, [this](QMediaPlayer::Error e, const QString &text) {
        if (e == QMediaPlayer::NoError)
            return;
        const auto t = current();
        const auto why = !t.local() ? "The Internet address can't be reached, or there is nothing to play at it."
            : !QFileInfo::exists(t.file) ? QStringLiteral("The file is no longer there. It may have been moved or deleted.")
                                         : "The player doesn't know the format of this file, or the file is damaged." + (text.isEmpty() ? QString() : "<br><br>" + text.toHtmlEscaped());
        // go on with the next one, but not for ever
        const bool goesOn = ++m_errors < m_list.size() && canNext();
        if (goesOn) {
            QTimer::singleShot(0, this, &Player::ended);
        } else {
            m_errors = 0;
            QTimer::singleShot(0, m_media, &QMediaPlayer::stop); // it would try again and again
        }
        Q_EMIT failed(t, why, e == QMediaPlayer::FormatError, goesOn);
    });
}

QAudioBufferOutput *Player::samples()
{
    if (!m_samples) {
        m_samples = new QAudioBufferOutput(this);
        m_media->setAudioBufferOutput(m_samples);
    }
    return m_samples;
}

void Player::newOrder()
{
    m_order.clear();
    if (!m_shuffle)
        return;
    for (int i = 0; i < m_list.size(); ++i)
        m_order << i;
    std::shuffle(m_order.begin(), m_order.end(), *QRandomGenerator::global());
    if (m_at >= 0) { // what is playing comes first
        m_order.removeOne(m_at);
        m_order.prepend(m_at);
    }
}

int Player::following(int by) const
{
    if (m_list.isEmpty())
        return -1;
    int i = m_shuffle ? m_order.indexOf(m_at) : m_at;
    i += by;
    if (m_repeat)
        i = (i + m_list.size()) % m_list.size();
    if (i < 0 || i >= m_list.size())
        return -1;
    return m_shuffle ? m_order[i] : i;
}

void Player::setList(const QList<Track> &l, int at, const QString &n)
{
    if (at < 0 && m_shuffle && !l.isEmpty())
        at = QRandomGenerator::global()->bounded(l.size());
    m_list = l, m_at = l.isEmpty() ? -1 : qBound(0, at, l.size() - 1), name = n, dirty = false, m_errors = 0;
    newOrder();
    Q_EMIT listChanged();
    l.isEmpty() ? stop() : play(m_at);
}

void Player::restore(const QList<Track> &l, int at, qint64 position)
{
    m_list = l;
    m_at = at >= 0 && at < l.size() ? at : -1;
    newOrder();
    Q_EMIT listChanged();
    if (m_at >= 0) {
        load(m_at);
        m_startAt = position;
    }
}

void Player::add(const QList<Track> &l, int where)
{
    if (where < 0 || where > m_list.size())
        where = m_list.size();
    for (int i = 0; i < l.size(); ++i)
        m_list.insert(where + i, l[i]);
    if (m_at >= where)
        m_at += l.size();
    dirty = true;
    newOrder();
    Q_EMIT listChanged();
}

void Player::remove(QList<int> rows)
{
    std::sort(rows.begin(), rows.end(), std::greater<int>());
    bool gone = false;
    for (const int r : std::as_const(rows)) {
        if (r < 0 || r >= m_list.size())
            continue;
        m_list.removeAt(r);
        if (r < m_at)
            --m_at;
        else if (r == m_at)
            gone = true;
    }
    dirty = true;
    if (gone)
        m_at = m_list.isEmpty() ? -1 : qMin(m_at, m_list.size() - 1);
    newOrder(); // before anyone hears of the change and asks what comes next
    if (gone) {
        const bool was = playing();
        if (m_at < 0) {
            m_media->stop();
            m_media->setSource({});
        } else
            was ? play(m_at) : load(m_at);
        Q_EMIT currentChanged();
    }
    Q_EMIT listChanged();
}

void Player::move(const QList<int> &rows, int to)
{
    const int was = m_at;
    QList<QPair<int, Track>> l;
    for (int i = 0; i < m_list.size(); ++i)
        l << qMakePair(i, m_list[i]);
    QList<QPair<int, Track>> part, rest;
    int before = 0;
    for (const auto &x : std::as_const(l))
        if (rows.contains(x.first)) {
            part << x;
            before += x.first < to;
        } else
            rest << x;
    to = qBound(0, to - before, int(rest.size()));
    for (int i = 0; i < part.size(); ++i)
        rest.insert(to + i, part[i]);
    m_list.clear();
    for (int i = 0; i < rest.size(); ++i) {
        m_list << rest[i].second;
        if (rest[i].first == was)
            m_at = i;
    }
    dirty = true;
    newOrder();
    Q_EMIT listChanged();
}

void Player::sort(const std::function<bool(const Track &, const Track &)> &less)
{
    QList<QPair<int, Track>> l;
    for (int i = 0; i < m_list.size(); ++i)
        l << qMakePair(i, m_list[i]);
    std::stable_sort(l.begin(), l.end(), [&](const auto &a, const auto &b) { return less(a.second, b.second); });
    const int was = m_at;
    for (int i = 0; i < l.size(); ++i) {
        m_list[i] = l[i].second;
        if (l[i].first == was)
            m_at = i;
    }
    dirty = true;
    newOrder();
    Q_EMIT listChanged();
}

void Player::clear()
{
    m_media->stop();
    m_media->setSource({});
    m_list.clear(), m_order.clear(), m_at = -1, name.clear(), dirty = false;
    Q_EMIT listChanged();
    Q_EMIT currentChanged();
}

void Player::changedTrack(const Track &t)
{
    bool any = false;
    for (auto &x : m_list)
        if (x.file == t.file)
            x = t, any = true;
    if (any) {
        Q_EMIT listChanged();
        Q_EMIT currentChanged();
    }
}

void Player::load(int i)
{
    m_at = i;
    m_counted = false;
    m_startAt = 0;
    m_media->setSource(m_list[i].url());
    Q_EMIT currentChanged();
}

void Player::play(int i)
{
    if (i < 0 || i >= m_list.size())
        return;
    load(i);
    m_media->play();
}

void Player::play()
{
    if (m_at < 0)
        return play(m_shuffle && !m_order.isEmpty() ? m_order.first() : 0);
    m_media->play();
}
void Player::pause() { m_media->pause(); }
void Player::toggle() { playing() ? pause() : play(); }
void Player::stop()
{
    m_media->stop();
    Q_EMIT positionChanged(0);
}

bool Player::canNext() const { return following(1) >= 0; }

void Player::next()
{
    if (const int i = following(1); i >= 0)
        playing() || m_media->mediaStatus() == QMediaPlayer::EndOfMedia || m_media->error() != QMediaPlayer::NoError ? play(i) : load(i);
}

void Player::previous()
{
    const int i = following(-1);
    if (position() > 3000 || i < 0)
        return seek(0);
    playing() ? play(i) : load(i);
}

void Player::ended()
{
    if (const int i = following(1); i >= 0) {
        if (m_shuffle && m_repeat && m_order.indexOf(i) == 0) // once around: another order
            newOrder();
        if (i != m_at)
            return play(i);
        m_counted = false; // the same once more, with the sound track and the subtitles that were chosen
        return m_media->play();
    }
    m_media->stop();
}

void Player::seek(qint64 ms)
{
    m_media->setPosition(qBound<qint64>(0, ms, qMax<qint64>(0, duration() - 200)));
    Q_EMIT jumped(ms);
}

void Player::setShuffle(bool on)
{
    m_shuffle = on;
    newOrder();
    App::config("Player").writeEntry("Shuffle", on);
    Q_EMIT modeChanged();
}
void Player::setRepeat(bool on)
{
    m_repeat = on;
    App::config("Player").writeEntry("Repeat", on);
    Q_EMIT modeChanged();
}
void Player::setRate(qreal r)
{
    m_media->setPlaybackRate(r);
    Q_EMIT modeChanged();
}
void Player::applyVolume()
{
    m_out->setVolume(QAudio::convertVolume(m_volume / 100.0f, QAudio::LogarithmicVolumeScale, QAudio::LinearVolumeScale));
    m_out->setMuted(m_muted);
}
void Player::setVolume(int v)
{
    m_volume = qBound(0, v, 100);
    if (m_volume)
        m_muted = false;
    applyVolume();
    App::config("Player").writeEntry("Volume", m_volume);
    Q_EMIT volumeChanged();
}
void Player::setMuted(bool on)
{
    m_muted = on;
    applyVolume();
    Q_EMIT volumeChanged();
}
