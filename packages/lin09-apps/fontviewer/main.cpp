// SPDX-License-Identifier: GPL-2.0-or-later
// lin09-fontviewer FILE [NUMBER FAMILY STYLE]: shows what a font looks like, prints it and installs it
#include "app.h"
#include "dialogs.h"
#include "fonts.h"
#include "window.h"
#include <QFileInfo>
#include <QFontDatabase>
#include <QPainter>
#include <QPrintDialog>
#include <QPrinter>
#include <QPushButton>
#include <QRawFont>
#include <QRegularExpression>
#include <QScrollArea>
#include <QUrl>
#include <QVBoxLayout>
#include <QtEndian>

using namespace Lin09;

namespace
{
constexpr char16_t letters[] = u"abcdefghijklmnopqrstuvwxyz ABCDEFGHIJKLMNOPQRSTUVWXYZ", digits[] = u"1234567890.:,; ' \" (!?) +-*/=", sentence[] = u"The quick brown fox jumps over the lazy dog. 1234567890";

/// A text from the font's own table of names: 5 is the version, 0 the copyright
QString nameIn(const QRawFont &f, int which)
{
    const auto t = f.fontTable("name");
    if (t.size() < 6)
        return {};
    const auto u16 = [&t](int at) { return at + 2 <= t.size() ? int(qFromBigEndian<quint16>(t.constData() + at)) : 0; };
    const int n = u16(2), texts = u16(4);
    QString other;
    for (int i = 0; i < n; ++i) {
        const int r = 6 + i * 12, platform = u16(r), language = u16(r + 4), id = u16(r + 6), size = u16(r + 8), at = texts + u16(r + 10);
        if (id != which || at + size > t.size())
            continue;
        if (platform == 3) {
            QString s;
            for (int k = 0; k + 1 < size; k += 2)
                s += QChar(u16(at + k));
            if (language == 0x409)
                return s;
            other = s;
        } else if (platform == 1 && other.isEmpty())
            other = QString::fromLatin1(t.mid(at, size));
    }
    return other;
}

/// The sheet with the samples, for the window and for paper
class Sample : public QWidget
{
public:
    QString name, version, kind;
    QFont font;
    QString own; ///< letters of the writing that the font is made for
    explicit Sample(QWidget *parent = nullptr) : QWidget(parent) { setBackgroundRole(QPalette::Base), setAutoFillBackground(true); }
    qreal draw(QPainter *p, qreal width, bool measure = false) const
    {
        qreal y = 8;
        const auto line = [&](const QString &t, const QFont &f, qreal x = 0) {
            const QFontMetricsF m(f, p->device());
            if (!measure) {
                p->setFont(f);
                p->drawText(QPointF(4 + x, y + m.ascent()), t);
            }
            y += m.height();
        };
        const auto rule = [&] {
            y += 5;
            if (!measure)
                p->drawLine(QPointF(4, y), QPointF(width - 4, y));
            y += 7;
        };
        const QFont small = QApplication::font();
        line("Font name: " + name, small);
        if (!version.isEmpty())
            line("Version: " + version, small);
        line(kind, small);
        rule();
        QFont f = font;
        f.setPointSizeF(18);
        if (own.isEmpty()) {
            const QFontMetricsF m(f, p->device());
            for (const auto &part : m.horizontalAdvance(QString::fromUtf16(letters)) > width - 8 ? QString::fromUtf16(letters).split(' ') : QStringList{QString::fromUtf16(letters)})
                line(part, f);
            line(QString::fromUtf16(digits), f);
        } else
            line(own, f);
        rule();
        for (const int size : {12, 18, 24, 36, 48, 60, 72}) {
            f.setPointSizeF(size);
            if (!measure) {
                p->setFont(small);
                p->drawText(QPointF(4, y + QFontMetricsF(f, p->device()).ascent()), QString::number(size));
            }
            line(own.isEmpty() ? QString::fromUtf16(sentence) : own, f, QFontMetricsF(small, p->device()).horizontalAdvance("0000"));
            y += 4;
        }
        return y + 8;
    }
    void fit()
    {
        QPixmap m(1, 1);
        QPainter p(&m);
        setMinimumHeight(qRound(draw(&p, qMax(300, width()), true)));
    }

protected:
    void resizeEvent(QResizeEvent *) override { fit(); }
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setPen(palette().color(QPalette::Text));
        draw(&p, width());
    }
};

