// SPDX-License-Identifier: GPL-2.0-or-later
#include "now.h"
#include "look.h"
#include <KConfigGroup>
#include <QAudioBuffer>
#include <QAudioBufferOutput>
#include <QContextMenuEvent>
#include <QGraphicsOpacityEffect>
#include <QPainter>
#include <QPainterPath>
#include <QQuickItem>
#include <QQuickWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QVideoSink>
#include <QWindow>
#include <complex>

using namespace Lin09;
using Look::c;

// ---------------------------------------------------------------- buttons

VolumeBar::VolumeBar(bool dark, QWidget *parent) : QWidget(parent), m_dark(dark), m_hover(new Hover(this))
{
    setFixedSize(66, 26);
    setToolTip("Volume");
    connect(Player::self(), &Player::volumeChanged, this, qOverload<>(&QWidget::update));
}
void VolumeBar::set(qreal x)
{
    Player::self()->setVolume(qRound((x - 6) * 100 / (width() - 12)));
    setToolTip(QString("Volume: %1%").arg(Player::self()->volume()));
}
void VolumeBar::wheelEvent(QWheelEvent *e) { Player::self()->setVolume(Player::self()->volume() + (e->angleDelta().y() > 0 ? 5 : -5)); }
void VolumeBar::paintEvent(QPaintEvent *)
{
    Look::dark = isDark(this);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const auto *k = Player::self();
    const qreal v = k->muted() ? 0 : k->volume() / 100.0, y = height() / 2. + .5, w = width() - 12;
    QPainterPath wedge;
    wedge.moveTo(6, y + 1.5), wedge.lineTo(6 + w, y - 3.5), wedge.lineTo(6 + w, y + 2.5), wedge.lineTo(6, y + 2.5), wedge.closeSubpath();
    p.fillPath(wedge, m_dark ? QColor(255, 255, 255, 60) : c(0xb4c8df));
    p.save();
    p.setClipRect(QRectF(0, 0, 6 + w * v, height()));
    QLinearGradient g(6, 0, 6 + w, 0);
    g.setColorAt(0, QColor(0x67c3f7)), g.setColorAt(1, QColor(0x1c7bd8));
    p.fillPath(wedge, g);
    p.restore();
    const QPointF m(6 + w * v, y - .5);
    QRadialGradient b(m - QPointF(1, 1.5), 6);
    b.setColorAt(0, QColor(0xffffff)), b.setColorAt(.5, Look::mix(QColor(0xa9d2f5), QColor(0xc9f0ff), m_hover->value())), b.setColorAt(1, QColor(0x2b72c0));
    p.setPen(QPen(QColor(0x1d5296), .8));
    p.setBrush(b);
    p.drawEllipse(m, 4.8, 4.8);
}

