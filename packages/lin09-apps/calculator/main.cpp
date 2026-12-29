// SPDX-License-Identifier: GPL-2.0-or-later
// Calculator: Standard, Scientific, Programmer, Statistics, unit conversion, dates and worksheets
#include "dialogs.h"
#include "engine.h"
#include "look.h"
#include "window.h"
#include <QActionGroup>
#include <QClipboard>
#include <QComboBox>
#include <QDateEdit>
#include <QFormLayout>
#include <QGridLayout>
#include <QKeyEvent>
#include <QListWidget>
#include <QMenuBar>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>

using namespace Lin09;
using Look::c;

class Key : public QAbstractButton
{
public:
    Key(const QString &text, const QString &code, QWidget *parent) : QAbstractButton(parent), code(code), m_hover(new Hover(this, 160))
    {
        setText(text);
        setFocusPolicy(Qt::NoFocus);
        number = code.size() == 1 && (code[0].isDigit() || code == ".");
    }
    void flash()
    {
        setDown(true);
        QTimer::singleShot(90, this, [this] { setDown(false); });
    }
    QString code;
    bool number;

protected:
    void paintEvent(QPaintEvent *) override
    {
        Look::dark = isDark(this);
        QPainter p(this);
        const qreal h = m_hover->value();
        const Look::Plate rest = number ? Look::plate(0x8797aa, 0xfdfeff, 0xf3f7fb, 0xe6edf5, 0xeff4fa) : Look::plate(0x8797aa, 0xf6fafe, 0xe4ecf6, 0xd3deec, 0xdbe5f1);
        const Look::Plate hot = Look::dark ? Look::hot() : Look::plate(0xe5a01a, 0xfff6dc, 0xffe7a8, 0xffd66e, 0xffe59a), down = Look::dark ? Look::down() : Look::plate(0xb07a20, 0xf0c866, 0xf6cd62, 0xffc94e, 0xffdc86);
        const QRectF r = QRectF(rect());
        Look::paint(&p, r, isDown() ? down : isEnabled() ? Look::mix(rest, hot, h) : Look::plate(0xb9c4d2, 0xf0f4f9, 0xecf1f7, 0xe6ecf4, 0xe9eff6), {3, 3, 3, 3}, isDown() ? .8 : 0);
        QFont f = font();
        f.setPointSizeF(f.pointSizeF() * (number ? 1.18 : text().size() > 3 ? .92 : 1.02));
        p.setFont(f);
        p.setPen(isEnabled() ? c(0x1e395b) : c(0xa5b1c0));
        QString t = text();
        // x^y, x^2: the last sign small and high
        const int up = t.indexOf('^');
        if (up < 0) {
            p.drawText(rect(), Qt::AlignCenter, t);
            return;
        }
        const QString a = t.left(up), b = t.mid(up + 1), rest2 = b.contains('|') ? b.section('|', 1) : QString(), sup = b.section('|', 0, 0);
        QFont s = f;
        s.setPointSizeF(f.pointSizeF() * .72);
        const QFontMetrics fm(f), sm(s);
        int x = (width() - fm.horizontalAdvance(a) - sm.horizontalAdvance(sup) - fm.horizontalAdvance(rest2)) / 2;
        const int y = (height() + fm.ascent() - fm.descent()) / 2;
        p.drawText(x, y, a);
        x += fm.horizontalAdvance(a);
        p.setFont(s);
        p.drawText(x, y - fm.ascent() * .42, sup);
        x += sm.horizontalAdvance(sup);
        p.setFont(f);
        p.drawText(x, y, rest2);
    }

private:
    Hover *m_hover;
};

class Readout : public QWidget
{
public:
    Readout(Engine &e, QWidget *parent) : QWidget(parent), engine(e) {}
    QString main, small;
    bool wide = false;

protected:
    void paintEvent(QPaintEvent *) override
    {
        Look::dark = isDark(this);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r = QRectF(rect()).adjusted(.5, .5, -.5, -.5);
        QLinearGradient g(r.topLeft(), r.bottomLeft());
        g.setColorAt(0, c(0xe9f2fc)), g.setColorAt(.4, c(0xf6fafe)), g.setColorAt(1, c(0xffffff));
        p.setBrush(g);
        p.setPen(c(0x7a93b4));
        p.drawRoundedRect(r, 3, 3);
        p.setPen(c(0x45576f));
        QFont f = font();
        p.setFont(f);
        const QFontMetrics fm(f);
        p.drawText(rect().adjusted(8, 4, -8, 0), Qt::AlignRight | Qt::AlignTop, fm.elidedText(small, Qt::ElideLeft, width() - 16));
        if (engine.hasMemory)
            p.drawText(rect().adjusted(8, 0, 0, -6), Qt::AlignLeft | Qt::AlignBottom, "M");
        p.setPen(c(0x0b1c33));
        f.setFamily("Noto Sans");
        // the number gets smaller until it fits
        for (qreal s = 2.0; s > .8; s -= .1) {
            f.setPointSizeF(font().pointSizeF() * s);
            if (QFontMetrics(f).horizontalAdvance(main) <= width() - 16 - (engine.hasMemory ? 16 : 0))
                break;
        }
        p.setFont(f);
        p.drawText(rect().adjusted(8, 0, -8, -4), Qt::AlignRight | Qt::AlignBottom, main);
    }

private:
    Engine &engine;
};

