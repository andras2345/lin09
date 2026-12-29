// SPDX-License-Identifier: GPL-2.0-or-later
// Desktop Gadget Gallery: all gadgets on pages of glass. A double-click puts one on the desktop, or the mouse pulls it there.
#include "dialogs.h"
#include "glass.h"
#include "store.h"
#include "window.h"
#include <QActionGroup>
#include <QContextMenuEvent>
#include <QDesktopServices>
#include <QDir>
#include <QDrag>
#include <QMimeData>
#include <QPainter>
#include <QPointer>
#include <QStyleOption>
#include <QToolTip>
#include <QUrl>

using namespace Lin09;

namespace
{
const int WIDE = 574, TOP = 40, CELL = 104, COLUMNS = 5, ROWS = 2, FOOT = 40, DETAILS = 146, MIDDLE = 2 * CELL + 27;
const QColor INK(0x0c1a2e);

/// Words with the soft light behind them that makes them readable on glass
void words(QPainter *p, const QRectF &r, const QString &text, int flags, const QFont &font, const QColor &color = INK, qreal glow = .8)
{
    p->setFont(font);
    paintGlowText(p, r, text, flags, color, glow, p->device()->devicePixelRatio());
}

void focusLine(QWidget *w, QPainter *p, const QRect &r)
{
    if (!w->hasFocus())
        return;
    QStyleOptionFocusRect o;
    o.initFrom(w);
    o.rect = r;
    w->style()->drawPrimitive(QStyle::PE_FrameFocusRect, &o, p, w);
}

/// A small round button of light glass with a sign on it
void round(QPainter *p, const QRectF &r, bool on, qreal hover, bool down)
{
    p->setRenderHint(QPainter::Antialiasing);
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    const auto light = [&](qreal a) { return hover > 0 && on ? QColor::fromRgbF(1 - .25 * hover, 1 - .09 * hover, 1, a) : QColor::fromRgbF(1, 1, 1, a); };
    g.setStops({{0, light(on ? .98 : .6)}, {.49, light(on ? .72 : .4)}, {.5, light(on ? .45 : .25)}, {1, light(on ? .85 : .5)}});
    p->setPen(QPen(QColor(52, 82, 120, on ? 210 : 105), 1));
    p->setBrush(g);
    p->drawEllipse(r.adjusted(.5, .5, -.5, -.5));
    if (down) {
        p->setPen(Qt::NoPen);
        p->setBrush(QColor(20, 60, 110, 60));
        p->drawEllipse(r.adjusted(1, 1, -1, -1));
    }
}

/// One gadget: its picture, its name, and a frame of glass around the chosen one
class Cell : public QAbstractButton
{
public:
    explicit Cell(QWidget *parent) : QAbstractButton(parent), m_hover(new Hover(this))
    {
        setFixedSize(CELL, CELL);
        setCheckable(true);
        setFocusPolicy(Qt::StrongFocus);
    }
    void set(const Gadget &g)
    {
        gadget = g;
        setText(g.name);
        setAccessibleDescription(g.text);
        setToolTip(g.text);
        update();
    }
    Gadget gadget;
    std::function<void()> chosen, opened;
    std::function<void(const QPoint &)> menu;
    std::function<bool(int key)> step;

protected:
    void nextCheckState() override {} // the gallery decides
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const qreal on = isChecked() ? 1 : m_hover->value() * .7;
        if (on > 0) {
            const QRectF r = QRectF(rect()).adjusted(.5, .5, -.5, -.5);
            QLinearGradient g(r.topLeft(), r.bottomLeft());
            g.setStops({{0, QColor(255, 255, 255, int(150 * on))}, {.5, QColor(214, 236, 255, int(105 * on))}, {1, QColor(150, 204, 255, int(150 * on))}});
            p.setPen(QPen(QColor(84, 146, 214, int(200 * on)), 1));
            p.setBrush(g);
            p.drawRoundedRect(r, 3.5, 3.5);
            p.setPen(QPen(QColor(255, 255, 255, int(190 * on)), 1));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(r.adjusted(1, 1, -1, -1), 2.5, 2.5);
        }
        gadget.picture.paint(&p, QRect((CELL - 62) / 2, 8, 62, 62));
        QFont f = font();
        words(&p, QRectF(3, 76, CELL - 6, 22), QFontMetrics(f).elidedText(text(), Qt::ElideRight, CELL - 8), Qt::AlignCenter, f);
        focusLine(this, &p, rect().adjusted(3, 3, -3, -3));
    }
    void focusInEvent(QFocusEvent *e) override
    {
        QAbstractButton::focusInEvent(e);
        chosen();
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        m_from = e->position().toPoint();
        setFocus(Qt::MouseFocusReason);
        chosen();
        e->accept();
    }
    void mouseReleaseEvent(QMouseEvent *e) override { e->accept(); }
    void mouseDoubleClickEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::LeftButton)
            opened();
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (!(e->buttons() & Qt::LeftButton) || (e->position().toPoint() - m_from).manhattanLength() < QApplication::startDragDistance())
            return;
        auto *drag = new QDrag(this);
        auto *data = new QMimeData;
        data->setData("text/x-plasmoidservicename", gadget.id.toUtf8()); // the desktop knows this name
        drag->setMimeData(data);
        drag->setPixmap(gadget.picture.pixmap({62, 62}, devicePixelRatio()));
        drag->setHotSpot({31, 31});
        drag->exec(Qt::CopyAction);
    }
    void contextMenuEvent(QContextMenuEvent *e) override
    {
        chosen();
        menu(e->reason() == QContextMenuEvent::Mouse ? e->globalPos() : mapToGlobal(QPoint(CELL / 2, CELL / 2)));
    }
    void keyPressEvent(QKeyEvent *e) override
    {
        if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter || e->key() == Qt::Key_Space)
            opened();
        else if (!step(e->key()))
            QAbstractButton::keyPressEvent(e);
    }

