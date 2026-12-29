// SPDX-License-Identifier: GPL-2.0-or-later
#include "stage.h"
#include "dialogs.h"
#include "glass.h"
#include "look.h"
#include <QCloseEvent>
#include <QFile>
#include <QGuiApplication>
#include <QImageReader>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QStackedWidget>
#include <QTextBrowser>
#include <QTimer>
#include <QVBoxLayout>
#include <cmath>

namespace Setup
{
constexpr int Border = 8, Footer = 50, BarHeight = 84;

// Page

Page::Page(const QString &heading, QWidget *parent)
    : QWidget(parent)
    , m_body(new QVBoxLayout(this))
    , m_heading(label(heading, 1.36, blue()))
{
    m_body->setContentsMargins(54, 24, 54, 12);
    m_body->setSpacing(10);
    m_body->addWidget(m_heading);
    m_body->addSpacing(14);
    m_heading->setVisible(!heading.isEmpty());
}

QPushButton *Page::addButton(const QString &text, bool isDefault)
{
    auto *b = new QPushButton(text, this);
    b->setMinimumWidth(86);
    b->hide();
    if (isDefault) {
        m_next = b;
        connect(b, &QPushButton::clicked, this, &Page::next);
    }
    m_buttons << b;
    return b;
}

// Pane

Pane::Pane(Kind kind, const QString &title, const QSize &size, QWidget *stage)
    : QWidget(stage)
    , m_kind(kind)
    , m_title(title)
    , m_back(new OrbButton(true, 30, this))
    , m_pages(new QStackedWidget(this))
    , m_footer(new QWidget(this))
    , m_foot(new QHBoxLayout(m_footer))
{
    // on a small screen the window becomes lower, so that the bar below stays free
    resize(size.boundedTo(stage->size() - QSize(24, 24 + BarHeight)).expandedTo({560, 420}));
    setMouseTracking(true);
    const QRect c = client();
    m_back->move(12, titleLine() - 15);
    m_back->setVisible(kind != Picture);
    m_back->setShortcut(QKeySequence::Back);
    m_back->setToolTip("Back");
    connect(m_back, &QAbstractButton::clicked, this, [this] {
        if (auto *p = qobject_cast<Page *>(page()))
            Q_EMIT p->back();
    });
    m_footer->setGeometry(c.left(), c.bottom() + 1 - Footer, c.width(), Footer);
    m_foot->setContentsMargins(16, 1, 16, 0);
    m_foot->setSpacing(8);
    m_foot->addStretch(1);
    m_pages->setGeometry(c);
}

int Pane::top() const
{
    return m_kind == Picture ? 30 : m_kind == Pages ? 52 : 78;
}

int Pane::titleLine() const
{
    return m_kind == Picture ? 15 : top() - 24;
}

QRect Pane::client() const
{
    return rect().adjusted(Border, top(), -Border, -Border);
}

QRect Pane::closeButton() const
{
    return {width() - Border - 47, 1, 47, 19};
}

void Pane::add(QWidget *page)
{
    m_pages->addWidget(page);
    if (auto *p = qobject_cast<Page *>(page)) {
        for (QPushButton *b : p->m_buttons) {
            b->setParent(m_footer);
            m_foot->addWidget(b);
        }
    }
}

void Pane::show(QWidget *page)
{
    m_pages->setCurrentWidget(page);
    updateFooter();
    QWidget::show();
    if (auto *p = qobject_cast<Page *>(page))
        p->shown();
}

QWidget *Pane::page() const
{
    return m_pages->currentWidget();
}

void Pane::updateFooter()
{
    auto *current = qobject_cast<Page *>(page());
    const bool footer = current && current->hasFooter;
    m_footer->setVisible(footer);
    m_back->setEnabled(current && current->canGoBack);
    QRect c = client();
    if (footer)
        c.setBottom(c.bottom() - Footer);
    m_pages->setGeometry(c);
    for (int i = 0; i < m_pages->count(); i++) {
        if (auto *p = qobject_cast<Page *>(m_pages->widget(i)))
            for (QPushButton *b : std::as_const(p->m_buttons))
                b->setVisible(p == current);
    }
    if (current && current->m_next) {
        current->m_next->setDefault(true);
        if (!current->focusWidget())
            current->m_next->setFocus();
    }
    update();
}

void Pane::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const auto *stage = static_cast<Stage *>(parentWidget());
    const QRectF frame = rect();
    QPainterPath outline;
    outline.addRoundedRect(frame, 7, 7);
    p.save();
    p.setClipPath(outline);
    p.drawPixmap(rect(), stage->blurred(), QRectF(QPointF(geometry().topLeft()) * stage->blurred().devicePixelRatio(), QSizeF(size()) * stage->blurred().devicePixelRatio()));
    p.restore();
    const QRect c = client();
    paintFrame(&p, frame, c, {.active = true, .radius = 7, .pixel = 1 / devicePixelRatio()});