/// 64 bits that can be switched one by one
class Bits : public QWidget
{
public:
    Bits(Engine &e, QWidget *parent, std::function<void()> changed) : QWidget(parent), engine(e), changed(changed) { setMouseTracking(true); }

protected:
    QRectF cell(int bit) const
    {
        const int col = 31 - bit % 32, row = bit / 32 ? 0 : 1;
        const qreal gw = (width() - 16) / 8., cw = (gw - 9) / 4;
        return {8 + col / 4 * gw + (col % 4) * cw + 4, 4 + row * (height() / 2.), cw, height() / 2. - 14.};
    }
    void paintEvent(QPaintEvent *) override
    {
        Look::dark = isDark(this);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setBrush(c(0xf6fafe));
        p.setPen(c(0x9fb2ca));
        p.drawRoundedRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5), 3, 3);
        const quint64 v = quint64(engine.toInt(engine.current())) & engine.mask();
        for (int i = 0; i < 64; i++) {
            const QRectF r = cell(i);
            const bool on = v >> i & 1, live = i < engine.bits;
            p.setPen(!live ? c(0xc6d0dc) : i == hot ? QColor(0x3399ff) : on ? c(0x0b3f8c) : c(0x45576f));
            QFont f = font();
            f.setBold(on);
            p.setFont(f);
            p.drawText(r, Qt::AlignCenter, on ? "1" : "0");
        }
        QFont f = font();
        f.setPointSizeF(f.pointSizeF() * .78);
        p.setFont(f);
        p.setPen(c(0x8a9ab0));
        for (int i : {63, 47, 32, 31, 15, 0})
            p.drawText(cell(i).adjusted(-6, 0, 6, 10), Qt::AlignHCenter | Qt::AlignBottom, QString::number(i));
    }
    int at(const QPointF &p) const
    {
        for (int i = 0; i < engine.bits; i++)
            if (cell(i).contains(p))
                return i;
        return -1;
    }
    void mouseMoveEvent(QMouseEvent *e) override { hot = at(e->position()); update(); }
    void leaveEvent(QEvent *) override { hot = -1; update(); }
    void mousePressEvent(QMouseEvent *e) override
    {
        if (const int i = at(e->position()); i >= 0) {
            engine.bit(i);
            changed();
        }
    }

private:
    Engine &engine;
    std::function<void()> changed;
    int hot = -1;
};

