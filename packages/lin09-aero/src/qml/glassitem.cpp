// SPDX-License-Identifier: GPL-2.0-or-later
#include "glassitem.h"
#include <KWindowEffects>
#include <QEvent>
#include <QPainter>
#include <QQuickWindow>

GlassSettings::GlassSettings(QObject *parent)
    : QObject(parent)
{
    connect(Lin09::Glass::self(), &Lin09::Glass::changed, this, &GlassSettings::changed);
}

/// Keeps the blurred area behind a window in step with the glass items in it.
class Blurrer : public QObject
{
public:
    static Blurrer *of(QQuickWindow *w)
    {
        if (auto b = w->findChild<QObject *>(QStringLiteral("lin09blur"), Qt::FindDirectChildrenOnly))
            return static_cast<Blurrer *>(b);
        return new Blurrer(w);
    }
    void add(Glass *g)
    {
        if (!m_items.contains(g))
            m_items.append(g);
        again();
    }
    void remove(Glass *g)
    {
        m_items.removeAll(g);
        again();
    }
    void again()
    {
        m_last = QRegion(-1, -1, 1, 1);
        if (m_window->isVisible())
            m_window->requestUpdate();
        update();
    }

private:
    explicit Blurrer(QQuickWindow *w)
        : QObject(w)
        , m_window(w)
    {
        setObjectName(QStringLiteral("lin09blur"));
        connect(w, &QQuickWindow::afterAnimating, this, &Blurrer::update);
        connect(w, &QWindow::visibleChanged, this, [this](bool on) { m_new |= !on; });
        connect(w, &QWindow::visibleChanged, this, &Blurrer::again, Qt::QueuedConnection);
        connect(Lin09::Glass::self(), &Lin09::Glass::changed, this, &Blurrer::again);
        w->installEventFilter(this);
    }
    bool eventFilter(QObject *, QEvent *e) override
    {
        // Qt also sends "exposed" each time when the screen was slow to show the last picture. Asking for another picture then
        // makes a slow computer draw without an end, so only the first one counts after the window was really gone.
        if (e->type() == QEvent::PlatformSurface || (e->type() == QEvent::Expose && m_new && m_window->isExposed())) {
            m_new = e->type() == QEvent::PlatformSurface;
            QMetaObject::invokeMethod(this, [this] { again(); }, Qt::QueuedConnection);
        }
        return false;
    }
    void update()
    {
        QRegion region;
        for (const auto &g : std::as_const(m_items)) {
            if (!g || !g->blur() || g->width() < 1 || g->height() < 1)
                continue;
            qreal opacity = 1;
            for (QQuickItem *i = g; i; i = i->parentItem())
                opacity *= i->opacity();
            if (opacity < .05)
                continue;
            const QRectF r = g->mapRectToScene(QRectF(0, 0, g->width(), g->height()));
            region += QRegion(g->shape(r, g->radius()).toFillPolygon().toPolygon());
        }
        if (region == m_last)
            return;
        m_last = region;
        KWindowEffects::enableBlurBehind(m_window, !region.isEmpty(), region);
    }

    QQuickWindow *m_window;
    QList<QPointer<Glass>> m_items;
    QRegion m_last;
    bool m_new = true; ///< the window has not been on the screen since it was made or hidden
};

Glass::Glass(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setAntialiasing(true);
    connect(this, &Glass::looksChanged, this, [this] {
        if (m_blurrer)
            static_cast<Blurrer *>(m_blurrer.data())->again();
        update();
    });
    connect(Lin09::Glass::self(), &Lin09::Glass::changed, this, [this] { update(); });
}
Glass::~Glass()
{
    if (m_blurrer)
        static_cast<Blurrer *>(m_blurrer.data())->remove(this);
}

void Glass::setRadius(qreal r)
{
    if (m_radius != r) {
        m_radius = r;
        Q_EMIT looksChanged();
    }
}

void Glass::itemChange(ItemChange change, const ItemChangeData &data)
{
    if (change == ItemSceneChange) {
        if (m_blurrer)
            static_cast<Blurrer *>(m_blurrer.data())->remove(this);
        m_blurrer = data.window ? Blurrer::of(data.window) : nullptr;
        if (m_blurrer)
            static_cast<Blurrer *>(m_blurrer.data())->add(this);
    } else if (change == ItemVisibleHasChanged && m_blurrer) {
        static_cast<Blurrer *>(m_blurrer.data())->again();
    }
    QQuickPaintedItem::itemChange(change, data);
}

QPainterPath Glass::shape(const QRectF &r, qreal rad) const
{
    QPainterPath p;
    const qreal t = m_squareTop ? 0 : rad, b = m_squareBottom ? 0 : rad;
    p.moveTo(r.left() + t, r.top());
    p.lineTo(r.right() - t, r.top());
    if (t > 0)
        p.arcTo(r.right() - 2 * t, r.top(), 2 * t, 2 * t, 90, -90);
    p.lineTo(r.right(), r.bottom() - b);
    if (b > 0)
        p.arcTo(r.right() - 2 * b, r.bottom() - 2 * b, 2 * b, 2 * b, 0, -90);
    p.lineTo(r.left() + b, r.bottom());
    if (b > 0)
        p.arcTo(r.left(), r.bottom() - 2 * b, 2 * b, 2 * b, 270, -90);
    p.lineTo(r.left(), r.top() + t);
    if (t > 0)
        p.arcTo(r.left(), r.top(), 2 * t, 2 * t, 180, -90);
    p.closeSubpath();
    return p;
}

