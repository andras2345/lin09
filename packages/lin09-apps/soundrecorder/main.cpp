// SPDX-License-Identifier: GPL-2.0-or-later
// Sound Recorder: one button, the time and the loudness
#include "dialogs.h"
#include "look.h"
#include "system.h"
#include "widgets.h"
#include "window.h"
#include <KConfigGroup>
#include <QAudioDevice>
#include <QAudioSource>
#include <QCloseEvent>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QMediaDevices>
#include <QPainter>
#include <QProgressDialog>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QTimer>
#include <QToolButton>
#include <cmath>

using namespace Lin09;

/// The green bar that jumps with the sound
class Meter : public QWidget
{
public:
    Meter() { setMinimumSize(110, 14), setMaximumHeight(16); }
    void set(qreal level) ///< 0 to 1
    {
        m_level = qMax(level, m_level * .82);
        if (level >= m_peak)
            m_peak = level, m_hold = 14;
        else if (--m_hold < 0)
            m_peak = qMax(0., m_peak - .03);
        update();
    }
    void clear() { m_level = m_peak = 0, update(); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        Look::dark = isDark(this);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r = QRectF(rect()).adjusted(.5, .5, -.5, -.5);
        p.setPen(Look::c(0x9aa6b4));
        p.setBrush(Look::c(0xe6eaef));
        p.drawRoundedRect(r, 2, 2);
        const QRectF in = r.adjusted(2, 2, -2, -2);
        const int parts = int(in.width() / 6);
        for (int i = 0; i < parts; ++i) {
            const qreal at = (i + 1.) / parts;
            const bool on = m_level >= at - .5 / parts, peak = m_peak > .02 && std::abs(m_peak - at) < .5 / parts;
            const QColor c = at > .92 ? QColor(0xe03a2a) : at > .78 ? QColor(0xf0c020) : QColor(0x2fb84a);
            QLinearGradient g(0, in.top(), 0, in.bottom());
            g.setColorAt(0, c.lighter(150)), g.setColorAt(.5, c), g.setColorAt(1, c.darker(115));
            p.setOpacity(on || peak ? 1 : .12);
            p.fillRect(QRectF(in.x() + i * in.width() / parts, in.y(), in.width() / parts - 1.4, in.height()), g);
        }
    }

private:
    qreal m_level = 0, m_peak = 0;
    int m_hold = 0;
};

/// A red dot or a blue square in a frame
class RecordButton : public QToolButton
{
public:
    RecordButton()
    {
        setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        setAutoRaise(true);
        setIconSize({18, 18});
        show(false, false);
    }
    void show(bool recording, bool more)
    {
        QPixmap x(QSize(18, 18) * devicePixelRatio());
        x.setDevicePixelRatio(devicePixelRatio());
        x.fill(Qt::transparent);
        QPainter p(&x);
        p.setRenderHint(QPainter::Antialiasing);
        const QColor c = recording ? QColor(0x2f6fd0) : QColor(0xe0261c);
        QRadialGradient g(QPointF(7, 6), 11);
        g.setColorAt(0, c.lighter(170)), g.setColorAt(.6, c), g.setColorAt(1, c.darker(140));
        p.setPen(QPen(c.darker(160), .8));
        p.setBrush(g);
        recording ? p.drawRoundedRect(QRectF(3, 3, 12, 12), 1.5, 1.5) : p.drawEllipse(QPointF(9, 9), 6.4, 6.4);
        p.end();
        setIcon(x);
        setText(recording ? "&Stop Recording" : more ? "Re&sume Recording" : "&Start Recording");
        setShortcut(recording || !more ? QKeySequence("Alt+S") : QKeySequence("Alt+S"));
    }
};