    // the contents
    if (m_kind == Picture) {
        p.drawPixmap(c, stage->wallpaper());
    } else {
        p.fillRect(c, palette().color(QPalette::Base));
        if (m_footer->isVisibleTo(this)) {
            const QRect f = m_footer->geometry();
            p.fillRect(f, palette().color(QPalette::Window));
            p.fillRect(QRect(f.topLeft(), QSize(f.width(), 1)), Look::c(0xdfdfdf));
        }
    }

    // the title
    const int line = titleLine(), left = m_kind == Picture ? Border : 50;
    icon("lin09-setup", "lin09-logo-icon").paint(&p, QRect(left, line - 8, 16, 16));
    p.setFont(font());
    paintGlowText(&p, QRectF(left + 22, line - 15, width() - left - 100, 30), m_title, Qt::AlignVCenter | Qt::AlignLeft, Qt::black, 1, devicePixelRatio());
    if (closable) {
        const CaptionButtonState state{.hover = m_closeHot ? 1. : 0., .pressed = m_closeDown && m_closeHot, .enabled = true, .active = true, .first = true, .last = true};
        paintCaptionGlow(&p, closeButton(), CaptionButton::Close, state.hover);
        paintCaptionButton(&p, closeButton(), CaptionButton::Close, state);
    }
}

void Pane::mousePressEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton)
        return;
    if (closable && closeButton().contains(e->position().toPoint())) {
        m_closeDown = true;
        update(closeButton().adjusted(-20, -4, 10, 20));
    } else if (!client().contains(e->position().toPoint())) {
        m_grab = e->position().toPoint();
        m_pulled = true;
    }
}

void Pane::mouseMoveEvent(QMouseEvent *e)
{
    if (m_pulled) {
        const QPoint to = mapToParent(e->position().toPoint()) - m_grab;
        move(qBound(80 - width(), to.x(), parentWidget()->width() - 80), qBound(0, to.y(), parentWidget()->height() - 40));
        parentWidget()->update();
        return;
    }
    const bool hot = closable && closeButton().contains(e->position().toPoint());
    if (hot != m_closeHot) {
        m_closeHot = hot;
        update(closeButton().adjusted(-20, -4, 10, 20));
    }
}

void Pane::mouseReleaseEvent(QMouseEvent *e)
{
    m_pulled = false;
    if (std::exchange(m_closeDown, false)) {
        update(closeButton().adjusted(-20, -4, 10, 20));
        if (closeButton().contains(e->position().toPoint()))
            Q_EMIT closed();
    }
}

void Pane::leaveEvent(QEvent *)
{
    m_closeHot = false;
    update(closeButton().adjusted(-20, -4, 10, 20));
}

void Pane::keyPressEvent(QKeyEvent *e)
{
    // Enter in a field means "Next", as in a dialog
    const auto *p = qobject_cast<Page *>(page());
    if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) && p && p->m_next && p->m_next->isEnabled())
        p->m_next->click();
    else
        QWidget::keyPressEvent(e);
}

// Stage