Transport::Transport(bool dark, QWidget *parent) : QWidget(parent), m_dark(dark)
{
    auto *k = Player::self();
    m_shuffle = new SignButton(Sign::Shuffle, "Turn shuffle on (Ctrl+H)", dark, this);
    m_repeat = new SignButton(Sign::Repeat, "Turn repeat on (Ctrl+T)", dark, this);
    m_shuffle->setCheckable(true), m_repeat->setCheckable(true);
    m_stop = new SignButton(Sign::Stop, "Stop (Ctrl+S)", dark, this);
    m_back = new SignButton(Sign::Previous, "Previous (press and hold to rewind)", dark, this, 38);
    m_next = new SignButton(Sign::Next, "Next (press and hold to fast-forward)", dark, this, 38);
    m_back->white = m_next->white = true;
    m_play = new RoundButton(Sign::Play, "Play (Ctrl+P)", 46, true, this);
    m_play->setFocusPolicy(Qt::NoFocus);
    m_play->setFixedSize(46, 46);
    m_mute = new SignButton(Sign::Volume, "Mute (F7)", dark, this);
    m_volume = new VolumeBar(dark, this);
    connect(m_shuffle, &SignButton::tapped, k, [k] { k->setShuffle(!k->shuffle()); });
    connect(m_repeat, &SignButton::tapped, k, [k] { k->setRepeat(!k->repeat()); });
    connect(m_stop, &SignButton::tapped, k, &Player::stop);
    connect(m_back, &SignButton::tapped, k, &Player::previous);
    connect(m_next, &SignButton::tapped, k, &Player::next);
    connect(m_back, &SignButton::held, k, [k] { k->seek(k->position() - 3000); });
    connect(m_next, &SignButton::held, k, [k] { k->seek(k->position() + 3000); });
    connect(m_mute, &SignButton::tapped, k, [k] { k->setMuted(!k->muted()); });
    connect(m_play, &QAbstractButton::clicked, k, &Player::toggle);
    for (auto s : {&Player::stateChanged, &Player::currentChanged, &Player::listChanged, &Player::modeChanged, &Player::volumeChanged})
        connect(k, s, this, &Transport::state);
    setFixedHeight(48);
    setFixedWidth(dark ? 236 : 344);
    if (dark)
        m_shuffle->hide(), m_repeat->hide();
    state();
}

void Transport::state()
{
    auto *k = Player::self();
    m_play->setSign(k->playing() ? Sign::Pause : Sign::Play);
    m_play->setToolTip(k->playing() ? "Pause (Ctrl+P)" : "Play (Ctrl+P)");
    m_play->setEnabled(!k->list().isEmpty());
    m_stop->setEnabled(!k->stopped());
    m_back->setEnabled(!k->list().isEmpty()), m_next->setEnabled(k->canNext());
    m_shuffle->setChecked(k->shuffle()), m_repeat->setChecked(k->repeat());
    m_shuffle->setToolTip(k->shuffle() ? "Turn shuffle off (Ctrl+H)" : "Turn shuffle on (Ctrl+H)");
    m_repeat->setToolTip(k->repeat() ? "Turn repeat off (Ctrl+T)" : "Turn repeat on (Ctrl+T)");
    m_mute->setSign(k->muted() ? Sign::Mute : Sign::Volume);
    m_mute->setToolTip(k->muted() ? "Sound (F7)" : "Mute (F7)");
}

void Transport::resizeEvent(QResizeEvent *)
{
    const int y = height() / 2 - 13;
    int x = m_dark ? 6 : 14;
    const auto put = [&](QWidget *w, int gap = 0) {
        w->move(x, w == m_play ? height() / 2 - 23 : y);
        x += w->width() + gap;
    };
    if (!m_dark)
        put(m_shuffle, 2), put(m_repeat, 14);
    put(m_stop, 8), put(m_back, -2), put(m_play, -2), put(m_next, 8), put(m_mute);
    put(m_volume);
    if (m_dark && x > width())
        setFixedWidth(x + 4);
}

void Transport::paintEvent(QPaintEvent *)
{
    Look::dark = isDark(this);
    QPainter p(this);
    const qreal m = height() / 2.;
    if (!m_dark)
        paintCapsule(&p, {1, m - 16, width() - 2., 32}, {m_repeat->geometry().right() + 8.5});
    paintPill(&p, QRectF(m_back->x() - 1, m - 13, m_next->geometry().right() - m_back->x() + 3, 26), m_dark);
}

// ---------------------------------------------------------------- lights

const QList<QPair<QString, QString>> &Visual::kinds()
{
    static const QList<QPair<QString, QString>> l{{"art", "Album art"}, {"aurora", "Aurora"}, {"bars", "Bars"}, {"mist", "Ocean mist"}, {"scope", "Scope"}, {"none", "No visualization"}};
    return l;
}

