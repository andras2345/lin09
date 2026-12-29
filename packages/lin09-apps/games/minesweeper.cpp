// SPDX-License-Identifier: GPL-2.0-or-later
#include "common.h"
#include "look.h"
#include "widgets.h"
#include <QBasicTimer>
#include <QButtonGroup>
#include <QElapsedTimer>
#include <QGridLayout>
#include <QGroupBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPointingDevice>
#include <QRadioButton>
#include <QRandomGenerator>
#include <QSpinBox>
#include <QStatusBar>
#include <QTimer>
#include <QVBoxLayout>
#include <cmath>

using namespace Lin09;

namespace Games
{
struct Level {
    int columns, rows, mines;
    bool operator==(const Level &) const = default;
};
static const Level levels[] = {{9, 9, 10}, {16, 16, 40}, {30, 16, 99}};

class Field : public QWidget
{
    Q_OBJECT
public:
    enum Mark : char { Nothing, Flag, Question };
    struct Cell {
        bool mine = false, open = false, burst = false;
        Mark mark = Nothing;
        int near = 0;
        qreal t = 1, wait = 0; ///< of the last change, 0 to 1
    };
    int style = 0, color = 0; ///< mines or flowers; blue, green, red, night
    bool questions = false;

    Field()
    {
        setMouseTracking(true);
        setFocusPolicy(Qt::StrongFocus);
        setAttribute(Qt::WA_OpaquePaintEvent);
        connect(&m_long, &QTimer::timeout, this, [this] { m_long.stop(), mark(m_down), m_down = -1; });
        m_long.setInterval(450);
    }
    void start(const Level &l)
    {
        m_level = l;
        m_cells = QList<Cell>(l.columns * l.rows);
        m_laid = m_over = m_moved = false;
        m_wave = -1, m_key = -1, m_down = -1;
        const int px = l.columns > 20 ? 26 : 30;
        setMinimumSize(l.columns * 18 + 50, l.rows * 18 + 78);
        m_hint = {l.columns * px + 44, l.rows * px + 78};
        updateGeometry();
        update();
        Q_EMIT changed();
    }
    void startAgain() ///< the same mines
    {
        for (auto &c : m_cells)
            c.open = c.burst = false, c.mark = Nothing, c.t = 1, c.wait = 0;
        m_over = m_moved = false, m_wave = -1;
        update();
        Q_EMIT changed();
    }
    const Level &level() const { return m_level; }
    bool moved() const { return m_moved && !m_over; }
    int left() const { return m_level.mines - std::count_if(m_cells.begin(), m_cells.end(), [](const Cell &c) { return c.mark == Flag; }); }
    void setSeconds(int s)
    {
        if (s != m_seconds)
            m_seconds = s, update();
    }
    QJsonObject json() const
    {
        QString t;
        for (const auto &c : m_cells)
            t += QChar('a' + c.mine + c.open * 2 + c.mark * 4);
        return {{"columns", m_level.columns}, {"rows", m_level.rows}, {"mines", m_level.mines}, {"cells", t}};
    }
    bool read(const QJsonObject &o)
    {
        const Level l{o["columns"].toInt(), o["rows"].toInt(), o["mines"].toInt()};
        const auto t = o["cells"].toString();
        if (l.columns < 9 || l.columns > 30 || l.rows < 9 || l.rows > 24 || t.size() != l.columns * l.rows)
            return false;
        int mines = 0;
        for (const auto c : t) {
            if (c.unicode() < 'a' || c.unicode() > 'a' + 11)
                return false;
            mines += (c.unicode() - 'a') & 1;
        }
        if (mines != l.mines)
            return false;
        start(l);
        for (int i = 0; i < t.size(); ++i) {
            const int v = t[i].unicode() - 'a';
            m_cells[i].mine = v & 1, m_cells[i].open = v & 2, m_cells[i].mark = Mark(v >> 2);
        }
        count();
        m_laid = m_moved = true;
        Q_EMIT changed();
        return true;
    }
    void hint() ///< shows a place that is safe
    {
        if (m_over)
            return;
        QList<int> safe, best;
        for (int i = 0; i < m_cells.size(); ++i)
            if (!m_cells[i].open && !m_cells[i].mine) {
                safe << i;
                for (const int j : around(i))
                    if (m_cells[j].open) {
                        best << i;
                        break;
                    }
            }
        const auto &from = best.isEmpty() ? safe : best;
        if (from.isEmpty() || !m_laid)
            return;
        m_shown = from[QRandomGenerator::global()->bounded(from.size())];
        m_shownFor = 1.6;
        run();
    }
    QSize sizeHint() const override { return m_hint; }

Q_SIGNALS:
    void changed();
    void ended(bool won);

protected:
    void paintEvent(QPaintEvent *) override;
    void mouseMoveEvent(QMouseEvent *e) override
    {
        const int i = at(e->position());
        if (i != m_hover) {
            m_hover = i;
            if (m_down >= 0)
                m_down = i, m_long.stop();
            update();
        }
    }
    void leaveEvent(QEvent *) override { m_hover = m_down = -1, m_both = false, update(); }
    void mousePressEvent(QMouseEvent *e) override
    {
        const int i = at(e->position());
        m_keys = false;
        if (m_over || i < 0)
            return;
        if (e->button() == Qt::MiddleButton || (e->buttons() & Qt::LeftButton && e->buttons() & Qt::RightButton))
            m_down = i, m_both = true;
        else if (e->button() == Qt::RightButton)
            mark(i);
        else if (e->button() == Qt::LeftButton) {
            m_down = i, m_both = false;
            if (e->pointingDevice()->type() == QInputDevice::DeviceType::TouchScreen)
                m_long.start();
        }
        update();
    }
    void mouseReleaseEvent(QMouseEvent *) override
    {
        m_long.stop();
        const int i = std::exchange(m_down, -1);
        const bool both = std::exchange(m_both, false);
        if (i >= 0 && !m_over)
            both ? chord(i) : open(i);
        update();
    }
    void mouseDoubleClickEvent(QMouseEvent *e) override
    {
        const int i = at(e->position());
        if (e->button() != Qt::LeftButton || i < 0 || !m_cells[i].open)
            return mousePressEvent(e);
        if (!m_over)
            m_down = i, m_both = true, update();
    }
    void focusOutEvent(QFocusEvent *) override { m_keys = false, update(); }
    void keyPressEvent(QKeyEvent *e) override
    {
        const int c = m_level.columns, n = m_cells.size();
        if (m_key < 0)
            m_key = n / 2;
        else if (!m_keys && e->key() >= Qt::Key_Left && e->key() <= Qt::Key_Down)
            ; // only shows where we are
        else
            switch (e->key()) {
            case Qt::Key_Left: m_key -= m_key % c ? 1 : 0; break;
            case Qt::Key_Right: m_key += (m_key + 1) % c ? 1 : 0; break;
            case Qt::Key_Up: m_key -= m_key >= c ? c : 0; break;
            case Qt::Key_Down: m_key += m_key + c < n ? c : 0; break;
            case Qt::Key_Return:
            case Qt::Key_Enter:
            case Qt::Key_Space:
                if (!m_over)
                    e->modifiers() & Qt::ShiftModifier ? mark(m_key) : m_cells[m_key].open ? chord(m_key) : open(m_key);
                break;
            case Qt::Key_F:
                if (!m_over)
                    mark(m_key);
                break;
            default: return QWidget::keyPressEvent(e);
            }
        m_keys = true;
        update();
    }
    void timerEvent(QTimerEvent *e) override
    {
        if (e->timerId() != m_timer.timerId())
            return;
        const qreal dt = qMin(.05, m_clock.restart() / 1000.);
        bool more = false;
        for (auto &c : m_cells) {
            if (c.t >= 1)
                continue;
            more = true;
            if (c.wait > 0) {
                c.wait -= dt;
                if (c.wait <= 0 && c.burst)
                    sound("game-mine");
                continue;
            }
            c.t = qMin(1., c.t + dt / (c.burst ? .5 : .18));
        }
        if (m_shownFor > 0)
            m_shownFor -= dt, more = true;
        if (m_wave >= 0) {
            m_wave += dt / 1.3, more = true;
            if (m_wave > 1)
                m_wave = -1;
        }
        update();
        if (!more) {
            m_timer.stop();
            if (m_over && std::exchange(m_tell, false))
                QTimer::singleShot(250, this, [this] { Q_EMIT ended(m_won); });
        }
    }

private:
    QList<int> around(int i) const
    {
        QList<int> l;
        const int x = i % m_level.columns, y = i / m_level.columns;
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
                if ((dx || dy) && x + dx >= 0 && x + dx < m_level.columns && y + dy >= 0 && y + dy < m_level.rows)
                    l << i + dx + dy * m_level.columns;
        return l;
    }
    qreal distance(int a, int b) const { return std::hypot(a % m_level.columns - b % m_level.columns, a / m_level.columns - b / m_level.columns); }
    void count()
    {
        for (int i = 0; i < m_cells.size(); ++i) {
            m_cells[i].near = 0;
            for (const int j : around(i))
                m_cells[i].near += m_cells[j].mine;
        }
    }
    void lay(int first) ///< the first tile and, if there is room, the ones around it are always safe
    {
        QList<int> free;
        const auto near = around(first);
        const bool wide = m_cells.size() - 9 >= m_level.mines;
        for (int i = 0; i < m_cells.size(); ++i)
            if (i != first && !(wide && near.contains(i)))
                free << i;
        std::shuffle(free.begin(), free.end(), *QRandomGenerator::global());
        for (int i = 0; i < m_level.mines; ++i)
            m_cells[free[i]].mine = true;
        count();
        m_laid = true;
    }
    void change(int i, qreal wait)
    {
        auto &c = m_cells[i];
        c.t = Options::now().animations ? 0 : 1, c.wait = wait;
        run();
    }
    void open(int i)
    {
        if (m_cells[i].open || m_cells[i].mark == Flag)
            return;
        if (!m_laid)
            lay(i);
        m_moved = true;
        if (m_cells[i].mine)
            return lose(i);
        sound("game-tile");
        flood(i);
        Q_EMIT changed();
        check(i);
    }
    void flood(int first)
    {
        QList<int> todo{first};
        while (!todo.isEmpty()) {
            const int i = todo.takeLast();
            auto &c = m_cells[i];
            if (c.open || c.mark == Flag)
                continue;
            c.open = true, c.mark = Nothing;
            change(i, distance(i, first) * .028);
            if (!c.near)
                todo += around(i);
        }
    }
    void chord(int i) ///< opens everything around a number whose mines are all marked
    {
        const auto &c = m_cells[i];
        if (!c.open || !c.near)
            return;
        int flags = 0;
        for (const int j : around(i))
            flags += m_cells[j].mark == Flag;
        if (flags != c.near)
            return;
        for (const int j : around(i))
            if (!m_cells[j].open && m_cells[j].mark != Flag && m_cells[j].mine)
                return lose(j);
        sound("game-tile");
        for (const int j : around(i))
            flood(j);
        Q_EMIT changed();
        check(i);
    }
    void mark(int i)
    {
        if (i < 0 || m_over || m_cells[i].open)
            return;
        auto &c = m_cells[i];
        c.mark = c.mark == Nothing ? Flag : c.mark == Flag && questions ? Question : Nothing;
        m_moved = true;
        sound(c.mark == Flag ? "game-flag" : "game-tile");
        change(i, 0);
        Q_EMIT changed();
    }
    void check(int from)
    {
        for (const auto &c : m_cells)
            if (!c.open && !c.mine)
                return;
        m_over = m_won = m_tell = true;
        for (int i = 0; i < m_cells.size(); ++i)
            if (m_cells[i].mine && m_cells[i].mark != Flag)
                m_cells[i].mark = Flag, change(i, .3 + distance(i, from) * .05);
        if (Options::now().animations)
            m_wave = 0;
        run();
        Q_EMIT changed();
    }
    void lose(int first)
    {
        m_over = m_tell = true, m_won = false;
        QList<std::pair<qreal, int>> mines;
        for (int i = 0; i < m_cells.size(); ++i)
            if (m_cells[i].mine && m_cells[i].mark != Flag)
                mines << std::pair{distance(i, first), i};
        std::sort(mines.begin(), mines.end());
        const qreal step = qMin(.16, 2.6 / qMax<qsizetype>(1, mines.size()));
        for (int k = 0; k < mines.size(); ++k) {
            m_cells[mines[k].second].burst = true;
            change(mines[k].second, k ? .35 + k * step : .001);
        }
        if (!Options::now().animations)
            sound("game-mine");
        m_first = first;
        Q_EMIT changed();
    }
    void run()
    {
        if (!m_timer.isActive())
            m_clock.start(), m_timer.start(16, Qt::PreciseTimer, this);
    }
    QRectF board() const
    {
        const qreal side = std::floor(qMin((width() - 44.) / m_level.columns, (height() - 78.) / m_level.rows));
        const QSizeF s(side * m_level.columns, side * m_level.rows);
        return {{std::floor((width() - s.width()) / 2), std::floor((height() - 42 - s.height()) / 2)}, s};
    }
    int at(const QPointF &p) const
    {
        const auto b = board();
        if (!b.contains(p) || m_cells.isEmpty())
            return -1;
        const qreal side = b.width() / m_level.columns;
        return qMin(m_level.columns - 1, int((p.x() - b.x()) / side)) + qMin(m_level.rows - 1, int((p.y() - b.y()) / side)) * m_level.columns;
    }
    void paintMine(QPainter *p, const QPointF &c, qreal r, const QColor &spikes = 0x20252e) const;
    void paintFlag(QPainter *p, const QRectF &r) const;