static QImage softened(const QImage &source, int radius)
{
    // small and large again gives the same soft picture as a wide blur, much faster
    const QImage small = source.scaled(source.size() / radius, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    return small.scaled(small.size() * 3, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).scaled(source.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

Stage::Stage(const QString &title)
    : m_ring(new QTimer(this))
{
    setWindowTitle(title);
    setWindowFlag(Qt::FramelessWindowHint);
    setAttribute(Qt::WA_OpaquePaintEvent);
    QImageReader reader("/usr/share/wallpapers/Lin09/contents/images/3840x2160.jpg");
    reader.setScaledSize(reader.size().scaled(screen()->size() * screen()->devicePixelRatio(), Qt::KeepAspectRatioByExpanding));
    m_source = reader.read();
    if (m_source.isNull()) {
        m_source = QImage(64, 64, QImage::Format_RGB32);
        m_source.fill(QColor(20, 86, 160));
    }
    m_ring->setInterval(40);
    connect(m_ring, &QTimer::timeout, this, [this] {
        m_angle = (m_angle + 12) % 360;
        update(QRect(width() / 2 - 260, height() / 2 - 60, 520, 120));
    });
    resize(screen()->size());
}

void Stage::setPane(Pane *pane)
{
    if (m_pane && m_pane != pane)
        m_pane->hide();
    m_pane = pane;
    m_big.clear();
    m_ring->stop();
    place();
    if (pane)
        pane->raise();
    update();
}

void Stage::setSteps(const QStringList &names)
{
    m_steps = names;
    m_parts.fill(0, names.size());
    place();
    update();
}

void Stage::setProgress(int step, qreal part)
{
    for (int i = 0; i < m_parts.size(); i++)
        m_parts[i] = i < step ? 1 : i == step ? qMax(part, m_parts[i]) : m_parts[i];
    update(bar());
}

void Stage::setText(const QString &big, const QString &small)
{
    setPane(nullptr);
    m_big = big;
    m_small = small;
    m_ring->start();
    update();
}

QRect Stage::bar() const
{
    return {0, height() - BarHeight, width(), BarHeight};
}

void Stage::place()
{
    if (!m_pane)
        return;
    const int room = height() - (m_steps.isEmpty() ? 0 : BarHeight);
    m_pane->move((width() - m_pane->width()) / 2, qMax(0, (room - m_pane->height()) / 2));
}

void Stage::resizeEvent(QResizeEvent *)
{
    const qreal ratio = devicePixelRatio();
    const QSize pixels = size() * ratio;
    const QSize fit = m_source.size().scaled(pixels, Qt::KeepAspectRatioByExpanding);
    const QImage picture = m_source.scaled(fit, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).copy((fit.width() - pixels.width()) / 2, (fit.height() - pixels.height()) / 2, pixels.width(), pixels.height());
    m_wallpaper = QPixmap::fromImage(picture);
    m_wallpaper.setDevicePixelRatio(ratio);
    m_blurred = QPixmap::fromImage(softened(picture, qMax(8, int(14 * ratio))));
    m_blurred.setDevicePixelRatio(ratio);
    place();
}

void Stage::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.drawPixmap(0, 0, m_wallpaper);
    p.setRenderHint(QPainter::Antialiasing);

    if (m_pane && m_pane->isVisible())
        paintShadow(&p, m_pane->geometry(), 7);

    if (!m_steps.isEmpty()) {
        const QRect b = bar();
        const int first = width() / 5, line = 7;
        p.fillRect(QRect(0, b.top(), width(), line), QColor(122, 148, 186));
        int x = 0;
        for (int i = 0; i < m_steps.size(); i++) {
            const int w = i == 0 ? first : (width() - first) / (m_steps.size() - 1);
            QLinearGradient green(0, b.top(), 0, b.top() + line);
            green.setStops({{0, QColor(178, 226, 84)}, {.5, QColor(138, 200, 40)}, {1, QColor(112, 176, 24)}});
            p.fillRect(QRectF(x, b.top(), w * m_parts[i], line), green);
            if (i > 0)
                p.fillRect(QRect(x, b.top() - 3, 2, line + 6), Qt::white);
            p.setPen(Qt::white);
            QFont number = big(3.1);
            number.setWeight(QFont::Light);
            p.setFont(number);
            const QString digit = QString::number(i + 1);
            const int nw = p.fontMetrics().horizontalAdvance(digit), nx = x + (i ? 14 : 18);
            p.drawText(QRect(nx, b.top() + 18, nw + 4, 56), Qt::AlignLeft | Qt::AlignVCenter, digit);
            p.setFont(font());
            p.drawText(QRect(nx + nw + 10, b.top() + 24, w, 22), Qt::AlignLeft | Qt::AlignVCenter, m_steps[i]);
            x += w;
        }
    }

    if (!m_big.isEmpty()) {
        QFont f = big(1.9);
        p.setFont(f);
        const int w = p.fontMetrics().horizontalAdvance(m_big), y = height() / 2;
        paintRing(&p, QRectF((width() - w) / 2. - 48, y - 16, 32, 32), m_angle);
        for (const QPoint &d : {QPoint(0, 1), QPoint(1, 1), QPoint(0, 0)}) {
            p.setPen(d.isNull() ? Qt::white : QColor(0, 20, 60, 130));
            p.drawText(QRect((width() - w) / 2, y - 24, w + 4, 48).translated(d), Qt::AlignVCenter | Qt::AlignLeft, m_big);
        }
        p.setPen(QColor(255, 255, 255, 225));
        p.setFont(font());
        p.drawText(QRect(0, y + 34, width(), 40), Qt::AlignHCenter | Qt::AlignTop, m_small);
    }
}

void Stage::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_F10 && e->modifiers() == Qt::ShiftModifier)
        Q_EMIT consoleRequested();
    else if (e->key() == Qt::Key_Escape && m_pane && m_pane->closable)
        Q_EMIT m_pane->closed();
    else
        QWidget::keyPressEvent(e);
}

