// SPDX-License-Identifier: GPL-2.0-or-later
// "Display": the size of text and other items, "Screen Resolution", "Night Light"
#include "look.h"
#include "pages.h"
#include "propertysheet.h"
#include "system.h"
#include <KConfigGroup>
#include <KScreen/Config>
#include <KScreen/ConfigMonitor>
#include <KScreen/EDID>
#include <KScreen/GetConfigOperation>
#include <KScreen/Mode>
#include <KScreen/Output>
#include <KScreen/SetConfigOperation>
#include <KSharedConfig>
#include <LayerShellQt/window.h>
#include <QCheckBox>
#include <QComboBox>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRadioButton>
#include <QScreen>
#include <QSlider>
#include <QTabWidget>
#include <QTimeEdit>
#include <QTimer>
#include <QVBoxLayout>
#include <QWindow>

using namespace Lin09;
using KScreen::ConfigPtr;
using KScreen::Output;
using KScreen::OutputPtr;

static ConfigPtr screensNow()
{
    auto *get = new KScreen::GetConfigOperation;
    return get->exec() ? get->config() : ConfigPtr();
}

/// The connected ones in the order of their numbers: the main display first
static QList<OutputPtr> displays(const ConfigPtr &c)
{
    QList<OutputPtr> l;
    if (c)
        for (const auto &o : c->outputs())
            if (o->isConnected())
                l << o;
    std::stable_sort(l.begin(), l.end(), [](const OutputPtr &a, const OutputPtr &b) { return a->id() < b->id(); });
    return l;
}

static QString nameOf(const OutputPtr &o)
{
    if (o->type() == Output::Panel)
        return "Mobile PC Display";
    const auto n = (o->vendor() + " " + o->model()).simplified();
    return n.isEmpty() ? "Generic Monitor (" + o->name() + ")" : n;
}

static KScreen::ModePtr modeOf(const OutputPtr &o)
{
    if (const auto m = o->currentMode())
        return m;
    return o->mode(o->preferredModeId());
}
static QSize pixels(const OutputPtr &o)
{
    const auto m = modeOf(o);
    return m ? m->size() : o->size();
}

/// Uses the settings, and takes them back after a quarter of a minute without an answer: a screen that stays black can't be asked.
static bool useScreens(QWidget *window, const ConfigPtr &now, const ConfigPtr &before)
{
    if (!KScreen::Config::canBeApplied(now)) {
        error(window, "Display Settings", "The displays can't be used like this", "Choose another resolution or another arrangement.");
        return false;
    }
    auto *set = new KScreen::SetConfigOperation(now);
    if (!set->exec()) {
        error(window, "Display Settings", "The display settings could not be changed", set->errorString().toHtmlEscaped());
        return false;
    }
    Dialog d(window, "Display Settings");
    d.setInstruction("Do you want to keep these display settings?", icon("dialog-question"));
    int left = 15;
    auto *text = label({});
    d.body()->addWidget(text);
    d.addButton("&Keep changes");
    d.addButton("&Revert", true);
    QTimer t;
    const auto tick = [&] {
        text->setText(QString("Reverting to previous display settings in %1 second%2.").arg(left).arg(left == 1 ? "" : "s"));
        if (left-- <= 0)
            d.reject();
    };
    QObject::connect(&t, &QTimer::timeout, &d, tick);
    tick();
    t.start(1000);
    if (d.choose() == 0)
        return true;
    (new KScreen::SetConfigOperation(before))->exec();
    return false;
}

// ---------------------------------------------------------------- the monitors

