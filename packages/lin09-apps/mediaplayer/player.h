// SPDX-License-Identifier: GPL-2.0-or-later
// Plays a list of songs and videos
#pragma once
#include "library.h"
#include <QMediaPlayer>
#include <QRandomGenerator>
#include <functional>

class QAudioBufferOutput;
class QAudioOutput;

class Player : public QObject
{
    Q_OBJECT
public:
    static Player *self();
    QMediaPlayer *media() const { return m_media; }
    QAudioBufferOutput *samples(); ///< for the visualizations; made when they are used

    const QList<Track> &list() const { return m_list; }
    int at() const { return m_at; }
    Track current() const { return m_list.value(m_at); }
    void setList(const QList<Track> &l, int at = 0, const QString &name = {});
    void restore(const QList<Track> &l, int at, qint64 position); ///< the list of last time, without playing
    void add(const QList<Track> &l, int where = -1);
    void remove(QList<int> rows);
    void move(const QList<int> &rows, int to);
    void sort(const std::function<bool(const Track &, const Track &)> &less);
    void clear();
    void changedTrack(const Track &t); ///< stars or names are different now
    QString name;        ///< of the saved playlist; empty for an unsaved one
    bool dirty = false;  ///< changed since it was saved

    void play(int i);
    void play();
    void pause();
    void toggle();
    void stop();
    void next();
    void previous();
    bool canNext() const;
    void seek(qint64 ms);
    bool playing() const { return m_media->playbackState() == QMediaPlayer::PlayingState; }
    bool stopped() const { return m_media->playbackState() == QMediaPlayer::StoppedState; }
    qint64 position() const { return m_media->position(); }
    qint64 duration() const { return m_media->duration() > 0 ? m_media->duration() : current().seconds * 1000LL; }
    bool isVideo() const { return m_media->hasVideo() || (m_media->mediaStatus() < QMediaPlayer::LoadedMedia && current().kind == Track::Video); }

    bool shuffle() const { return m_shuffle; }
    void setShuffle(bool on);
    bool repeat() const { return m_repeat; }
    void setRepeat(bool on);
    int volume() const { return m_volume; } ///< 0 to 100, as the ear hears it
    void setVolume(int v);
    bool muted() const { return m_muted; }
    void setMuted(bool on);
    qreal rate() const { return m_media->playbackRate(); }
    void setRate(qreal r);

Q_SIGNALS:
    void listChanged();
    void currentChanged();
    void stateChanged();
    void positionChanged(qint64 ms);
    void modeChanged(); ///< shuffle, repeat, rate
    void volumeChanged();
    void jumped(qint64 ms);
    /// A file can't be played. @p format: it was found, so its format is the reason. @p skipped: the player goes on with the next one
    void failed(const Track &track, const QString &why, bool format, bool skipped);

private:
    Player();
    void load(int i);
    void ended();
    void newOrder();
    void applyVolume();
    int following(int by) const;
    QMediaPlayer *m_media;
    QAudioOutput *m_out;
    QAudioBufferOutput *m_samples = nullptr;
    QList<Track> m_list;
    QList<int> m_order; ///< for shuffle
    int m_at = -1, m_volume = 80, m_errors = 0;
    qint64 m_startAt = 0;
    bool m_shuffle = false, m_repeat = false, m_muted = false, m_counted = false;
};

void startRemote(QObject *window); ///< keys on the keyboard, the taskbar and other programs can control the player (MPRIS)