    Level m_level = levels[0];
    QList<Cell> m_cells;
    bool m_laid = false, m_over = false, m_won = false, m_tell = false, m_moved = false, m_both = false, m_keys = false;
    int m_hover = -1, m_down = -1, m_key = -1, m_seconds = 0, m_shown = -1, m_first = -1;
    qreal m_wave = -1, m_shownFor = 0;
    QSize m_hint;
    QBasicTimer m_timer;
    QTimer m_long;
    QElapsedTimer m_clock;
};

static const QRgb covers[][3] = {{0x9cc4f5, 0x4b86dc, 0x2350a8}, {0xb4e59a, 0x57a944, 0x24682a}, {0xf2b0a0, 0xc8544c, 0x7e2028}, {0x8f9cb4, 0x4a566e, 0x232b3c}};
static const QRgb grounds[][2] = {{0x34548f, 0x17264f}, {0x3c6f43, 0x16351c}, {0x7c3a3c, 0x36141a}, {0x2c3444, 0x0e121b}};

void Field::paintMine(QPainter *p, const QPointF &c, qreal r, const QColor &spikes) const
{
    p->save();
    p->translate(c);
    p->scale(r / 10, r / 10);
    if (style == 1) { // a flower
        p->setPen(QPen(QColor(120, 20, 60, 160), .5));
        for (int i = 0; i < 7; ++i) {
            p->save();
            p->rotate(i * 360 / 7.);
            QLinearGradient g(0, -10, 0, 0);
            g.setColorAt(0, 0xff9ac0), g.setColorAt(1, 0xd63a78);
            p->setBrush(g);
            p->drawEllipse(QPointF(0, -6), 3.1, 4.4);
            p->restore();
        }
        QRadialGradient g(QPointF(-1, -1), 4);
        g.setColorAt(0, 0xfff3a0), g.setColorAt(1, 0xe09a10);
        p->setBrush(g);
        p->drawEllipse(QPointF(), 3, 3);
        p->restore();
        return;
    }
    p->setPen(QPen(spikes, 1.9, Qt::SolidLine, Qt::RoundCap));
    for (int i = 0; i < 8; ++i)
        p->drawLine(QPointF(), QPointF(9, 0)), p->rotate(45);
    QRadialGradient g(QPointF(-2, -2.4), 9);
    g.setColorAt(0, 0x9aa4b4), g.setColorAt(.35, 0x4a5362), g.setColorAt(1, 0x0c0f15);
    p->setPen(QPen(QColor(0x0c0f15), .5));
    p->setBrush(g);
    p->drawEllipse(QPointF(), 6.4, 6.4);
    p->setPen(Qt::NoPen);
    p->setBrush(QColor(255, 255, 255, 210));
    p->drawEllipse(QPointF(-2.3, -2.6), 1.5, 1.1);
    p->restore();
}

void Field::paintFlag(QPainter *p, const QRectF &r) const
{
    p->save();
    p->translate(r.topLeft());
    p->scale(r.width() / 20, r.height() / 20);
    p->setPen(Qt::NoPen);
    p->setBrush(QColor(0, 0, 0, 70));
    p->drawEllipse(QPointF(10, 17), 5, 1.4);
    QLinearGradient pole(6.6, 0, 8.2, 0);
    pole.setColorAt(0, 0xffffff), pole.setColorAt(1, 0x8a94a4);
    p->setBrush(pole);
    p->drawRoundedRect(QRectF(6.6, 2.6, 1.6, 14.6), .7, .7);
    QPainterPath f(QPointF(8.2, 3));
    f.cubicTo(10.5, 1.8, 12.5, 4.6, 16.4, 3.2), f.lineTo(16.4, 9.6), f.cubicTo(12.5, 11, 10.5, 8.2, 8.2, 9.6), f.closeSubpath();
    QLinearGradient g(8, 2, 14, 11);
    if (style == 1)
        g.setColorAt(0, 0xffd76a), g.setColorAt(1, 0xe08a08);
    else
        g.setColorAt(0, 0xff7a66), g.setColorAt(.5, 0xe02a20), g.setColorAt(1, 0x9c0c10);
    p->setPen(QPen(QColor(60, 0, 0, 120), .4));
    p->setBrush(g);
    p->drawPath(f);
    p->restore();
}

void Field::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QLinearGradient back(0, 0, 0, height());
    back.setColorAt(0, grounds[color][0]), back.setColorAt(1, grounds[color][1]);
    p.fillRect(rect(), back);
    if (m_cells.isEmpty())
        return;
    const auto b = board();
    const qreal side = b.width() / m_level.columns;
    const int columns = m_level.columns;
    p.fillRect(b.adjusted(-2, -2, 2, 2), QColor(8, 14, 32, 235));
    p.setPen(QColor(255, 255, 255, 40));
    p.setBrush(Qt::NoBrush);
    p.drawRect(b.adjusted(-2.5, -2.5, 2.5, 2.5));

