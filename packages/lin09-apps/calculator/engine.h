// SPDX-License-Identifier: GPL-2.0-or-later
// The arithmetic of the calculator, without any window: 50 digits, of which up to 32 are shown
#pragma once
#include <QList>
#include <QLocale>
#include <QString>
#include <boost/multiprecision/cpp_dec_float.hpp>
#include <cmath>

using Num = boost::multiprecision::number<boost::multiprecision::cpp_dec_float<50>, boost::multiprecision::et_off>;

class Engine
{
public:
    enum Mode { Standard, Scientific, Programmer, Statistics };
    enum Angle { Degrees, Radians, Grads };
    Mode mode = Standard;
    Angle angle = Degrees;
    int base = 10, bits = 64;      // Programmer
    bool grouping = false, scientific = false;
    Num memory = 0;
    bool hasMemory = false;
    QList<Num> data;               // Statistics
    QStringList history;           // "1 + 2", "3", ...

    QString display() const
    {
        if (!error.isEmpty())
            return error;
        if (typing)
            return mode == Programmer ? groupProgrammer(entry) : group(entry);
        return text(value);
    }
    QString expression() const { return expr + (pendingText.isEmpty() ? QString() : (expr.isEmpty() ? "" : " ") + pendingText); }
    const Num &current() const { return value; }
    int depth() const { return int(std::count_if(ops.begin(), ops.end(), [](const Op &o) { return o.sign == "("; })); }