struct Unit {
    const char *name;
    double factor, offset = 0; // in the base unit: value * factor + offset
};
static const QList<QPair<QString, QList<Unit>>> units = {
    {"Angle", {{"Degree", 1}, {"Gradian", .9}, {"Radian", 57.29577951308232}}},
    {"Area", {{"Square meter", 1}, {"Square centimeter", 1e-4}, {"Square kilometer", 1e6}, {"Hectare", 1e4}, {"Acre", 4046.8564224}, {"Square foot", .09290304}, {"Square inch", .00064516}, {"Square mile", 2589988.110336}, {"Square yard", .83612736}}},
    {"Data", {{"Byte", 1}, {"Bit", .125}, {"Kilobyte", 1e3}, {"Megabyte", 1e6}, {"Gigabyte", 1e9}, {"Terabyte", 1e12}, {"Kibibyte", 1024}, {"Mebibyte", 1048576}, {"Gibibyte", 1073741824}, {"Tebibyte", 1099511627776.}}},
    {"Energy", {{"Joule", 1}, {"Kilojoule", 1e3}, {"Calorie", 4.184}, {"Kilocalorie", 4184}, {"Kilowatt-hour", 3.6e6}, {"Electron volt", 1.602176634e-19}, {"British thermal unit", 1055.05585262}, {"Foot-pound", 1.3558179483314}}},
    {"Length", {{"Meter", 1}, {"Millimeter", 1e-3}, {"Centimeter", 1e-2}, {"Kilometer", 1e3}, {"Micron", 1e-6}, {"Nanometer", 1e-9}, {"Inch", .0254}, {"Feet", .3048}, {"Yard", .9144}, {"Mile", 1609.344}, {"Nautical mile", 1852}}},
    {"Power", {{"Watt", 1}, {"Kilowatt", 1e3}, {"Horsepower", 745.6998715822702}, {"Metric horsepower", 735.49875}, {"BTU per minute", 17.584264210333}}},
    {"Pressure", {{"Pascal", 1}, {"Kilopascal", 1e3}, {"Bar", 1e5}, {"Atmosphere", 101325}, {"Millimeter of mercury", 133.322387415}, {"Pound per square inch", 6894.757293168}}},
    {"Temperature", {{"Degrees Celsius", 1}, {"Degrees Fahrenheit", 5. / 9, -160. / 9}, {"Kelvin", 1, -273.15}}},
    {"Time", {{"Second", 1}, {"Millisecond", 1e-3}, {"Minute", 60}, {"Hour", 3600}, {"Day", 86400}, {"Week", 604800}, {"Year", 31557600}}},
    {"Velocity", {{"Meter per second", 1}, {"Kilometer per hour", 1 / 3.6}, {"Mile per hour", .44704}, {"Feet per second", .3048}, {"Knots", 1852. / 3600}, {"Mach", 340.3}}},
    {"Volume", {{"Liter", 1}, {"Milliliter", 1e-3}, {"Cubic meter", 1000}, {"Cubic centimeter", 1e-3}, {"Gallon (US)", 3.785411784}, {"Gallon (UK)", 4.54609}, {"Pint (US)", .473176473}, {"Pint (UK)", .56826125}, {"Quart (US)", .946352946}, {"Fluid ounce (US)", .0295735295625}, {"Cubic foot", 28.316846592}, {"Cubic inch", .016387064}}},
    {"Weight/Mass", {{"Kilogram", 1}, {"Gram", 1e-3}, {"Milligram", 1e-6}, {"Metric tonne", 1e3}, {"Pound", .45359237}, {"Ounce", .028349523125}, {"Stone", 6.35029318}, {"Carat", 2e-4}}},
};