    QList<int> pressed;
    if (m_down >= 0 && !m_over) {
        if (!m_both)
            pressed << m_down;
        else if (m_cells[m_down].open)
            pressed = around(m_down);
        else
            pressed = around(m_down) << m_down;
    }
    QFont f = font();
    f.setPixelSize(qRound(side * .62));
    f.setWeight(QFont::Bold);
    static const QRgb numbers[] = {0, 0x3a50c8, 0x1d7a12, 0xb01010, 0x0a1a86, 0x7c0a0a, 0x0a7a7a, 0x6a1a86, 0x303642};
    const auto light = [&](int i) { return 1.14 - .30 * (qreal(i % columns) / columns + qreal(i / columns) / m_level.rows) / 2; }; // the light comes from the left above
    const auto shade = [](QColor c, qreal k) { return QColor::fromHslF(c.hslHueF() < 0 ? 0 : c.hslHueF(), c.hslSaturationF(), qBound(0., c.lightnessF() * k, 1.)); };
    for (int i = 0; i < m_cells.size(); ++i) {
        const auto &c = m_cells[i];
        const QRectF r(b.x() + i % columns * side + .5, b.y() + i / columns * side + .5, side - 1, side - 1);
        const qreal k = light(i);
        const bool opened = c.open || c.burst;
        const qreal t = c.wait > 0 ? 0 : c.t;
        if (opened && t > 0) { // the ground
            QLinearGradient g(r.topLeft(), r.bottomRight());
            const bool night = color == 3;
            const QColor lit = night ? QColor(0x5a6478) : QColor(0xe9eef7);
            g.setColorAt(0, shade(lit, k * .985)), g.setColorAt(1, shade(lit, k * .90));
            p.fillRect(r, g);
            p.setPen(QColor(255, 255, 255, night ? 30 : 150));
            p.drawLine(r.topLeft() + QPointF(.5, .5), r.topRight() + QPointF(-.5, .5));
            if (c.open && c.near) {
                p.setFont(f);
                p.setPen(QColor(numbers[c.near]).lighter(night ? 210 : 100));
                p.drawText(r, Qt::AlignCenter, QString::number(c.near));
            }
            if (c.burst) {
                if (i == m_first)
                    p.fillRect(r, QColor(230, 40, 30, 150));
                paintMine(&p, r.center(), side * .38);
            }
        }
        if (!opened || t < 1) { // the cover
            const bool down = pressed.contains(i) && c.mark != Flag;
            p.setOpacity(opened ? 1 - t : 1);
            const qreal grow = opened ? t * side * .16 : 0;
            const auto q = r.adjusted(-grow, -grow, grow, grow);
            QLinearGradient g(q.topLeft(), q.bottomRight());
            const qreal more = i == m_hover && !m_over && !down ? 1.16 : down ? .82 : 1;
            for (int s = 0; s < 3; ++s)
                g.setColorAt(s / 2., shade(QColor(covers[color][s]), k * more));
            p.fillRect(q, g);
            if (!down) { // a shine from above and a lit edge
                QPainterPath shine(q.topLeft());
                shine.lineTo(q.topRight()), shine.quadTo(q.center() + QPointF(0, -side * .08), q.bottomLeft() - QPointF(0, side * .34)), shine.closeSubpath();
                p.fillPath(shine, QColor(255, 255, 255, 38));
                p.setPen(QColor(255, 255, 255, 130));
                p.drawLine(q.topLeft() + QPointF(.5, .5), q.topRight() + QPointF(-.5, .5));
                p.drawLine(q.topLeft() + QPointF(.5, .5), q.bottomLeft() + QPointF(.5, -.5));
            }
            p.setPen(QColor(0, 10, 40, 90));
            p.drawLine(q.bottomLeft() + QPointF(.5, -.5), q.bottomRight() + QPointF(-.5, -.5));
            if (i == m_hover && !m_over && !down) {
                QRadialGradient glow(q.center(), side * .7);
                glow.setColorAt(0, QColor(255, 255, 255, 90)), glow.setColorAt(1, QColor(255, 255, 255, 0));
                p.fillRect(q, glow);
            }
            const qreal pop = c.mark && !opened ? .6 + .4 * std::sin(qMin(1., t) * M_PI / 2) : 1;
            if (c.mark == Flag && !(opened)) {
                const qreal s = side * .84 * pop;
                p.setOpacity(c.wait > 0 ? 0 : 1);
                paintFlag(&p, {q.center().x() - s / 2, q.center().y() - s / 2, s, s});
                if (m_over && !m_won && !c.mine) { // marked for nothing
                    p.setPen(QPen(QColor(230, 30, 20), side * .09, Qt::SolidLine, Qt::RoundCap));
                    p.drawLine(q.topLeft() + QPointF(side * .2, side * .2), q.bottomRight() - QPointF(side * .2, side * .2));
                    p.drawLine(q.topRight() + QPointF(-side * .2, side * .2), q.bottomLeft() + QPointF(side * .2, -side * .2));
                }
            } else if (c.mark == Question && !opened) {
                p.setFont(f);
                p.setPen(Qt::white);
                p.drawText(q, Qt::AlignCenter, "?");
            }
            p.setOpacity(1);
        }
    }
    for (int i = 0; i < m_cells.size(); ++i) { // bursts lie over their neighbours
        const auto &c = m_cells[i];
        if (!c.burst || c.wait > 0 || c.t >= 1)
            continue;
        const QPointF m(b.x() + (i % columns + .5) * side, b.y() + (i / columns + .5) * side);
        const qreal r = side * (.5 + 1.5 * c.t);
        QRadialGradient g(m, r);
        const QColor hot = style == 1 ? QColor(0xffc0dc) : QColor(0xfff0a0), warm = style == 1 ? QColor(0xf06aa0) : QColor(0xff7a1a);
        g.setColorAt(0, QColor(hot.red(), hot.green(), hot.blue(), qRound(255 * (1 - c.t)))), g.setColorAt(.5, QColor(warm.red(), warm.green(), warm.blue(), qRound(200 * (1 - c.t)))), g.setColorAt(1, QColor(warm.red(), warm.green(), warm.blue(), 0));
        p.setPen(Qt::NoPen);
        p.setBrush(g);
        p.drawEllipse(m, r, r);
    }
    if (m_wave >= 0) { // a light runs over the board
        const qreal x = b.x() - b.width() * .5 + m_wave * b.width() * 2;
        QLinearGradient g(x, b.y(), x + b.width() * .4, b.y() + b.height() * .3);
        g.setColorAt(0, QColor(255, 255, 255, 0)), g.setColorAt(.5, QColor(255, 255, 255, 150)), g.setColorAt(1, QColor(255, 255, 255, 0));
        p.fillRect(b, g);
    }
    const auto frame = [&](int i, const QColor &c, qreal w) {
        p.setPen(QPen(c, w));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(b.x() + i % columns * side + 1, b.y() + i / columns * side + 1, side - 2, side - 2));
    };
    if (m_shownFor > 0 && m_shown >= 0)
        frame(m_shown, QColor(130, 255, 160, qRound(255 * qBound(0., m_shownFor, 1.))), 3);
    if (m_keys && m_key >= 0 && hasFocus())
        frame(m_key, QColor(255, 230, 120), 2.4);

    // the clock and the mines below
    const qreal y = b.bottom() + 16;
    QFont small = font();
    small.setPixelSize(16);
    p.setFont(small);
    const auto box = [&](const QRectF &r, const QString &text) {
        p.setPen(QColor(120, 160, 230, 190));
        p.setBrush(QColor(6, 14, 38, 210));
        p.drawRoundedRect(r, 3, 3);
        p.fillRect(QRectF(r.x() + 1, r.y() + 1, r.width() - 2, r.height() * .45), QColor(255, 255, 255, 22));
        p.setPen(Qt::white);
        p.drawText(r, Qt::AlignCenter, text);
    };
    const QPointF m(b.x() + 13, y + 13);
    p.setPen(QPen(QColor(0x5a6880), 1.4));
    QRadialGradient face(m - QPointF(3, 4), 16);
    face.setColorAt(0, 0xffffff), face.setColorAt(1, 0xb9c6d8);
    p.setBrush(face);
    p.drawEllipse(m, 12, 12);
    p.setPen(QPen(QColor(0x1c2838), 1.6, Qt::SolidLine, Qt::RoundCap));
    p.save();
    p.translate(m);
    p.drawLine(QPointF(), QPointF(5, 0));
    p.setPen(QPen(QColor(0xc02020), 1.4, Qt::SolidLine, Qt::RoundCap));
    p.rotate(m_seconds * 6);
    p.drawLine(QPointF(), QPointF(0, -9));
    p.restore();
    box({b.x() + 33, y, 58, 26}, QString::number(qMin(m_seconds, 99999)));
    box({b.right() - 87, y, 54, 26}, QString::number(left()));
    paintMine(&p, {b.right() - 13, y + 13}, 13, 0xc3d2ea);
}