    void setValue(const Num &n)
    {
        clearError();
        value = fit(n), typing = false, fresh = true, pendingText = {};
    }
    void clearAll()
    {
        ops.clear(), expr.clear(), pendingText.clear(), entry = "0", value = 0, typing = false, error.clear(), fresh = false, afterOp = false, repeat = {};
    }
    void clearEntry()
    {
        if (!error.isEmpty())
            return clearAll();
        entry = "0", value = 0, typing = false, pendingText.clear();
    }
    void digit(QChar d)
    {
        if (!error.isEmpty())
            clearAll();
        if (!typing) {
            if (fresh && !afterOp && ops.isEmpty())
                expr.clear();
            entry = "0", typing = true, pendingText.clear();
        }
        const int e = entry.indexOf('e');
        if (e >= 0) { // exponent: at most four digits
            QString x = entry.mid(e + 2);
            x = x == "0" ? QString(d) : x.size() < 4 ? x + d : x;
            entry = entry.left(e + 2) + x;
        } else if (mode == Programmer) {
            const QString next = entry == "0" ? QString(d) : entry + d;
            bool ok;
            const quint64 v = next.toULongLong(&ok, base);
            if (ok && (base == 10 ? v <= (mask() >> 1) : (v & ~mask()) == 0))
                entry = next;
        } else {
            int count = 0;
            for (QChar c : std::as_const(entry))
                count += c.isDigit();
            if (count < (mode == Standard ? 16 : 32) || entry == "0")
                entry = entry == "0" ? QString(d) : entry == "-0" ? "-" + QString(d) : entry + d;
        }
        value = parse(entry);
        afterOp = false;
    }
    void point()
    {
        if (mode == Programmer)
            return;
        if (!typing)
            digit('0');
        if (!entry.contains('.') && !entry.contains('e'))
            entry += '.';
    }
    void exponent()
    {
        if (typing && !entry.contains('e'))
            entry += entry.contains('.') ? "e+0" : ".e+0";
    }
    void back()
    {
        if (!typing || !error.isEmpty())
            return;
        const int e = entry.indexOf('e');
        if (e >= 0 && entry.size() - e == 3)
            entry = entry.endsWith('0') ? entry.left(e) : entry.left(e + 2) + "0";
        else
            entry.chop(1);
        if (entry.isEmpty() || entry == "-")
            entry = "0";
        value = parse(entry);
    }
    void negate()
    {
        if (!error.isEmpty())
            return;
        if (typing) {
            const int e = entry.indexOf('e');
            if (e >= 0)
                entry[e + 1] = entry[e + 1] == '+' ? '-' : '+';
            else if (mode == Programmer)
                entry = programmer(-toInt(value));
            else if (entry != "0")
                entry = entry.startsWith('-') ? entry.mid(1) : "-" + entry;
            value = parse(entry);
        } else {
            pendingText = pendingText.isEmpty() ? QString() : "negate(" + pendingText + ")";
            value = fit(-value);
        }
    }
    void op(const QString &sign)
    {
        if (!error.isEmpty())
            return;
        if (afterOp && !ops.isEmpty() && ops.last().sign != "(") { // changed one's mind
            ops.last().sign = sign;
            expr.chop(expr.size() - expr.lastIndexOf(' '));
            expr += " " + sign;
            return;
        }
        push();
        while (!ops.isEmpty() && ops.last().sign != "(" && (mode != Scientific || rank(ops.last().sign) >= rank(sign)))
            if (!reduce())
                return;
        ops << Op{sign, value};
        expr += " " + sign;
        typing = false, afterOp = true, fresh = true, repeat = {};
    }
    void open()
    {
        if (!error.isEmpty())
            clearAll();
        if (fresh && ops.isEmpty())
            expr.clear();
        ops << Op{"(", 0};
        expr += expr.isEmpty() ? "(" : " (";
        value = 0, typing = false, afterOp = false, pendingText.clear();
    }
    void close()
    {
        if (!depth() || !error.isEmpty())
            return;
        push();
        while (!ops.isEmpty() && ops.last().sign != "(")
            if (!reduce())
                return;
        ops.removeLast();
        expr += " )";
        closed = true;
        typing = false, fresh = true, afterOp = false;
    }
    void equals()
    {
        if (!error.isEmpty())
            return clearAll();
        if (ops.isEmpty() && !repeat.sign.isEmpty() ) { // = again: the last step once more
            const Num right = repeat.left;
            const QString e = text(value) + " " + repeat.sign + " " + text(right);
            const auto r = apply(repeat.sign, value, right);
            if (!r.has_value())
                return;
            value = *r, typing = false, fresh = true;
            history << e << text(value);
            return;
        }
        if (ops.isEmpty() && pendingText.isEmpty() && expr.isEmpty()) {
            typing = false, fresh = true;
            return;
        }
        push();
        repeat = ops.isEmpty() || ops.last().sign == "(" ? Op{} : Op{ops.last().sign, value};
        while (!ops.isEmpty()) {
            if (ops.last().sign == "(")
                ops.removeLast();
            else if (!reduce())
                return;
        }
        history << expr << text(value);
        expr.clear(), typing = false, fresh = true, afterOp = false, closed = false;
    }
    void percent()
    {
        if (!error.isEmpty())
            return;
        const Num left = ops.isEmpty() ? Num(0) : ops.last().left;
        value = fit(left * value / 100), typing = false, afterOp = false, fresh = true;
        pendingText = text(value);
    }
    void unary(const QString &f)
    {
        if (!error.isEmpty())
            return;
        using namespace boost::multiprecision;
        const Num x = value;
        const Num pi = boost::math::constants::pi<Num>();
        const Num turn = angle == Degrees ? pi / 180 : angle == Grads ? pi / 200 : Num(1);
        const auto trim = [](const Num &n) { return abs(n) < Num("1e-42") ? Num(0) : n; };
        Num r = 0;
        QString name = f;
        if (mode == Programmer) {
            const qint64 i = toInt(x);
            if (f == "Not") r = fromInt(~i);
            else if (f == "RoL") r = fromInt(qint64((quint64(i) & mask()) << 1 | ((quint64(i) & mask()) >> (bits - 1))));
            else if (f == "RoR") r = fromInt(qint64((quint64(i) & mask()) >> 1 | ((quint64(i) & 1) << (bits - 1))));
        } else if (f == "sqrt") {
            if (x < 0) return fail("Invalid input");
            r = sqrt(x);
        } else if (f == "1/x") {
            if (x == 0) return fail("Cannot divide by zero");
            r = 1 / x, name = "reciproc";
        } else if (f == "sqr") r = x * x;
        else if (f == "cube") r = x * x * x;
        else if (f == "cuberoot") r = x < 0 ? Num(-pow(Num(-x), Num(1) / 3)) : x == 0 ? Num(0) : Num(pow(x, Num(1) / 3)), r = snap(r);
        else if (f == "fact") {
            if (x < 0 && floor(x) == x) return fail("Invalid input");
            if (x > 3248) return fail("Overflow");
            if (floor(x) == x) {
                r = 1;
                for (int i = 2; i <= x.convert_to<int>(); i++) r *= i;
            } else
                r = Num(std::tgamma(x.convert_to<long double>() + 1));
        } else if (f == "log" || f == "ln") {
            if (x <= 0) return fail("Invalid input");
            r = snap(f == "ln" ? log(x) : log10(x));
        } else if (f == "powten") r = snap(pow(Num(10), x));
        else if (f == "powe") r = exp(x);
        else if (f == "Int") r = trunc(x);
        else if (f == "frac") r = x - trunc(x);
        else if (f == "sin") r = trim(sin(x * turn));
        else if (f == "cos") r = trim(cos(x * turn));
        else if (f == "tan") {
            if (trim(cos(x * turn)) == 0) return fail("Invalid input");
            r = trim(tan(x * turn));
        } else if (f == "asin" || f == "acos") {
            if (abs(x) > 1) return fail("Invalid input");
            r = snap((f == "asin" ? asin(x) : acos(x)) / turn);
        } else if (f == "atan") r = snap(atan(x) / turn);
        else if (f == "sinh") r = trim((exp(x) - exp(Num(-x))) / 2);
        else if (f == "cosh") r = (exp(x) + exp(Num(-x))) / 2;
        else if (f == "tanh") r = trim((exp(x) - exp(Num(-x))) / (exp(x) + exp(Num(-x))));
        else if (f == "asinh") r = log(x + sqrt(Num(x * x + 1)));
        else if (f == "acosh") {
            if (x < 1) return fail("Invalid input");
            r = log(x + sqrt(Num(x * x - 1)));
        } else if (f == "atanh") {
            if (abs(x) >= 1) return fail("Invalid input");
            r = log(Num((1 + x) / (1 - x))) / 2;
        } else if (f == "dms") { // 1.5 degrees -> 1.30 (1 degree 30 minutes)
            const Num a = abs(x), d = floor(a), m = floor(Num((a - d) * 60 + Num("1e-30"))), s = ((a - d) * 60 - m) * 60;
            r = d + m / 100 + trim(s) / 10000;
            if (x < 0) r = -r;
        } else if (f == "degrees") {
            const Num a = abs(x), d = floor(a), m = floor(Num((a - d) * 100 + Num("1e-30"))), s = ((a - d) * 100 - m) * 100;
            r = d + m / 60 + trim(s) / 3600;
            if (x < 0) r = -r;
        }
        if (!isfinite(r)) return fail("Overflow");
        pendingText = name + "(" + (pendingText.isEmpty() ? text(value) : pendingText) + ")";
        value = fit(snap(r)), typing = false, afterOp = false, fresh = true;
    }
    void constant(const QString &name)
    {
        setValue(name == "pi" ? boost::math::constants::pi<Num>() : boost::multiprecision::exp(Num(1)));
        afterOp = false;
    }
    void bit(int i)
    {
        setValue(fromInt(qint64(quint64(toInt(value)) ^ (quint64(1) << i))));
        afterOp = false;
    }