class Viewer : public Window
{
public:
    Viewer(const QString &file, const QString &family, const QString &style) : m_file(file)
    {
        const int id = QFontDatabase::addApplicationFont(file);
        const auto families = QFontDatabase::applicationFontFamilies(id);
        const auto name = !family.isEmpty() ? family : families.value(0);
        auto *s = new Sample;
        const auto styles = QFontDatabase::styles(name);
        const auto look = !style.isEmpty() ? style : styles.contains("Regular") ? QStringLiteral("Regular") : styles.value(0);
        s->font = QFontDatabase::font(name, look, 12);
        s->name = name + (look.isEmpty() || look == "Regular" ? QString() : " " + look);
        const QRawFont raw(file, 16);
        s->version = nameIn(raw, 5);
        const bool postscript = !raw.fontTable("CFF ").isEmpty() || !raw.fontTable("CFF2").isEmpty(), open = !raw.fontTable("GSUB").isEmpty() || !raw.fontTable("GPOS").isEmpty();
        s->kind = QStringList{open ? "OpenType Layout" : "", !raw.fontTable("fvar").isEmpty() ? "Variable" : "", postscript ? "PostScript Outlines" : "TrueType Outlines"}.join(", ").remove(QRegularExpression("^(, )+")).replace(", , ", ", ");
        if (!QFontDatabase::writingSystems(name).contains(QFontDatabase::Latin))
            s->own = fontSample(name) + " " + designedFor(name).join(", ");
        setWindowTitle(QString("%1 (%2)").arg(s->name, open ? "OpenType" : "TrueType"));
        setWindowIcon(icon("org.lin09.fontviewer", "lin09-fonts"));
        auto *w = new QWidget;
        auto *v = new QVBoxLayout(w);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(0);
        auto *bar = new QWidget;
        auto *h = new QHBoxLayout(bar);
        h->setContentsMargins(10, 8, 10, 8);
        auto *print = new QPushButton("&Print"), *install = new QPushButton("&Install");
        print->setMinimumWidth(84), install->setMinimumWidth(84);
        h->addWidget(print), h->addWidget(install), h->addStretch(1);
        v->addWidget(bar);
        auto *area = new QScrollArea;
        area->setWidgetResizable(true);
        area->setWidget(s);
        v->addWidget(area, 1);
        setCentralWidget(w);
        // a font that every program has already can't be installed again
        const auto installed = [this] {
            const auto own = QFileInfo(m_file).canonicalFilePath();
            for (const auto &f : fontFamilies())
                for (const auto &x : f.faces)
                    if (QFileInfo(x.file).canonicalFilePath() == own || QFileInfo(x.file).fileName() == QFileInfo(m_file).fileName())
                        return true;
            return false;
        };
        install->setEnabled(!installed());
        connect(install, &QPushButton::clicked, this, [=, this] {
            const auto e = installFont(m_file);
            if (!e.isEmpty())
                return error(this, "Fonts", "The font could not be installed", e.toHtmlEscaped());
            install->setEnabled(false);
        });
        connect(print, &QPushButton::clicked, this, [=, this] {
            QPrinter p(QPrinter::HighResolution);
            QPrintDialog d(&p, this);
            if (d.exec() != QDialog::Accepted)
                return;
            QPainter x(&p);
            x.setPen(Qt::black);
            // the sheet is as wide as the paper; what does not fit on its height gets smaller
            const QRectF page = p.pageRect(QPrinter::DevicePixel);
            const qreal tall = s->draw(&x, page.width(), true);
            if (tall > page.height())
                x.scale(page.height() / tall, page.height() / tall);
            s->draw(&x, page.width());
        });
        resize(720, 560);
        if (id < 0 || name.isEmpty())
            m_broken = true;
    }
    bool broken() const { return m_broken; }

private:
    QString m_file;
    bool m_broken = false;
};
}

int main(int argc, char **argv)
{
    App app(argc, argv, {"fontviewer", "Font Viewer", "Shows what a font looks like, and installs it."});
    const auto a = app.arguments().mid(1);
    QString file = a.value(0);
    if (file.startsWith("file://"))
        file = QUrl(file).toLocalFile();
    if (file.isEmpty()) {
        run("lin09-controlpanel", {"fonts"});
        return 0;
    }
    auto *w = new Viewer(file, a.value(2), a.value(3)); // it is deleted when it is closed
    if (w->broken()) {
        error(nullptr, "Font Viewer", QString("%1 is not a valid font file").arg(QFileInfo(file).fileName().toHtmlEscaped()));
        return 1;
    }
    w->show();
    return app.exec();
}