class Calculator : public Window
{
    Q_OBJECT
public:
    Calculator()
    {
        auto central = new QWidget(this);
        setCentralWidget(central);
        box = new QHBoxLayout(central);
        box->setContentsMargins(0, 0, 0, 0);
        box->setSpacing(0);
        area = new QWidget(central);
        box->addWidget(area);
        display = new Readout(e, area);
        bits = new Bits(e, area, [this] { refresh(); });
        history = new QListWidget(area);
        history->setFrameShape(QFrame::NoFrame);
        dataList = new QListWidget(area);
        for (auto l : {history, dataList})
            l->hide();
        connect(history, &QListWidget::itemClicked, this, [this](QListWidgetItem *i) { e.setValue(Engine::parse10(i->text().section("= ", 1))); refresh(); });

        auto view = menuBar()->addMenu("&View");
        auto modes = new QActionGroup(this);
        const char *names[] = {"&Standard", "S&cientific", "&Programmer", "St&atistics"};
        for (int i = 0; i < 4; i++) {
            auto a = view->addAction(names[i], QKeySequence(QString("Alt+%1").arg(i + 1)), this, [this, i] { setMode(Engine::Mode(i)); });
            a->setCheckable(true);
            modes->addAction(a);
            modeActions << a;
        }
        view->addSeparator();
        historyAction = view->addAction("Histor&y", QKeySequence("Ctrl+H"), this, [this] { build(); });
        historyAction->setCheckable(true);
        auto grouping = view->addAction("D&igit grouping", this, [this](bool on) { e.grouping = on; App::config().writeEntry("Grouping", on); refresh(); });
        grouping->setCheckable(true);
        view->addSeparator();
        auto panels = new QActionGroup(this);
        const auto panel = [&](QMenu *m, const QString &t, const QString &key, std::function<QWidget *()> make) {
            auto a = m->addAction(t, QKeySequence(key), this, [this, make] { setSide(make()); });
            a->setCheckable(true);
            panels->addAction(a);
            return a;
        };
        basic = panel(view, "&Basic", "Ctrl+F4", [] { return nullptr; });
        basic->setChecked(true);
        panel(view, "&Unit conversion", "Ctrl+U", [this] { return unitPanel(); });
        panel(view, "&Date calculation", "Ctrl+E", [this] { return datePanel(); });
        auto sheets = view->addMenu("&Worksheets");
        panel(sheets, "&Mortgage", {}, [this] { return sheet("Monthly payment", {"Purchase price", "Down payment", "Term (years)", "Interest rate (%)"}, [](const QList<double> &v) {
            const double p = v[0] - v[1], n = v[2] * 12, r = v[3] / 1200;
            return n <= 0 ? NAN : r == 0 ? p / n : p * r / (1 - std::pow(1 + r, -n));
        }); });
        panel(sheets, "&Vehicle lease", {}, [this] { return sheet("Periodic payment", {"Lease value", "Residual value", "Payments per year", "Lease period (years)", "Interest rate (%)"}, [](const QList<double> &v) {
            const double n = v[2] * v[3], r = v[4] / 100 / v[2];
            return n <= 0 ? NAN : r == 0 ? (v[0] - v[1]) / n : (v[0] - v[1] / std::pow(1 + r, n)) * r / (1 - std::pow(1 + r, -n));
        }); });
        panel(sheets, "&Fuel economy (L/100 km)", {}, [this] { return sheet("Fuel economy (L/100 km)", {"Distance (kilometers)", "Fuel used (liters)"}, [](const QList<double> &v) { return v[0] <= 0 ? NAN : v[1] / v[0] * 100; }); });

        auto edit = menuBar()->addMenu("&Edit");
        edit->addAction("&Copy", QKeySequence::Copy, this, [this] { QString t = e.display(); QApplication::clipboard()->setText(t.remove(',')); });
        edit->addAction("&Paste", QKeySequence::Paste, this, [this] { type(QApplication::clipboard()->text()); });
        edit->addSeparator();
        edit->addAction("Clear h&istory", QKeySequence("Ctrl+Shift+D"), this, [this] { e.history.clear(); refresh(); });
        auto h = menuBar()->addMenu("&Help");
        h->addAction("View &Help", QKeySequence(Qt::Key_F1), this, [] { help("calculator"); });
        h->addSeparator();
        h->addAction("&About Calculator", this, [this] { about(this); });

        const KConfigGroup conf = App::config();
        e.grouping = conf.readEntry("Grouping", false);
        grouping->setChecked(e.grouping);
        setWindowTitle("Calculator");
        layout()->setSizeConstraint(QLayout::SetFixedSize);
        setMode(Engine::Mode(qBound(0, conf.readEntry("Mode", 0), 3)));
        setFocusPolicy(Qt::StrongFocus);
        setFocus();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        Look::dark = isDark(this);
        QPainter p(this);
        QLinearGradient g(0, 0, 0, height());
        g.setColorAt(0, c(0xe3ecf7)), g.setColorAt(1, c(0xd4e1f1));
        p.fillRect(rect(), g);
    }
    void keyPressEvent(QKeyEvent *k) override
    {
        static const QHash<int, QString> keys = {{Qt::Key_Return, "="}, {Qt::Key_Enter, "="}, {Qt::Key_Equal, "="}, {Qt::Key_Escape, "C"}, {Qt::Key_Delete, "CE"}, {Qt::Key_Backspace, "back"}, {Qt::Key_F9, "neg"}, {Qt::Key_Plus, "+"}, {Qt::Key_Minus, "-"}, {Qt::Key_Asterisk, "×"}, {Qt::Key_Slash, "÷"}, {Qt::Key_Period, "."}, {Qt::Key_Comma, "."}, {Qt::Key_ParenLeft, "("}, {Qt::Key_ParenRight, ")"}};
        static const QHash<QString, QString> letters = {{"@", "sqrt"}, {"r", "1/x"}, {"%", "%"}, {"q", "sqr"}, {"y", "^"}, {"^", "^"}, {"#", "cube"}, {"!", "fact"}, {"s", "sin"}, {"o", "cos"}, {"t", "tan"}, {"n", "ln"}, {"l", "log"}, {"p", "pi"}, {"x", "Exp"}, {"i", "Inv"}, {"d", "Mod"}, {";", "Int"}, {"m", "dms"}, {"v", "F-E"}};
        static const QHash<QString, QString> bitLetters = {{"&", "And"}, {"|", "Or"}, {"^", "Xor"}, {"~", "Not"}, {"<", "Lsh"}, {">", "Rsh"}, {"%", "Mod"}};
        QString code = keys.value(k->key());
        if (k->modifiers() & Qt::ControlModifier) {
            static const QHash<int, QString> mem = {{Qt::Key_M, "MS"}, {Qt::Key_R, "MR"}, {Qt::Key_P, "M+"}, {Qt::Key_Q, "M-"}, {Qt::Key_L, "MC"}};
            code = mem.value(k->key());
        } else if (code.isEmpty()) {
            const QString t = k->text();
            if (t.size() == 1 && t[0].isDigit())
                code = t;
            else if (e.mode == Engine::Programmer && t.size() == 1 && e.base == 16 && QString("ABCDEFabcdef").contains(t))
                code = t.toUpper();
            else if (e.mode == Engine::Programmer)
                code = bitLetters.value(t);
            else if (e.mode == Engine::Scientific || QStringList{"@", "r", "%"}.contains(t))
                code = letters.value(t);
        }
        if (e.mode == Engine::Statistics && code == "=")
            code = "Add";
        for (Key *key : std::as_const(buttons))
            if (key->code == code && key->isEnabled()) {
                key->flash();
                return press(code);
            }
        Window::keyPressEvent(k);
    }

private:
    void setMode(Engine::Mode m)
    {
        const Num keep = e.current();
        e.mode = m;
        e.scientific = false;
        e.clearAll();
        if (keep != 0)
            e.setValue(keep);
        inverse = false;
        modeActions[m]->setChecked(true);
        App::config().writeEntry("Mode", int(m));
        build();
    }
    void add(int row, int col, const QString &text, const QString &code, int cols = 1, int rows = 1, const QString &tip = {})
    {
        auto k = new Key(text, code, area);
        k->setToolTip(tip);
        connect(k, &Key::clicked, this, [this, k] { press(k->code); });
        k->setGeometry(12 + col * (kw + 5), top + row * (kh + 5), cols * kw + (cols - 1) * 5, rows * kh + (rows - 1) * 5);
        k->show();
        buttons << k;
    }
    void build()
    {
        qDeleteAll(buttons);
        buttons.clear();
        qDeleteAll(extras);
        extras.clear();
        const bool sci = e.mode == Engine::Scientific, pro = e.mode == Engine::Programmer, st = e.mode == Engine::Statistics, hist = historyAction->isChecked() && !pro && !st;
        kw = pro ? 38 : 36, kh = 28;
        const int cols = sci ? 10 : pro ? 8 : 5, extra = pro ? 78 : 0, w = 24 + cols * kw + (cols - 1) * 5 + extra;
        int y = 12;
        historyAction->setEnabled(!pro && !st);
        history->setVisible(hist);
        if (hist) {
            history->setGeometry(12, y, w - 24, 92);
            y += 96;
        }
        dataList->setVisible(st);
        if (st) {
            dataList->setGeometry(12, y, w - 24, 84);
            y += 90;
        }
        display->setGeometry(12, y, w - 24, st ? 40 : 54);
        y += display->height() + 9;
        bits->setVisible(pro);
        if (pro) {
            bits->setGeometry(12, y, w - 24, 66);
            y += 74;
        }
        top = y;
        const auto grid = [this](int c0, const QStringList &keys, int perRow, int r0 = 0) {
            for (int i = 0; i < keys.size(); i++)
                if (!keys[i].isEmpty()) {
                    const QString t = keys[i].section('~', 0, 0), code = keys[i].contains('~') ? keys[i].section('~', 1, 1) : t;
                    add(r0 + i / perRow, c0 + i % perRow, t, code, code == "0" ? 2 : 1, code == "=" ? 2 : 1, keys[i].section('~', 2, 2));
                }
        };
        const QStringList common = {"MC~MC~Memory clear", "MR~MR~Memory recall", "MS~MS~Memory store", "M+~M+~Memory add", "M−~M-~Memory subtract", "←~back~Backspace", "CE~CE~Clear entry", "C~C~Clear", "±~neg", "√~sqrt",
                                    "7", "8", "9", "/~÷", "%", "4", "5", "6", "*~×", "1/x~1/x~Reciprocal", "1", "2", "3", "−~-", "=", "0", "", ".", "+", ""};
        if (st) {
            grid(0, {"MC", "MR", "MS", "M+", "M−~M-", "←~back", "CAD~CAD~Clear all data", "C", "F-E", "Exp", "7", "8", "9", "x̄~mean~Mean", "x̄^2~meansq~Mean of the squares", "4", "5", "6", "Σx~sum~Sum", "Σx^2~sumsq~Sum of the squares", "1", "2", "3", "σ^n~dev~Standard deviation", "σ^n-1~dev1~Standard deviation of a sample", "0", "", ".", "±~neg", "Add~Add~Add to the list"}, 5);
        } else if (sci) {
            grid(5, common, 5);
            auto a = angleRow(QRect(12, top, 5 * kw + 20, kh));
            extras << a;
            grid(0, inverse ? QStringList{"", "Inv", "e^x~powe", "(", ")", "Frac~frac", "sinh^-1~asinh", "sin^-1~asin", "x^2~sqr", "n!~fact", "deg~degrees~Degrees from d.mmss", "cosh^-1~acosh", "cos^-1~acos", "x^y~^", "ʸ√x~yroot", "2π~2pi", "tanh^-1~atanh", "tan^-1~atan", "x^3~cube", "³√x~cuberoot", "F-E", "Exp", "Mod", "log", "10^x~powten"}
                            : QStringList{"", "Inv", "ln", "(", ")", "Int", "sinh", "sin", "x^2~sqr", "n!~fact", "dms~dms~Degrees, minutes, seconds", "cosh", "cos", "x^y~^", "ʸ√x~yroot", "π~pi", "tanh", "tan", "x^3~cube", "³√x~cuberoot", "F-E", "Exp", "Mod", "log", "10^x~powten"}, 5, 1);
        } else if (pro) {
            for (int i = 0; i < 2; i++) {
                auto g = new QWidget(area);
                auto v = new QVBoxLayout(g);
                v->setContentsMargins(8, 4, 2, 4);
                v->setSpacing(1);
                const QStringList t = i ? QStringList{"Qword", "Dword", "Word", "Byte"} : QStringList{"Hex", "Dec", "Oct", "Bin"};
                for (int k = 0; k < 4; k++) {
                    auto r = new QRadioButton(t[k], g);
                    r->setFocusPolicy(Qt::NoFocus);
                    r->setChecked(i ? e.bits == 64 >> k : e.base == QList<int>{16, 10, 8, 2}[k]);
                    connect(r, &QRadioButton::clicked, this, [this, i, k] {
                        const Num v = e.current();
                        if (i)
                            e.bits = 64 >> k;
                        else
                            e.base = QList<int>{16, 10, 8, 2}[k];
                        e.setValue(v);
                        enable();
                        refresh();
                    });
                    v->addWidget(r);
                }
                g->setGeometry(12, top + i * (3 * kh + 15), 74, 3 * kh + 10);
                g->show();
                extras << g;
            }
            grid(0, {"", "Mod", "A", "(", ")", "B", "RoL", "RoR", "C", "Or", "Xor", "D", "Lsh", "Rsh", "E", "Not", "And", "F"}, 3);
            // the letter C and the key C (clear) are different keys
            for (Key *k : std::as_const(buttons))
                if (k->text() == "C")
                    k->code = "hexC";
            for (Key *k : std::as_const(buttons))
                if (k->code == "hexC" || (k->code.size() == 1 && k->code[0].isLetter()))
                    k->number = true;
            grid(3, common, 5);
            for (Key *k : std::as_const(buttons)) {
                k->move(k->x() + extra, k->y());
                if (k->code == "%" || k->code == "sqrt" || k->code == "1/x" || k->code == ".")
                    k->setEnabled(false);
            }
            enable();
        } else
            grid(0, common, 5);
        area->setFixedSize(w, top + 6 * (kh + 5) + 8);
        refresh();
    }
    void enable()
    {
        if (e.mode != Engine::Programmer)
            return;
        for (Key *k : std::as_const(buttons))
            if (k->number && k->code != ".")
                k->setEnabled((k->code == "hexC" ? 12 : k->code.toInt(nullptr, 16)) < e.base);
    }
    QWidget *angleRow(const QRect &r)
    {
        auto g = new QWidget(area);
        auto h = new QHBoxLayout(g);
        h->setContentsMargins(2, 0, 0, 0);
        h->setSpacing(0);
        g->setFont(big(.9));
        const char *t[] = {"Degrees", "Radians", "Grads"};
        for (int i = 0; i < 3; i++) {
            auto b = new QRadioButton(t[i], g);
            b->setFocusPolicy(Qt::NoFocus);
            b->setChecked(int(e.angle) == i);
            connect(b, &QRadioButton::clicked, this, [this, i] { e.angle = Engine::Angle(i); });
            h->addWidget(b);
        }
        g->setGeometry(r);
        g->show();
        return g;
    }
    void press(const QString &k)
    {
        static const QStringList binary = {"+", "-", "×", "÷", "^", "yroot", "Mod", "And", "Or", "Xor", "Lsh", "Rsh"};
        if (k == "hexC")
            e.digit('C');
        else if (k.size() == 1 && (k[0].isDigit() || (e.mode == Engine::Programmer && k != "C" && k[0] >= 'A' && k[0] <= 'F')))
            e.digit(k[0]);
        else if (k == ".") e.point();
        else if (binary.contains(k)) e.op(k);
        else if (k == "=") e.equals();
        else if (k == "C") e.clearAll();
        else if (k == "CE") e.clearEntry();
        else if (k == "back") e.back();
        else if (k == "neg") e.negate();
        else if (k == "%") e.percent();
        else if (k == "(") e.open();
        else if (k == ")") e.close();
        else if (k == "Exp") e.exponent();
        else if (k == "F-E") {
            const Num v = e.current();
            e.scientific = !e.scientific;
            e.setValue(v);
        } else if (k == "Inv") {
            inverse = !inverse;
            QTimer::singleShot(0, this, [this] { build(); });
            return;
        } else if (k == "pi" || k == "2pi") {
            e.constant("pi");
            if (k == "2pi")
                e.setValue(e.current() * 2);
        } else if (k == "MC") e.memory = 0, e.hasMemory = false;
        else if (k == "MR") e.setValue(e.memory);
        else if (k == "MS" || k == "M+" || k == "M-") {
            e.memory = k == "MS" ? e.current() : k == "M+" ? Num(e.memory + e.current()) : Num(e.memory - e.current());
            e.hasMemory = e.memory != 0;
            e.setValue(e.current());
        } else if (k == "Add") {
            e.data << e.current();
            e.clearAll();
        } else if (k == "CAD") e.data.clear();
        else if (e.mode == Engine::Statistics) e.setValue(e.stat(k));
        else e.unary(k);
        if (inverse && k != "Inv") {
            inverse = false;
            QTimer::singleShot(0, this, [this] { build(); });
        }
        refresh();
    }
    void type(const QString &t)
    {
        for (QChar ch : t) {
            QString k = ch == '*' ? QString("×") : ch == '/' ? QString("÷") : QString(ch).toUpper();
            if (k == ",") // grouping in English numbers
                continue;
            if (QString("0123456789.+-×÷=()ABCDEF").contains(k))
                press(k == "C" ? "hexC" : k);
        }
    }
    void refresh()
    {
        display->main = e.display(), display->small = e.expression();
        display->update();
        bits->update();
        if (history->count() != e.history.size() / 2) {
            history->clear();
            for (int i = 0; i + 1 < e.history.size(); i += 2) {
                auto item = new QListWidgetItem(e.history[i] + "  = " + e.history[i + 1], history);
                item->setTextAlignment(Qt::AlignRight);
            }
            history->scrollToBottom();
        }
        if (dataList->count() != e.data.size()) {
            dataList->clear();
            for (const Num &n : std::as_const(e.data))
                (new QListWidgetItem(e.text(n), dataList))->setTextAlignment(Qt::AlignRight);
            dataList->scrollToBottom();
        }
    }