namespace
{
/// Blue screens with numbers; they are pulled to where they stand on the desk
class Monitors : public QWidget
{
    Q_OBJECT
public:
    Monitors() { setMinimumHeight(150), setMouseTracking(true); }
    void show(const QList<OutputPtr> &l, int selected) { m_list = l, m_selected = selected, update(); }
    int selected() const { return m_selected; }

Q_SIGNALS:
    void chosen(int n);
    void moved();

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        lay();
        for (int i = 0; i < m_list.size(); ++i) {
            const auto r = m_rects.value(i);
            const bool on = i == m_selected, off = !m_list[i]->isEnabled();
            const QColor frame = on ? QColor(0x3f, 0xb1, 0xec) : QColor(0x8f, 0x9d, 0xad);
            p.setPen(Qt::NoPen);
            QLinearGradient edge(r.topLeft(), r.bottomRight());
            edge.setColorAt(0, frame.lighter(118)), edge.setColorAt(1, frame.darker(108));
            p.setBrush(edge);
            p.drawRoundedRect(r, 3, 3);
            const auto in = r.adjusted(4, 4, -4, -4);
            QLinearGradient g(in.topLeft(), in.bottomLeft());
            g.setColorAt(0, off ? QColor(0x77, 0x7f, 0x8a) : QColor(0x5a, 0x7c, 0xc4));
            g.setColorAt(1, off ? QColor(0x4e, 0x55, 0x5e) : QColor(0x2f, 0x4c, 0x96));
            p.setBrush(g);
            p.drawRect(in);
            p.save();
            p.setClipRect(in);
            // two small windows and a taskbar
            p.setPen(QPen(QColor(0, 0, 0, 60), 1));
            p.setBrush(QColor(255, 255, 255, off ? 40 : 90));
            p.drawRect(QRectF(in.x() + in.width() * .52, in.y() + in.height() * .14, in.width() * .4, in.height() * .46));
            p.setBrush(QColor(255, 255, 255, off ? 60 : 200));
            p.drawRect(QRectF(in.x() + in.width() * .06, in.y() + in.height() * .4, in.width() * .34, in.height() * .44));
            p.fillRect(QRectF(in.x(), in.bottom() - 5, in.width(), 5), QColor(20, 40, 80, 150));
            p.restore();
            const qreal d = qMin(in.width(), in.height()) * .74;
            const QRectF c(in.center() - QPointF(d / 2, d / 2), QSizeF(d, d));
            p.setBrush(off ? QColor(70, 74, 80, 220) : QColor(0x1c, 0x32, 0x86, 225));
            p.setPen(QPen(QColor(255, 255, 255, 235), qMax(2., d * .07)));
            p.drawEllipse(c);
            QFont f = font();
            f.setPixelSize(qMax(12, int(d * .56)));
            f.setBold(true);
            p.setFont(f);
            p.setPen(Qt::white);
            p.drawText(c, Qt::AlignCenter, QString::number(i + 1));
        }
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        for (int i = m_list.size() - 1; i >= 0; --i)
            if (m_rects.value(i).contains(e->position())) {
                m_selected = i;
                m_drag = m_list[i]->isEnabled() && m_list.size() > 1;
                m_from = e->position(), m_start = m_list[i]->pos();
                m_scale = m_factor;
                update();
                Q_EMIT chosen(i);
                return;
            }
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (!m_drag || !(e->buttons() & Qt::LeftButton) || (e->position() - m_from).manhattanLength() < 4)
            return;
        m_hold = true;
        const auto by = (e->position() - m_from) / m_scale;
        m_list[m_selected]->setPos(m_start + by.toPoint());
        update();
    }
    void mouseReleaseEvent(QMouseEvent *) override
    {
        if (m_hold)
            snap(), Q_EMIT moved();
        m_drag = m_hold = false;
        update();
    }

private:
    static QSize logical(const OutputPtr &o)
    {
        auto s = pixels(o);
        if (o->rotation() == Output::Left || o->rotation() == Output::Right)
            s.transpose();
        return (QSizeF(s) / qMax(.1, o->scale())).toSize();
    }
    /// Displays touch each other without a gap, or the pointer could not go from one to the other
    void snap()
    {
        const auto o = m_list[m_selected];
        QRect r(o->pos(), logical(o));
        QPoint best;
        int least = INT_MAX;
        for (const auto &other : std::as_const(m_list)) {
            if (other == o || !other->isEnabled())
                continue;
            const QRect b(other->pos(), logical(other));
            const int y = qBound(b.top() - r.height() + 40, r.y(), b.bottom() - 40), x = qBound(b.left() - r.width() + 40, r.x(), b.right() - 40);
            const auto line = [](int v, int to) { return qAbs(v - to) < 120 ? to : v; };
            for (const auto &c : {QPoint(b.right() + 1, line(y, b.top())), QPoint(b.left() - r.width(), line(y, b.top())), QPoint(line(x, b.left()), b.bottom() + 1), QPoint(line(x, b.left()), b.top() - r.height())}) {
                bool free = true;
                for (const auto &x : std::as_const(m_list))
                    free &= x == o || !x->isEnabled() || !QRect(x->pos(), logical(x)).intersects(QRect(c, r.size()));
                if (const int d = (c - r.topLeft()).manhattanLength(); free && d < least)
                    least = d, best = c;
            }
        }
        if (least < INT_MAX)
            o->setPos(best);
        // the corner of all displays together is 0, 0
        QPoint corner(INT_MAX, INT_MAX);
        for (const auto &x : std::as_const(m_list))
            if (x->isEnabled())
                corner = {qMin(corner.x(), x->pos().x()), qMin(corner.y(), x->pos().y())};
        for (const auto &x : std::as_const(m_list))
            if (x->isEnabled())
                x->setPos(x->pos() - corner);
    }
    void lay()
    {
        QList<QRectF> l;
        QRectF all;
        int offX = 0;
        for (const auto &o : std::as_const(m_list))
            if (o->isEnabled())
                offX = qMax(offX, o->pos().x() + logical(o).width());
        QHash<QPoint, int> same; // duplicated displays lie at the same place: show them a little apart
        for (const auto &o : std::as_const(m_list)) {
            QRectF r(o->pos(), logical(o));
            if (!o->isEnabled())
                r.moveTo(offX + 60, 0), offX += int(r.width()) + 60;
            else if (const int n = same[o->pos()]++)
                r.translate(r.width() * .16 * n, r.height() * .16 * n);
            l << r;
            all |= r;
        }
        if (!m_hold) {
            m_factor = all.isEmpty() ? 1 : qMin((width() - 24) / all.width(), (height() - 24) / all.height());
            m_factor = qMin(m_factor, 104. / qMax(1., l.value(0).width())); // one display alone stays small
            m_off = QPointF(width() / 2., height() / 2.) - all.center() * m_factor;
        }
        m_rects.clear();
        for (const auto &r : std::as_const(l))
            m_rects << QRectF(r.topLeft() * m_factor + m_off, r.size() * m_factor).adjusted(1, 1, -1, -1);
    }
    QList<OutputPtr> m_list;
    QList<QRectF> m_rects;
    int m_selected = 0;
    bool m_drag = false, m_hold = false;
    QPointF m_from, m_off;
    QPoint m_start;
    qreal m_factor = 1, m_scale = 1;
};