Visual::Visual(QWidget *parent) : QWidget(parent), m_kind(App::config("Player").readEntry("Visualization", "art")), m_timer(new QTimer(this)), m_wave(2048), m_bars(48), m_peaks(48)
{
    setAttribute(Qt::WA_TransparentForMouseEvents);
    m_timer->setInterval(33);
    connect(m_timer, &QTimer::timeout, this, &Visual::step);
    connect(Player::self(), &Player::stateChanged, this, &Visual::run);
    connect(Player::self(), &Player::currentChanged, this, qOverload<>(&QWidget::update));
    connect(Library::self(), &Library::coversChanged, this, qOverload<>(&QWidget::update));
}

void Visual::setKind(const QString &id)
{
    m_kind = id;
    App::config("Player").writeEntry("Visualization", id);
    m_flow = {};
    run();
    update();
}

void Visual::run()
{
    const bool moves = m_kind != "art" && m_kind != "none" && isVisible() && !Player::self()->isVideo();
    if (moves && !property("listens").toBool()) {
        setProperty("listens", true);
        connect(Player::self()->samples(), &QAudioBufferOutput::audioBufferReceived, this, &Visual::take);
    }
    moves && !Player::self()->stopped() ? m_timer->start() : m_timer->stop();
}

void Visual::take(const QAudioBuffer &b)
{
    if (!isVisible())
        return;
    const auto f = b.format();
    const int ch = qMax(1, f.channelCount()), n = b.frameCount();
    QList<float> mono(n);
    for (int i = 0; i < n; ++i) {
        float v = 0;
        for (int k = 0; k < ch; ++k)
            v += f.normalizedSampleValue(b.constData<char>() + (qsizetype(i) * ch + k) * f.bytesPerSample());
        mono[i] = v / ch;
    }
    m_wave = (m_wave + mono).last(2048);
}

static void fourier(std::complex<float> *a, int n)
{
    for (int i = 1, j = 0; i < n; ++i) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap(a[i], a[j]);
    }
    for (int len = 2; len <= n; len <<= 1) {
        const std::complex<float> w = std::polar(1.f, float(-2 * M_PI / len));
        for (int i = 0; i < n; i += len) {
            std::complex<float> t = 1;
            for (int k = 0; k < len / 2; ++k, t *= w) {
                const auto u = a[i + k], v = a[i + k + len / 2] * t;
                a[i + k] = u + v, a[i + k + len / 2] = u - v;
            }
        }
    }
}

void Visual::step()
{
    const bool on = Player::self()->playing();
    std::vector<std::complex<float>> a(2048);
    for (int i = 0; i < 2048; ++i)
        a[i] = on ? m_wave[i] * float(.5 - .5 * std::cos(2 * M_PI * i / 2047)) : 0.f;
    fourier(a.data(), 2048);
    qreal loud = 0;
    for (int b = 0; b < m_bars.size(); ++b) {
        // equal steps for the ear, from 45 Hz to 15 kHz
        const auto edge = [&](int k) { return 45 * std::pow(15000.0 / 45, qreal(k) / m_bars.size()) * 2048 / 48000; };
        const int from = qMax(1, int(edge(b))), to = qMax(from + 1, int(edge(b + 1)));
        float m = 0;
        for (int i = from; i < qMin(to, 1023); ++i)
            m = qMax(m, std::abs(a[i]));
        const qreal v = qBound(0.0, (20 * std::log10(m / 512 + 1e-6) + 58 + b * .28) / 58, 1.0);
        m_bars[b] = v > m_bars[b] ? m_bars[b] + (v - m_bars[b]) * .7 : qMax(v, m_bars[b] - .035);
        m_peaks[b] = m_bars[b] > m_peaks[b] ? m_bars[b] : m_peaks[b] - .011;
        loud += m_bars[b];
    }
    m_loud += (loud / m_bars.size() - m_loud) * .25;
    m_time += .033;
    if (m_kind == "aurora")
        flow();
    update();
}