    // Statistics
    Num stat(const QString &f) const
    {
        Num s = 0, q = 0;
        for (const Num &n : data)
            s += n, q += n * n;
        const int n = data.size();
        if (f == "sum") return s;
        if (f == "sumsq") return q;
        if (!n) return 0;
        if (f == "mean") return s / n;
        if (f == "meansq") return q / n;
        const Num v = q - s * s / n;
        if (f == "dev") return boost::multiprecision::sqrt(Num(v / n));
        return n > 1 ? Num(boost::multiprecision::sqrt(Num(v / (n - 1)))) : Num(0);
    }

    QString text(const Num &n) const
    {
        if (mode == Programmer)
            return groupProgrammer(programmer(toInt(n)));
        const int digits = mode == Standard ? 16 : 32;
        if (n == 0)
            return scientific ? "0.e+0" : "0";
        // digits and exponent
        QString s = QString::fromStdString(n.str(digits, std::ios_base::scientific));
        const int e = s.indexOf('e');
        const int x = s.mid(e + 1).toInt();
        QString m = s.left(e);
        const bool minus = m.startsWith('-');
        m.remove('-').remove('.');
        m = m.left(digits);
        while (m.size() > 1 && m.endsWith('0'))
            m.chop(1);
        QString r;
        if (scientific || x >= digits || x < (mode == Standard ? -16 : -32) || (x < 0 && m.size() - x > digits + 8))
            r = m.left(1) + "." + m.mid(1) + "e" + (x < 0 ? "-" : "+") + QString::number(std::abs(x));
        else if (x < 0)
            r = "0." + QString(-x - 1, '0') + m;
        else if (m.size() <= x + 1)
            r = m + QString(x + 1 - m.size(), '0');
        else
            r = m.left(x + 1) + "." + m.mid(x + 1);
        return group(minus ? "-" + r : r);
    }
    qint64 toInt(const Num &n) const
    {
        if (n > Num("18446744073709551615") || n < Num("-9223372036854775808"))
            return 0;
        const Num t = boost::multiprecision::trunc(n);
        return t > Num("9223372036854775807") ? qint64(t.convert_to<quint64>()) : t.convert_to<qint64>();
    }
    Num fromInt(qint64 i) const
    {
        const quint64 u = quint64(i) & mask();
        return bits < 64 && (u >> (bits - 1)) ? Num(qint64(u | ~mask())) : bits == 64 ? Num(i) : Num(u);
    }
    quint64 mask() const { return bits == 64 ? ~quint64(0) : (quint64(1) << bits) - 1; }
    static Num parse10(QString s)
    {
        s.remove(' ').remove(',');
        if (s.endsWith('.'))
            s.chop(1);
        s.replace(".e", "e");
        try {
            return s.isEmpty() || s == "-" ? Num(0) : Num(s.toStdString());
        } catch (...) {
            return 0;
        }
    }

private:
    struct Op {
        QString sign;
        Num left = 0;
    };
    static Num snap(const Num &n)
    {
        // 2.9999...9 and 3.0000...1 from logarithms and roots are meant to be 3
        const Num r = boost::multiprecision::round(n);
        return r != 0 && boost::multiprecision::abs(n - r) < Num("1e-38") * boost::multiprecision::abs(r) ? r : n;
    }
    static int rank(const QString &s) { return s == "Or" || s == "Xor" ? 1 : s == "And" ? 2 : s == "+" || s == "-" ? 3 : s == "^" || s == "yroot" ? 5 : 4; }
    Num fit(const Num &n) const { return mode == Programmer ? fromInt(toInt(n)) : n; }
    Num parse(const QString &s) const
    {
        if (mode != Programmer)
            return parse10(s);
        return base == 10 ? Num(s.toLongLong()) : fromInt(qint64(s.toULongLong(nullptr, base)));
    }
    QString programmer(qint64 i) const { return base == 10 ? QString::number(fromInt(i).convert_to<qint64>()) : QString::number(quint64(i) & mask(), base).toUpper(); }
    QString groupProgrammer(const QString &s) const
    {
        if (!grouping)
            return s;
        const int n = base == 10 ? 3 : base == 8 ? 3 : 4;
        QString r = s;
        for (int i = r.size() - n; i > (r.startsWith('-') ? 1 : 0); i -= n)
            r.insert(i, base == 10 ? QLocale().groupSeparator() : " ");
        return r;
    }
    QString group(const QString &s) const
    {
        if (!grouping || s.contains('e'))
            return s;
        const int start = s.startsWith('-') ? 1 : 0;
        QString r = s;
        for (int i = (r.indexOf('.') < 0 ? r.size() : r.indexOf('.')) - 3; i > start; i -= 3)
            r.insert(i, ',');
        return r;
    }
    void push()
    {
        if (closed)
            closed = false;
        else {
            const QString t = pendingText.isEmpty() ? (typing ? display() : text(value)) : pendingText;
            expr += (expr.isEmpty() ? "" : " ") + t;
        }
        pendingText.clear();
    }
    std::optional<Num> apply(const QString &s, const Num &a, const Num &b)
    {
        using namespace boost::multiprecision;
        Num r = 0;
        const qint64 i = mode == Programmer ? toInt(a) : 0, j = mode == Programmer ? toInt(b) : 0;
        if (s == "+") r = a + b;
        else if (s == "-") r = a - b;
        else if (s == "×") r = a * b;
        else if (s == "÷" || s == "Mod") {
            if (b == 0) {
                fail(a == 0 ? "Result is undefined" : "Cannot divide by zero");
                return {};
            }
            r = s == "Mod" ? fmod(a, b) : mode == Programmer ? trunc(Num(a / b)) : a / b;
        } else if (s == "^") {
            if ((a < 0 && floor(b) != b) || (a == 0 && b < 0)) {
                fail("Invalid input");
                return {};
            }
            r = floor(b) == b && abs(b) < 100000 ? pow(a, b.convert_to<int>()) : snap(pow(a, b));
        } else if (s == "yroot") {
            if (b == 0 || (a < 0 && fmod(b, Num(2)) == 0)) {
                fail("Invalid input");
                return {};
            }
            r = snap(a < 0 ? Num(-pow(Num(-a), Num(1 / b))) : a == 0 ? Num(0) : Num(pow(a, Num(1 / b))));
        } else if (s == "And") r = fromInt(i & j);
        else if (s == "Or") r = fromInt(i | j);
        else if (s == "Xor") r = fromInt(i ^ j);
        else if (s == "Lsh") r = j < 0 || j >= bits ? Num(0) : fromInt(qint64(quint64(i) << j));
        else if (s == "Rsh") r = j < 0 || j >= bits ? Num(0) : fromInt(i >> j);
        if (!isfinite(r)) {
            fail("Overflow");
            return {};
        }
        return fit(r);
    }
    bool reduce()
    {
        const Op o = ops.takeLast();
        const auto r = apply(o.sign, o.left, value);
        if (!r.has_value())
            return false;
        value = *r;
        return true;
    }
    void fail(const QString &what) { error = what, typing = false, ops.clear(), expr.clear(), pendingText.clear(), afterOp = false; }
    void clearError() { if (!error.isEmpty()) clearAll(); }

    QList<Op> ops;
    Op repeat;
    QString entry = "0", expr, pendingText, error;
    Num value = 0;
    bool typing = false, fresh = false, afterOp = false, closed = false;
};
