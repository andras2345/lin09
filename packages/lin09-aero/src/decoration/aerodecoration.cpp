// SPDX-License-Identifier: GPL-2.0-or-later
#include "aerodecoration.h"
#include <KDecoration3/DecoratedWindow>
#include <KDecoration3/DecorationSettings>
#include <KDecoration3/DecorationShadow>
#include <KDecoration3/ScaleHelpers>
#include <KPluginFactory>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QGuiApplication>
#include <QHoverEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QStyleHints>

K_PLUGIN_FACTORY_WITH_JSON(Lin09DecorationFactory, "aero.json", registerPlugin<Lin09::Decoration>();)

using KDecoration3::DecorationButtonType;

namespace Lin09
{

static constexpr qreal Border = 8, Title = 30, TitleMaximized = 23, ButtonHeight = 20, Radius = 7;
static constexpr qreal QuickSize = 23;

Decoration::Decoration(QObject *parent, const QVariantList &args)
    : KDecoration3::Decoration(parent, args)
    , m_fade(new QVariantAnimation(this))
{
}
Decoration::~Decoration() = default;

bool Decoration::maximized() const { return window()->isMaximized(); }
qreal Decoration::pixel() const { return qMax(1. / window()->nextScale(), KDecoration3::snapToPixelGrid(1, window()->nextScale())); }
qreal Decoration::titleHeight() const { return maximized() ? TitleMaximized : Title; }
qreal Decoration::buttonTop() const { return maximized() ? 0 : pixel(); }

bool Decoration::init()
{
    const auto w = window();
    m_active = w->isActive();
    m_fade->setDuration(160);
    m_fade->setStartValue(0.);
    m_fade->setEndValue(1.);
    connect(m_fade, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
        m_active = v.toReal();
        update();
    });
    connect(w, &KDecoration3::DecoratedWindow::activeChanged, this, [this](bool active) {
        m_fade->setDirection(active ? QAbstractAnimation::Forward : QAbstractAnimation::Backward);
        if (m_fade->state() != QAbstractAnimation::Running)
            m_fade->start();
        updateShadow();
    });
    for (auto signal : {&KDecoration3::DecoratedWindow::maximizedChanged, &KDecoration3::DecoratedWindow::shadedChanged, &KDecoration3::DecoratedWindow::resizeableChanged})
        connect(w, signal, this, &Decoration::updateBorders);
    connect(w, &KDecoration3::DecoratedWindow::adjacentScreenEdgesChanged, this, &Decoration::updateBorders);
    connect(w, &KDecoration3::DecoratedWindow::nextScaleChanged, this, &Decoration::updateBorders);
    connect(w, &KDecoration3::DecoratedWindow::widthChanged, this, &Decoration::updateLayout);
    connect(w, &KDecoration3::DecoratedWindow::heightChanged, this, &Decoration::updateLayout);
    connect(this, &KDecoration3::Decoration::bordersChanged, this, &Decoration::updateLayout);
    connect(w, &KDecoration3::DecoratedWindow::captionChanged, this, [this] { update(titleStrip()); });
    connect(w, &KDecoration3::DecoratedWindow::iconChanged, this, [this] { update(titleStrip()); });
    connect(w, &KDecoration3::DecoratedWindow::applicationMenuChanged, this, &Decoration::readHints);
    connect(settings().get(), &KDecoration3::DecorationSettings::reconfigured, this, &Decoration::updateBorders);
    connect(settings().get(), &KDecoration3::DecorationSettings::decorationButtonsRightChanged, this, &Decoration::createButtons);
    connect(Glass::self(), &Glass::changed, this, [this] {
        updateShadow();
        update();
    });
    setOpaque(false);
    readHints();
    createButtons();
    updateBorders();
    updateShadow();
    return true;
}

