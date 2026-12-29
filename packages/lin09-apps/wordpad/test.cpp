// Round trips through all formats: text, formats, lists, pictures and tables must survive.
#include "formats.h"
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextList>
#include <QTextTable>
#include <cstdio>
static QString dump(QTextDocument &d)
{
    QString r;
    for (QTextBlock b = d.begin(); b.isValid(); b = b.next()) {
        const auto f = b.blockFormat();
        r += QString("[%1%2%3] ").arg(b.textList() ? (b.textList()->format().style() <= QTextListFormat::ListDecimal ? "#" : "*") + QString::number(b.textList()->format().indent()) : "-", QTextCursor(b).currentTable() ? "T" : "", (f.alignment() & Qt::AlignHCenter) ? "c" : (f.alignment() & Qt::AlignRight) ? "r" : (f.alignment() & Qt::AlignJustify) ? "j" : "");
        if (!b.textList()) r += QString("%1/%2 ").arg(qRound(f.leftMargin() + 48 * f.indent())).arg(qRound(f.textIndent()));
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const auto c = it.fragment().charFormat();
            r += "<";
            if (c.isImageFormat()) r += QString("img %1x%2").arg(qRound(c.toImageFormat().width())).arg(qRound(c.toImageFormat().height()));
            if (c.fontWeight() > 500) r += "b"; if (c.fontItalic()) r += "i"; if (c.fontUnderline() && !c.isAnchor()) r += "u"; if (c.fontStrikeOut()) r += "s";
            if (c.verticalAlignment() == QTextCharFormat::AlignSuperScript) r += "^"; if (c.verticalAlignment() == QTextCharFormat::AlignSubScript) r += "_";
            if (!c.isImageFormat() && c.fontPointSize() > 0 && qRound(c.fontPointSize()) != 11) r += QString::number(c.fontPointSize());
            if (c.hasProperty(QTextFormat::ForegroundBrush) && !c.isAnchor() && c.foreground().color() != Qt::black) r += c.foreground().color().name();
            if (c.hasProperty(QTextFormat::BackgroundBrush)) r += "/" + c.background().color().name();
            if (c.isAnchor()) r += c.anchorHref();
            r += ">" + (c.isImageFormat() ? QString() : QString(it.fragment().text()).replace(QChar(QChar::LineSeparator), "|"));
        }
        r += "\n";
    }
    return r;
}
int main(int c, char **v)
{
    QGuiApplication a(c, v);
    QTextDocument d;
    QFont f("Noto Sans", 11);
    d.setDefaultFont(f);
    QTextCursor k(&d);
    QTextCharFormat n, b, i, big, col, sup, link;
    n.setFontPointSize(11), b = i = col = sup = link = n;
    b.setFontWeight(QFont::Bold), i.setFontItalic(true), i.setFontUnderline(true), big.setFontPointSize(20), big.setFontFamilies({"Noto Serif"}), col.setForeground(QColor(0xc00000)), col.setBackground(QColor(0xffff00)), sup.setVerticalAlignment(QTextCharFormat::AlignSuperScript);
    link.setAnchor(true), link.setAnchorHref("https://example.org/?a=1&b=2");
    QTextBlockFormat ce, in;
    ce.setAlignment(Qt::AlignHCenter), in.setLeftMargin(48), in.setTextIndent(24), in.setAlignment(Qt::AlignJustify);
    k.setBlockFormat(ce);
    k.insertText("Árvíztűrő tükörfúrógép {x\\y} 🚀", big);
    k.insertBlock(in, n), k.insertText("Plain ", n), k.insertText("bold", b), k.insertText(" and ", n), k.insertText("italic", i), k.insertText(" x", n), k.insertText("2", sup), k.insertText(" red", col), k.insertText(" tab\tline" + QString(QChar(QChar::LineSeparator)) + "next", n);
    k.insertBlock(QTextBlockFormat(), n), k.insertText("See ", n), k.insertText("this page", link);
    k.insertBlock(QTextBlockFormat(), n), k.insertText("one", n);
    QTextListFormat l; l.setStyle(QTextListFormat::ListDisc);
    k.createList(l), k.insertBlock(), k.insertText("two", n);
    k.insertBlock(), k.insertText("first", n);
    k.block().textList()->remove(k.block());
    l.setStyle(QTextListFormat::ListDecimal);
    k.createList(l), k.insertBlock(), k.insertText("second", n);
    k.insertBlock(QTextBlockFormat(), n);
    QImage img(60, 40, QImage::Format_RGB32); img.fill(Qt::green);
    d.addResource(QTextDocument::ImageResource, QUrl("p1"), img);
    QTextImageFormat im; im.setName("p1"), im.setWidth(120), im.setHeight(80);
    k.insertImage(im);
    k.insertBlock(QTextBlockFormat(), n), k.insertText("End.", n);
    const QString want = dump(d);
    int bad = 0;
    for (const char *e : {"rtf", "docx", "odt", "html"}) {
        PageSetup p, q; p.size = QSizeF(612, 792), p.margins = QMarginsF(50, 60, 70, 80);
        const QString file = QString("/tmp/wp.%1").arg(e);
        const QString w = writeFile(file, &d, p);
        QTextDocument r; r.setDefaultFont(f);
        const QString g = readFile(file, &r, &q);
        const QString got = dump(r);
        if (!w.isEmpty() || !g.isEmpty() || got != want) {
            bad++;
            printf("== %s: %s %s\n", e, qPrintable(w), qPrintable(g));
            const auto x = want.split('\n'), y = got.split('\n');
            for (int z = 0; z < qMax(x.size(), y.size()); z++) if (x.value(z) != y.value(z)) printf("  want %s\n  got  %s\n", qPrintable(x.value(z)), qPrintable(y.value(z)));
        }
        if ((!strcmp(e, "rtf") || !strcmp(e, "docx")) && (qAbs(q.size.width() - 612) > 1 || qAbs(q.margins.right() - 70) > 1)) printf("== %s: page %g %g\n", e, q.size.width(), q.margins.right()), bad++;
    }
    for (int z = 1; z < c; z++) { QTextDocument r; PageSetup q; printf("%s: %s\n%s\n", v[z], qPrintable(readFile(v[z], &r, &q)), qPrintable(dump(r).left(3000))); }
    printf("%d of 4 formats differ\n", bad);
}