void Stage::closeEvent(QCloseEvent *e)
{
    // Alt+F4 does the same as the red button of the window
    e->ignore();
    if (m_pane && m_pane->closable)
        Q_EMIT m_pane->closed();
}

void paintRing(QPainter *p, const QRectF &r, int angle)
{
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    const qreal thick = r.width() * .17;
    const QRectF ring = r.adjusted(thick / 2, thick / 2, -thick / 2, -thick / 2);
    p->setPen(QPen(QColor(255, 255, 255, 60), thick));
    p->drawEllipse(ring);
    QConicalGradient turn(r.center(), -angle);
    turn.setStops({{0, QColor(230, 252, 255)}, {.12, QColor(110, 226, 240)}, {.45, QColor(24, 158, 196, 210)}, {.8, QColor(16, 120, 170, 60)}, {1, QColor(16, 120, 170, 0)}});
    p->setPen(QPen(QBrush(turn), thick));
    p->drawEllipse(ring);
    p->restore();
}

// Choice

Choice::Choice(const QIcon &icon, const QString &title, const QString &text, QWidget *parent, int iconSize)
    : QAbstractButton(parent)
    , m_icon(icon)
    , m_text(text)
    , m_iconSize(iconSize)
    , m_hover(new Hover(this, 160))
{
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::PointingHandCursor);
    QSizePolicy policy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    policy.setHeightForWidth(true);
    setSizePolicy(policy);
    setTitle(title);
    setAccessibleDescription(text);
}

QSize Choice::sizeHint() const
{
    return {560, heightForWidth(560)};
}

int Choice::heightForWidth(int w) const
{
    const int text = QFontMetrics(font()).boundingRect(QRect(0, 0, w - m_iconSize - 34, 10000), Qt::TextWordWrap, m_text).height();
    return qMax((pictureSize ? pictureSize : m_iconSize) + 16, 12 + QFontMetrics(big(1.2)).height() + text + 14);
}

