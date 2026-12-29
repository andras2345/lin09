// SPDX-License-Identifier: GPL-2.0-or-later
#include "ribbon.h"
#include "look.h"
#include <QGridLayout>
#include <QHelpEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QShortcut>
#include <QToolTip>

namespace Lin09
{
using Look::c;
static Look::Plate orange() { return Look::dark ? Look::toolHot() : Look::plate(0xf0c35a, 0xfffaea, 0xffeeb8, 0xffdf86, 0xffeeb4); }
static Look::Plate orangeDown() { return Look::dark ? Look::toolDown() : Look::plate(0xc28a30, 0xffdd9a, 0xffc974, 0xffb64c, 0xffd77c); }
static Look::Plate orangeOn() { return Look::dark ? Look::toolDown() : Look::plate(0xd09a3c, 0xffe7a8, 0xffd886, 0xffc862, 0xffe394); }

RibbonButton::RibbonButton(Kind kind, QWidget *parent) : QToolButton(parent), m_kind(kind), m_hover(new Hover(this))
{
    setAutoRaise(true);
    setFocusPolicy(Qt::NoFocus);
    setIconSize(kind == Large ? QSize(32, 32) : QSize(16, 16));
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}
QStringList RibbonButton::lines() const
{
    const QString t = text();
    if (m_kind != Large || QFontMetrics(font()).horizontalAdvance(t) < 48 || !t.contains(' '))
        return {t};
    // the space nearest to the middle
    int best = -1;
    for (int i = t.indexOf(' '); i >= 0; i = t.indexOf(' ', i + 1))
        if (best < 0 || qAbs(i - t.size() / 2) < qAbs(best - t.size() / 2))
            best = i;
    return {t.left(best), t.mid(best + 1)};
}
QSize RibbonButton::sizeHint() const
{
    const QFontMetrics fm(font());
    const int arrow = menu() ? 11 : 0;
    if (m_kind == IconOnly)
        return {24 + arrow, 24};
    if (m_kind == Small)
        return {24 + fm.horizontalAdvance(text()) + 6 + arrow, 24};
    const QStringList l = lines();
    int w = 42;
    for (int i = 0; i < l.size(); i++)
        w = qMax(w, fm.horizontalAdvance(l[i]) + 8 + (i == 1 ? arrow : 0));
    return {w, 72};
}
void RibbonButton::paintEvent(QPaintEvent *)
{
    Look::dark = isDark(this);
    QPainter p(this);
    const bool open = menu() && menu()->isVisible(), split = menu() && popupMode() == MenuButtonPopup;
    const qreal h = isEnabled() ? m_hover->value() : 0;
    const QRectF r = QRectF(rect());
    if (isChecked() || isDown() || open)
        Look::paint(&p, r, isDown() || open ? orangeDown() : Look::mix(orangeOn(), orange(), h * .4), {3, 3, 3, 3}, isDown() || open ? .6 : 0);
    else if (h > 0) {
        p.setOpacity(h);
        Look::paint(&p, r, orange());
        if (split) {
            p.setPen(c(0xe0b050));
            m_kind == Large ? p.drawLine(QPointF(1.5, 40.5), QPointF(width() - 2.5, 40.5)) : p.drawLine(QPointF(width() - 13.5, 2), QPointF(width() - 13.5, height() - 3));
        }
        p.setOpacity(1);
    }
    const QColor ink = isEnabled() ? c(0x1e395b) : c(0x9aa6b5);
    const auto mode = isEnabled() ? QIcon::Normal : QIcon::Disabled;
    const QFontMetrics fm(font());
    p.setPen(ink);
    const int arrow = menu() ? 11 : 0;
    if (m_kind == Large) {
        icon().paint(&p, QRect((width() - 32) / 2, 4, 32, 32), Qt::AlignCenter, mode);
        const QStringList l = lines();
        for (int i = 0; i < l.size(); i++) {
            const int room = i == 1 && arrow ? arrow : 0;
            p.drawText(QRect(0, 39 + i * (fm.height() - 1), width() - room, fm.height()), Qt::AlignHCenter | Qt::AlignVCenter, l[i]);
        }
        if (arrow)
            Look::arrow(&p, l.size() > 1 ? QRectF(width() / 2. + (fm.horizontalAdvance(l[1]) - arrow) / 2. + 2, 39 + fm.height() - 1, 10, fm.height()) : QRectF(0, 39 + fm.height(), width(), 11), Qt::DownArrow, ink, 6);
    } else {
        icon().paint(&p, QRect(4, (height() - 16) / 2, 16, 16), Qt::AlignCenter, mode);
        if (m_kind == Small)
            p.drawText(QRect(24, 0, width() - 24, height()), Qt::AlignVCenter, text());
        if (arrow)
            Look::arrow(&p, QRectF(width() - 13, 0, 11, height()), Qt::DownArrow, ink, 6);
    }
}

void RibbonButton::mousePressEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton || !menu() || popupMode() != MenuButtonPopup)
        return QToolButton::mousePressEvent(e);
    // the part with the arrow opens the menu: the lower one of a large button, the right one of a small button
    if (m_kind == Large ? e->position().y() > 40 : e->position().x() > width() - 14)
        showMenu();
    else
        QAbstractButton::mousePressEvent(e);
}