void Decoration::readHints()
{
    WindowHints h;
    const QString path = window()->applicationMenuObjectPath();
    if (path.startsWith(QLatin1String("/org/lin09/window/"))) {
        for (const QStringView part : QStringView(path).split(u'/').mid(5)) {
            const QStringView value = part.mid(1);
            switch (part.isEmpty() ? 0 : part[0].unicode()) {
            case 'g': h.glassTop = value.toInt(); break;
            case 't': h.title = value != u"0"; break;
            case 'i': h.icon = value != u"0"; break;
            case 'q': h.quick = value.toString(); break;
            case 'c': h.closeOnly = true; break;
            case 'b': h.back = value == u"1" ? WindowHints::BackOn : WindowHints::BackOff; break;
            }
        }
    }
    if (h != m_hints) {
        const bool buttons = m_hints.closeOnly != h.closeOnly || !m_hints.back != !h.back;
        m_hints = h;
        if (m_menu)
            m_menu->setVisible(h.icon);
        if (buttons && m_menu)
            createButtons();
        update();
    }
}

bool Decoration::closeOnly() const
{
    const auto w = window();
    return m_hints.closeOnly || w->isModal() || (!w->isMinimizeable() && !w->isMaximizeable());
}

void Decoration::createButtons()
{
    qDeleteAll(m_buttons);
    m_buttons.clear();
    delete m_menu;
    const auto w = window();
    // the window's icon at the left opens the window menu, a double click closes the window
    m_menu = new Button(DecorationButtonType::Menu, this, this);
    m_menu->setAcceptedButtons(Qt::LeftButton | Qt::RightButton);
    m_menu->setVisible(m_hints.icon);
    for (DecorationButtonType type : {DecorationButtonType::ContextHelp, DecorationButtonType::Minimize, DecorationButtonType::Maximize, DecorationButtonType::Close}) {
        // as in Windows: no Minimize and Maximize when a window can do neither
        if (type == DecorationButtonType::ContextHelp && !w->providesContextHelp())
            continue;
        if ((type == DecorationButtonType::Minimize || type == DecorationButtonType::Maximize) && closeOnly())
            continue;
        auto b = new Button(type, this, this);
        if (type == DecorationButtonType::Maximize)
            b->setAcceptedButtons(Qt::LeftButton | Qt::MiddleButton | Qt::RightButton);
        m_buttons << b;
    }
    for (int i = 0; i < m_buttons.size(); i++) {
        static_cast<Button *>(m_buttons[i])->first = i == 0;
        static_cast<Button *>(m_buttons[i])->last = i == m_buttons.size() - 1;
    }
    disconnect(w, &KDecoration3::DecoratedWindow::minimizeableChanged, this, nullptr);
    disconnect(w, &KDecoration3::DecoratedWindow::maximizeableChanged, this, nullptr);
    // nothing tells about this one, so it is looked at again when the window gets or loses the focus
    if (!m_modalLink)
        m_modalLink = connect(w, &KDecoration3::DecoratedWindow::activeChanged, this, [this, modal = w->isModal()]() mutable {
            if (modal != window()->isModal()) {
                modal = !modal;
                createButtons();
            }
        });
    connect(w, &KDecoration3::DecoratedWindow::minimizeableChanged, this, &Decoration::createButtons, Qt::QueuedConnection);
    connect(w, &KDecoration3::DecoratedWindow::maximizeableChanged, this, &Decoration::createButtons, Qt::QueuedConnection);
    updateLayout();
}

void Decoration::updateBorders()
{
    const qreal scale = window()->nextScale();
    auto snap = [scale](qreal v) { return KDecoration3::snapToPixelGrid(v, scale); };
    const bool max = maximized(), shaded = window()->isShaded();
    const qreal side = max ? 0 : snap(Border);
    setBorders(QMarginsF(side, snap(titleHeight()), side, max || shaded ? 0 : snap(Border)));
    const qreal grab = max ? 0 : 6; // a little more than the visible edge can be grabbed
    setResizeOnlyBorders(QMarginsF(grab, grab, grab, grab));
    const Qt::Edges e = window()->adjacentScreenEdges();
    const bool tl = e & (Qt::TopEdge | Qt::LeftEdge), tr = e & (Qt::TopEdge | Qt::RightEdge);
    const bool bl = e & (Qt::BottomEdge | Qt::LeftEdge), br = e & (Qt::BottomEdge | Qt::RightEdge);
    const bool tiled = tl || tr || bl || br;
    setBorderRadius(max || tiled ? KDecoration3::BorderRadius() : KDecoration3::BorderRadius(snap(Radius)));
    updateLayout();
}