void Choice::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const bool on = isEnabled();
    const qreal hot = on ? m_hover->value() : 0;
    if (hot > 0 || (on && isDown())) {
        p.setOpacity(isDown() ? 1 : hot);
        QLinearGradient g(0, 0, 0, height());
        g.setStops({{0, Look::c(0xffffff)}, {1, isDown() ? Look::c(0xe4f1fb) : Look::c(0xf1f8fd)}});
        p.setBrush(g);
        p.setPen(QPen(Look::c(0x9fdcf4), 1));
        p.drawRoundedRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5), 3, 3);
        p.setOpacity(1);
    }
    if (on && hasFocus()) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(Look::c(0x9fdcf4), 1));
        p.drawRoundedRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5), 3, 3);
    }
    const int side = pictureSize ? pictureSize : m_iconSize;
    m_icon.paint(&p, QRect(10 + (m_iconSize - side) / 2, 10, side, side), Qt::AlignCenter, on ? QIcon::Normal : QIcon::Disabled);
    const int x = m_iconSize + 24;
    const QColor grey = palette().color(QPalette::Disabled, QPalette::Text);
    const QColor title = titleColor.isValid() ? titleColor : linkBlue();
    p.setPen(on ? Look::mix(title, linkBlue(), hot) : grey);
    p.setFont(big(1.2));
    const int th = p.fontMetrics().height();
    p.drawText(QRect(x, 9, width() - x - 10, th), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextShowMnemonic, QAbstractButton::text());
    p.setFont(font());
    p.setPen(on ? textColor.isValid() ? textColor : palette().color(QPalette::Text) : grey);
    p.drawText(QRect(x, 11 + th, width() - x - 10, height()), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, m_text);
}

void Choice::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter)
        click();
    else if (e->key() == Qt::Key_Down)
        focusNextChild();
    else if (e->key() == Qt::Key_Up)
        focusPreviousChild();
    else
        QAbstractButton::keyPressEvent(e);
}

// Logo

Logo::Logo(bool large, QWidget *parent)
    : QWidget(parent)
    , m_large(large)
{
    setFixedSize(sizeHint());
    setAccessibleName("Lin09");
}

QSize Logo::sizeHint() const
{
    return m_large ? QSize(280, 166) : QSize(280, 64);
}

void Logo::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QFont f = big(m_large ? 3.7 : 2.9);
    f.setWeight(QFont::Light);
    p.setFont(f);
    const QString word = "Lin09";
    const int w = p.fontMetrics().horizontalAdvance(word);
    if (m_large) {
        icon("lin09-logo-icon", "start-here").paint(&p, QRect((width() - 96) / 2, 0, 96, 96));
        p.setPen(QColor(0, 20, 60, 110));
        p.drawText(QRect(1, 97, width(), 66), Qt::AlignCenter, word);
        p.setPen(Qt::white);
        p.drawText(QRect(0, 96, width(), 66), Qt::AlignCenter, word);
    } else {
        const int left = (width() - w - 58) / 2;
        icon("lin09-logo-icon", "start-here").paint(&p, QRect(left, 8, 48, 48));
        p.setPen(palette().color(QPalette::Text));
        p.drawText(QRect(left + 58, 0, w + 8, height()), Qt::AlignVCenter | Qt::AlignLeft, word);
    }
}

// Help

static bool load(QTextBrowser *text, const QString &topic)
{
    QFile file("/usr/share/lin09/help/" + topic + ".md");
    if (topic.contains('/') || !file.open(QFile::ReadOnly))
        return false;
    QStringList lines = QString::fromUtf8(file.readAll()).split('\n');
    lines.removeIf([](const QString &line) { return line.startsWith("<!--"); });
    text->setMarkdown(lines.join('\n'));
    return true;
}

void showTopic(QWidget *parent, const QString &topic)
{
    Dialog d(parent, "Help and Support");
    auto *text = new QTextBrowser;
    text->setOpenLinks(false);
    text->setFrameShape(QFrame::NoFrame);
    text->setMinimumSize(560, 380);
    // only links to other topics work here: there is no browser and no Control Panel yet
    QObject::connect(text, &QTextBrowser::anchorClicked, text, [text](const QUrl &link) {
        if (link.scheme() == "topic")
            load(text, link.path());
    });
    load(text, topic);
    d.body()->addWidget(text);
    d.addButton("Close", true);
    d.choose();
}
}