void Glass::paint(QPainter *p)
{
    const QRectF r(0, 0, width(), height());
    if (r.width() < 2 || r.height() < 2)
        return;
    p->setRenderHint(QPainter::Antialiasing);
    const QPainterPath path = shape(r, m_radius);
    const auto ink = [](qreal a) { return QColor::fromRgbF(8 / 255., 32 / 255., 66 / 255., a); };
    const auto white = [](qreal a) { return QColor::fromRgbF(1, 1, 1, a); };
    // light colors get a veil under the white text
    const auto veil = [](const QColor &c) { return qBound(0., (qGray(c.rgb()) / 255. - .70) / .28, 1.) * .42; };
    if (m_kind == QLatin1String("taskbar")) {
        // darker than window frames, so white text stays readable
        QColor c = Lin09::Glass::self()->tint(true);
        p->fillPath(path, ink(veil(c)));
        const qreal a = c.alphaF();
        c = QColor::fromRgbF(c.redF() * .50, c.greenF() * .56, c.blueF() * .66, Lin09::Glass::self()->transparent() ? qMin(1., a * .98 + .04) : 1);
        p->fillPath(path, c);
        QLinearGradient g(0, 0, 0, r.height());
        g.setStops({{0, white(.36)}, {.06, white(.27)}, {.48, white(.10)}, {.5, QColor(0, 0, 0, 24)}, {1, white(.05)}});
        p->fillPath(path, g);
        QLinearGradient streaks(0, 0, 420 * .88, 420 * .47);
        streaks.setSpread(QGradient::RepeatSpread);
        streaks.setStops({{0, white(0)}, {.2, white(0)}, {.3, white(.07)}, {.4, white(0)}, {1, white(0)}});
        p->fillPath(path, streaks);
        if (m_outline) {
            p->setRenderHint(QPainter::Antialiasing, false);
            p->fillRect(QRectF(0, 0, r.width(), 1), ink(.85));
            p->fillRect(QRectF(0, 1, r.width(), 1), white(.55));
        }
        return;
    }
    if (m_kind == QLatin1String("menu")) {
        QColor c = Lin09::Glass::self()->tint(true);
        p->fillPath(path, ink(veil(c)));
        const qreal a = c.alphaF();
        c = QColor::fromRgbF(c.redF() * .36, c.greenF() * .52, c.blueF() * .68, Lin09::Glass::self()->transparent() ? qMin(1., a + .13) : 1);
        p->fillPath(path, c);
        QLinearGradient g(0, 0, 0, 90);
        g.setStops({{0, white(.34)}, {.5, white(.12)}, {1, white(0)}});
        p->fillPath(path, g);
        QLinearGradient side(0, 0, r.width(), 0);
        side.setStops({{0, white(.0)}, {.62, white(.0)}, {.8, white(.10)}, {1, white(.02)}});
        p->fillPath(path, side);
    } else {
        Lin09::paintGlass(p, path, r, m_active);
    }
    if (m_outline) {
        p->setBrush(Qt::NoBrush);
        p->setPen(QPen(white(m_active ? .66 : .5), 1));
        p->drawPath(shape(r.adjusted(1.5, 1.5, -1.5, m_squareBottom ? 2 : -1.5), qMax(0., m_radius - 1.5)));
        p->setPen(QPen(ink(m_active ? .82 : .55), 1));
        p->drawPath(shape(r.adjusted(.5, .5, -.5, m_squareBottom ? 2 : -.5), qMax(0., m_radius - .5)));
    }
    if (m_hole.isValid()) {
        p->setRenderHint(QPainter::Antialiasing, false);
        p->setPen(QPen(white(.6), 1));
        p->drawRect(m_hole.adjusted(-2, -2, 1, 1));
        p->setPen(QPen(ink(.65), 1));
        p->drawRect(m_hole.adjusted(-1, -1, 0, 0));
    }
}

GlowText::GlowText(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    connect(this, &GlowText::looksChanged, this, [this] {
        measure();
        update();
    });
}
void GlowText::measure()
{
    const QFontMetricsF fm(m_font);
    setImplicitSize(std::ceil(fm.horizontalAdvance(m_text)) + 20, std::ceil(fm.height()) + 8);
}
void GlowText::paint(QPainter *p)
{
    p->setFont(m_font);
    const QRectF r(10, 0, width() - 20, height());
    const QString t = QFontMetricsF(m_font).elidedText(m_text, Qt::ElideRight, r.width() + 1);
    Lin09::paintGlowText(p, r, t, (m_centered ? Qt::AlignHCenter : Qt::AlignLeft) | Qt::AlignVCenter | Qt::TextSingleLine, m_color, m_glow, window() ? window()->devicePixelRatio() : 1);
}

CaptionButtonItem::CaptionButtonItem(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    connect(this, &CaptionButtonItem::looksChanged, this, [this] { update(); });
}
void CaptionButtonItem::paint(QPainter *p)
{
    Lin09::CaptionButtonState s;
    s.hover = m_hover;
    s.pressed = m_pressed;
    s.first = s.last = true;
    const auto t = m_type == QLatin1String("minimize") ? Lin09::CaptionButton::Minimize : m_type == QLatin1String("maximize") ? Lin09::CaptionButton::Maximize : Lin09::CaptionButton::Close;
    Lin09::paintCaptionButton(p, QRectF(.5, 0, width() - 1, height() - .5), t, s);
}

#include "moc_glassitem.cpp"
