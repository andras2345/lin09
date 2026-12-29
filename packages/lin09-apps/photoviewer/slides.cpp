// SPDX-License-Identifier: GPL-2.0-or-later
#include "slides.h"
#include "system.h"
#include <QActionGroup>
#include <QContextMenuEvent>
#include <QDBusReply>
#include <QMenu>
#include <QPainter>
#include <QPointer>
#include <QRandomGenerator>
#include <QScreen>
#include <QThreadPool>

using namespace Lin09;

static KConfigGroup options() { return App::config("Slide Show"); }

Slides::Slides(const QStringList &files, const QString &first, QWidget *parent) : QWidget(parent, Qt::Window | Qt::FramelessWindowHint), m_files(files), m_order(files)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_OpaquePaintEvent);
    setWindowTitle(App::self()->info().name);
    setMouseTracking(true);
    setCursor(Qt::BlankCursor);
    m_fade.setStartValue(0.0), m_fade.setEndValue(1.0), m_fade.setDuration(900);
    connect(&m_fade, &QVariantAnimation::valueChanged, this, qOverload<>(&QWidget::update));
    connect(&m_fade, &QVariantAnimation::finished, this, [this] { m_before = {}; });
    m_next.setSingleShot(true);
    connect(&m_next, &QTimer::timeout, this, [this] { step(1); });
    m_hide.setSingleShot(true), m_hide.setInterval(2000);
    connect(&m_hide, &QTimer::timeout, this, [this] { setCursor(Qt::BlankCursor); });
    m_move.setInterval(33);
    connect(&m_move, &QTimer::timeout, this, qOverload<>(&QWidget::update));
    if (options().readEntry("Shuffle", false))
        std::shuffle(m_order.begin(), m_order.end(), *QRandomGenerator::global());
    // the screen stays on
    const QDBusReply<uint> r = Bus{"org.freedesktop.ScreenSaver", "/ScreenSaver", true}.call("org.freedesktop.ScreenSaver", "Inhibit", {QString("org.lin09.photoviewer"), QString("Slide show")}, 2000);
    m_cookie = r.isValid() ? r.value() : 0;
    if (options().readEntry("Move", false))
        m_move.start();
    showFullScreen();
    activateWindow();
    to(qMax(0, int(m_order.indexOf(first))));
}
Slides::~Slides()
{
    if (m_cookie)
        Bus{"org.freedesktop.ScreenSaver", "/ScreenSaver", true}.call("org.freedesktop.ScreenSaver", "UnInhibit", {m_cookie}, 2000);
}
int Slides::speed() const { return options().readEntry("Seconds", 5); }

void Slides::to(int i)
{
    m_at = i;
    m_next.stop();
    const auto want = QSizeF(screen()->size()) * devicePixelRatio();
    // this one and the next one, just large enough for the screen
    for (int k = 0; k < qMin(2, int(m_order.size())); ++k) {
        const auto f = m_order[(i + k) % m_order.size()];
        if (m_ready.contains(f)) {
            if (!k)
                take(f, {});
            continue;
        }
        QThreadPool::globalInstance()->start([f, want, me = QPointer(this)] {
            auto p = readPicture(f);
            for (int n = p.levels.size() - 1; n >= 0; --n)
                if (p.levels[n].width() >= want.width() * 1.15 || p.levels[n].height() >= want.height() * 1.15 || !n) {
                    p.levels = {p.levels[n]};
                    break;
                }
            QMetaObject::invokeMethod(qApp, [me, f, p] {
                if (me)
                    me->take(f, p);
            }, Qt::QueuedConnection);
        });
    }
}

void Slides::take(const QString &file, const Picture &p)
{
    if (!m_ready.contains(file)) {
        m_ready[file] = p.levels.value(0);
        const auto keep = QStringList{m_order[m_at], m_order[(m_at + 1) % m_order.size()], file};
        for (const auto &f : m_ready.keys())
            if (!keep.contains(f))
                m_ready.remove(f);
    }
    if (file != m_order[m_at])
        return;
    if (m_ready[file].isNull()) { // can't be read: go on, but not for ever
        if (++m_misses < m_order.size())
            step(1);
        else
            close();
        return;
    }
    m_misses = 0;
    m_before = m_now, m_beforeSince = m_since;
    m_now = m_ready[file], m_since = QDateTime::currentMSecsSinceEpoch();
    m_fade.stop();
    m_fade.start();
    if (!m_paused)
        m_next.start(speed() * 1000);
}

