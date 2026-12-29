// SPDX-License-Identifier: GPL-2.0-or-later
// Getting Started: the first window after the first sign-in
#include "look.h"
#include "pages.h"
#include <KConfigGroup>
#include <QCheckBox>
#include <QFile>
#include <QGridLayout>
#include <QKeyEvent>
#include <QPainter>
#include <QScrollArea>

using namespace Lin09;

namespace
{
struct Choice {
    QString title, icon;
    QStringList points;
    QString action, target; ///< the green arrow at the right
};

/// Lin09 runs from the stick and is not installed
bool fromStick() { return QFile::exists("/run/initramfs/live"); }

QList<Choice> choices()
{
    QList<Choice> l{
        {"Find out what's new in Lin09", "lin09-started-new", {"See how windows snap to the edges, shake and show the desktop", "Get to know the taskbar, the Start menu and the gadgets"}, "Take the tour", "run:lin09-help whatsnew"},
        {"Personalize Lin09", "lin09-cat-appearance", {"Choose a theme with its background, window color and sounds", "Make the glass of the windows lighter, darker or another color"}, "Open Personalization", "personalization"},
        {"Transfer files from another computer or drive", "lin09-started-transfer", {"Open the files of Windows or another system on this computer", "Copy files from a USB drive, a phone or a computer on your network"}, "Open Computer", "run:lin09-explorer computer:/"},
        {"Connect to a network", "lin09-cat-network", {"Go online with Wi-Fi, a cable or a phone", "See the other computers, printers and shared folders on your network"}, "Open the Network Center", "network"},
        {"Choose when Lin09 installs updates", "lin09-update", {"Let Lin09 stay up to date by itself, or decide about each update", "See what was installed and when"}, "Change the settings", "update/1"},
        {"Get more programs", "org.lin09.getprograms", {"Office, games, photos, music: choose from thousands of free programs", "Install and remove them with one click"}, "Open Get Programs", "getprograms"},
        {"Coming from Windows? See where things are", "lin09-started-windows", {"Find the programs and settings that you know", "Learn how to open your Windows programs and files"}, "Show the list", "run:lin09-help windows"},
        {"Add new users to your computer", "lin09-cat-users", {"Give everybody an own account with own files and settings", "Choose who may change the computer"}, "Open Manage Accounts", "users/1"},
        {"Change the size of the text on your screen", "lin09-started-text", {"Make text and pictures larger or smaller", "Set the resolution, and arrange several screens"}, "Open Display", "display"},
    };
    if (fromStick()) { // other accounts make no sense there
        l[7] = l[0];
        l[0] = {"Install Lin09 on this computer", "lin09-setup", {"Keep Lin09, your programs and your files after a restart", "Put it next to the system that you have, or use the whole drive"}, "Install now", "run:lin09-setup"};
    }
    return l;
}

/// Tells about the chosen item
class Banner : public QWidget
{
public:
    explicit Banner(std::function<void()> open) : m_open(std::move(open)), m_hover(new Hover(this))
    {
        setFixedHeight(172);
        setMouseTracking(true);
    }
    void show(const Choice &c)
    {
        m_choice = c;
        m_link = {};
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        Look::dark = isDark(this);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r = rect();
        QLinearGradient g(0, 0, 0, r.height());
        g.setColorAt(0, Look::c(0xd5e3fb)), g.setColorAt(.45, Look::c(0xc3d8fa)), g.setColorAt(1, Look::c(0xa5c3f3));
        p.fillRect(r, g);
        QRadialGradient glow(r.width() * .36, -20, r.width() * .42);
        glow.setColorAt(0, Look::light(1)), glow.setColorAt(.45, Look::light(.75)), glow.setColorAt(1, Look::light(0));
        p.fillRect(r, glow);
        p.setPen(Look::c(0x8fb0e4));
        p.drawLine(QPointF(0, r.height() - .5), QPointF(r.width(), r.height() - .5));

        QFont f = big(5);
        f.setWeight(QFont::Light);
        p.setFont(f);
        p.setPen(Look::c(0x3e66b4, .42));
        const QFontMetricsF m(f);
        p.drawText(QPointF(r.width() - m.horizontalAdvance("welcome") - 8, r.height() - m.descent() * .2), "welcome");

        icon(m_choice.icon, "org.lin09.welcome").paint(&p, QRect(22, 26, 112, 112));

        f = big(1.12);
        const QString arrow = m_choice.action;
        const QFontMetricsF am(f);
        const qreal aw = am.horizontalAdvance(arrow) + 28;
        m_link = QRectF(r.width() - aw - 20, 58, aw, 26);
        const qreal left = 152, room = m_link.x() - left - 16;
        p.setPen(Look::c(0x1a1a1a));
        p.setFont(big(1.65));
        const auto title = QFontMetricsF(p.font()).elidedText(m_choice.title, Qt::ElideRight, r.width() - left - 20);
        p.drawText(QPointF(left, 48), title);
        p.setFont(font());
        qreal y = 60;
        for (const auto &t : std::as_const(m_choice.points)) {
            const QRectF b = p.boundingRect(QRectF(left + 12, y, room - 12, 60), Qt::TextWordWrap, t);
            p.drawText(QPointF(left, y + p.fontMetrics().ascent()), QStringLiteral("•"));
            p.drawText(b, Qt::TextWordWrap, t);
            y = b.bottom() + 5;
        }
        p.setFont(f);
        paintArrow(p, QRectF(m_link.x(), m_link.y() + 5, 18, 16));
        f.setUnderline(m_over);
        p.setFont(f);
        p.setPen(m_over ? palette().link().color() : Look::c(0x1a1a1a));
        p.drawText(m_link.adjusted(27, 0, 4, 0), Qt::AlignVCenter, arrow);
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (const bool over = m_link.contains(e->position()); over != m_over)
            m_over = over, setCursor(over ? Qt::PointingHandCursor : Qt::ArrowCursor), update();
    }
    void leaveEvent(QEvent *) override { m_over = false, update(); }
    void mouseReleaseEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::LeftButton && m_link.contains(e->position()))
            m_open();
    }