private:
    Hover *m_hover;
    QPoint m_from;
};

/// The arrows at both ends of "Page 1 of 1"
class Turn : public QAbstractButton
{
public:
    Turn(bool back, QWidget *parent) : QAbstractButton(parent), m_back(back), m_hover(new Hover(this))
    {
        setFixedSize(21, 21);
        setAccessibleName(back ? "Previous page" : "Next page");
        setToolTip(accessibleName());
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        round(&p, QRectF(rect()).adjusted(1, 1, -1, -1), isEnabled(), m_hover->value(), isDown());
        p.setPen(Qt::NoPen);
        p.setBrush(isEnabled() ? QColor(24, 60, 110) : QColor(70, 96, 130, 130));
        const qreal s = m_back ? -1 : 1, x = width() / 2. + s * 1.2, y = height() / 2.;
        p.drawPolygon(QPolygonF{QPointF(x + s * 3, y), QPointF(x - s * 2.4, y - 4.4), QPointF(x - s * 2.4, y + 4.4)});
        focusLine(this, &p, rect());
    }

private:
    bool m_back;
    Hover *m_hover;
};

class Pager : public QWidget
{
public:
    explicit Pager(QWidget *parent) : QWidget(parent), back(new Turn(true, this)), forward(new Turn(false, this))
    {
        setFixedSize(136, 25);
        back->move(2, 2);
        forward->move(width() - 23, 2);
    }
    void set(int page, int pages)
    {
        m_text = QString("Page %1 of %2").arg(page + 1).arg(pages);
        setAccessibleName(m_text);
        back->setEnabled(page > 0);
        forward->setEnabled(page < pages - 1);
        update();
    }
    Turn *const back, *const forward;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r = QRectF(rect()).adjusted(.5, .5, -.5, -.5);
        QLinearGradient g(r.topLeft(), r.bottomLeft());
        g.setStops({{0, QColor(255, 255, 255, 120)}, {.5, QColor(255, 255, 255, 60)}, {.51, QColor(255, 255, 255, 30)}, {1, QColor(255, 255, 255, 110)}});
        p.setPen(QPen(QColor(60, 92, 134, 120), 1));
        p.setBrush(g);
        p.drawRoundedRect(r, 12, 12);
        words(&p, QRectF(rect()), m_text, Qt::AlignCenter, font());
    }

private:
    QString m_text;
};

/// The arrow at the right end of the search box
class Drop : public QAbstractButton
{
public:
    explicit Drop(QWidget *parent) : QAbstractButton(parent), m_hover(new Hover(this))
    {
        setFixedSize(17, 26);
        setAccessibleName("What the gallery shows");
        setFocusPolicy(Qt::TabFocus);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setPen(QColor(38, 66, 104, 175));
        p.setBrush(QColor::fromRgbF(1, 1, 1, .72 + .28 * m_hover->value()));
        p.drawRect(QRectF(rect()).adjusted(-1.5, .5, -.5, -.5));
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(20, 30, 46));
        const qreal x = width() / 2. - 1, y = height() / 2.;
        p.drawPolygon(QPolygonF{QPointF(x - 4, y - 2), QPointF(x + 4, y - 2), QPointF(x, y + 2.4)});
        focusLine(this, &p, rect().adjusted(1, 3, -2, -3));
    }