/// Lines of light that grow, turn and fade away
void Visual::flow()
{
    const QSize s(qBound(120, width() / 2, 480), qBound(90, height() / 2, 320));
    if (m_flow.size() != s) {
        m_flow = QImage(s, QImage::Format_RGB32);
        m_flow.fill(Qt::black);
    }
    QImage next(s, QImage::Format_RGB32);
    next.fill(Qt::black);
    QPainter p(&next);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    p.save();
    p.translate(s.width() / 2., s.height() / 2.);
    p.rotate(1.1 * std::sin(m_time * .31));
    const qreal z = 1.022 + .02 * m_loud;
    p.scale(z, z);
    p.setOpacity(.945);
    p.drawImage(QPointF(-s.width() / 2., -s.height() / 2.), m_flow);
    p.restore();
    p.setCompositionMode(QPainter::CompositionMode_Plus);
    p.translate(s.width() / 2., s.height() / 2.);
    const qreal r = qMin(s.width(), s.height()) * (.13 + .2 * m_loud);
    for (int k = 0; k < 3; ++k) {
        QPainterPath line;
        const int n = 72;
        for (int i = 0; i <= n; ++i) {
            const qreal w = 2 * M_PI * i / n, band = m_bars[(i % n * 2 + k * 7) % 40];
            const qreal d = r * (1 + .5 * k) * (1 + .55 * band * std::sin(w * (3 + k) + m_time * (1.3 - .4 * k)) + .12 * std::sin(w * 7 - m_time * 2));
            const QPointF q(std::cos(w + m_time * .2 * (k - 1)) * d * 1.25, std::sin(w + m_time * .2 * (k - 1)) * d);
            i ? line.lineTo(q) : line.moveTo(q);
        }
        const QColor color = QColor::fromHsvF(std::fmod(m_time * .021 + k * .16 + .5, 1.0), .82, .35 + .55 * m_loud);
        p.setPen(QPen(color, 1.3 + 1.6 * m_loud));
        p.setBrush(Qt::NoBrush);
        p.drawPath(line);
    }
    p.end();
    m_flow = next;
}