/// A large number in the corner of a display
class Number : public QWidget
{
public:
    Number(QScreen *s, int n) : m_n(n)
    {
        setAttribute(Qt::WA_DeleteOnClose);
        setAttribute(Qt::WA_TranslucentBackground);
        setWindowFlags(Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus | Qt::WindowTransparentForInput);
        setFixedSize(220, 260);
        winId();
        windowHandle()->setScreen(s);
        if (auto *l = LayerShellQt::Window::get(windowHandle())) {
            l->setLayer(LayerShellQt::Window::LayerOverlay);
            l->setAnchors({LayerShellQt::Window::AnchorLeft | LayerShellQt::Window::AnchorBottom});
            l->setMargins({40, 0, 0, 60});
            l->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityNone);
            l->setExclusiveZone(-1);
        }
        show();
        QTimer::singleShot(2500, this, &QWidget::close);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QFont f = font();
        f.setPixelSize(230);
        f.setBold(true);
        QPainterPath path;
        path.addText(20, 225, f, QString::number(m_n));
        p.setPen(QPen(Qt::black, 6));
        p.drawPath(path);
        p.fillPath(path, Qt::white);
    }

private:
    int m_n;
};

// ---------------------------------------------------------------- Screen Resolution

class ResolutionPage : public Sheet
{
public:
    explicit ResolutionPage(Panel *panel) : Sheet(panel)
    {
        pane = false;
        body()->setContentsMargins(60, 20, 60, 14);
        m_before = screensNow();
        m_now = m_before ? m_before->clone() : ConfigPtr();
        m_list = displays(m_now);
        body()->addWidget(label(m_list.size() > 1 ? "Change the appearance of your displays" : "Change the appearance of your display", 1.32, blue(), false));
        gap(8);
        auto *frame = new QFrame;
        frame->setObjectName("monitors");
        frame->setStyleSheet(QString("QFrame#monitors { border: 1px solid %1; }").arg(Look::c(0x8e99a6).name()));
        auto *h = new QHBoxLayout(frame);
        h->setContentsMargins(12, 10, 12, 10);
        h->addWidget(m_monitors = new Monitors, 1);
        auto *buttons = new QVBoxLayout;
        auto *detect = new QPushButton("Dete&ct"), *identify = new QPushButton("&Identify");
        buttons->addWidget(detect), buttons->addWidget(identify), buttons->addStretch(1);
        h->addLayout(buttons);
        add(frame);
        gap(6);
        auto *g = new QGridLayout;
        g->setHorizontalSpacing(26);
        g->setVerticalSpacing(9);
        g->setColumnStretch(2, 1);
        int row = 0;
        const auto line = [&](const QString &name) {
            auto *b = new QComboBox;
            g->addWidget(PropertySheet::caption(name, b), row, 0);
            g->addWidget(b, row++, 1, Qt::AlignLeft);
            return b;
        };
        m_display = line("Di&splay:"), m_size = line("&Resolution:"), m_turn = line("&Orientation:"), m_many = line("&Multiple displays:");
        m_size->setMaxVisibleItems(16);
        for (const auto &[r, name] : {std::pair{Output::None, "Landscape"}, {Output::Right, "Portrait"}, {Output::Inverted, "Landscape (flipped)"}, {Output::Left, "Portrait (flipped)"}})
            m_turn->addItem(name, int(r));
        add(g);
        m_main = new QCheckBox("Make this my &main display");
        m_isMain = label("This is currently your main display.");
        add(m_main), add(m_isMain);
        auto *advanced = new Link("Advanced settings", nullptr, [this] { more(); });
        advanced->wrap = false;
        add(advanced, 0, Qt::AlignRight);
        gap(2);
        auto *rule = new QFrame;
        rule->setFixedHeight(1);
        rule->setStyleSheet(QString("background: %1").arg(Look::c(0xd5dfe9).name()));
        add(rule);
        gap(6);
        if (m_list.size() > 1)
            action("Connect to a projector (or press the Windows key and tap P)", [] { run("lin09-mobilitycenter", {"--project"}); });
        link("Make text and other items larger or smaller", "display");
        action("What display settings should I choose?", [] { help("display"); });
        stretch();

        auto *f = static_cast<QHBoxLayout *>(foot()->layout());
        f->addStretch(1);
        auto *ok = new QPushButton("OK"), *cancel = new QPushButton("Cancel");
        m_apply = new QPushButton("&Apply");
        m_apply->setEnabled(false);
        for (auto *b : {ok, cancel, m_apply})
            b->setMinimumWidth(76), f->addWidget(b);
        connect(cancel, &QPushButton::clicked, this, [this] { m_changed = false, m_panel->go("display"); });
        connect(ok, &QPushButton::clicked, this, [this] {
            if (!m_changed || use())
                m_panel->go("display");
        });
        connect(m_apply, &QPushButton::clicked, this, [this] { use(); });
        connect(detect, &QPushButton::clicked, this, [this] { m_panel->go("display/1"), m_panel->reload(); });
        connect(identify, &QPushButton::clicked, this, [this] {
            for (int i = 0; i < m_list.size(); ++i)
                for (auto *s : QGuiApplication::screens())
                    if (s->name() == m_list[i]->name())
                        new Number(s, i + 1);
        });
        connect(m_monitors, &Monitors::chosen, this, [this](int n) { m_display->setCurrentIndex(n), showOne(); });
        connect(m_monitors, &Monitors::moved, this, [this] { changed(); });
        connect(m_display, &QComboBox::activated, this, [this](int n) { m_monitors->show(m_list, n), showOne(); });
        connect(m_size, &QComboBox::activated, this, [this] {
            const auto o = one();
            o->setCurrentModeId(m_size->currentData().toString());
            fit(o);
        });
        connect(m_turn, &QComboBox::activated, this, [this] { one()->setRotation(Output::Rotation(m_turn->currentData().toInt())), fit(one()); });
        connect(m_many, &QComboBox::activated, this, [this] { arrange(m_many->currentData().toInt()); });
        connect(m_main, &QCheckBox::clicked, this, [this] {
            m_now->setOutputPriority(one(), 1);
            changed();
        });
        for (int i = 0; i < m_list.size(); ++i)
            m_display->addItem(QString("%1. %2").arg(i + 1).arg(nameOf(m_list[i])));
        int first = 0;
        for (int i = 0; i < m_list.size(); ++i)
            if (m_list[i]->isEnabled() && m_list[i]->priority() == 1)
                first = i;
        m_display->setCurrentIndex(first);
        m_monitors->show(m_list, first);
        if (m_list.isEmpty()) {
            for (QWidget *w : {static_cast<QWidget *>(m_display), static_cast<QWidget *>(m_size), static_cast<QWidget *>(m_turn), static_cast<QWidget *>(identify), static_cast<QWidget *>(advanced)})
                w->setEnabled(false);
            m_main->hide(), m_isMain->hide();
        } else
            showOne();
        for (int r = 0; r < g->rowCount(); ++r)
            if (g->itemAtPosition(r, 1) && g->itemAtPosition(r, 1)->widget() == m_many)
                for (int c = 0; c < 2; ++c)
                    g->itemAtPosition(r, c)->widget()->setVisible(m_list.size() > 1);
    }
    bool leave() override
    {
        if (!m_changed)
            return true;
        const int n = ask(this, "Display Settings", "Do you want to use the changed display settings?", {}, {"&Apply", "&Discard", "Cancel"});
        if (n == 0)
            return use();
        return n == 1;
    }

private:
    OutputPtr one() const { return m_list.value(m_display->currentIndex()); }
    void changed()
    {
        m_changed = true;
        m_apply->setEnabled(true);
        showOne();
    }
    /// Another size of one display: those at its right and below it move along
    void fit(const OutputPtr &o)
    {
        const auto was = m_before->output(o->id());
        const QSize a = m_now->logicalSizeForOutputInt(*o), b = m_before->logicalSizeForOutputInt(*was);
        for (const auto &x : std::as_const(m_list)) {
            const auto old = m_before->output(x->id());
            if (x == o || !x->isEnabled() || !old)
                continue;
            if (old->pos().x() >= was->pos().x() + b.width())
                x->setPos({old->pos().x() + a.width() - b.width(), x->pos().y()});
            if (old->pos().y() >= was->pos().y() + b.height())
                x->setPos({x->pos().x(), old->pos().y() + a.height() - b.height()});
        }
        changed();
    }
    void showOne()
    {
        const auto o = one();
        if (!o)
            return;
        m_monitors->show(m_list, m_display->currentIndex());
        m_size->clear();
        // the largest first; of every size the mode that repeats fastest
        QMap<std::pair<int, int>, KScreen::ModePtr> sizes;
        const auto now = modeOf(o);
        for (const auto &m : o->modes()) {
            auto &x = sizes[{-m->size().width(), -m->size().height()}];
            if (!x || m == now || (x != now && m->refreshRate() > x->refreshRate()))
                x = m;
        }
        const auto best = o->preferredMode();
        for (const auto &m : std::as_const(sizes)) {
            if (m->size().width() < 800 && m != now)
                continue;
            m_size->addItem(QString("%1 \u00d7 %2%3").arg(m->size().width()).arg(m->size().height()).arg(best && best->size() == m->size() ? " (recommended)" : ""), m->id());
            if (m == now)
                m_size->setCurrentIndex(m_size->count() - 1);
        }
        m_turn->setCurrentIndex(qMax(0, m_turn->findData(int(o->rotation()))));
        m_size->setEnabled(o->isEnabled()), m_turn->setEnabled(o->isEnabled());
        const bool main = o->priority() == 1 || m_list.size() == 1;
        m_main->setVisible(!main && o->isEnabled()), m_main->setChecked(false);
        m_isMain->setVisible(main && m_list.size() > 1);
        if (m_list.size() < 2)
            return;
        m_many->clear();
        m_many->addItem("Duplicate these displays", -2);
        m_many->addItem("Extend these displays", -1);
        for (int i = 0; i < m_list.size(); ++i)
            m_many->addItem(QString("Show desktop only on %1").arg(i + 1), i);
        int on = 0, last = 0, same = 0;
        for (int i = 0; i < m_list.size(); ++i)
            if (m_list[i]->isEnabled())
                on++, last = i, same += m_list[i]->replicationSource() != 0;
        m_many->setCurrentIndex(on == 1 ? last + 2 : same ? 0 : 1);
    }
    /// -2 the same picture on all, -1 side by side, else only this one
    void arrange(int how)
    {
        int x = 0;
        uint priority = 1;
        for (int i = 0; i < m_list.size(); ++i) {
            const auto &o = m_list[i];
            const bool on = how < 0 || how == i;
            o->setEnabled(on);
            o->setReplicationSource(how == -2 && i ? m_list[0]->id() : 0);
            if (!on) {
                o->setPriority(0);
                continue;
            }
            if (!o->currentMode())
                o->setCurrentModeId(o->preferredModeId());
            o->setPriority(priority++);
            o->setPos({how == -2 ? 0 : x, 0});
            x += m_now->logicalSizeForOutputInt(*o).width();
        }
        if (how >= 0)
            m_display->setCurrentIndex(how);
        changed();
    }
    bool use()
    {
        if (!useScreens(this, m_now, m_before)) {
            m_now = m_before->clone();
            m_list = displays(m_now);
            m_changed = false;
            m_apply->setEnabled(false);
            showOne();
            return false;
        }
        m_changed = false;
        m_apply->setEnabled(false);
        m_before = m_now->clone();
        return true;
    }
    /// "Advanced settings": what this display and its connection can do
    void more()
    {
        const auto o = one();
        if (!o)
            return;
        PropertySheet d(this, nameOf(o) + " Properties", icon("video-display"));
        auto *v = d.page("Monitor");
        auto *b = PropertySheet::box(v, "Monitor Type");
        auto *top = new QHBoxLayout;
        auto *pic = new QLabel;
        pic->setPixmap(icon("video-display").pixmap(QSize(32, 32), devicePixelRatio()));
        const auto mm = o->sizeMm();
        const double inches = std::hypot(mm.width(), mm.height()) / 25.4;
        top->addWidget(pic), top->addWidget(label(nameOf(o) + (inches > 5 ? QString("\n%1 inches, connected as %2").arg(inches, 0, 'f', 1).arg(o->name()) : "\nconnected as " + o->name())), 1);
        b->addLayout(top);
        b = PropertySheet::box(v, "Monitor Settings");
        auto *rate = new QComboBox;
        QList<KScreen::ModePtr> modes;
        for (const auto &m : o->modes())
            if (m->size() == pixels(o))
                modes << m;
        std::sort(modes.begin(), modes.end(), [](const auto &x, const auto &y) { return x->refreshRate() < y->refreshRate(); });
        for (const auto &m : std::as_const(modes)) {
            const auto text = QString("%1 Hertz").arg(m->refreshRate(), 0, 'f', qAbs(m->refreshRate() - qRound(m->refreshRate())) < .05 ? 0 : 2);
            if (rate->findText(text) >= 0 && m != modeOf(o))
                continue;
            rate->addItem(text, m->id());
            if (m == modeOf(o))
                rate->setCurrentIndex(rate->count() - 1);
        }
        b->addWidget(PropertySheet::caption("&Screen refresh rate:", rate));
        PropertySheet::row(b, {rate, nullptr});
        const auto can = o->capabilities();
        QComboBox *vrr = nullptr, *range = nullptr, *turn = nullptr;
        if (can & Output::Capability::Vrr) {
            vrr = new QComboBox;
            vrr->addItem("Never", int(Output::VrrPolicy::Never)), vrr->addItem("Automatic, for games and films in full screen", int(Output::VrrPolicy::Automatic)), vrr->addItem("Always", int(Output::VrrPolicy::Always));
            vrr->setCurrentIndex(vrr->findData(int(o->vrrPolicy())));
            b->addWidget(PropertySheet::caption("Refresh rate follows the &picture (adaptive sync):", vrr));
            PropertySheet::row(b, {vrr, nullptr});
        }
        if (can & Output::Capability::AutoRotation) {
            b = PropertySheet::box(v, "Orientation");
            turn = new QComboBox;
            turn->addItem("Never", int(Output::AutoRotatePolicy::Never)), turn->addItem("Only when used as a tablet", int(Output::AutoRotatePolicy::InTabletMode)), turn->addItem("Always", int(Output::AutoRotatePolicy::Always));
            turn->setCurrentIndex(turn->findData(int(o->autoRotatePolicy())));
            b->addWidget(PropertySheet::caption("Turn the picture when the computer is &turned:", turn));
            PropertySheet::row(b, {turn, nullptr});
        }
        v->addStretch(1);
        d.whenSaved([&] {
            if (rate->currentIndex() >= 0)
                o->setCurrentModeId(rate->currentData().toString());
            if (vrr)
                o->setVrrPolicy(Output::VrrPolicy(vrr->currentData().toInt()));
            if (turn)
                o->setAutoRotatePolicy(Output::AutoRotatePolicy(turn->currentData().toInt()));
            changed();
            return use();
        });
        QCheckBox *hdr = nullptr, *saver = nullptr;
        if ((can & Output::Capability::HighDynamicRange) || (can & Output::Capability::RgbRange) || (can & Output::Capability::AbmLevel) || o->type() == Output::Panel) {
            v = d.page("Color");
            if (can & Output::Capability::HighDynamicRange) {
                b = PropertySheet::box(v, "High dynamic range");
                hdr = PropertySheet::check(b, "&Use HDR for films, games and pictures that have it", o->isHdrEnabled());
            }
            if (can & Output::Capability::RgbRange) {
                b = PropertySheet::box(v, "Range of colors");
                range = new QComboBox;
                range->addItem("Automatic", int(Output::RgbRange::Automatic)), range->addItem("Full", int(Output::RgbRange::Full)), range->addItem("Limited", int(Output::RgbRange::Limited));
                range->setCurrentIndex(range->findData(int(o->rgbRange())));
                b->addWidget(label("If black looks gray, or dark parts of a picture are lost, choose another range."));
                PropertySheet::row(b, {range, nullptr});
            }
            b = PropertySheet::box(v, "Colors and energy");
            saver = PropertySheet::check(b, "Prefer &exact colors to saving energy", o->colorPowerPreference() == Output::ColorPowerTradeoff::PreferAccuracy);
            v->addStretch(1);
            d.whenSaved([&] {
                if (hdr)
                    o->setHdrEnabled(hdr->isChecked()), o->setWcgEnabled(hdr->isChecked());
                if (range)
                    o->setRgbRange(Output::RgbRange(range->currentData().toInt()));
                o->setColorPowerPreference(saver->isChecked() ? Output::ColorPowerTradeoff::PreferAccuracy : Output::ColorPowerTradeoff::PreferEfficiency);
                changed();
                return use();
            });
        }
        v = d.page("Color Management");
        v->addWidget(label("A color profile describes how a display shows colors. Pictures then look alike on displays and printers that have one."));
        PropertySheet::row(v, {PropertySheet::button("Color &Management...", [&] { d.reject(), m_panel->go("color"); }), nullptr});
        v->addStretch(1);
        d.resize(430, 470);
        d.exec();
    }