    void setSide(QWidget *w)
    {
        delete side;
        side = w;
        if (w)
            box->addWidget(w);
        setFocus();
    }
    QWidget *panel(QFormLayout **form)
    {
        auto w = new QWidget(this);
        w->setFixedWidth(270);
        *form = new QFormLayout(w);
        (*form)->setRowWrapPolicy(QFormLayout::WrapAllRows);
        (*form)->setContentsMargins(10, 12, 14, 12);
        return w;
    }
    static QString plain(double v) { return std::isfinite(v) ? QString::number(v, 'g', 12) : "–"; }
    QWidget *unitPanel()
    {
        QFormLayout *f;
        auto w = panel(&f);
        auto kind = new QComboBox, from = new QComboBox, to = new QComboBox;
        auto in = new QLineEdit, out = new QLineEdit;
        out->setReadOnly(true);
        for (const auto &u : units)
            kind->addItem(u.first);
        const auto calc = [=] {
            const auto &l = units[kind->currentIndex()].second;
            if (from->currentIndex() < 0 || to->currentIndex() < 0)
                return;
            const Unit a = l[from->currentIndex()], b = l[to->currentIndex()];
            bool ok;
            const double v = QString(in->text()).replace(',', '.').toDouble(&ok);
            out->setText(ok ? plain((v * a.factor + a.offset - b.offset) / b.factor) : QString());
        };
        const auto fill = [=] {
            from->clear(), to->clear();
            for (const Unit &u : units[kind->currentIndex()].second)
                from->addItem(u.name), to->addItem(u.name);
            to->setCurrentIndex(1);
            calc();
        };
        connect(kind, &QComboBox::activated, w, fill);
        connect(from, &QComboBox::activated, w, calc), connect(to, &QComboBox::activated, w, calc), connect(in, &QLineEdit::textChanged, w, calc);
        kind->setCurrentIndex(4);
        fill();
        in->setPlaceholderText("Enter value");
        f->addRow("Select the type of unit you want to convert", kind);
        f->addRow("From", in), f->addRow(from), f->addRow("To", out), f->addRow(to);
        return w;
    }
    QWidget *datePanel()
    {
        QFormLayout *f;
        auto w = panel(&f);
        auto kind = new QComboBox;
        kind->addItems({"Calculate the difference between two dates", "Add or subtract days to a specified date"});
        auto a = new QDateEdit(QDate::currentDate()), b = new QDateEdit(QDate::currentDate());
        a->setCalendarPopup(true), b->setCalendarPopup(true);
        auto days = new QSpinBox, months = new QSpinBox, years = new QSpinBox;
        for (auto s : {years, months, days})
            s->setRange(-9999, 9999);
        auto diff = new QLineEdit, count = new QLineEdit;
        diff->setReadOnly(true), count->setReadOnly(true);
        f->addRow("Select the date calculation you want", kind);
        f->addRow("From", a), f->addRow("To", b);
        f->addRow("Year(s)", years), f->addRow("Month(s)", months), f->addRow("Day(s)", days);
        f->addRow("Difference (years, months, weeks, days)", diff), f->addRow("Difference (days)", count);
        const auto calc = [=] {
            const bool d = kind->currentIndex() == 0;
            f->setRowVisible(b, d), f->setRowVisible(count, d), f->setRowVisible(years, !d), f->setRowVisible(months, !d), f->setRowVisible(days, !d);
            static_cast<QLabel *>(f->labelForField(diff))->setText(d ? "Difference (years, months, weeks, days)" : "Date");
            if (!d) {
                diff->setText(QLocale().toString(a->date().addYears(years->value()).addMonths(months->value()).addDays(days->value()), QLocale::LongFormat));
                return;
            }
            QDate x = qMin(a->date(), b->date());
            const QDate y = qMax(a->date(), b->date());
            count->setText(QString("%1 days").arg(x.daysTo(y)));
            int m = 0;
            while (x.addMonths(m + 1) <= y)
                m++;
            const int rest = x.addMonths(m).daysTo(y);
            QStringList l;
            const auto part = [&l](int n, const QString &t) { if (n) l << QString("%1 %2%3").arg(n).arg(t, n == 1 ? "" : "s"); };
            part(m / 12, "year"), part(m % 12, "month"), part(rest / 7, "week"), part(rest % 7, "day");
            diff->setText(l.isEmpty() ? "Same dates" : l.join(", "));
        };
        connect(kind, &QComboBox::activated, w, calc);
        connect(a, &QDateEdit::dateChanged, w, calc), connect(b, &QDateEdit::dateChanged, w, calc);
        for (auto s : {years, months, days})
            connect(s, &QSpinBox::valueChanged, w, calc);
        calc();
        return w;
    }
    QWidget *sheet(const QString &result, const QStringList &fields, std::function<double(const QList<double> &)> calc)
    {
        QFormLayout *f;
        auto w = panel(&f);
        QList<QLineEdit *> in;
        f->addRow(label(result, 1.1, blue()));
        for (const QString &t : fields) {
            in << new QLineEdit;
            f->addRow(t, in.last());
        }
        auto out = new QLineEdit;
        out->setReadOnly(true);
        auto go = new QPushButton("Calculate");
        f->addRow(go), f->addRow(out);
        connect(go, &QPushButton::clicked, w, [=] {
            QList<double> v;
            for (auto l : in)
                v << QString(l->text()).replace(',', '.').toDouble();
            const double r = calc(v);
            out->setText(std::isfinite(r) ? QLocale().toString(r, 'f', 2) : "–");
        });
        return w;
    }

    Engine e;
    QHBoxLayout *box;
    QWidget *area, *side = nullptr;
    Readout *display;
    Bits *bits;
    QListWidget *history, *dataList;
    QAction *historyAction, *basic;
    QList<QAction *> modeActions;
    QList<Key *> buttons;
    QList<QWidget *> extras;
    int kw = 36, kh = 28, top = 0;
    bool inverse = false;
};

int main(int argc, char **argv)
{
    App app(argc, argv, {"calculator", "Calculator", "Adds, multiplies, converts units and works with dates."});
    auto w = new Calculator;
    w->show();
    return app.exec();
}
#include "main.moc"