void Decoration::updateLayout()
{
    const qreal w = size().width(), h = titleHeight();
    const qreal edge = maximized() ? 0 : 4; // here the height can be changed
    setTitleBar(QRectF(0, edge, w, h - edge));
    setBlurRegion(QRegion(rect().toAlignedRect()));
    // caption buttons hang from the top edge at the right
    qreal x = w - (maximized() ? 1 : 7);
    for (int i = m_buttons.size() - 1; i >= 0; i--) {
        auto b = static_cast<Button *>(m_buttons[i]);
        const bool alone = m_buttons.size() == 1;
        const qreal bw = b->type() == DecorationButtonType::Close ? (alone ? 43 : 48) : b->first ? 29 : 27;
        // the area for a finger or pointer goes to the edges of the screen and down to the contents
        const qreal extra = b->last ? w - x : 0;
        b->setGeometry(QRectF(x - bw, 0, bw + extra, h - 2));
        x -= bw;
    }
    if (m_menu)
        m_menu->setGeometry(QRectF(m_hints.back ? backRect().right() + 3 : maximized() ? 0 : 4, 0, 24, h));
    update();
}

void Decoration::updateShadow()
{
    if (!Glass::self()->shadows())
        return setShadow(nullptr);
    static std::shared_ptr<KDecoration3::DecorationShadow> shadows[2];
    static int users = 0;
    Q_UNUSED(users)
    const bool active = window()->isActive();
    auto &s = shadows[active];
    if (!s) {
        const int margin = active ? 36 : 22, corner = 8;
        const QImage img = windowShadow(active, margin, corner, Radius);
        s = std::make_shared<KDecoration3::DecorationShadow>();
        s->setPadding(QMarginsF(margin, margin, margin, margin));
        s->setInnerShadowRect(QRectF(margin + corner, margin + corner, img.width() - 2 * (margin + corner), img.height() - 2 * (margin + corner)));
        s->setShadow(img);
    }
    setShadow(s);
}

static void mixPaint(QPainter *p, qreal active, const std::function<void(bool)> &paint)
{
    // between the two states the paler one is painted over the stronger one
    if (active >= 1 || active <= 0) {
        paint(active >= 1);
        return;
    }
    p->save();
    p->setOpacity(1 - active);
    paint(false);
    p->setOpacity(active);
    paint(true);
    p->restore();
}