RibbonGroup::RibbonGroup(const QString &title, const QIcon &icon, QWidget *parent) : QWidget(parent), m_title(title), m_content(new QWidget(this)), m_button(new RibbonButton(RibbonButton::Large, this))
{
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
    auto l = new QHBoxLayout(this);
    l->setContentsMargins(4, 2, 5, 17);
    l->setSpacing(0);
    l->addWidget(m_content);
    l->addWidget(m_button, 0, Qt::AlignTop);
    m_row = new QHBoxLayout(m_content);
    m_row->setContentsMargins(0, 0, 0, 0);
    m_row->setSpacing(2);
    m_button->hide();
    m_button->setText(title);
    m_button->setIcon(icon);
    connect(m_button, &QToolButton::clicked, this, [this] {
        // the group's contents in a small window below
        auto pop = new QFrame(this, Qt::Popup);
        pop->setAttribute(Qt::WA_DeleteOnClose);
        pop->setFrameShape(QFrame::StyledPanel);
        auto b = new QHBoxLayout(pop);
        b->setContentsMargins(6, 6, 6, 6);
        b->addWidget(m_content);
        m_content->show();
        connect(pop, &QObject::destroyed, this, [this] { });
        pop->installEventFilter(this);
        pop->adjustSize();
        pop->move(mapToGlobal(QPoint(0, height())));
        pop->show();
        struct Back : QObject {
            RibbonGroup *g;
            Back(QObject *o, RibbonGroup *g) : QObject(o), g(g) { o->installEventFilter(this); }
            bool eventFilter(QObject *, QEvent *e) override
            {
                if (e->type() == QEvent::Close || e->type() == QEvent::Hide) {
                    g->m_content->setParent(g);
                    static_cast<QHBoxLayout *>(g->layout())->insertWidget(0, g->m_content);
                    g->m_content->setVisible(!g->m_collapsed);
                }
                return false;
            }
        };
        new Back(pop, this);
    });
}
RibbonButton *RibbonGroup::button(QAction *a, QMenu *menu, RibbonButton::Kind kind)
{
    auto b = new RibbonButton(kind);
    b->setDefaultAction(a);
    b->setIconSize(kind == RibbonButton::Large ? QSize(32, 32) : QSize(16, 16));
    if (menu) {
        b->setMenu(menu);
        b->setPopupMode(QToolButton::MenuButtonPopup);
    }
    return b;
}
RibbonButton *RibbonGroup::addLarge(QAction *a, QMenu *menu, bool menuOnly)
{
    m_small = nullptr;
    auto b = button(a, menu, RibbonButton::Large);
    if (menuOnly)
        b->setPopupMode(QToolButton::InstantPopup);
    m_row->addWidget(b, 0, Qt::AlignTop);
    return b;
}
RibbonButton *RibbonGroup::addSmall(QAction *a, QMenu *menu, bool menuOnly, bool text)
{
    if (!m_small || m_smallCount == 3) {
        m_small = new QGridLayout;
        m_small->setContentsMargins(0, 0, 0, 0);
        m_small->setVerticalSpacing(0);
        m_row->addLayout(m_small);
        m_smallCount = 0;
    }
    auto b = button(a, menu, text ? RibbonButton::Small : RibbonButton::IconOnly);
    if (menuOnly)
        b->setPopupMode(QToolButton::InstantPopup);
    m_small->addWidget(b, m_smallCount++, 0, Qt::AlignLeft | Qt::AlignTop);
    m_small->setRowStretch(3, 1);
    return b;
}
void RibbonGroup::addWidget(QWidget *w)
{
    m_small = nullptr;
    m_row->addWidget(w, 0, Qt::AlignTop);
}
void RibbonGroup::addRows(const QList<QList<QWidget *>> &rows)
{
    m_small = nullptr;
    auto v = new QVBoxLayout;
    v->setSpacing(rows.size() == 2 ? 8 : 0);
    v->setContentsMargins(2, rows.size() == 2 ? 7 : 0, 2, 0);
    for (const auto &r : rows) {
        auto h = new QHBoxLayout;
        h->setSpacing(1);
        for (QWidget *w : r)
            h->addWidget(w);
        h->addStretch();
        v->addLayout(h);
    }
    v->addStretch();
    m_row->addLayout(v);
}
QWidget *RibbonGroup::gap(int px)
{
    auto w = new QWidget;
    w->setFixedWidth(px);
    return w;
}
void RibbonGroup::setCollapsed(bool on)
{
    if (m_collapsed == on)
        return;
    m_collapsed = on;
    m_content->setVisible(!on);
    m_button->setVisible(on);
}
int RibbonGroup::fullWidth() const { return qMax(m_content->sizeHint().width(), QFontMetrics(font()).horizontalAdvance(m_title)) + 9; }
int RibbonGroup::smallWidth() const { return m_button->sizeHint().width() + 9; }
void RibbonGroup::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setPen(c(0x6b7c96));
    p.drawText(QRect(0, height() - 18, width() - 1, 16), Qt::AlignCenter, m_title);
    QLinearGradient g(0, 0, 0, height());
    g.setColorAt(0, c(0xbccde2, 0)), g.setColorAt(.25, c(0xbccde2)), g.setColorAt(.75, c(0xbccde2)), g.setColorAt(1, c(0xbccde2, 0));
    p.fillRect(width() - 2, 0, 1, height(), g);
    p.fillRect(width() - 1, 0, 1, height(), Look::light(.8));
}