void Visual::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    const QRectF r = rect();
    if (m_kind == "aurora" && !m_flow.isNull()) {
        p.drawImage(r, m_flow);
        return;
    }
    QRadialGradient g(QPointF(r.center().x(), r.height() * .62), qMax(r.width(), r.height()) * .72);
    g.setColorAt(0, QColor(0x14507f)), g.setColorAt(.5, QColor(0x082846)), g.setColorAt(1, QColor(0x01060d));
    p.fillRect(r, g);
    if (m_kind == "none")
        return;
    if (m_kind == "art" || m_kind == "aurora" || (Player::self()->stopped() && m_loud < .02)) {
        const auto t = Player::self()->current();
        const int s = int(qMin(r.width() * .74, r.height() * .62));
        if (s < 24)
            return;
        const auto pic = t.exists() ? Library::self()->cover(t, s, devicePixelRatio()) : Library::general(Track::Music, s, devicePixelRatio());
        const QSizeF z = pic.deviceIndependentSize();
        const QRectF q(r.center().x() - z.width() / 2, r.height() * .47 - z.height() / 2, z.width(), z.height());
        // its mirror image on the floor
        QPixmap mirror(pic.size());
        mirror.fill(Qt::transparent);
        QPainter m(&mirror);
        m.drawPixmap(0, 0, pic.transformed(QTransform::fromScale(1, -1)));
        m.setCompositionMode(QPainter::CompositionMode_DestinationIn);
        QLinearGradient f(0, 0, 0, mirror.height() * .34);
        f.setColorAt(0, QColor(0, 0, 0, 90)), f.setColorAt(1, QColor(0, 0, 0, 0));
        m.fillRect(mirror.rect(), f);
        m.end();
        p.drawPixmap(QRectF(q.left(), q.bottom() + 1.5, q.width(), q.height()), mirror, QRectF(mirror.rect()));
        for (int i = 8; i > 0; i -= 2) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0, 0, 0, 26));
            p.drawRoundedRect(q.adjusted(-i, -i, i, i), i, i);
        }
        p.drawPixmap(q, pic, QRectF(pic.rect()));
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(255, 255, 255, 60), 1));
        p.drawRect(q.adjusted(.5, .5, -.5, -.5));
        return;
    }
    const qreal floor = r.height() * .74, high = r.height() * .6, w = r.width() * .9, x0 = r.width() * .05;
    const int n = m_bars.size();
    if (m_kind == "bars") {
        const qreal one = w / n;
        for (int i = 0; i < n; ++i) {
            const qreal h = qMax(2.0, m_bars[i] * high);
            const QRectF b(x0 + i * one + 1, floor - h, qMax(1.0, one - 2), h);
            QLinearGradient l(0, floor - high, 0, floor);
            l.setColorAt(0, QColor(0xd9fbff)), l.setColorAt(.35, QColor(0x5fd0ff)), l.setColorAt(1, QColor(0x1468c4));
            p.fillRect(b, l);
            p.fillRect(QRectF(b.left(), b.top(), b.width() * .4, b.height()), QColor(255, 255, 255, 46));
            p.fillRect(QRectF(b.left(), floor - qMax(0.0, m_peaks[i]) * high - 4, b.width(), 2), QColor(235, 250, 255, 220));
            QLinearGradient f(0, floor, 0, floor + h * .35);
            f.setColorAt(0, QColor(60, 160, 235, 90)), f.setColorAt(1, QColor(60, 160, 235, 0));
            p.fillRect(QRectF(b.left(), floor + 2, b.width(), h * .35), f);
        }
    } else if (m_kind == "mist") {
        for (int layer = 0; layer < 3; ++layer) {
            QPainterPath a;
            a.moveTo(0, r.height());
            for (int i = 0; i < n; ++i) {
                const qreal v = (m_bars[i] * .5 + m_bars[qMax(0, i - 1)] * .25 + m_bars[qMin(n - 1, i + 1)] * .25) * (1 - layer * .22);
                const QPointF q(r.width() * i / (n - 1), floor + 12 * layer - v * high + 7 * std::sin(m_time * 1.4 + i * .42 + layer * 2));
                i ? a.lineTo(q) : a.lineTo(0, q.y());
            }
            a.lineTo(r.width(), r.height()), a.closeSubpath();
            QLinearGradient l(0, floor - high, 0, r.height());
            const QColor top = QColor::fromHsv((188 + layer * 18 + int(12 * std::sin(m_time * .4))) % 360, 170, 255, 150), low(0, 40, 90, 60);
            l.setColorAt(0, top), l.setColorAt(1, low);
            p.fillPath(a, l);
            p.setPen(QPen(QColor(220, 250, 255, 110), 1));
            p.setBrush(Qt::NoBrush);
            p.drawPath(a);
        }
    } else {
        QPainterPath a;
        const int count = 900;
        int start = 0; // begins where the wave goes up, so that it stands still
        for (int i = 1; i < 2048 - count; ++i)
            if (m_wave[i - 1] < 0 && m_wave[i] >= 0) {
                start = i;
                break;
            }
        for (int i = 0; i < count; i += 2) {
            const QPointF q(r.width() * i / count, r.height() * .47 - m_wave[start + i] * r.height() * .42);
            i ? a.lineTo(q) : a.moveTo(q);
        }
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(70, 190, 255, 60), 6)), p.drawPath(a);
        p.setPen(QPen(QColor(190, 240, 255), 1.6)), p.drawPath(a);
    }
}

// ---------------------------------------------------------------- the dark view

namespace
{
class Shade : public QWidget
{
public:
    Shade(bool top, QWidget *parent) : QWidget(parent), m_top(top) {}

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        QLinearGradient g(0, m_top ? 0 : height(), 0, m_top ? height() : 0);
        g.setColorAt(0, QColor(0, 0, 0, 200)), g.setColorAt(.6, QColor(0, 0, 0, 130)), g.setColorAt(1, QColor(0, 0, 0, 0));
        p.fillRect(rect(), g);
    }

private:
    bool m_top;
};
}