    ConfigPtr m_before, m_now;
    QList<OutputPtr> m_list;
    Monitors *m_monitors;
    QComboBox *m_display, *m_size, *m_turn, *m_many;
    QCheckBox *m_main;
    QLabel *m_isMain;
    QPushButton *m_apply;
    bool m_changed = false;
};

// ---------------------------------------------------------------- the size of text

/// A window with text in it, as large as it will be
class Preview : public QWidget
{
public:
    Preview() { setFixedSize(236, 142); }
    void show(qreal scale) { m_scale = scale, update(); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QLinearGradient sky(0, 0, width(), height());
        sky.setColorAt(0, QColor(0x2a, 0x7f, 0xb8)), sky.setColorAt(.6, QColor(0x5f, 0xb7, 0xd9)), sky.setColorAt(1, QColor(0x2d, 0x8f, 0x8d));
        p.setPen(QColor(0x7c, 0x8a, 0x9a));
        p.setBrush(sky);
        p.drawRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5));
        p.setClipRect(rect().adjusted(1, 1, -1, -1));
        p.scale(m_scale, m_scale);
        const QRectF w(18, 14, 150, 92);
        p.setPen(QColor(0, 0, 0, 90));
        p.setBrush(QColor(0xcf, 0xe3, 0xf6, 230));
        p.drawRoundedRect(w, 4, 4);
        p.setPen(QColor(0x9a, 0xb4, 0xcd));
        p.setBrush(Qt::white);
        p.drawRect(w.adjusted(4, 15, -4, -4));
        QFont f = font();
        f.setPixelSize(9);
        p.setFont(f);
        p.setPen(Qt::black);
        p.drawText(QRectF(w.x() + 6, w.y() + 1, 100, 14), Qt::AlignVCenter, "Letter - Notepad");
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0xd0, 0x5a, 0x45));
        p.drawRoundedRect(QRectF(w.right() - 22, w.y() + 1, 18, 9), 2, 2);
        p.setPen(Qt::black);
        p.drawText(w.adjusted(9, 20, -8, -6), Qt::TextWordWrap, "This is how large text and other items will be on your screen.");
    }