class Recorder : public Window
{
public:
    Recorder()
    {
        auto *w = new QWidget;
        auto *h = new QHBoxLayout(w);
        h->setContentsMargins(10, 9, 8, 9);
        h->setSpacing(10);
        m_button = new RecordButton;
        m_time = new QLabel;
        m_time->setMinimumWidth(m_time->fontMetrics().horizontalAdvance("0:00:00 "));
        m_meter = new Meter;
        auto *more = new QToolButton;
        more->setAutoRaise(true);
        more->setIcon(icon("audio-input-microphone"));
        more->setToolTip("Choose the microphone and its loudness");
        connect(more, &QToolButton::clicked, this, [] { run("lin09-controlpanel", {"sound/1"}); });
        auto *q = new QToolButton;
        q->setAutoRaise(true);
        q->setIcon(icon("help-contents", "help-browser"));
        q->setToolTip("Help");
        q->setShortcut(Qt::Key_F1);
        connect(q, &QToolButton::clicked, this, [] { help("soundrecorder"); });
        h->addWidget(m_button), h->addWidget(m_time), h->addWidget(m_meter, 1), h->addWidget(more), h->addWidget(q);
        setCentralWidget(w);
        connect(m_button, &QToolButton::clicked, this, [this] { m_source ? stop(true) : start(); });
        setWindowTitle("Sound Recorder");
        setFixedSize(QSize(qMax(460, sizeHint().width()), sizeHint().height()));
        showTime();
    }

protected:
    void closeEvent(QCloseEvent *e) override
    {
        if (m_source)
            stop(false);
        if (m_raw.isOpen() && m_raw.size() > 0) {
            const auto s = askSave(this, "the recording");
            if (s == Save::Cancel || (s == Save::Save && !save()))
                return e->ignore();
        }
        Window::closeEvent(e);
    }

private:
    static constexpr int Rate = 48000, Frame = 4; // 16 bits, two channels
    void start()
    {
        const auto device = QMediaDevices::defaultAudioInput();
        if (device.isNull()) {
            if (ask(this, "Sound Recorder", "Lin09 can't find a microphone", "Connect a microphone, or choose one in the sound settings.", {"Sound settings", "Close"}, 1, icon("dialog-warning")) == 0)
                run("lin09-controlpanel", {"sound/1"});
            return;
        }
        if (!m_raw.isOpen() && !m_raw.open())
            return error(this, "Sound Recorder", "The recording could not be started", m_raw.errorString());
        m_raw.seek(m_raw.size());
        QAudioFormat f;
        f.setSampleRate(Rate), f.setChannelCount(2), f.setSampleFormat(QAudioFormat::Int16);
        m_source = new QAudioSource(device, f, this);
        auto *in = m_source->start();
        if (!in || m_source->error() != QAudio::NoError) {
            delete std::exchange(m_source, nullptr);
            return error(this, "Sound Recorder", "The recording could not be started", "The microphone does not answer. Another program may be using it.");
        }
        connect(in, &QIODevice::readyRead, this, [this, in] {
            const auto a = in->readAll();
            m_raw.write(a);
            int most = 0;
            const auto *s = reinterpret_cast<const qint16 *>(a.constData());
            for (int i = 0; i < a.size() / 2; ++i)
                most = qMax(most, qAbs(int(s[i])));
            // in decibels, from -60 to 0
            m_meter->set(most ? qBound(0., 1 + 20 * std::log10(most / 32768.) / 60, 1.) : 0);
            showTime();
        });
        m_button->show(true, false);
    }
    void stop(bool ask)
    {
        m_source->stop();
        m_source->deleteLater();
        m_source = nullptr;
        m_meter->clear();
        m_raw.flush();
        m_button->show(false, true);
        if (ask && m_raw.size() > 0)
            save();
    }
    bool save()
    {
        static const QList<std::pair<QString, QStringList>> kinds{{"ogg", {"-c:a", "libvorbis", "-q:a", "5"}}, {"flac", {"-c:a", "flac"}}, {"mp3", {"-c:a", "libmp3lame", "-q:a", "2"}}, {"wav", {"-c:a", "pcm_s16le"}}};
        const auto dir = App::config().readPathEntry("Folder", QStandardPaths::writableLocation(QStandardPaths::MusicLocation));
        QString name = "Untitled";
        for (int i = 2; QFile::exists(dir + '/' + name + ".ogg"); ++i)
            name = QString("Untitled (%1)").arg(i);
        QString filter;
        auto file = QFileDialog::getSaveFileName(this, "Save As", dir + '/' + name + ".ogg", "Ogg Vorbis audio (*.ogg);;FLAC audio without loss (*.flac);;MP3 audio (*.mp3);;WAV audio (*.wav)", &filter);
        if (file.isEmpty())
            return false;
        const auto ending = filter.section("(*.", 1).chopped(1);
        QStringList how;
        for (const auto &[e, args] : kinds)
            if (file.endsWith('.' + e, Qt::CaseInsensitive))
                how = args;
        if (how.isEmpty()) {
            file += '.' + (ending.isEmpty() ? "ogg" : ending);
            for (const auto &[e, args] : kinds)
                if (file.endsWith('.' + e))
                    how = args;
        }
        App::config().writePathEntry("Folder", QFileInfo(file).path());
        QString trouble;
        bool done = false;
        QEventLoop wait;
        runLater(this, "ffmpeg", QStringList{"-nostdin", "-hide_banner", "-loglevel", "error", "-y", "-f", "s16le", "-ar", QString::number(Rate), "-ac", "2", "-i", m_raw.fileName()} + how + QStringList{file}, [&](int code, const QString &out) {
            done = !code, trouble = out;
            wait.quit();
        });
        m_button->setEnabled(false);
        QApplication::setOverrideCursor(Qt::WaitCursor);
        wait.exec(QEventLoop::ExcludeUserInputEvents);
        QApplication::restoreOverrideCursor();
        m_button->setEnabled(true);
        if (!done) {
            error(this, "Sound Recorder", "The recording could not be saved", trouble);
            return false;
        }
        m_raw.resize(0), m_raw.seek(0);
        m_button->show(false, false);
        showTime();
        return true;
    }
    void showTime()
    {
        const int s = m_raw.isOpen() ? m_raw.size() / (Rate * Frame) : 0;
        m_time->setText(QString("%1:%2:%3").arg(s / 3600).arg(s / 60 % 60, 2, 10, QChar('0')).arg(s % 60, 2, 10, QChar('0')));
    }
    RecordButton *m_button;
    QLabel *m_time;
    Meter *m_meter;
    QTemporaryFile m_raw{"/var/tmp/lin09-recording-XXXXXX.raw"}; // not /tmp, which is in the memory
    QAudioSource *m_source = nullptr;
};

int main(int argc, char **argv)
{
    App app(argc, argv, {"soundrecorder", "Sound Recorder", "Records what the microphone hears.", true});
    auto *w = new Recorder;
    QObject::connect(&app, &App::started, w, [w] { w->showNormal(), w->raise(), w->activateWindow(); });
    w->show();
    return app.exec();
}