NowPlaying::NowPlaying(QWidget *parent) : QWidget(parent)
{
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    // Films are drawn by the scene graph, so that the graphics card does the work and the buttons can lie on top.
    // The widget is there from the start: a window that gets one later has to be made anew.
    m_video = new QQuickWidget(this);
    m_video->setResizeMode(QQuickWidget::SizeRootObjectToView);
    m_video->setClearColor(Qt::black);
    m_video->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_video->hide();
    m_visual = new Visual(this);
    const auto white = [](qreal factor = 1) {
        auto *l = new QLabel;
        l->setStyleSheet("color: white; background: transparent");
        l->setFont(big(factor));
        l->setTextFormat(Qt::PlainText);
        l->setAttribute(Qt::WA_TransparentForMouseEvents);
        return l;
    };
    m_top = new Shade(true, this);
    auto *t = new QHBoxLayout(m_top);
    t->setContentsMargins(12, 6, 8, 16);
    m_title = white(1.04);
    t->addWidget(m_title, 1);
    auto *back = new SignButton(Sign::Library, "Switch to Library (Ctrl+1)", true, m_top);
    t->addWidget(back, 0, Qt::AlignTop);
    m_bottom = new Shade(false, this);
    auto *b = new QVBoxLayout(m_bottom);
    b->setContentsMargins(10, 14, 10, 4);
    b->setSpacing(0);
    m_seek = new SeekBar;
    m_seek->dark = true;
    b->addWidget(m_seek);
    auto *row = new QHBoxLayout;
    row->setContentsMargins(0, 0, 0, 0);
    m_time = white(.92);
    m_time->setFixedWidth(64);
    m_full = new SignButton(Sign::FullScreen, "View full screen (Alt+Enter)", true, m_bottom);
    row->addWidget(m_time);
    row->addStretch(1);
    row->addWidget(new Transport(true));
    row->addStretch(1);
    auto *right = new QHBoxLayout;
    right->addStretch(1), right->addWidget(m_full);
    auto *box = new QWidget;
    box->setFixedWidth(64);
    right->setContentsMargins(0, 0, 0, 0);
    box->setLayout(right);
    row->addWidget(box);
    b->addLayout(row);
    for (int i : {0, 1}) {
        m_effects[i] = new QGraphicsOpacityEffect(this);
        (i ? m_bottom : m_top)->setGraphicsEffect(m_effects[i]);
        (i ? m_bottom : m_top)->installEventFilter(this);
        (i ? m_bottom : m_top)->setMouseTracking(true);
    }
    m_fade = new QVariantAnimation(this);
    m_fade->setDuration(260);
    connect(m_fade, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
        for (auto *e : m_effects)
            e->setOpacity(v.toReal());
        const bool on = v.toReal() > .01;
        m_top->setVisible(on), m_bottom->setVisible(on);
    });
    m_sleep = new QTimer(this);
    m_sleep->setSingleShot(true);
    connect(m_sleep, &QTimer::timeout, this, [this] {
        if (m_bottom->underMouse() || m_top->underMouse() || !Player::self()->playing())
            return m_sleep->start(2500);
        fade(false);
    });
    // one click plays or pauses a video, two make it fill the screen
    m_click = new QTimer(this);
    m_click->setSingleShot(true);
    m_click->setInterval(QApplication::doubleClickInterval());
    connect(m_click, &QTimer::timeout, Player::self(), &Player::toggle);
    connect(back, &SignButton::tapped, this, &NowPlaying::library);
    connect(m_full, &SignButton::tapped, this, &NowPlaying::fullScreen);
    auto *k = Player::self();
    connect(m_seek, &SeekBar::moved, k, &Player::seek);
    connect(k, &Player::positionChanged, this, [this, k](qint64 ms) {
        m_seek->setRange(k->duration());
        m_seek->setValue(ms);
        m_time->setText(lengthText(int(ms / 1000)));
    });
    connect(k, &Player::currentChanged, this, &NowPlaying::state);
    connect(k, &Player::stateChanged, this, &NowPlaying::state);
    state();
}