private:
    qreal m_scale = 1;
};
}

static PageView *sizePage(Panel *panel)
{
    auto *s = new Sheet(panel, "Make it easier to read what's on your screen", "You can change the size of text and other items on your screen by choosing one of these options. To enlarge just part of the screen temporarily, use the Magnifier.");
    s->tabs = false;
    s->left = {{"Adjust resolution", "display/1"}, {"Night light", "display/2"}, {"Calibrate color", "color"}, {"Change display settings", "display/1"}, {"Adjust text smoothing", "fonts/1"}, {"Set custom text size (DPI)", "display?dpi"}};
    s->action("Open the Magnifier", [] { run("lin09-magnifier"); }, icon("org.lin09.magnifier"));
    s->gap(10);
    const auto before = screensNow();
    const auto list = displays(before);
    QList<OutputPtr> on;
    for (const auto &o : list)
        if (o->isEnabled())
            on << o;
    if (on.isEmpty()) {
        s->text("The size can't be changed here: no display was found.");
        s->stretch();
        return s;
    }
    auto *which = new QComboBox;
    int main = 0;
    for (int i = 0; i < on.size(); ++i) {
        which->addItem(nameOf(on[i]));
        if (on[i]->priority() == 1)
            main = i;
    }
    which->setCurrentIndex(main);
    if (on.size() > 1)
        s->factRow("Display:", which), s->gap(6);
    else
        which->setParent(s), which->hide();
    auto *h = new QHBoxLayout;
    auto *left = new QVBoxLayout;
    left->setSpacing(10);
    auto *preview = new Preview;
    h->addLayout(left), h->addSpacing(30), h->addWidget(preview, 0, Qt::AlignTop), h->addStretch(1);
    struct Size {
        qreal scale;
        const char *name;
    };
    static const Size sizes[] = {{1, "&Smaller - 100%"}, {1.25, "&Medium - 125%"}, {1.5, "&Larger - 150%"}, {2, "&Extra large - 200%"}, {3, "&Huge - 300%"}};
    QList<QRadioButton *> radios;
    for (const auto &z : sizes) {
        auto *r = new QRadioButton(z.name);
        r->setProperty("scale", z.scale);
        QObject::connect(r, &QRadioButton::toggled, preview, [preview, r](bool yes) {
            if (yes)
                preview->show(r->property("scale").toReal());
        });
        left->addWidget(r);
        radios << r;
    }
    auto *custom = new QRadioButton;
    left->addWidget(custom);
    QObject::connect(custom, &QRadioButton::toggled, preview, [=](bool yes) {
        if (yes)
            preview->show(custom->property("scale").toReal());
    });
    left->addStretch(1);
    s->add(h);
    auto *apply = new QPushButton("&Apply");
    const auto fill = [=] {
        const auto o = on[which->currentIndex()];
        const auto size = o->rotation() == Output::Left || o->rotation() == Output::Right ? pixels(o).transposed() : pixels(o);
        bool found = false;
        for (auto *r : radios) {
            const qreal z = r->property("scale").toReal();
            const bool fits = z == 1 || (size.width() / z >= 960 && size.height() / z >= 600);
            r->setVisible(fits || qAbs(o->scale() - z) < .01);
            if (qAbs(o->scale() - z) < .01)
                r->setChecked(true), found = true;
        }
        custom->setProperty("scale", o->scale());
        custom->setText(QString("Custom - %1%").arg(qRound(o->scale() * 100)));
        custom->setVisible(!found);
        if (!found)
            custom->setChecked(true);
        apply->setEnabled(false);
    };
    fill();
    const auto use = [=](qreal scale) {
        const auto now = before->clone();
        const auto o = now->output(on[which->currentIndex()]->id());
        const QSize was = now->logicalSizeForOutputInt(*o);
        o->setScale(scale);
        const QSize is = now->logicalSizeForOutputInt(*o);
        for (const auto &x : now->outputs())
            if (x != o && x->isEnabled() && x->isConnected() && x->pos().x() >= o->pos().x() + was.width())
                x->setPos({x->pos().x() + is.width() - was.width(), x->pos().y()});
        useScreens(s, now, before);
        panel->reload();
    };
    for (auto *r : radios)
        QObject::connect(r, &QRadioButton::clicked, s, [=] { apply->setEnabled(true); });
    QObject::connect(which, &QComboBox::activated, s, fill);
    QObject::connect(apply, &QPushButton::clicked, s, [=] {
        for (auto *r : radios)
            if (r->isChecked())
                return use(r->property("scale").toReal());
    });
    s->gap(8);
    auto *row = new QHBoxLayout;
    row->addStretch(1), row->addWidget(apply);
    s->add(row);
    s->stretch();
    s->setProperty("use", QVariant::fromValue(std::function<void(qreal)>(use)));
    return s;
}