RibbonPage::RibbonPage(QWidget *parent) : QWidget(parent), m_layout(new QHBoxLayout(this))
{
    m_layout->setContentsMargins(2, 1, 2, 1);
    m_layout->setSpacing(1);
    m_layout->addStretch();
}
RibbonGroup *RibbonPage::addGroup(const QString &title, const QIcon &icon)
{
    auto g = new RibbonGroup(title, icon, this);
    m_layout->insertWidget(m_groups.size(), g);
    m_groups << g;
    return g;
}
void RibbonPage::resizeEvent(QResizeEvent *)
{
    // the groups at the right shrink to one button when the window gets too narrow
    int need = 6 + int(m_groups.size());
    for (auto g : std::as_const(m_groups))
        need += g->fullWidth();
    for (int i = m_groups.size() - 1; i >= 0; i--) {
        const bool shrink = need > width() && m_groups[i]->fullWidth() > m_groups[i]->smallWidth();
        if (shrink)
            need -= m_groups[i]->fullWidth() - m_groups[i]->smallWidth();
        m_groups[i]->setCollapsed(shrink);
    }
}

Ribbon::Ribbon(QWidget *parent) : QWidget(parent), m_file(new QMenu(this))
{
    setMouseTracking(true);
    setFixedHeight(TabHeight + BodyHeight);
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    connect(new QShortcut(QKeySequence(Qt::ALT | Qt::Key_F), this), &QShortcut::activated, this, &Ribbon::openFileMenu);
    connect(new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_F1), this), &QShortcut::activated, this, [this] { setMinimized(!m_min); });
}
void Ribbon::openFileMenu()
{
    m_fileOpen = true;
    update();
    m_file->exec(mapToGlobal(QPoint(2, TabHeight)));
    m_fileOpen = false;
    update();
}
RibbonPage *Ribbon::addPage(const QString &title)
{
    auto p = new RibbonPage(this);
    m_titles << title;
    m_pages << p;
    p->setVisible(m_pages.size() == 1);
    p->setGeometry(0, TabHeight, width(), BodyHeight - 2);
    return p;
}
void Ribbon::setCurrent(int i)
{
    m_current = i;
    for (int k = 0; k < m_pages.size(); k++)
        m_pages[k]->setVisible(k == i && !m_min);
    update();
}
void Ribbon::setPageShown(int i, bool on)
{
    on ? void(m_hidden.remove(i)) : void(m_hidden.insert(i));
    if (!on && m_current == i)
        setCurrent(0);
    update();
}
void Ribbon::setMinimized(bool on)
{
    m_min = on;
    setFixedHeight(TabHeight + (on ? 0 : BodyHeight));
    setCurrent(m_current);
}
void Ribbon::resizeEvent(QResizeEvent *)
{
    for (auto p : std::as_const(m_pages))
        p->setGeometry(0, TabHeight, width(), BodyHeight - 2);
}
QRect Ribbon::tabRect(int i) const
{
    int x = 62;
    const QFontMetrics fm(font());
    for (int k = 0; k < i; k++)
        x += m_hidden.contains(k) ? 0 : fm.horizontalAdvance(m_titles[k]) + 28;
    if (m_hidden.contains(i))
        return {};
    return {x, 1, fm.horizontalAdvance(m_titles[i]) + 26, TabHeight - 1};
}
int Ribbon::at(const QPoint &p) const
{
    if (p.y() >= TabHeight)
        return -1;
    if (p.x() < 58)
        return -2;
    if (!m_help.isEmpty() && p.x() > width() - 26)
        return -4;
    if (p.x() > width() - 48 && p.x() <= width() - 26)
        return -3;
    for (int i = 0; i < m_titles.size(); i++)
        if (tabRect(i).contains(p))
            return i;
    return -1;
}
void Ribbon::paintEvent(QPaintEvent *)
{
    Look::dark = isDark(this);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QLinearGradient t(0, 0, 0, TabHeight);
    t.setColorAt(0, c(0xdfe9f5)), t.setColorAt(1, c(0xe9f1fa));
    p.fillRect(0, 0, width(), TabHeight, t);
    // the blue button with the page
    const QRectF f(2, 1, 56, TabHeight - 2);
    const bool hot = m_hover == -2 || m_fileOpen;
    Look::Plate b{QColor(0x1f4b8e), QColor(hot ? 0x7db8f2 : 0x5e9ae0), QColor(hot ? 0x4b90e0 : 0x3673c4), QColor(hot ? 0x2a74cf : 0x1d57a8), QColor(hot ? 0x62c0f4 : 0x3f8cd8)};
    Look::paint(&p, f, b, {3, 3, 0, 0}, m_fileOpen, QColor(255, 255, 255, 130));
    p.setPen(QPen(Qt::white, 1.2));
    p.setBrush(QColor(255, 255, 255, 70));
    p.drawRect(QRectF(20.5, 6.5, 12, 11));
    p.drawLine(QPointF(22.5, 10), QPointF(30.5, 10)), p.drawLine(QPointF(22.5, 12.5), QPointF(30.5, 12.5)), p.drawLine(QPointF(22.5, 15), QPointF(28, 15));
    Look::arrow(&p, QRectF(36, 4, 10, 18), Qt::DownArrow, Qt::white, 6);
    if (!m_min) {
        QLinearGradient g(0, TabHeight, 0, height());
        g.setColorAt(0, c(0xfcfdff)), g.setColorAt(.35, c(0xf1f6fc)), g.setColorAt(1, c(0xdde8f4));
        p.fillRect(0, TabHeight, width(), BodyHeight, g);
        p.fillRect(0, height() - 2, width(), 1, c(0xaabdd6));
        p.fillRect(0, height() - 1, width(), 1, Look::light(.8));
    }
    p.setPen(c(0xb4c6dd));
    p.drawLine(QPointF(0, TabHeight - .5), QPointF(width(), TabHeight - .5));
    for (int i = 0; i < m_titles.size(); i++) {
        const QRectF r = tabRect(i);
        if (r.isEmpty())
            continue;
        if (i == m_current && !m_min) {
            QLinearGradient g(r.topLeft(), r.bottomLeft());
            g.setColorAt(0, c(0xffffff)), g.setColorAt(1, c(0xfcfdff));
            p.setBrush(g);
            p.setPen(c(0xb4c6dd));
            p.drawPath(Look::rounded(r.adjusted(.5, .5, -.5, 2), 3, 3, 0, 0));
            p.fillRect(r.adjusted(1, r.height() - 2, -1, 1), c(0xfcfdff));
        } else if (i == m_hover) {
            QLinearGradient g(r.topLeft(), r.bottomLeft());
            g.setColorAt(0, c(0xf6fafe)), g.setColorAt(1, c(0xe2edf9));
            p.setBrush(g);
            p.setPen(c(0xc3d4e8));
            p.drawPath(Look::rounded(r.adjusted(.5, .5, -.5, -1), 3, 3, 0, 0));
        }
        p.setPen(c(0x1e395b));
        p.drawText(r, Qt::AlignCenter, m_titles[i]);
    }
    p.setPen(QPen(c(0x4a6a92), 1.8));
    const qreal y = TabHeight / 2. - (m_min ? 1.5 : -1.5), d = m_min ? 4 : -4;
    p.drawPolyline(QPolygonF({QPointF(width() - 41, y), QPointF(width() - 37, y + d), QPointF(width() - 33, y)}));
    if (!m_help.isEmpty())
        icon("help-contents").paint(&p, QRect(width() - 23, 4, 16, 16));
}
void Ribbon::mousePressEvent(QMouseEvent *e)
{
    const int i = at(e->position().toPoint());
    if (i == -2)
        openFileMenu();
    else if (i == -3)
        setMinimized(!m_min);
    else if (i == -4)
        help(m_help);
    else if (i >= 0) {
        if (m_min)
            setMinimized(false);
        setCurrent(i);
    }
}
void Ribbon::mouseDoubleClickEvent(QMouseEvent *e)
{
    if (at(e->position().toPoint()) >= 0)
        setMinimized(!m_min);
}
void Ribbon::mouseMoveEvent(QMouseEvent *e)
{
    const int i = at(e->position().toPoint());
    if (i != m_hover) {
        m_hover = i;
        update();
    }
}
void Ribbon::leaveEvent(QEvent *)
{
    m_hover = -1;
    update();
}
void Ribbon::wheelEvent(QWheelEvent *e)
{
    const int to = m_current + (e->angleDelta().y() < 0 ? 1 : -1);
    if (e->position().y() < TabHeight && !m_min && to >= 0 && to < m_pages.size() && !m_hidden.contains(to))
        setCurrent(to);
}

