// SPDX-License-Identifier: GPL-2.0-or-later
// Media keys, the buttons in the taskbar and other programs reach the player over D-Bus (MPRIS)
#include "app.h"
#include "player.h"
#include <QDBusAbstractAdaptor>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QTimer>
#include <QWidget>

using namespace Lin09;

class RootAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2")
    Q_PROPERTY(bool CanQuit READ yes)
    Q_PROPERTY(bool CanRaise READ yes)
    Q_PROPERTY(bool HasTrackList READ no)
    Q_PROPERTY(QString Identity READ name)
    Q_PROPERTY(QString DesktopEntry READ entry)
    Q_PROPERTY(QStringList SupportedUriSchemes READ schemes)
    Q_PROPERTY(QStringList SupportedMimeTypes READ types)
public:
    explicit RootAdaptor(QObject *parent) : QDBusAbstractAdaptor(parent) {}
    bool yes() const { return true; }
    bool no() const { return false; }
    QString name() const { return App::self()->info().name; }
    QString entry() const { return "org.lin09.mediaplayer"; }
    QStringList schemes() const { return {"file", "http", "https"}; }
    QStringList types() const { return {"audio/mpeg", "audio/ogg", "audio/flac", "audio/mp4", "audio/x-wav", "video/mp4", "video/webm", "video/x-matroska"}; }
public Q_SLOTS:
    void Raise()
    {
        auto *w = static_cast<QWidget *>(parent()->property("window").value<QObject *>());
        w->show(), w->raise(), w->activateWindow();
    }
    void Quit() { static_cast<QWidget *>(parent()->property("window").value<QObject *>())->close(); }
};

class PlayerAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2.Player")
    Q_PROPERTY(QString PlaybackStatus READ status)
    Q_PROPERTY(QString LoopStatus READ loop WRITE setLoop)
    Q_PROPERTY(double Rate READ rate WRITE setRate)
    Q_PROPERTY(bool Shuffle READ shuffle WRITE setShuffle)
    Q_PROPERTY(QVariantMap Metadata READ metadata)
    Q_PROPERTY(double Volume READ volume WRITE setVolume)
    Q_PROPERTY(qlonglong Position READ position)
    Q_PROPERTY(double MinimumRate READ minRate)
    Q_PROPERTY(double MaximumRate READ maxRate)
    Q_PROPERTY(bool CanGoNext READ canNext)
    Q_PROPERTY(bool CanGoPrevious READ canPlay)
    Q_PROPERTY(bool CanPlay READ canPlay)
    Q_PROPERTY(bool CanPause READ canPlay)
    Q_PROPERTY(bool CanSeek READ canPlay)
    Q_PROPERTY(bool CanControl READ yes)
public:
    explicit PlayerAdaptor(QObject *parent) : QDBusAbstractAdaptor(parent)
    {
        m_later.setSingleShot(true);
        m_later.setInterval(40);
        connect(&m_later, &QTimer::timeout, this, &PlayerAdaptor::tell);
        auto *p = Player::self();
        for (auto s : {&Player::stateChanged, &Player::currentChanged, &Player::listChanged, &Player::modeChanged, &Player::volumeChanged})
            connect(p, s, &m_later, qOverload<>(&QTimer::start));
        connect(p, &Player::jumped, this, [this](qint64 ms) { Q_EMIT Seeked(ms * 1000); });
        connect(Library::self(), &Library::coversChanged, &m_later, qOverload<>(&QTimer::start));
    }
    bool yes() const { return true; }
    QString status() const { return Player::self()->playing() ? "Playing" : Player::self()->stopped() ? "Stopped" : "Paused"; }
    QString loop() const { return Player::self()->repeat() ? "Playlist" : "None"; }
    void setLoop(const QString &s) { Player::self()->setRepeat(s != "None"); }
    double rate() const { return Player::self()->rate(); }
    void setRate(double r) { Player::self()->setRate(qBound(.5, r, 2.0)); }
    bool shuffle() const { return Player::self()->shuffle(); }
    void setShuffle(bool on) { Player::self()->setShuffle(on); }
    double volume() const { return Player::self()->volume() / 100.0; }
    void setVolume(double v) { Player::self()->setVolume(qRound(v * 100)); }
    qlonglong position() const { return Player::self()->position() * 1000; }
    double minRate() const { return .5; }
    double maxRate() const { return 2; }
    bool canNext() const { return Player::self()->canNext(); }
    bool canPlay() const { return !Player::self()->list().isEmpty(); }
    QVariantMap metadata() const
    {
        const auto t = Player::self()->current();
        if (!t.exists())
            return {{"mpris:trackid", QVariant::fromValue(QDBusObjectPath("/org/mpris/MediaPlayer2/TrackList/NoTrack"))}};
        QVariantMap m{{"mpris:trackid", QVariant::fromValue(track())}, {"mpris:length", qlonglong(Player::self()->duration() * 1000)}, {"xesam:title", t.title}, {"xesam:url", t.url().toString()}};
        if (t.kind == Track::Music)
            m["xesam:artist"] = QStringList{t.artist}, m["xesam:album"] = t.album;
        if (const auto c = Library::self()->coverFile(t); !c.isEmpty())
            m["mpris:artUrl"] = QUrl::fromLocalFile(c).toString();
        return m;
    }
    QDBusObjectPath track() const { return QDBusObjectPath("/org/lin09/mediaplayer/track/" + QString::number(Player::self()->at())); }
public Q_SLOTS:
    void Next() { Player::self()->next(); }
    void Previous() { Player::self()->previous(); }
    void Pause() { Player::self()->pause(); }
    void PlayPause() { Player::self()->toggle(); }
    void Stop() { Player::self()->stop(); }
    void Play() { Player::self()->play(); }
    void Seek(qlonglong us) { Player::self()->seek(Player::self()->position() + us / 1000); }
    void SetPosition(const QDBusObjectPath &id, qlonglong us)
    {
        if (id == track())
            Player::self()->seek(us / 1000);
    }
    void OpenUri(const QString &u)
    {
        const QUrl url(u);
        Player::self()->setList({Library::self()->track(url.isLocalFile() ? url.toLocalFile() : u)});
    }
Q_SIGNALS:
    void Seeked(qlonglong Position);

private:
    void tell()
    {
        auto m = QDBusMessage::createSignal("/org/mpris/MediaPlayer2", "org.freedesktop.DBus.Properties", "PropertiesChanged");
        m << "org.mpris.MediaPlayer2.Player"
          << QVariantMap{{"PlaybackStatus", status()}, {"LoopStatus", loop()}, {"Rate", rate()}, {"Shuffle", shuffle()}, {"Metadata", metadata()}, {"Volume", volume()}, {"CanGoNext", canNext()}, {"CanGoPrevious", canPlay()}, {"CanPlay", canPlay()}, {"CanPause", canPlay()}, {"CanSeek", canPlay()}}
          << QStringList();
        QDBusConnection::sessionBus().send(m);
    }
    QTimer m_later;
};

void startRemote(QObject *window)
{
    auto *o = new QObject(window);
    o->setProperty("window", QVariant::fromValue(window));
    new RootAdaptor(o);
    new PlayerAdaptor(o);
    auto bus = QDBusConnection::sessionBus();
    bus.registerObject("/org/mpris/MediaPlayer2", o);
    bus.registerService("org.mpris.MediaPlayer2.lin09mediaplayer");
}
#include "mpris.moc"