private:
    Hover *m_hover;
};

/// "Show details" with its round arrow
class Details : public QAbstractButton
{
public:
    explicit Details(QWidget *parent) : QAbstractButton(parent), m_hover(new Hover(this)) { setCheckable(true); }
    QSize sizeHint() const override { return {QFontMetrics(font()).horizontalAdvance("Show details") + 36, 24}; }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const QRectF r(2, 2.5, 19, 19);
        round(&p, r, true, m_hover->value(), isDown());
        p.setPen(QPen(QColor(24, 34, 50), 1.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        const QPointF c = r.center();
        const qreal s = isChecked() ? -1 : 1;
        p.drawPolyline(QPolygonF{c + QPointF(-3.6, -1.7 * s), c + QPointF(0, 2 * s), c + QPointF(3.6, -1.7 * s)});
        words(&p, QRectF(27, 0, width() - 27, height()), text(), Qt::AlignLeft | Qt::AlignVCenter, font());
        focusLine(this, &p, rect());
    }

private:
    Hover *m_hover;
};

/// A light veil on the glass of the whole window, and what the details say
class Sheet : public GlassBar
{
public:
    Sheet() { edge = false; }
    Gadget gadget;
    QString empty; ///< in place of the gadgets
    int details = 0;

protected:
    void paintEvent(QPaintEvent *e) override
    {
        GlassBar::paintEvent(e);
        QPainter p(this);
        const int foot = height() - FOOT, middle = TOP + MIDDLE;
        p.fillRect(QRect(0, 0, width(), TOP), QColor(236, 245, 255, 92));
        p.fillRect(QRect(0, TOP, width(), foot - TOP), QColor(240, 247, 255, 132));
        p.fillRect(QRect(0, foot, width(), FOOT), QColor(236, 245, 255, 100));
        for (const int y : {TOP, foot, details ? middle : foot}) {
            p.fillRect(QRect(0, y - 1, width(), 1), QColor(70, 110, 156, 105));
            p.fillRect(QRect(0, y, width(), 1), QColor(255, 255, 255, 150));
        }
        if (!empty.isEmpty())
            words(&p, QRectF(20, TOP, width() - 40, MIDDLE), empty, Qt::AlignCenter, font());
        if (!details || gadget.id.isEmpty())
            return;
        words(&p, QRectF(20, middle + 12, 316, 28), QFontMetrics(big(1.35)).elidedText(gadget.name + ' ' + gadget.version, Qt::ElideRight, 316), Qt::AlignLeft | Qt::AlignVCenter, big(1.35));
        words(&p, QRectF(20, middle + 42, 316, 64), gadget.text, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, font());
        icon(gadget.own ? "start-here-lin09" : "lin09-gadgets").paint(&p, QRect(350, middle + 14, 44, 44));
        words(&p, QRectF(404, middle + 12, width() - 414, 24), QFontMetrics(big(1.12)).elidedText(gadget.publisher.isEmpty() ? "Unknown publisher" : gadget.publisher, Qt::ElideRight, width() - 416), Qt::AlignLeft | Qt::AlignVCenter, big(1.12));
        words(&p, QRectF(404, middle + 35, width() - 414, 20), gadget.own ? "Comes with Lin09" : gadget.removable ? "Installed " + dateText(gadget.since.date()) : "Comes with a program", Qt::AlignLeft | Qt::AlignVCenter, font());
    }
};

class Gallery : public Window
{
public:
    Gallery()
    {
        setWindowTitle("Desktop Gadget Gallery");
        setWindowIcon(icon("lin09-gadgets"));
        setFrame(false, false);
        m_sheet = new Sheet;
        setGlassBar(m_sheet);
        m_pager = new Pager(m_sheet);
        m_pager->move(8, 7);
        m_find = new SearchBox("Search gadgets", m_sheet);
        m_find->setAccessibleName("Search gadgets");
        m_find->setGeometry(WIDE - 210, 7, 186, 26);
        auto *drop = new Drop(m_sheet);
        drop->move(WIDE - 25, 7);
        for (int i = 0; i < COLUMNS * ROWS; ++i) {
            auto *c = new Cell(m_sheet);
            c->move((WIDE - COLUMNS * CELL) / 2 + i % COLUMNS * CELL, TOP + 10 + i / COLUMNS * CELL);
            c->chosen = [this, i] { choose(i); };
            c->opened = [this] { put(); };
            c->menu = [this](const QPoint &at) { menu(at); };
            c->step = [this, i](int key) { return step(i, key); };
            m_cells << c;
        }
        m_more = new Details(m_sheet);
        m_get = new Lin09::Link("Get more gadgets online", m_sheet, [] { QDesktopServices::openUrl(QUrl("https://store.kde.org/browse?cat=705")); });
        m_get->color = QColor(0x0b4ea2); // on light glass in every theme
        m_get->wrap = false;
        m_get->setIcon(icon("lin09-internet"));
        m_get->setIconSize({16, 16});
        m_help = new Lin09::Link("Read about gadgets in Help and Support", m_sheet, [] { help("gadgets"); });
        m_site = new Lin09::Link("", m_sheet, [this] { QDesktopServices::openUrl(QUrl(m_sheet->gadget.site)); });
        m_help->wrap = m_site->wrap = false;
        connect(m_pager->back, &QAbstractButton::clicked, this, [this] { turn(-1); });
        connect(m_pager->forward, &QAbstractButton::clicked, this, [this] { turn(1); });
        connect(m_find, &QLineEdit::textChanged, this, [this] { m_page = 0; list(); });
        connect(m_more, &QAbstractButton::toggled, this, [this](bool on) {
            auto c = App::config();
            c.writeEntry("Details", on);
            arrange();
        });
        connect(drop, &QAbstractButton::clicked, this, [this, drop] {
            QMenu m;
            auto *g = new QActionGroup(&m);
            for (const bool recent : {true, false}) {
                auto *a = g->addAction(m.addAction(recent ? "Recently installed gadgets" : "All gadgets", this, [this, recent] {
                    m_recent = recent;
                    m_page = 0;
                    list();
                }));
                a->setCheckable(true);
                a->setChecked(m_recent == recent);
            }
            m.exec(drop->mapToGlobal(QPoint(0, drop->height())));
        });
        m_more->setChecked(App::config().readEntry("Details", false));
        read();
        arrange();
        m_cells[0]->setFocus();
    }
    void read()
    {
        m_all = Gadgets::all();
        list();
    }
    void lead(const QString &id) ///< goes to the page of this gadget
    {
        m_find->clear();
        m_recent = false;
        read();
        for (int i = 0; i < m_list.size(); ++i)
            if (m_list[i].id == id) {
                m_page = i / m_cells.size();
                list();
                m_cells[i % m_cells.size()]->setFocus();
            }
    }

protected:
    void wheelEvent(QWheelEvent *e) override
    {
        m_wheel += e->angleDelta().y();
        if (qAbs(m_wheel) >= 120)
            turn(std::exchange(m_wheel, 0) > 0 ? -1 : 1);
    }
    void keyPressEvent(QKeyEvent *e) override
    {
        if (e->key() == Qt::Key_Escape)
            close();
        else if (e->key() == Qt::Key_F1)
            help("gadgets");
        else if (e->key() == Qt::Key_F5)
            read();
        else if (e->key() == Qt::Key_PageUp || e->key() == Qt::Key_PageDown)
            turn(e->key() == Qt::Key_PageUp ? -1 : 1);
        else if (e->matches(QKeySequence::Find))
            m_find->setFocus();
        else
            Window::keyPressEvent(e);
    }

private:
    int pages() const { return qMax(1, int(m_list.size() + m_cells.size() - 1) / int(m_cells.size())); }
    void list()
    {
        const auto want = m_find->text().simplified().split(' ', Qt::SkipEmptyParts);
        m_list.clear();
        for (const auto &g : std::as_const(m_all))
            if ((!m_recent || g.removable) && std::all_of(want.cbegin(), want.cend(), [&](const QString &w) { return QStringList{g.name, g.text, g.words}.join(' ').contains(w, Qt::CaseInsensitive); }))
                m_list << g;
        if (m_recent)
            std::stable_sort(m_list.begin(), m_list.end(), [](const Gadget &a, const Gadget &b) { return a.since > b.since; });
        m_page = qBound(0, m_page, pages() - 1);
        for (int i = 0; i < m_cells.size(); ++i) {
            const int n = m_page * m_cells.size() + i;
            m_cells[i]->setVisible(n < m_list.size());
            if (n < m_list.size())
                m_cells[i]->set(m_list[n]);
        }
        m_sheet->empty = !m_list.isEmpty() ? QString() : m_recent && want.isEmpty() ? "You have not installed any gadgets yet." : "No gadgets match your search.";
        m_pager->set(m_page, pages());
        choose(0);
    }
    void choose(int i)
    {
        m_at = i;
        for (int n = 0; n < m_cells.size(); ++n)
            m_cells[n]->setChecked(n == i);
        m_sheet->gadget = m_list.value(m_page * m_cells.size() + i);
        m_site->setText(QUrl(m_sheet->gadget.site).host().isEmpty() ? QString() : "Website of the publisher");
        m_site->setToolTip(m_sheet->gadget.site);
        arrange();
    }
    void arrange()
    {
        const bool on = m_more->isChecked();
        m_sheet->details = on ? DETAILS : 0;
        const int h = TOP + MIDDLE + m_sheet->details + FOOT, middle = TOP + MIDDLE;
        m_sheet->setFixedHeight(h);
        setFixedSize(WIDE, h);
        m_more->setText(on ? "Hide details" : "Show details");
        m_more->setGeometry(QRect(QPoint(18, h - FOOT + 8), m_more->sizeHint()));
        m_get->setGeometry(QRect(QPoint(WIDE - m_get->sizeHint().width() - 20, h - FOOT + 11), m_get->sizeHint()));
        m_help->setVisible(on);
        m_help->setGeometry(QRect(QPoint(20, middle + DETAILS - 28), m_help->sizeHint()));
        m_site->setVisible(on && !m_site->text().isEmpty());
        m_site->setGeometry(QRect(QPoint(404, middle + 58), m_site->sizeHint()));
        m_sheet->update();
    }
    void turn(int by)
    {
        if (m_page + by < 0 || m_page + by >= pages())
            return;
        m_page += by;
        list();
    }
    /// The arrow keys go from gadget to gadget, and on to the next page
    bool step(int i, int key)
    {
        const int by = key == Qt::Key_Left ? -1 : key == Qt::Key_Right ? 1 : key == Qt::Key_Up ? -COLUMNS : key == Qt::Key_Down ? COLUMNS : 0;
        const int to = key == Qt::Key_Home ? 0 : key == Qt::Key_End ? int(m_list.size()) - 1 : m_page * int(m_cells.size()) + i + by;
        if (!by && key != Qt::Key_Home && key != Qt::Key_End)
            return false;
        if (to < 0 || to >= m_list.size())
            return true;
        if (to / m_cells.size() != m_page) {
            m_page = to / m_cells.size();
            list();
        }
        m_cells[to % m_cells.size()]->setFocus();
        return true;
    }
    void put()
    {
        const Gadget g = m_sheet->gadget;
        if (g.id.isEmpty())
            return;
        Gadgets::add(g.id, [this, g, self = QPointer(this)](bool done) {
            if (self && !done)
                error(this, "Desktop Gadgets", QString("\"%1\" can't be put on the desktop.").arg(g.name), "Sign out and in again, then try once more.");
        });
    }
    void menu(const QPoint &at)
    {
        const Gadget g = m_sheet->gadget;
        QMenu m;
        auto *add = m.addAction("Add", this, [this] { put(); });
        m.setDefaultAction(add);
        m.addSeparator();
        m.addAction("Uninstall", this, [this, g] { Gadgets::uninstall(this, g, [self = QPointer(this)] { if (self) self->read(); }); })->setEnabled(g.own || g.removable);
        m.exec(at);
    }

    Sheet *m_sheet;
    Pager *m_pager;
    SearchBox *m_find;
    QList<Cell *> m_cells;
    Details *m_more;
    Lin09::Link *m_get, *m_help, *m_site;
    QList<Gadget> m_all, m_list;
    int m_page = 0, m_at = 0, m_wheel = 0;
    bool m_recent = false;
};
}

int main(int argc, char **argv)
{
    App app(argc, argv, {"gadgets", "Desktop Gadget Gallery", "Puts a clock, the weather and other small programs on the desktop.", true});
    static QPointer<Gallery> window;
    const auto open = [] {
        if (!window)
            window = new Gallery;
        window->show();
        window->raise();
        window->activateWindow();
    };
    const auto start = [open](const QStringList &args, const QString &dir) {
        if (args.contains("--restore")) {
            Gadgets::restore();
            if (window)
                window->read();
        }
        open();
        for (const auto &f : App::self()->files(args, dir))
            Gadgets::install(window, f, [](const QString &id) {
                if (!window)
                    return;
                window->lead(id);
                Gadgets::add(id, [](bool) {});
            });
    };
    QObject::connect(&app, &App::started, start);
    start(app.arguments().mid(1), QDir::currentPath());
    return app.exec();
}