/// "Custom DPI Setting": a percentage between those that are offered
static void customSize(Panel *panel, Sheet *page)
{
    const auto use = page->property("use").value<std::function<void(qreal)>>();
    if (!use)
        return;
    Dialog d(panel, "Custom DPI Setting");
    d.body()->addWidget(label("For custom DPI settings, select a percentage from the list or drag the ruler."));
    auto *box = new QComboBox;
    typeInto(box, false);
    for (int p = 100; p <= 300; p += 25)
        box->addItem(QString("%1%").arg(p));
    auto *slider = new QSlider(Qt::Horizontal);
    slider->setRange(20, 60); // steps of 5 percent
    slider->setTickInterval(5);
    slider->setTickPosition(QSlider::TicksBelow);
    auto *sample = label({});
    sample->setFixedHeight(80);
    const auto value = [box] { return qBound(50, box->currentText().remove('%').trimmed().toInt(), 400); };
    const auto show = [&d, slider, sample, value] {
        QFont f = d.font();
        f.setPointSizeF(9 * value() / 100.);
        sample->setFont(f);
        sample->setText(QString("9 point text at %1 pixels per inch.").arg(qRound(96 * value() / 100.)));
        QSignalBlocker b(slider);
        slider->setValue(value() / 5);
    };
    QObject::connect(box, &QComboBox::currentTextChanged, &d, show);
    QObject::connect(slider, &QSlider::valueChanged, &d, [=](int v) { box->setCurrentText(QString("%1%").arg(v * 5)); });
    PropertySheet::row(d.body(), {PropertySheet::caption("Scale to this &percentage of normal size:", box), box, nullptr});
    d.body()->addWidget(slider);
    d.body()->addWidget(sample);
    const auto c = screensNow();
    for (const auto &o : displays(c))
        if (o->isEnabled() && o->priority() == 1)
            box->setCurrentText(QString("%1%").arg(qRound(o->scale() * 100)));
    show();
    d.addButton("OK", true);
    d.addButton("Cancel");
    if (d.choose() == 0)
        use(value() / 100.);
}