void Slides::step(int by)
{
    const int i = m_at + by, n = m_order.size();
    if ((i < 0 || i >= n) && !options().readEntry("Loop", true)) {
        close();
        return;
    }
    if (n > 1)
        to((i + n) % n);
    else if (!m_paused)
        m_next.start(speed() * 1000);
}

void Slides::pause(bool on)
{
    m_paused = on;
    on ? m_next.stop() : m_next.start(speed() * 1000);
}

void Slides::draw(QPainter *p, const QImage &i, qreal age) const
{
    if (i.isNull())
        return;
    const QRectF w = rect();
    auto s = QSizeF(i.size());
    s = s.width() / devicePixelRatio() < w.width() / 2 && s.height() / devicePixelRatio() < w.height() / 2 ? s / devicePixelRatio() : s.scaled(w.size(), Qt::KeepAspectRatio);
    if (m_move.isActive()) {
        const qreal t = qMin(1.0, age / (speed() + 1));
        s *= 1.02 + .1 * t;
    }
    p->drawImage(QRectF(w.center() - QPointF(s.width() / 2, s.height() / 2), s), i);
}

void Slides::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.fillRect(rect(), Qt::black);
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const qreal t = m_fade.state() ? m_fade.currentValue().toReal() : 1;
    if (t < 1) {
        p.setOpacity(1 - t);
        draw(&p, m_before, (now - m_beforeSince) / 1000.0);
    }
    p.setOpacity(t);
    draw(&p, m_now, (now - m_since) / 1000.0);
}

void Slides::keyPressEvent(QKeyEvent *e)
{
    switch (e->key()) {
    case Qt::Key_Escape:
    case Qt::Key_F11: close(); return;
    case Qt::Key_Space:
    case Qt::Key_P: pause(!m_paused); return;
    case Qt::Key_Right:
    case Qt::Key_Down:
    case Qt::Key_PageDown:
    case Qt::Key_Return: step(1); return;
    case Qt::Key_Left:
    case Qt::Key_Up:
    case Qt::Key_PageUp:
    case Qt::Key_Backspace: step(-1); return;
    default: QWidget::keyPressEvent(e);
    }
}
void Slides::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton)
        step(1);
}
void Slides::mouseMoveEvent(QMouseEvent *e)
{
    if (m_mouse.isNull())
        m_mouse = e->globalPosition().toPoint();
    if ((e->globalPosition().toPoint() - m_mouse).manhattanLength() > 6) {
        m_mouse = e->globalPosition().toPoint();
        unsetCursor();
        m_hide.start();
    }
}

void Slides::contextMenuEvent(QContextMenuEvent *e)
{
    unsetCursor();
    m_hide.stop();
    QMenu m;
    auto *play = m.addAction("Play", this, [this] { pause(false); }), *halt = m.addAction("Pause", this, [this] { pause(true); });
    play->setEnabled(m_paused), halt->setEnabled(!m_paused);
    m.addAction("Next", this, [this] { step(1); });
    m.addAction("Back", this, [this] { step(-1); });
    m.addSeparator();
    const auto check = [&](const QString &text, const QString &key, bool on, const std::function<void(bool)> &then) {
        auto *a = m.addAction(text);
        a->setCheckable(true);
        a->setChecked(options().readEntry(key, on));
        connect(a, &QAction::toggled, this, [key, then](bool on) {
            options().writeEntry(key, on);
            then(on);
        });
    };
    check("Shuffle", "Shuffle", false, [this](bool on) {
        const auto now = m_order[m_at];
        m_order = m_files;
        if (on)
            std::shuffle(m_order.begin(), m_order.end(), *QRandomGenerator::global());
        m_at = m_order.indexOf(now);
    });
    check("Loop", "Loop", true, [](bool) {});
    check("Pictures move slowly", "Move", false, [this](bool on) { on ? m_move.start() : m_move.stop(), update(); });
    m.addSeparator();
    auto *g = new QActionGroup(&m);
    for (const auto &[text, s] : {std::pair("Slide show speed - Slow", 9), {"Slide show speed - Medium", 5}, {"Slide show speed - Fast", 2}}) {
        auto *a = g->addAction(m.addAction(text, this, [this, s] {
            options().writeEntry("Seconds", s);
            if (!m_paused)
                m_next.start(s * 1000);
        }));
        a->setCheckable(true);
        a->setChecked(speed() == s);
    }
    m.addSeparator();
    m.addAction("Exit", this, &QWidget::close);
    m.exec(e->globalPos());
    m_hide.start();
}

void Slides::closeEvent(QCloseEvent *)
{
    m_next.stop();
    Q_EMIT closed(m_order.value(m_at));
}