void NowPlaying::showEvent(QShowEvent *)
{
    state();
    wake();
}

void NowPlaying::state()
{
    auto *k = Player::self();
    const auto t = k->current();
    m_title->setText(t.exists() ? t.title + (t.kind == Track::Music && t.artist != "Unknown artist" ? "\n" + t.artist : QString()) : App::self()->info().name);
    const bool film = k->isVideo() && t.exists();
    if (film && m_video->source().isEmpty() && isVisible()) {
        m_video->setSource(QUrl("qrc:/mediaplayer/Video.qml"));
        if (auto *o = m_video->rootObject())
            k->media()->setVideoOutput(o->findChild<QObject *>("out"));
    }
    m_video->setVisible(film);
    m_visual->setVisible(!film);
    if (!k->playing())
        wake();
    else if (!m_sleep->isActive())
        m_sleep->start(2500);
}

QSize NowPlaying::videoSize() const
{
    if (!m_video->rootObject())
        return {};
    const auto r = m_video->rootObject()->property("source").toRectF();
    return r.size().toSize();
}
void NowPlaying::setFill(bool on)
{
    if (m_video->rootObject())
        m_video->rootObject()->setProperty("fill", on);
}

void NowPlaying::fade(bool on)
{
    if (on == m_shown)
        return;
    m_shown = on;
    m_fade->stop();
    m_fade->setStartValue(m_effects[0]->opacity());
    m_fade->setEndValue(on ? 1.0 : 0.0);
    m_fade->start();
    window()->isFullScreen() && !on ? setCursor(Qt::BlankCursor) : unsetCursor();
}
void NowPlaying::wake()
{
    fade(true);
    unsetCursor();
    m_sleep->start(2500);
}
void NowPlaying::leaveEvent(QEvent *)
{
    if (!rect().contains(mapFromGlobal(QCursor::pos())))
        m_sleep->start(700);
}
bool NowPlaying::eventFilter(QObject *, QEvent *e)
{
    if (e->type() == QEvent::MouseMove || e->type() == QEvent::Enter)
        wake();
    return false;
}

void NowPlaying::paintEvent(QPaintEvent *) { QPainter(this).fillRect(rect(), Qt::black); }
void NowPlaying::resizeEvent(QResizeEvent *)
{
    m_video->setGeometry(rect());
    m_visual->setGeometry(rect());
    m_top->setGeometry(0, 0, width(), m_top->sizeHint().height());
    const int h = m_bottom->sizeHint().height();
    m_bottom->setGeometry(0, height() - h, width(), h);
    m_time->setVisible(width() > 370);
    m_full->parentWidget()->setVisible(width() > 370);
}
void NowPlaying::mousePressEvent(QMouseEvent *e)
{
    m_press = e->position().toPoint();
    m_moved = false;
}
void NowPlaying::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && Player::self()->isVideo() && (e->position().toPoint() - m_press).manhattanLength() < 6 && !m_moved)
        m_click->start();
}
void NowPlaying::mouseDoubleClickEvent(QMouseEvent *)
{
    m_click->stop();
    m_moved = true; // the release that follows is no click
    Q_EMIT fullScreen();
}
void NowPlaying::contextMenuEvent(QContextMenuEvent *e) { Q_EMIT menu(e->globalPos()); }
void NowPlaying::wheelEvent(QWheelEvent *e)
{
    Player::self()->setVolume(Player::self()->volume() + (e->angleDelta().y() > 0 ? 5 : -5));
    wake();
}