private:
    /// The small green arrow of Windows 7's "Go online" links
    static void paintArrow(QPainter &p, const QRectF &r)
    {
        const qreal y = r.center().y(), half = r.height() * .19, neck = r.x() + r.width() * .48;
        const QPolygonF a{{r.x(), y - half}, {neck, y - half}, {neck, r.y()}, {r.right(), y}, {neck, r.bottom()}, {neck, y + half}, {r.x(), y + half}};
        QLinearGradient g(r.topLeft(), r.bottomLeft());
        g.setColorAt(0, QColor(0xa8e87a)), g.setColorAt(.5, QColor(0x4fbf2a)), g.setColorAt(1, QColor(0x2f8f16));
        p.setPen(QPen(QColor(0x226b10), 1, Qt::SolidLine, Qt::SquareCap, Qt::RoundJoin));
        p.setBrush(g);
        p.drawPolygon(a);
    }
    std::function<void()> m_open;
    Hover *m_hover;
    Choice m_choice;
    QRectF m_link;
    bool m_over = false;
};

/// A picture with its name. One of them is chosen.
class Tile : public QAbstractButton
{
public:
    Tile(const Choice &c) : m_hover(new Hover(this))
    {
        setText(c.title);
        setIcon(Lin09::icon(c.icon, "org.lin09.welcome"));
        setCheckable(true);
        setAutoExclusive(true);
        setFixedHeight(64);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setFocusPolicy(Qt::StrongFocus);
    }
    std::function<void()> open;
    QSize sizeHint() const override { return {270, 64}; }

protected:
    void paintEvent(QPaintEvent *) override
    {
        Look::dark = isDark(this);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        if (isChecked() || m_hover->value() > 0) {
            p.setOpacity(isChecked() ? 1 : m_hover->value());
            Look::row(&p, QRectF(rect()).adjusted(.5, .5, -.5, -.5), isChecked(), m_hover->value(), hasFocus());
            p.setOpacity(1);
        }
        icon().paint(&p, QRect(8, 8, 48, 48));
        p.setPen(palette().text().color());
        p.drawText(rect().adjusted(66, 2, -8, -2), Qt::AlignVCenter | Qt::TextWordWrap, text());
    }
    void mouseDoubleClickEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::LeftButton)
            open();
    }
    void keyPressEvent(QKeyEvent *e) override
    {
        if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter)
            return open();
        QAbstractButton::keyPressEvent(e);
    }
    void focusInEvent(QFocusEvent *e) override
    {
        QAbstractButton::focusInEvent(e);
        if (e->reason() == Qt::TabFocusReason || e->reason() == Qt::BacktabFocusReason || e->reason() == Qt::OtherFocusReason)
            click();
    }

private:
    Hover *m_hover;
};

class Started : public PageView
{
public:
    Started(Panel *panel, const QString &args) : PageView(panel), m_all(choices())
    {
        pane = false;
        auto c = App::config("Started");
        if (args == "first")
            c.writeEntry("Show", false), c.syncNow(); // only once by itself
        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(0);
        m_banner = new Banner([this] { open(m_now); });
        v->addWidget(m_banner);
        auto *area = new QScrollArea;
        area->setFrameShape(QFrame::NoFrame);
        area->setWidgetResizable(true);
        auto *w = new QWidget;
        auto *g = new QGridLayout(w);
        g->setContentsMargins(14, 14, 14, 10);
        g->setSpacing(4);
        for (int i = 0; i < m_all.size(); ++i) {
            auto *t = new Tile(m_all[i]);
            t->open = [this, i] { open(i); };
            connect(t, &QAbstractButton::clicked, this, [this, i] { m_now = i, m_banner->show(m_all[i]); });
            g->addWidget(t, i / 3, i % 3);
            g->setColumnStretch(i % 3, 1);
            if (!i)
                t->setChecked(true), setFocusProxy(t);
        }
        g->setRowStretch(3, 1);
        area->setWidget(w);
        v->addWidget(area, 1);
        auto *show = new QCheckBox("Show this window when I sign in");
        show->setChecked(c.readEntry("Show", false));
        show->setVisible(!fromStick());
        connect(show, &QCheckBox::toggled, this, [](bool on) { App::config("Started").writeEntry("Show", on); });
        auto *h = new QHBoxLayout;
        h->setContentsMargins(20, 6, 20, 12);
        h->addWidget(show);
        v->addLayout(h);
        m_banner->show(m_all[0]);
    }

private:
    void open(int i)
    {
        const auto t = m_all[i].target;
        if (t.startsWith("run:") && !Panel::isPage(t))
            return message(m_panel, "Getting Started", "This program is not installed", "It may have been removed.");
        m_panel->go(t);
    }
    QList<Choice> m_all;
    Banner *m_banner;
    int m_now = 0;
};
}

PageView *startedPage(Panel *panel, const QString &args) { return new Started(panel, args); }