Gallery::Gallery(const QSize &cell, int columns, int rows, QWidget *parent) : QWidget(parent), m_cell(cell), m_columns(columns), m_rows(rows)
{
    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}
void Gallery::add(const QIcon &icon, const QString &tip) { m_items << qMakePair(icon, tip); update(); }
QSize Gallery::sizeHint() const { return {m_columns * m_cell.width() + 4 + 16, m_rows * m_cell.height() + 4}; }
int Gallery::at(const QPoint &p) const
{
    const int x = (p.x() - 2) / m_cell.width(), y = (p.y() - 2) / m_cell.height();
    if (p.x() >= width() - 16)
        return -2 - qBound(0, p.y() * 3 / height(), 2); // -2 up, -3 down, -4 all
    const int i = (m_top + y) * m_columns + x;
    return p.x() >= 2 && p.y() >= 2 && x < m_columns && y < m_rows && i < m_items.size() ? i : -1;
}
void Gallery::paintEvent(QPaintEvent *)
{
    Look::dark = isDark(this);
    QPainter p(this);
    p.setPen(c(0xb9cbe2));
    p.setBrush(c(0xffffff));
    p.drawRect(0, 0, width() - 1, height() - 1);
    for (int i = m_top * m_columns; i < qMin(int(m_items.size()), (m_top + m_rows) * m_columns); i++) {
        const QRect r(2 + i % m_columns * m_cell.width(), 2 + (i / m_columns - m_top) * m_cell.height(), m_cell.width(), m_cell.height());
        if (i == m_current || i == m_hover)
            Look::paint(&p, r, i == m_current ? orangeOn() : orange(), {2, 2, 2, 2});
        m_items[i].first.paint(&p, r.adjusted(3, 3, -3, -3));
    }
    const int last = (m_items.size() - 1) / m_columns - m_rows + 1;
    for (int k = 0; k < 3; k++) {
        const QRectF r(width() - 16, k * height() / 3., 16, height() / 3.);
        Look::paint(&p, r, m_hover == -2 - k ? orange() : Look::plate(0xb9cbe2, 0xfafcff, 0xeef4fb, 0xe2ecf7, 0xe8f0f9), {0, 0, 0, 0});
        const bool on = k == 0 ? m_top > 0 : k == 1 ? m_top < last : true;
        Look::arrow(&p, r.translated(0, k == 2 ? 1.5 : 0), k == 0 ? Qt::UpArrow : Qt::DownArrow, on ? c(0x1e395b) : c(0xa9b7c9), 6);
        if (k == 2)
            p.fillRect(QRectF(r.center().x() - 3, r.top() + 5, 6, 1), c(0x1e395b));
    }
}
void Gallery::mousePressEvent(QMouseEvent *e)
{
    const int i = at(e->position().toPoint()), last = qMax(0, int(m_items.size() - 1) / m_columns - m_rows + 1);
    if (i >= 0) {
        m_current = i;
        Q_EMIT picked(i);
    } else if (i == -2)
        m_top = qMax(0, m_top - 1);
    else if (i == -3)
        m_top = qMin(last, m_top + 1);
    else if (i == -4)
        showAll();
    update();
}
void Gallery::showAll()
{
    QMenu m(this);
    for (int i = 0; i < m_items.size(); i++)
        connect(m.addAction(m_items[i].first, m_items[i].second), &QAction::triggered, this, [this, i] {
            m_current = i;
            m_top = qBound(0, i / m_columns, qMax(0, int(m_items.size() - 1) / m_columns - m_rows + 1));
            update();
            Q_EMIT picked(i);
        });
    m.exec(mapToGlobal(QPoint(0, height())));
}
void Gallery::mouseMoveEvent(QMouseEvent *e)
{
    const int i = at(e->position().toPoint());
    if (i != m_hover) {
        m_hover = i;
        update();
    }
}
void Gallery::leaveEvent(QEvent *)
{
    m_hover = -1;
    update();
}
void Gallery::wheelEvent(QWheelEvent *e)
{
    m_top = qBound(0, m_top + (e->angleDelta().y() < 0 ? 1 : -1), qMax(0, int(m_items.size() - 1) / m_columns - m_rows + 1));
    update();
}
bool Gallery::event(QEvent *e)
{
    if (e->type() == QEvent::ToolTip) {
        const int i = at(static_cast<QHelpEvent *>(e)->pos());
        if (i >= 0)
            QToolTip::showText(static_cast<QHelpEvent *>(e)->globalPos(), m_items[i].second, this);
        else
            QToolTip::hideText();
        return true;
    }
    return QWidget::event(e);
}
}