void Decoration::paint(QPainter *painter, const QRectF &repaintArea)
{
    const auto w = window();
    painter->save();
    painter->setClipRect(repaintArea, Qt::IntersectClip);
    const QRectF frame = rect();
    const QMarginsF b = borders();
    const QRectF client(b.left(), b.top(), frame.width() - b.left() - b.right(), frame.height() - b.top() - b.bottom());
    FrameOptions o;
    o.maximized = maximized();
    o.radius = borderRadius().topLeft();
    o.pixel = pixel();
    o.glassTop = m_hints.glassTop;
    o.clientEdge = !w->isShaded() && !(o.maximized && o.glassTop > 0);
    mixPaint(painter, m_active, [&](bool active) {
        o.active = active;
        paintFrame(painter, frame, client, o);
    });

    // title: window icon, text on a soft white light
    const qreal h = titleHeight();
    if (m_menu && m_menu->isVisible())
        m_menu->paint(painter, repaintArea);
    qreal left = m_menu && m_menu->isVisible() ? m_menu->geometry().right() + 1 : 9;
    if (!m_hints.quick.isEmpty())
        left = quickRect(m_hints.quick.size()).left() + 8;
    if (m_hints.title) {
        const qreal right = m_buttons.isEmpty() ? frame.width() - 8 : m_buttons.first()->geometry().left() - 10;
        QFont f = settings()->font();
        painter->setFont(f);
        const QRectF r(left, o.maximized ? 0 : 2, qMax(0., right - left), h - (o.maximized ? 0 : 2));
        const QString text = QFontMetricsF(f).elidedText(w->caption(), Qt::ElideRight, r.width());
        const QColor ink = m_active > .5 ? QColor(0, 0, 0) : QColor(58, 66, 78);
        paintGlowText(painter, r, text, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, ink, .55 + .45 * m_active, w->scale());
    }

    if (m_hints.back) {
        const QRectF r = backRect();
        const bool on = m_hints.back == WindowHints::BackOn;
        paintOrb(painter, r, on, on && m_quickHover == BackButton, m_quickPressed == BackButton);
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(Qt::NoPen);
        painter->setBrush(QColor(255, 255, 255, on ? 255 : 190));
        painter->drawPath(arrowPath(r, true));
    }

    // quick buttons of Paint and WordPad
    for (int i = 0; i < m_hints.quick.size(); i++) {
        const QRectF r = quickRect(i);
        const QChar c = m_hints.quick[i];
        const bool enabled = c.isUpper();
        if (enabled && (i == m_quickHover || i == m_quickPressed)) {
            painter->setRenderHint(QPainter::Antialiasing);
            QLinearGradient g(r.topLeft(), r.bottomLeft());
            const int a = i == m_quickPressed ? 120 : 200;
            g.setStops({{0, QColor(255, 255, 255, a)}, {.49, QColor(232, 243, 255, a - 40)}, {.5, QColor(190, 220, 250, a - 40)}, {1, QColor(225, 240, 255, a)}});
            painter->setBrush(g);
            painter->setPen(QPen(QColor(70, 110, 160, 170), pixel()));
            painter->drawRoundedRect(r.adjusted(.5, .5, -.5, -.5), 3, 3);
        }
        const char *names[] = {"document-save", "edit-undo", "edit-redo", "document-new", "document-open", "document-print"};
        const int n = QStringLiteral("surnop").indexOf(c.toLower());
        if (n >= 0) {
            const QIcon icon = QIcon::fromTheme(QLatin1String(names[n]));
            const QRectF q(r.center().x() - 8, r.center().y() - 8, 16, 16);
            icon.paint(painter, q.toRect(), Qt::AlignCenter, enabled ? QIcon::Normal : QIcon::Disabled);
        }
    }

    for (auto button : std::as_const(m_buttons)) // light first, so it lies under the neighbours
        paintCaptionGlow(painter, static_cast<Button *>(button)->visual(), static_cast<Button *>(button)->look(), static_cast<Button *>(button)->hover);
    for (auto button : std::as_const(m_buttons))
        button->paint(painter, repaintArea);
    painter->restore();
}