PageView *displayPage(Panel *panel, const QString &args)
{
    auto *s = static_cast<Sheet *>(sizePage(panel));
    if (args == "dpi")
        QTimer::singleShot(0, s, [=] { customSize(panel, s); });
    return s;
}

PageView *resolutionPage(Panel *panel, const QString &) { return new ResolutionPage(panel); }

// ---------------------------------------------------------------- Night light

PageView *nightLightPage(Panel *panel, const QString &)
{
    auto *s = new Sheet(panel, "Make the screen warmer at night", "Displays give blue light, which can keep you from falling asleep. In the evening the night light shows warmer colors.");
    const Bus kwin{"org.kde.KWin", "/org/kde/KWin/NightLight", true};
    const auto conf = [](const char *file, const char *group) { return KSharedConfig::openConfig(file)->group(group); };
    KSharedConfig::openConfig("kwinrc")->reparseConfiguration();
    const auto light = conf("kwinrc", "NightColor");
    const auto tell = [](const QString &method, const QVariantList &args = {}) {
        auto m = QDBusMessage::createMethodCall("org.kde.KWin", "/org/kde/KWin/NightLight", "org.kde.KWin.NightLight", method);
        m.setArguments(args);
        QDBusConnection::sessionBus().send(m);
    };
    const auto write = [](KConfigGroup g, const char *key, const auto &value) { g.writeEntry(key, value, KConfig::Notify), g.config()->syncNow(); };
    if (!kwin.get("org.kde.KWin.NightLight", "available").toBool())
        s->text("The night light does not work with this display or its driver."), s->gap(6);
    const bool active = light.readEntry("Active", false);
    const auto mode = light.readEntry("Mode", "DarkLight");
    const auto source = conf("knighttimerc", "General").readEntry("Source", "Location");
    s->section("Night light");
    auto *v = new QVBoxLayout;
    v->setContentsMargins(12, 2, 0, 4);
    v->setSpacing(7);
    auto *off = PropertySheet::radio(v, "&Off", !active);
    auto *sun = PropertySheet::radio(v, "From &sunset to sunrise", active && mode != "Constant" && source != "Times");
    auto *times = PropertySheet::radio(v, "At these &times:", active && mode != "Constant" && source == "Times");
    auto *from = new QTimeEdit(QTime::fromString(conf("knighttimerc", "Times").readEntry("SunsetStart", "18:00:00"))), *to = new QTimeEdit(QTime::fromString(conf("knighttimerc", "Times").readEntry("SunriseStart", "06:00:00")));
    auto *line = PropertySheet::row(v, {label("Turn on:", 1, {}, false), from, label("  Turn off:", 1, {}, false), to, nullptr}, 22);
    Q_UNUSED(line)
    auto *always = PropertySheet::radio(v, "&Always", active && mode == "Constant");
    s->add(v);
    s->section("Color");
    auto *w = new QVBoxLayout;
    w->setContentsMargins(12, 2, 0, 4);
    // the scale counts from cold to warm, the numbers of the light the other way round
    auto *warm = PropertySheet::slider(w, "&Color at night:", "Less warm", "Warmer", 0, 30, (6000 - qBound(1000, light.readEntry("NightTemperature", 4500), 6000)) / 100 * 30 / 50);
    w->addWidget(label("The screen shows the color while you move the slider."));
    s->add(w);
    const auto kelvin = [warm] { return 6000 - warm->value() * 5000 / 30; };
    const auto enable = [=] {
        from->setEnabled(times->isChecked()), to->setEnabled(times->isChecked());
        warm->setEnabled(!off->isChecked());
    };
    enable();
    const auto save = [=] {
        const auto g = conf("kwinrc", "NightColor");
        write(g, "Active", !off->isChecked());
        if (!off->isChecked()) {
            write(g, "Mode", QString(always->isChecked() ? "Constant" : "DarkLight"));
            if (!always->isChecked())
                write(conf("knighttimerc", "General"), "Source", QString(times->isChecked() ? "Times" : "Location"));
            if (times->isChecked())
                write(conf("knighttimerc", "Times"), "SunsetStart", from->time().toString("HH:mm:ss")), write(conf("knighttimerc", "Times"), "SunriseStart", to->time().toString("HH:mm:ss"));
        }
        enable();
    };
    for (auto *r : {off, sun, times, always})
        QObject::connect(r, &QRadioButton::clicked, s, save);
    for (auto *t : {from, to})
        QObject::connect(t, &QTimeEdit::editingFinished, s, save);
    auto *still = new QTimer(s);
    still->setSingleShot(true);
    still->setInterval(1500);
    QObject::connect(still, &QTimer::timeout, s, [tell] { tell("stopPreview"); });
    QObject::connect(s, &QObject::destroyed, qApp, [tell] { tell("stopPreview"); });
    QObject::connect(warm, &QSlider::valueChanged, s, [=] {
        write(conf("kwinrc", "NightColor"), "NightTemperature", kelvin());
        tell("preview", {uint(kelvin())});
        still->start();
    });
    s->stretch();
    return s;
}

#include "pages_display.moc"