class MineWindow : public GameWindow
{
public:
    MineWindow()
    {
        const auto c = App::config();
        m_kind = qBound(0, c.readEntry("Level", 0), 3);
        m_custom = {qBound(9, c.readEntry("Width", 9), 30), qBound(9, c.readEntry("Height", 9), 24), c.readEntry("Mines", 10)};
        m_field.questions = c.readEntry("QuestionMarks", false);
        m_field.style = qBound(0, c.readEntry("Style", 0), 1), m_field.color = qBound(0, c.readEntry("Color", 0), 3);
        m_field.start(m_kind < 3 ? levels[m_kind] : m_custom);
        m_playing = m_kind;
        setCentralWidget(&m_field);
        a_undo->setVisible(false);
        m_tip->hide();
        connect(&m_field, &Field::changed, this, [this] {
            if (m_field.moved())
                startClock();
            else
                stopClock();
        });
        connect(&m_field, &Field::ended, this, [this](bool won) {
            m_done = true;
            record(won, 0);
            ended(won, {}, {{"Time", QString("%1 seconds").arg(m_seconds)}});
        });
        setWindowTitle("Minesweeper");
    }
    ~MineWindow() override { m_field.setParent(nullptr); }

protected:
    bool playing() const override { return m_field.moved() && !m_done; }
    void newGame() override
    {
        const auto l = m_kind < 3 ? levels[m_kind] : m_custom;
        const bool other = l != m_field.level();
        m_playing = m_kind;
        reset();
        m_field.start(l);
        if (other)
            fit();
    }
    void restart() override { reset(), m_field.startAgain(); }
    void lost() override { Scores(modes()[mode()].group, true).add(false, 0); }
    QJsonObject toSave() const override
    {
        auto o = m_field.json();
        o["seconds"] = m_seconds, o["level"] = m_playing;
        return o;
    }
    bool load(const QJsonObject &o) override
    {
        reset();
        if (!m_field.read(o))
            return false;
        m_playing = qBound(0, o["level"].toInt(), 3);
        m_seconds = o["seconds"].toInt();
        m_field.setSeconds(m_seconds);
        fit();
        startClock();
        return true;
    }
    void options(Dialog *d, QList<std::function<void()>> *apply) override
    {
        auto *g = new QGroupBox("Difficulty");
        auto *l = new QGridLayout(g);
        auto *group = new QButtonGroup(d);
        static const char *const texts[] = {"&Beginner\n10 mines\n9 x 9 tile grid", "&Intermediate\n40 mines\n16 x 16 tile grid", "&Advanced\n99 mines\n16 x 30 tile grid", "C&ustom"};
        for (int i = 0; i < 4; ++i) {
            auto *b = new QRadioButton(texts[i]);
            b->setChecked(i == m_kind);
            group->addButton(b, i);
            i < 3 ? l->addWidget(b, i, 0) : l->addWidget(b, 0, 1, Qt::AlignTop);
        }
        auto *fields = new QWidget;
        auto *f = new QGridLayout(fields);
        f->setContentsMargins(18, 0, 0, 0);
        const auto number = [&](int row, const QString &text, int low, int high, int now) {
            auto *s = new QSpinBox;
            s->setRange(low, high);
            s->setValue(now);
            auto *t = new QLabel(text);
            t->setBuddy(s);
            f->addWidget(t, row, 0), f->addWidget(s, row, 1);
            return s;
        };
        auto *rows = number(0, "&Height (9-24):", 9, 24, m_custom.rows), *columns = number(1, "&Width (9-30):", 9, 30, m_custom.columns), *mines = number(2, "&Mines (10-668):", 10, 668, m_custom.mines);
        const auto most = [=] { mines->setMaximum((rows->value() - 1) * (columns->value() - 1) + 1); };
        connect(rows, &QSpinBox::valueChanged, d, most), connect(columns, &QSpinBox::valueChanged, d, most);
        most();
        l->addWidget(fields, 1, 1, 2, 1, Qt::AlignTop);
        fields->setEnabled(m_kind == 3);
        connect(group, &QButtonGroup::idToggled, d, [=](int id, bool on) {
            if (id == 3)
                fields->setEnabled(on);
        });
        d->body()->addWidget(g);
        auto *ask = new QCheckBox("Allow &question marks (on double right-click)");
        ask->setChecked(m_field.questions);
        d->body()->addWidget(ask);
        *apply << [=, this] {
            m_kind = group->checkedId(), m_custom = {columns->value(), rows->value(), mines->value()}, m_field.questions = ask->isChecked();
            auto c = App::config();
            c.writeEntry("Level", m_kind), c.writeEntry("Width", m_custom.columns), c.writeEntry("Height", m_custom.rows), c.writeEntry("Mines", m_custom.mines), c.writeEntry("QuestionMarks", m_field.questions);
        };
    }
    void optionsChanged() override
    {
        if ((m_kind < 3 ? levels[m_kind] : m_custom) == m_field.level())
            return;
        if (!playing())
            return newGame();
        if (ask(this, "Options", "Do you want to start a new game now?", "The new settings apply from the next game. If you leave the current game, it counts as a loss.", {"New game", "Finish this game"}, 1) == 0)
            lost(), newGame();
    }
    void appearance() override
    {
        Dialog d(this, "Change Appearance");
        const auto group = [&](const QString &title, const QStringList &names, int now) {
            d.body()->addWidget(new Heading(title));
            auto *h = new QHBoxLayout;
            auto *g = new QButtonGroup(&d);
            for (int i = 0; i < names.size(); ++i) {
                auto *b = new QRadioButton(names[i]);
                b->setChecked(i == now);
                g->addButton(b, i);
                h->addWidget(b);
            }
            h->addStretch(1);
            d.body()->addLayout(h);
            return g;
        };
        const int style = m_field.style, color = m_field.color;
        auto *styles = group("Select a game style", {"Minesweeper", "Flower Garden"}, style);
        auto *colors = group("Select a board color", {"Blue", "Green", "Red", "Night"}, color);
        connect(styles, &QButtonGroup::idClicked, &d, [this](int i) { m_field.style = i, m_field.update(); });
        connect(colors, &QButtonGroup::idClicked, &d, [this](int i) { m_field.color = i, m_field.update(); });
        d.addButton("OK", true), d.addButton("Cancel");
        if (d.choose() != 0)
            m_field.style = style, m_field.color = color, m_field.update();
        else
            App::config().writeEntry("Style", m_field.style), App::config().writeEntry("Color", m_field.color);
    }
    void hint() override { m_field.hint(); }
    void undo() override {}
    QList<Mode> modes() const override { return {{"Beginner", "Beginner", true}, {"Intermediate", "Intermediate", true}, {"Advanced", "Advanced", true}, {"Custom", "Custom", true}}; }
    int mode() const override { return m_playing; }
    void second() override { m_field.setSeconds(m_seconds); }

private:
    void reset()
    {
        stopClock();
        m_done = false, m_seconds = 0;
        m_field.setSeconds(0);
        m_field.setFocus();
    }
    void fit()
    {
        if (!isMaximized() && !isFullScreen())
            layout()->activate(), resize(layout()->sizeHint());
    }
    Field m_field;
    Level m_custom;
    int m_kind = 0, m_playing = 0;
    bool m_done = false;
};
}

int main(int argc, char **argv)
{
    App app(argc, argv, {"minesweeper", "Minesweeper", "Uncover all tiles that hide no mine.", true});
    auto *w = new Games::MineWindow;
    QObject::connect(&app, &App::started, w, [w] { w->showNormal(), w->raise(), w->activateWindow(); });
    w->show();
    QMetaObject::invokeMethod(w, &Games::GameWindow::begin, Qt::QueuedConnection);
    return app.exec();
}
#include "minesweeper.moc"