QRectF Decoration::quickRect(int i) const
{
    const qreal left = m_menu && m_menu->isVisible() ? m_menu->geometry().right() + 4 : 10;
    return QRectF(left + i * QuickSize, (titleHeight() - QuickSize) / 2 + (maximized() ? 0 : 1), QuickSize, QuickSize);
}
QRectF Decoration::backRect() const { return QRectF(maximized() ? 3 : 7, (titleHeight() - 24) / 2 + (maximized() ? 0 : 1), 24, 24); }
int Decoration::quickAt(const QPointF &pos) const
{
    if (m_hints.back && backRect().contains(pos))
        return BackButton;
    for (int i = 0; i < m_hints.quick.size(); i++)
        if (quickRect(i).contains(pos))
            return i;
    return -1;
}
void Decoration::hoverMoveEvent(QHoverEvent *event)
{
    const int q = quickAt(event->position());
    if (q != m_quickHover) {
        m_quickHover = q;
        update(titleStrip());
    }
    KDecoration3::Decoration::hoverMoveEvent(event);
}
void Decoration::hoverLeaveEvent(QHoverEvent *event)
{
    if (m_quickHover >= 0) {
        m_quickHover = -1;
        update(titleStrip());
    }
    KDecoration3::Decoration::hoverLeaveEvent(event);
}
void Decoration::mousePressEvent(QMouseEvent *event)
{
    const int q = event->button() == Qt::LeftButton ? quickAt(event->position()) : -1;
    if (q >= 0) {
        m_quickPressed = q;
        update(titleStrip());
        event->accept();
        return;
    }
    KDecoration3::Decoration::mousePressEvent(event);
    // KWin maximizes with a double-click whatever can be resized. For small windows it does not get the second click.
    if (event->button() == Qt::LeftButton && !event->isAccepted() && closeOnly()) {
        if (m_pressed.isValid() && m_pressed.elapsed() <= QGuiApplication::styleHints()->mouseDoubleClickInterval())
            event->accept();
        m_pressed.start();
    }
}
void Decoration::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_quickPressed >= 0) {
        const int q = std::exchange(m_quickPressed, -1);
        const QChar letter = q != BackButton ? m_hints.quick[q] : QLatin1Char(m_hints.back == WindowHints::BackOn ? 'B' : 'b');
        if (quickAt(event->position()) == q && letter.isUpper()) {
            // the window's id is the same in the path for messages
            const QString path = window()->applicationMenuObjectPath().section(u'/', 0, 4);
            QDBusMessage m = QDBusMessage::createMethodCall(window()->applicationMenuServiceName(), path, QStringLiteral("org.lin09.Window"), QStringLiteral("Quick"));
            m << QString(letter.toLower());
            QDBusConnection::sessionBus().call(m, QDBus::NoBlock);
        }
        update(titleStrip());
        event->accept();
        return;
    }
    KDecoration3::Decoration::mouseReleaseEvent(event);
}

// ---------------------------------------------------------------- buttons

Button::Button(DecorationButtonType type, Decoration *decoration, QObject *parent)
    : KDecoration3::DecorationButton(type, decoration, parent)
    , m_fade(new QVariantAnimation(this))
{
    m_fade->setStartValue(0.);
    m_fade->setEndValue(1.);
    connect(m_fade, &QVariantAnimation::valueChanged, this, [this, decoration](const QVariant &v) {
        hover = v.toReal();
        decoration->update(decoration->titleStrip());
    });
    connect(this, &DecorationButton::hoveredChanged, this, [this](bool in) {
        m_fade->setDirection(in ? QAbstractAnimation::Forward : QAbstractAnimation::Backward);
        m_fade->setDuration(in ? 150 : 320);
        if (m_fade->state() != QAbstractAnimation::Running)
            m_fade->start();
    });
}

QRectF Button::visual() const
{
    auto d = static_cast<Decoration *>(decoration());
    QRectF r = geometry();
    if (last)
        r.setWidth(type() == DecorationButtonType::Close ? (first ? 43 : 48) : 27);
    r.setTop(d->buttonTop());
    r.setHeight(d->maximized() ? ButtonHeight - 1 : ButtonHeight);
    return r;
}

CaptionButton Button::look() const
{
    switch (type()) {
    case DecorationButtonType::Minimize: return CaptionButton::Minimize;
    case DecorationButtonType::Maximize: return decoration()->window()->isMaximized() ? CaptionButton::Restore : CaptionButton::Maximize;
    case DecorationButtonType::ContextHelp: return CaptionButton::Help;
    default: return CaptionButton::Close;
    }
}

void Button::paint(QPainter *painter, const QRectF &)
{
    if (!isVisible())
        return;
    const auto w = decoration()->window();
    if (type() == DecorationButtonType::Menu) {
        const QRectF g = geometry();
        const QRectF r(g.left() + 4, g.center().y() - 8 + (w->isMaximized() ? 0 : 1), 16, 16);
        painter->save();
        painter->setOpacity(painter->opacity() * (w->isActive() ? 1 : .75));
        w->icon().paint(painter, r.toRect());
        painter->restore();
        return;
    }
    CaptionButtonState s;
    s.hover = hover;
    s.pressed = isPressed();
    s.enabled = isEnabled();
    s.active = w->isActive();
    s.first = first;
    s.last = last;
    paintCaptionButton(painter, visual(), look(), s);
}

}

#include "aerodecoration.moc"
#include "moc_aerodecoration.cpp"
