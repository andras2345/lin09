// SPDX-License-Identifier: GPL-2.0-or-later
#include "formats.h"
#include <KZip>
#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QImage>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStack>
#include <QStringDecoder>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocumentWriter>
#include <QTextFrame>
#include <QTextList>
#include <QTextTable>
#include <QUrl>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>
#include <optional>

// all lengths in the document are pixels at 96 dots per inch
static qreal px(qreal points) { return points * 96 / 72; }
static qreal pt(qreal pixels) { return pixels * 72 / 96; }

static QString suffix(const QString &f) { return QFileInfo(f).suffix().toLower(); }
bool losesFormat(const QString &f) { return !QStringList{"rtf", "docx", "odt", "html", "htm"}.contains(suffix(f)); }

/// Adds paragraphs one after the other, also into the cells of tables.
class Builder
{
public:
    explicit Builder(QTextDocument *d) : doc(d), c(d) { doc->clear(); c.movePosition(QTextCursor::Start); }
    void text(const QString &t, const QTextCharFormat &f)
    {
        c.insertText(t, f);
        last = f;
    }
    void paragraph(const QTextBlockFormat &b, const QTextCharFormat &f = {})
    {
        if (!fresh)
            c.insertBlock(b, f);
        else {
            c.setBlockFormat(b);
            c.setBlockCharFormat(f);
        }
        fresh = false;
    }
    void list(const QString &id, int level, QTextListFormat::Style style)
    {
        const QString key = id + "/" + QString::number(level);
        listId = key;
        if (QTextList *l = lists.value(key))
            l->add(c.block());
        else {
            QTextListFormat f;
            f.setStyle(style);
            f.setIndent(level + 1);
            lists[key] = c.createList(f);
        }
        QTextBlockFormat b = c.blockFormat();
        b.setLeftMargin(0), b.setTextIndent(0), b.setIndent(0);
        c.setBlockFormat(b);
    }
    void noList() { listId.clear(); }
    void image(const QByteArray &data, QSizeF size, const QTextCharFormat &f = {})
    {
        QImage i = QImage::fromData(data);
        if (i.isNull())
            return;
        const QString name = QString("picture%1").arg(++images);
        doc->addResource(QTextDocument::ImageResource, QUrl(name), data);
        QTextImageFormat m;
        m.merge(f);
        m.setName(name);
        m.setWidth(size.width() > 0 ? size.width() : i.width());
        m.setHeight(size.height() > 0 ? size.height() : i.height());
        c.insertImage(m);
    }
    QTextDocument *doc;
    QTextCursor c;
    bool fresh = true;
    int images = 0;
    QHash<QString, QTextList *> lists;
    QString listId;
    QTextCharFormat last;
};

// ---------------------------------------------------------------- Rich Text

class RtfReader
{
public:
    RtfReader(const QByteArray &data, QTextDocument *d, PageSetup *page) : in(data), b(d), page(page) {}
    bool read()
    {
        if (!in.startsWith("{\\rtf"))
            return false;
        State s;
        s.block.setLineHeight(100, QTextBlockFormat::ProportionalHeight);
        st.push(s);
        fontCode << 1252;
        for (int i = 0; i < in.size();) {
            const char ch = in[i];
            if (ch == '{') { flush(); st.push(st.top()); st.top().star = false; i++; }
            else if (ch == '}') { flush(); close(); i++; if (st.size() <= 1) break; }
            else if (ch == '\\') i = control(i + 1);
            else if (ch == '\r' || ch == '\n') i++;
            else { put(QByteArray(1, ch)); i++; }
        }
        flush();
        // the last \par makes an empty paragraph at the end
        if (b.doc->blockCount() > 1 && b.doc->lastBlock().text().isEmpty()) {
            QTextCursor e(b.doc);
            e.movePosition(QTextCursor::End);
            e.deletePreviousChar();
        }
        return true;
    }

private:
    enum Dest { Text, Fonts, Colors, Skip, Picture, Link, ListText, PnText };
    struct State {
        Dest dest = Text;
        QTextCharFormat ch;
        QTextBlockFormat block;
        int font = 0, uc = 1, bullet = 0; // 1 bullet, 2 number
        bool star = false, hidden = false;
        QString link;
        int ls = 0, level = 0;
    };
    void put(const QByteArray &bytes)
    {
        if (skip > 0) { // the replacement after \u
            skip--;
            return;
        }
        raw += bytes;
    }
    void flush()
    {
        if (!raw.isEmpty()) {
            const QByteArray r = std::exchange(raw, {});
            State &s = st.top();
            if (s.dest == Text && !s.hidden) {
                const int cp = s.font < fontCodes.size() + 100000 ? fontCodes.value(s.font, codePage) : codePage;
                add(decode(r, cp));
            } else if (s.dest == Fonts) {
                QString n = decode(r, codePage);
                if (n.contains(';')) {
                    n.chop(n.size() - n.indexOf(';'));
                    if (!fonts.contains(s.font))
                        fonts[s.font] = (fontName + n).trimmed();
                    fontName.clear();
                } else
                    fontName += n;
            } else if (s.dest == Colors) {
                for (char k : r)
                    if (k == ';') colors << (colorSet ? QColor(red, green, blue) : QColor()), red = green = blue = 0, colorSet = false;
            } else if (s.dest == Picture)
                hex += r;
            else if (s.dest == Link)
                field += decode(r, codePage);
        }
    }
    static QString decode(const QByteArray &r, int cp)
    {
        if (cp == 1252 || cp == 0 || cp == 1) {
            static const ushort hi[] = {0x20AC, 0x81, 0x201A, 0x192, 0x201E, 0x2026, 0x2020, 0x2021, 0x2C6, 0x2030, 0x160, 0x2039, 0x152, 0x8D, 0x17D, 0x8F, 0x90, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x2DC, 0x2122, 0x161, 0x203A, 0x153, 0x9D, 0x17E, 0x178};
            QString t = QString::fromLatin1(r);
            for (QChar &c : t)
                if (c.unicode() >= 0x80 && c.unicode() < 0xA0)
                    c = QChar(hi[c.unicode() - 0x80]);
            return t;
        }
        QStringDecoder d(QString("windows-%1").arg(cp).toLatin1().constData());
        return d.isValid() ? QString(d(r)) : QString::fromLatin1(r);
    }
    void begin()
    {
        if (!started) {
            b.paragraph(st.top().block, st.top().ch);
            started = true;
            const State &s = st.top();
            if (s.bullet)
                b.list(s.ls ? QString("ls%1").arg(s.ls) : QString("pn%1-%2").arg(run).arg(s.bullet), s.level, s.bullet == 2 ? QTextListFormat::ListDecimal : QTextListFormat::ListDisc);
        }
    }
    void add(const QString &t)
    {
        begin();
        QTextCharFormat f = st.top().ch;
        if (!st.top().link.isEmpty()) {
            f.setAnchor(true), f.setAnchorHref(st.top().link);
            f.setForeground(QColor(0x0066cc)), f.setFontUnderline(true);
        }
        b.text(t, f);
    }
    void par()
    {
        begin();
        // the settings that count are those at the end of the paragraph
        QTextBlockFormat f = st.top().block;
        if (b.c.block().textList())
            f.setLeftMargin(0), f.setTextIndent(0);
        const int obj = b.c.blockFormat().objectIndex();
        f.setObjectIndex(obj);
        b.c.setBlockFormat(f);
        wasBullet = st.top().bullet;
        started = false;
    }
    void close()
    {
        const State s = st.pop();
        if (st.isEmpty())
            st.push(s);
        if (s.dest == Picture && st.top().dest != Picture && !hex.isEmpty()) {
            begin();
            const QByteArray data = binary.isEmpty() ? QByteArray::fromHex(hex) : binary;
            b.image(data, QSizeF(px(picW / 20.) * scaleX / 100., px(picH / 20.) * scaleY / 100.));
            hex.clear(), binary.clear();
            picW = picH = 0, scaleX = scaleY = 100;
        }
        if (s.dest == Link && st.top().dest != Link) {
            const int i = field.indexOf("HYPERLINK");
            if (i >= 0) {
                QString u = field.mid(i + 9).trimmed();
                if (u.startsWith('"'))
                    u = u.mid(1).section('"', 0, 0);
                st.top().link = u.section(' ', 0, 0);
            }
            field.clear();
        }
    }
    int control(int i)
    {
        if (i >= in.size())
            return i;
        const char ch = in[i];
        State &s = st.top();
        if (!isalpha(uchar(ch))) {
            if (ch == '\'') {
                put(QByteArray::fromHex(in.mid(i + 1, 2)));
                return i + 3;
            }
            if (ch == '*') { flush(); s.star = true; return i + 1; }
            if (ch == '~') { flush(); special(0xA0); return i + 1; }
            if (ch == '_') { flush(); special(0x2011); return i + 1; }
            if (ch == '-') return i + 1;
            if (ch == '\r' || ch == '\n') { flush(); if (s.dest == Text) par(); return i + 1; }
            put(QByteArray(1, ch));
            return i + 1;
        }
        int e = i;
        while (e < in.size() && isalpha(uchar(in[e])))
            e++;
        const QByteArray w = in.mid(i, e - i);
        int n = 1;
        bool has = false;
        if (e < in.size() && (isdigit(uchar(in[e])) || (in[e] == '-' && e + 1 < in.size() && isdigit(uchar(in[e + 1]))))) {
            int k = e + 1;
            while (k < in.size() && isdigit(uchar(in[k])))
                k++;
            n = in.mid(e, k - e).toInt(), has = true, e = k;
        }
        if (e < in.size() && in[e] == ' ')
            e++;
        if (w == "bin") {
            flush();
            if (s.dest == Picture)
                binary = in.mid(e, qMax(0, n));
            return e + qMax(0, n);
        }
        if (w == "u") {
            flush();
            special(ushort(n));
            skip = s.uc;
            return e;
        }
        flush();
        word(w, n, has);
        return e;
    }
    void special(ushort c)
    {
        State &s = st.top();
        if (s.dest == Text && !s.hidden) {
            if (QChar::isHighSurrogate(c)) { high = c; return; }
            QString t = high && QChar::isLowSurrogate(c) ? QString(QChar(high)) + QChar(c) : QString(QChar(c));
            high = 0;
            add(t);
        } else if (s.dest == Fonts)
            fontName += QChar(c);
        else if (s.dest == Link)
            field += QChar(c);
    }
    void word(const QByteArray &w, int n, bool has)
    {
        State &s = st.top();
        const bool on = !has || n != 0;
        if (s.star && s.dest == Text && w != "shppict" && w != "fldinst" && w != "pn" && w != "pntext" && w != "listtext") {
            s.dest = Skip;
            return;
        }
        s.star = false;
        if (w == "fonttbl") s.dest = Fonts;
        else if (w == "colortbl") s.dest = Colors;
        else if (w == "stylesheet" || w == "info" || w == "header" || w == "footer" || w == "headerf" || w == "footerf" || w == "nonshppict" || w == "listtable" || w == "listoverridetable" || w == "generator" || w == "object" || w == "footnote" || w == "themedata") s.dest = Skip;
        else if (w == "pict") s.dest = Picture;
        else if (w == "fldinst") s.dest = Link;
        else if (w == "pntext" || w == "listtext") s.dest = PnText;
        else if (w == "ansicpg") codePage = n;
        else if (s.dest == Fonts) {
            if (w == "f") s.font = n;
            else if (w == "fcharset") fontCodes[s.font] = QHash<int, int>{{0, 1252}, {238, 1250}, {204, 1251}, {161, 1253}, {162, 1254}, {177, 1255}, {178, 1256}, {186, 1257}, {163, 1258}, {222, 874}}.value(n, codePage);
        } else if (s.dest == Colors) {
            if (w == "red") red = n, colorSet = true;
            else if (w == "green") green = n, colorSet = true;
            else if (w == "blue") blue = n, colorSet = true;
        } else if (s.dest == Picture) {
            if (w == "picwgoal") picW = n;
            else if (w == "pichgoal") picH = n;
            else if (w == "picscalex") scaleX = n;
            else if (w == "picscaley") scaleY = n;
        } else if (s.dest == PnText || s.dest == Skip) {
            if ((w == "pnlvlbody" || w == "pndec") && st.size() > 1) st[st.size() - 2].bullet = 2;
        } else if (w == "par") par();
        else if (w == "line") special(QChar::LineSeparator);
        else if (w == "tab" || w == "cell") special('\t');
        else if (w == "row") par();
        else if (w == "page") { par(); s.block.setPageBreakPolicy(QTextFormat::PageBreak_AlwaysBefore); begin(); s.block.setPageBreakPolicy(QTextFormat::PageBreak_Auto); }
        else if (w == "emdash") special(0x2014);
        else if (w == "endash") special(0x2013);
        else if (w == "bullet") special(0x2022);
        else if (w == "lquote") special(0x2018);
        else if (w == "rquote") special(0x2019);
        else if (w == "ldblquote") special(0x201C);
        else if (w == "rdblquote") special(0x201D);
        else if (w == "uc") s.uc = n;
        else if (w == "plain") { const QTextCharFormat keep; s.ch = keep; s.hidden = false; s.ch.setFontPointSize(12); }
        else if (w == "b") s.ch.setFontWeight(on ? QFont::Bold : QFont::Normal);
        else if (w == "i") s.ch.setFontItalic(on);
        else if (w == "ul" || w == "uld" || w == "uldb" || w == "ulw") s.ch.setFontUnderline(on);
        else if (w == "ulnone") s.ch.setFontUnderline(false);
        else if (w == "strike") s.ch.setFontStrikeOut(on);
        else if (w == "super") s.ch.setVerticalAlignment(QTextCharFormat::AlignSuperScript);
        else if (w == "sub") s.ch.setVerticalAlignment(QTextCharFormat::AlignSubScript);
        else if (w == "nosupersub") s.ch.setVerticalAlignment(QTextCharFormat::AlignNormal);
        else if (w == "v") s.hidden = on;
        else if (w == "fs") s.ch.setFontPointSize(qMax(1.0, n / 2.));
        else if (w == "f") { s.font = n; if (fonts.contains(n)) s.ch.setFontFamilies({fonts[n]}); }
        else if (w == "cf") { const QColor c = colors.value(n); c.isValid() ? s.ch.setForeground(c) : s.ch.clearForeground(); }
        else if (w == "highlight" || w == "cb" || w == "chcbpat") { const QColor c = colors.value(n); c.isValid() && n ? s.ch.setBackground(c) : s.ch.clearBackground(); }
        else if (w == "pard") { s.block = QTextBlockFormat(); s.bullet = 0; s.ls = 0; s.level = 0; if (!wasBullet) run++; }
        else if (w == "pnlvlblt") s.bullet = 1;
        else if (w == "pnlvlbody" || w == "pndec") s.bullet = 2;
        else if (w == "pn") { // the kind of list follows inside this group
            s.dest = Skip;
            if (st.size() > 1) st[st.size() - 2].bullet = 1;
        }
        else if (w == "ls") { s.ls = n; s.bullet = numbered(n) ? 2 : 1; }
        else if (w == "ilvl") s.level = n;
        else if (w == "ql") s.block.setAlignment(Qt::AlignLeft);
        else if (w == "qc") s.block.setAlignment(Qt::AlignHCenter);
        else if (w == "qr") s.block.setAlignment(Qt::AlignRight);
        else if (w == "qj") s.block.setAlignment(Qt::AlignJustify);
        else if (w == "li") s.block.setLeftMargin(px(n / 20.));
        else if (w == "ri") s.block.setRightMargin(px(n / 20.));
        else if (w == "fi") s.block.setTextIndent(px(n / 20.));
        else if (w == "sb") s.block.setTopMargin(px(n / 20.));
        else if (w == "sa") s.block.setBottomMargin(px(n / 20.));
        else if (w == "sl") { if (n > 0) s.block.setLineHeight(n / 240. * 100, QTextBlockFormat::ProportionalHeight); }
        else if (w == "paperw") page->size.setWidth(n / 20.);
        else if (w == "paperh") page->size.setHeight(n / 20.);
        else if (w == "margl") page->margins.setLeft(n / 20.);
        else if (w == "margr") page->margins.setRight(n / 20.);
        else if (w == "margt") page->margins.setTop(n / 20.);
        else if (w == "margb") page->margins.setBottom(n / 20.);
    }
    /// Looks into the list tables whether list @p ls has numbers.
    bool numbered(int ls)
    {
        if (listKinds.isEmpty()) {
            listKinds[-1] = false;
            QHash<int, bool> byId;
            for (int i = in.indexOf("{\\list\\"); i >= 0; i = in.indexOf("{\\list\\", i + 5)) {
                const int fc = in.indexOf("\\levelnfc", i), id = in.indexOf("\\listid", i);
                if (fc < 0 || id < 0)
                    break;
                byId[number(id + 7)] = number(in.mid(fc, 10) == "\\levelnfcn" ? fc + 10 : fc + 9) != 23;
            }
            for (int i = in.indexOf("{\\listoverride\\"); i >= 0; i = in.indexOf("{\\listoverride\\", i + 5)) {
                const int id = in.indexOf("\\listid", i), l = in.indexOf("\\ls", i);
                if (id >= 0 && l >= 0)
                    listKinds[number(l + 3)] = byId.value(number(id + 7));
            }
        }
        return listKinds.value(ls);
    }
    int number(int i) const
    {
        int e = i;
        while (e < in.size() && (isdigit(uchar(in[e])) || in[e] == '-'))
            e++;
        return in.mid(i, e - i).toInt();
    }

    const QByteArray &in;
    Builder b;
    PageSetup *page;
    QStack<State> st;
    QList<int> fontCode;
    QHash<int, int> fontCodes;
    QHash<int, bool> listKinds;
    QHash<int, QString> fonts;
    QList<QColor> colors;
    QByteArray raw, hex, binary;
    QString fontName, field;
    int codePage = 1252, skip = 0, red = 0, green = 0, blue = 0, picW = 0, picH = 0, scaleX = 100, scaleY = 100, run = 0, wasBullet = 0;
    ushort high = 0;
    bool started = false, colorSet = false;
};

static QByteArray imageData(const QTextDocument *doc, const QString &name, QImage *out = nullptr)
{
    const QVariant v = doc->resource(QTextDocument::ImageResource, QUrl(name));
    QByteArray d = v.typeId() == QMetaType::QByteArray ? v.toByteArray() : QByteArray();
    QImage i = v.typeId() == QMetaType::QByteArray ? QImage::fromData(d) : v.typeId() == QMetaType::QPixmap ? v.value<QPixmap>().toImage() : v.value<QImage>();
    if (i.isNull()) {
        i.load(QUrl(name).isLocalFile() ? QUrl(name).toLocalFile() : name);
        d.clear();
    }
    if (out)
        *out = i;
    if (!d.startsWith("\x89PNG") && !d.startsWith("\xFF\xD8")) {
        d.clear();
        QBuffer b(&d);
        b.open(QBuffer::WriteOnly);
        i.save(&b, "PNG");
    }
    return d;
}
static bool isNumbered(const QTextList *l) { return l && l->format().style() <= QTextListFormat::ListDecimal; }

static QByteArray writeRtf(const QTextDocument *doc, const PageSetup &page)
{
    QStringList fonts;
    QList<QRgb> colors;
    const auto font = [&](const QString &f) { if (!fonts.contains(f)) fonts << f; return fonts.indexOf(f); };
    const auto color = [&](const QColor &c) { if (!colors.contains(c.rgb())) colors << c.rgb(); return colors.indexOf(c.rgb()) + 1; };
    const auto escape = [](const QString &t) {
        QByteArray r;
        for (QChar c : t) {
            const ushort u = c.unicode();
            if (u == '\\' || u == '{' || u == '}') r += '\\', r += char(u);
            else if (u == '\t') r += "\\tab ";
            else if (u == QChar::LineSeparator || u == '\n') r += "\\line ";
            else if (u == 0xA0) r += "\\~";
            else if (u < 0x80) r += char(u);
            else r += "\\u" + QByteArray::number(short(u)) + "?";
        }
        return r;
    };
    const auto tw = [](qreal p) { return QByteArray::number(qRound(pt(p) * 20)); };
    const QFont base = doc->defaultFont();
    font(base.family());
    QByteArray body;
    const std::function<void(QTextBlock)> block = [&](const QTextBlock &b) {
        const QTextBlockFormat f = b.blockFormat();
        const QTextList *l = b.textList();
        body += "\\pard";
        if (l) {
            const int in = l->format().indent();
            body += isNumbered(l) ? "{\\pntext\\f0 " + QByteArray::number(l->itemNumber(b) + 1) + ".\\tab}{\\*\\pn\\pnlvlbody\\pnf0\\pnindent0\\pnstart1\\pndec{\\pntxta.}}" : QByteArray("{\\pntext\\f0\\'B7\\tab}{\\*\\pn\\pnlvlblt\\pnf0\\pnindent0{\\pntxtb\\'B7}}");
            body += "\\fi-360\\li" + QByteArray::number(720 * in);
        } else {
            if (f.leftMargin() + f.indent() * 48 > 0) body += "\\li" + tw(f.leftMargin() + f.indent() * 48);
            if (f.textIndent() != 0) body += "\\fi" + tw(f.textIndent());
        }
        if (f.rightMargin() > 0) body += "\\ri" + tw(f.rightMargin());
        if (f.topMargin() > 0) body += "\\sb" + tw(f.topMargin());
        if (f.bottomMargin() > 0) body += "\\sa" + tw(f.bottomMargin());
        if (f.lineHeightType() == QTextBlockFormat::ProportionalHeight && f.lineHeight() > 0) body += "\\sl" + QByteArray::number(qRound(f.lineHeight() / 100 * 240)) + "\\slmult1";
        const Qt::Alignment a = f.alignment() & Qt::AlignHorizontal_Mask;
        body += a == Qt::AlignHCenter ? "\\qc" : a == Qt::AlignRight ? "\\qr" : a == Qt::AlignJustify ? "\\qj" : "";
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextCharFormat c = it.fragment().charFormat();
            if (c.isImageFormat()) {
                const QTextImageFormat i = c.toImageFormat();
                QImage img;
                const QByteArray d = imageData(doc, i.name(), &img);
                for (int k = 0; k < it.fragment().length(); k++)
                    body += "{\\pict" + QByteArray(d.startsWith("\xFF\xD8") ? "\\jpegblip" : "\\pngblip") + "\\picw" + QByteArray::number(img.width()) + "\\pich" + QByteArray::number(img.height()) + "\\picwgoal" + tw(i.width() > 0 ? i.width() : img.width()) + "\\pichgoal" + tw(i.height() > 0 ? i.height() : img.height()) + " " + d.toHex() + "}";
                continue;
            }
            const QFont k = c.font().resolve(base);
            QByteArray r = "\\plain\\f" + QByteArray::number(font(c.hasProperty(QTextFormat::FontFamilies) ? c.fontFamilies().toStringList().value(0, base.family()) : k.family()));
            r += "\\fs" + QByteArray::number(qRound((c.fontPointSize() > 0 ? c.fontPointSize() : base.pointSizeF()) * 2));
            if (c.fontWeight() >= QFont::DemiBold) r += "\\b";
            if (c.fontItalic()) r += "\\i";
            if (c.fontUnderline() && !c.isAnchor()) r += "\\ul";
            if (c.fontStrikeOut()) r += "\\strike";
            if (c.verticalAlignment() == QTextCharFormat::AlignSuperScript) r += "\\super";
            if (c.verticalAlignment() == QTextCharFormat::AlignSubScript) r += "\\sub";
            if (c.hasProperty(QTextFormat::ForegroundBrush) && !c.isAnchor()) r += "\\cf" + QByteArray::number(color(c.foreground().color()));
            if (c.hasProperty(QTextFormat::BackgroundBrush)) { const QByteArray n = QByteArray::number(color(c.background().color())); r += "\\highlight" + n + "\\cb" + n; }
            const QByteArray t = escape(it.fragment().text());
            if (c.isAnchor() && !c.anchorHref().isEmpty())
                body += "{\\field{\\*\\fldinst HYPERLINK \"" + escape(c.anchorHref()) + "\"}{\\fldrslt" + r + "\\ul\\cf" + QByteArray::number(color(QColor(0x0066cc))) + " " + t + "}}";
            else
                body += "{" + r + " " + t + "}";
        }
        body += "\\par\r\n";
    };
    const std::function<void(QTextFrame *)> frame = [&](QTextFrame *f) {
        for (auto it = f->begin(); !it.atEnd(); ++it) {
            if (auto t = qobject_cast<QTextTable *>(it.currentFrame())) {
                for (int r = 0; r < t->rows(); r++) {
                    body += "\\trowd\\trgaph108";
                    for (int c = 0; c < t->columns(); c++)
                        body += "\\clbrdrt\\brdrs\\brdrw10\\clbrdrl\\brdrs\\brdrw10\\clbrdrb\\brdrs\\brdrw10\\clbrdrr\\brdrs\\brdrw10\\cellx" + QByteArray::number((c + 1) * 9000 / t->columns());
                    for (int c = 0; c < t->columns(); c++) {
                        const QTextTableCell cell = t->cellAt(r, c);
                        body += "\\pard\\intbl ";
                        if (cell.row() == r && cell.column() == c)
                            for (auto k = cell.begin(); !k.atEnd(); ++k)
                                body += (k == cell.begin() ? QByteArray() : QByteArray("\\line ")) + escape(k.currentBlock().text());
                        body += "\\cell";
                    }
                    body += "\\row\r\n";
                }
                body += "\\pard\r\n";
            } else if (it.currentBlock().isValid())
                block(it.currentBlock());
        }
    };
    frame(doc->rootFrame());
    const auto tp = [](qreal p) { return QByteArray::number(qRound(p * 20)); };
    QByteArray out = "{\\rtf1\\ansi\\ansicpg1252\\deff0{\\fonttbl";
    for (int i = 0; i < fonts.size(); i++)
        out += "{\\f" + QByteArray::number(i) + "\\fnil\\fcharset0 " + escape(fonts[i]) + ";}";
    out += "}\r\n{\\colortbl ;";
    for (QRgb c : colors)
        out += "\\red" + QByteArray::number(qRed(c)) + "\\green" + QByteArray::number(qGreen(c)) + "\\blue" + QByteArray::number(qBlue(c)) + ";";
    out += "}\r\n{\\*\\generator Lin09 WordPad 1.0;}\\paperw" + tp(page.size.width()) + "\\paperh" + tp(page.size.height()) + "\\margl" + tp(page.margins.left()) + "\\margr" + tp(page.margins.right()) + "\\margt" + tp(page.margins.top()) + "\\margb" + tp(page.margins.bottom()) + "\\viewkind4\\uc1\r\n";
    return out + body + "}\r\n";
}

// ---------------------------------------------------------------- Word

struct Node { // a small tree of XML, without name spaces
    QString name, text;
    QHash<QString, QString> a;
    QList<Node> c;
    const Node *find(const QString &n) const
    {
        for (const Node &k : c)
            if (k.name == n)
                return &k;
        return nullptr;
    }
    const Node *deep(const QString &n) const
    {
        for (const Node &k : c) {
            if (k.name == n)
                return &k;
            if (const Node *d = k.deep(n))
                return d;
        }
        return nullptr;
    }
    QString val(const QString &n, const QString &def = {}) const { const Node *k = find(n); return k ? k->a.value("val", def) : def; }
};
static Node parse(QXmlStreamReader &x, int depth = 0)
{
    Node n;
    n.name = x.name().toString();
    for (const QXmlStreamAttribute &a : x.attributes())
        n.a[a.name().toString()] = a.value().toString();
    while (!x.atEnd() && depth < 200) {
        switch (x.readNext()) {
        case QXmlStreamReader::StartElement:
            if (x.name() == u"AlternateContent") { // the older of two forms is the simple one
                Node m = parse(x, depth + 1);
                if (const Node *f = m.find("Fallback"); f && f->deep("imagedata") == nullptr && m.find("Choice"))
                    n.c << m.find("Choice")->c;
                else if (const Node *f = m.find("Choice"))
                    n.c << f->c;
            } else
                n.c << parse(x, depth + 1);
            break;
        case QXmlStreamReader::Characters: {
            Node t;
            t.name = "#", t.text = x.text().toString();
            n.c << t;
            n.text += t.text;
            break;
        }
        case QXmlStreamReader::EndElement: return n;
        default: break;
        }
    }
    return n;
}
static Node tree(const QByteArray &d)
{
    QXmlStreamReader x(d);
    while (!x.atEnd())
        if (x.readNext() == QXmlStreamReader::StartElement)
            return parse(x);
    return {};
}
static QByteArray entry(const KZip &z, const QString &name)
{
    const KArchiveFile *f = z.directory()->file(name);
    return f && f->size() < 200 * 1024 * 1024 ? f->data() : QByteArray();
}

class DocxReader
{
public:
    DocxReader(KZip &z, QTextDocument *d, PageSetup *p) : zip(z), b(d), page(p) {}
    bool read()
    {
        const Node doc = tree(entry(zip, "word/document.xml"));
        const Node *body = doc.find("body");
        if (!body)
            return false;
        const Node rel = tree(entry(zip, "word/_rels/document.xml.rels"));
        for (const Node &r : rel.c)
            rels[r.a["Id"]] = r.a["Target"];
        for (const Node &c : tree(entry(zip, "word/theme/theme1.xml")).c)
            if (const Node *f = c.deep("fontScheme")) {
                if (const Node *m = f->find("majorFont")) if (m->find("latin")) major = m->find("latin")->a["typeface"];
                if (const Node *m = f->find("minorFont")) if (m->find("latin")) minor = m->find("latin")->a["typeface"];
            }
        const Node st = tree(entry(zip, "word/styles.xml"));
        if (const Node *d = st.find("docDefaults")) {
            if (const Node *r = d->deep("rPr")) base = run(*r, base);
            if (const Node *p = d->deep("pPr")) baseBlock = paragraph(*p, baseBlock);
        }
        for (const Node &s : st.c)
            if (s.name == "style") {
                styles[s.a["styleId"]] = s;
                if (s.a["type"] == "paragraph" && s.a["default"] == "1")
                    normal = s.a["styleId"];
            }
        const Node num = tree(entry(zip, "word/numbering.xml"));
        QHash<QString, QHash<int, QString>> abstract;
        for (const Node &n : num.c)
            if (n.name == "abstractNum")
                for (const Node &l : n.c)
                    if (l.name == "lvl")
                        abstract[n.a["abstractNumId"]][l.a["ilvl"].toInt()] = l.val("numFmt");
        for (const Node &n : num.c)
            if (n.name == "num")
                numbers[n.a["numId"]] = abstract.value(n.val("abstractNumId"));
        if (base.fontPointSize() <= 0)
            base.setFontPointSize(10);
        content(*body);
        if (const Node *s = body->find("sectPr")) {
            if (const Node *z = s->find("pgSz")) page->size = QSizeF(z->a["w"].toDouble() / 20, z->a["h"].toDouble() / 20);
            if (const Node *m = s->find("pgMar")) page->margins = QMarginsF(m->a["left"].toDouble() / 20, m->a["top"].toDouble() / 20, m->a["right"].toDouble() / 20, m->a["bottom"].toDouble() / 20);
            if (page->size.width() < 100 || page->size.height() < 100) page->size = QSizeF(595.3, 841.9);
        }
        return true;
    }

private:
    static bool on(const Node *n) { return n && n->a.value("val", "1") != "0" && n->a.value("val") != "false"; }
    static qreal twips(const QString &s) { return px(s.toDouble() / 20); }
    QTextCharFormat run(const Node &r, QTextCharFormat f) const
    {
        if (const Node *n = r.find("rFonts")) {
            QString t = n->a.value("ascii", n->a.value("hAnsi"));
            const QString th = n->a.value("asciiTheme");
            if (!th.isEmpty()) t = th.startsWith("major") ? major : minor;
            if (!t.isEmpty()) f.setFontFamilies({t});
        }
        if (const Node *n = r.find("sz")) f.setFontPointSize(qMax(1.0, n->a["val"].toDouble() / 2));
        if (const Node *n = r.find("b")) f.setFontWeight(on(n) ? QFont::Bold : QFont::Normal);
        if (const Node *n = r.find("i")) f.setFontItalic(on(n));
        if (const Node *n = r.find("strike")) f.setFontStrikeOut(on(n));
        if (const Node *n = r.find("u")) f.setFontUnderline(n->a.value("val") != "none");
        if (const Node *n = r.find("caps")) f.setFontCapitalization(on(n) ? QFont::AllUppercase : QFont::MixedCase);
        if (const Node *n = r.find("smallCaps")) f.setFontCapitalization(on(n) ? QFont::SmallCaps : QFont::MixedCase);
        if (const Node *n = r.find("color")) n->a["val"] == "auto" ? f.clearForeground() : f.setForeground(QColor("#" + n->a["val"]));
        if (const Node *n = r.find("highlight")) {
            const QColor c(QString(n->a["val"]).toLower());
            c.isValid() && n->a["val"] != "none" ? f.setBackground(c) : f.clearBackground();
        } else if (const Node *n = r.find("shd")) {
            const QColor c("#" + n->a["fill"]);
            if (n->a["fill"] != "auto" && c.isValid()) f.setBackground(c);
        }
        const QString v = r.val("vertAlign");
        if (!v.isEmpty()) f.setVerticalAlignment(v == "superscript" ? QTextCharFormat::AlignSuperScript : v == "subscript" ? QTextCharFormat::AlignSubScript : QTextCharFormat::AlignNormal);
        return f;
    }
    QTextBlockFormat paragraph(const Node &p, QTextBlockFormat f) const
    {
        const QString j = p.val("jc");
        if (!j.isEmpty()) f.setAlignment(j == "center" ? Qt::AlignHCenter : j == "right" || j == "end" ? Qt::AlignRight : j == "both" ? Qt::AlignJustify : Qt::AlignLeft);
        if (const Node *n = p.find("ind")) {
            const QString l = n->a.value("left", n->a.value("start")), r = n->a.value("right", n->a.value("end"));
            if (!l.isEmpty()) f.setLeftMargin(twips(l));
            if (!r.isEmpty()) f.setRightMargin(twips(r));
            if (n->a.contains("firstLine")) f.setTextIndent(twips(n->a["firstLine"]));
            if (n->a.contains("hanging")) f.setTextIndent(-twips(n->a["hanging"]));
        }
        if (const Node *n = p.find("spacing")) {
            if (n->a.contains("before")) f.setTopMargin(twips(n->a["before"]));
            if (n->a.contains("after")) f.setBottomMargin(twips(n->a["after"]));
            if (n->a.contains("line") && n->a.value("lineRule", "auto") == "auto") f.setLineHeight(n->a["line"].toDouble() / 240 * 100, QTextBlockFormat::ProportionalHeight);
        }
        if (on(p.find("pageBreakBefore"))) f.setPageBreakPolicy(QTextFormat::PageBreak_AlwaysBefore);
        return f;
    }
    void style(const QString &id, QTextBlockFormat &bf, QTextCharFormat &cf, QString &num, int &lvl, int depth = 0) const
    {
        const auto it = styles.constFind(id);
        if (it == styles.cend() || depth > 12)
            return;
        style(it->val("basedOn"), bf, cf, num, lvl, depth + 1);
        if (const Node *p = it->find("pPr")) {
            bf = paragraph(*p, bf);
            if (const Node *n = p->find("numPr")) num = n->val("numId", num), lvl = n->val("ilvl", QString::number(lvl)).toInt();
        }
        if (const Node *r = it->find("rPr")) cf = run(*r, cf);
    }
    void content(const Node &n)
    {
        for (const Node &c : n.c) {
            if (c.name == "p") para(c);
            else if (c.name == "tbl") table(c);
            else if (c.name == "sdt") { if (const Node *s = c.find("sdtContent")) content(*s); }
        }
    }
    void para(const Node &p)
    {
        QTextBlockFormat bf = baseBlock;
        QTextCharFormat cf = base;
        QString num;
        int lvl = 0;
        const Node *pp = p.find("pPr");
        style(pp ? pp->val("pStyle", normal) : normal, bf, cf, num, lvl);
        if (pp) {
            bf = paragraph(*pp, bf);
            if (const Node *n = pp->find("numPr")) num = n->val("numId", num), lvl = n->val("ilvl", QString::number(lvl)).toInt();
        }
        b.paragraph(bf, cf);
        if (!num.isEmpty() && num != "0" && numbers.contains(num)) {
            const QString k = numbers[num].value(lvl);
            b.list(num, lvl, k == "bullet" ? (lvl % 3 == 0 ? QTextListFormat::ListDisc : lvl % 3 == 1 ? QTextListFormat::ListCircle : QTextListFormat::ListSquare) : k == "lowerLetter" ? QTextListFormat::ListLowerAlpha : k == "upperLetter" ? QTextListFormat::ListUpperAlpha : k == "lowerRoman" ? QTextListFormat::ListLowerRoman : k == "upperRoman" ? QTextListFormat::ListUpperRoman : QTextListFormat::ListDecimal);
        }
        runs(p, cf);
    }
    void runs(const Node &p, const QTextCharFormat &cf)
    {
        for (const Node &r : p.c) {
            if (r.name == "hyperlink") {
                QTextCharFormat l = cf;
                l.setAnchor(true);
                l.setAnchorHref(rels.value(r.a["id"], "#" + r.a["anchor"]));
                l.setForeground(QColor(0x0066cc)), l.setFontUnderline(true);
                runs(r, l);
                continue;
            }
            if (r.name == "ins" || r.name == "smartTag" || r.name == "sdt" || r.name == "sdtContent" || r.name == "fldSimple") {
                runs(r, cf);
                continue;
            }
            if (r.name != "r")
                continue;
            QTextCharFormat f = cf;
            if (const Node *rp = r.find("rPr")) {
                QTextBlockFormat none;
                QString n;
                int l = 0;
                if (rp->find("rStyle") && !cf.isAnchor()) style(rp->val("rStyle"), none, f, n, l);
                f = run(*rp, f);
                if (on(rp->find("vanish"))) continue;
            }
            for (const Node &t : r.c) {
                if (t.name == "t") b.text(t.text, f);
                else if (t.name == "tab") b.text("\t", f);
                else if (t.name == "br" || t.name == "cr") b.text(QString(QChar(QChar::LineSeparator)), f);
                else if (t.name == "noBreakHyphen") b.text(QString(QChar(0x2011)), f);
                else if (t.name == "sym") b.text(QString(QChar(ushort(t.a["char"].toInt(nullptr, 16)))), f);
                else if (t.name == "drawing" || t.name == "pict") {
                    QString id;
                    QSizeF s;
                    if (const Node *bl = t.deep("blip")) id = bl->a["embed"];
                    else if (const Node *im = t.deep("imagedata")) id = im->a["id"];
                    if (const Node *e = t.deep("extent")) s = QSizeF(e->a["cx"].toDouble() / 9525, e->a["cy"].toDouble() / 9525);
                    const QString target = rels.value(id);
                    if (!target.isEmpty()) b.image(entry(zip, target.startsWith('/') ? target.mid(1) : "word/" + target), s, f);
                }
            }
        }
    }
    void table(const Node &t)
    {
        int cols = 0, rows = 0;
        for (const Node &r : t.c)
            if (r.name == "tr") {
                int n = 0;
                for (const Node &c : r.c)
                    if (c.name == "tc") { const Node *p = c.find("tcPr"); n += qMax(1, p ? p->val("gridSpan", "1").toInt() : 1); }
                cols = qMax(cols, n), rows++;
            }
        if (!cols || !rows || rows * cols > 20000)
            return;
        QTextTableFormat f;
        f.setCellSpacing(0), f.setCellPadding(5), f.setBorder(1), f.setBorderCollapse(true), f.setBorderStyle(QTextFrameFormat::BorderStyle_Solid);
        f.setWidth(QTextLength(QTextLength::PercentageLength, 100));
        if (const Node *g = t.find("tblGrid")) {
            QList<QTextLength> w;
            qreal sum = 0;
            for (const Node &c : g->c) sum += c.a["w"].toDouble();
            for (const Node &c : g->c) if (c.name == "gridCol" && sum > 0) w << QTextLength(QTextLength::PercentageLength, c.a["w"].toDouble() / sum * 100);
            if (w.size() == cols) f.setColumnWidthConstraints(w);
        }
        if (b.fresh) b.fresh = false;
        const QTextCursor outer = b.c;
        QTextTable *tab = b.c.insertTable(rows, cols, f);
        int ri = 0;
        for (const Node &r : t.c) {
            if (r.name != "tr") continue;
            int ci = 0;
            for (const Node &c : r.c) {
                if (c.name != "tc" || ci >= cols) continue;
                const Node *p = c.find("tcPr");
                const int span = qBound(1, p ? p->val("gridSpan", "1").toInt() : 1, cols - ci);
                if (span > 1) tab->mergeCells(ri, ci, 1, span);
                if (p && p->find("vMerge") && p->val("vMerge") != "restart" && ri > 0) {
                    const QTextTableCell up = tab->cellAt(ri - 1, ci);
                    tab->mergeCells(up.row(), ci, ri - up.row() + 1, up.columnSpan());
                } else {
                    QTextTableCell cell = tab->cellAt(ri, ci);
                    if (p) if (const Node *s = p->find("shd")) if (s->a["fill"] != "auto" && QColor("#" + s->a["fill"]).isValid()) { QTextCharFormat cf = cell.format(); cf.setBackground(QColor("#" + s->a["fill"])); cell.setFormat(cf); }
                    b.c = cell.firstCursorPosition();
                    b.fresh = true;
                    content(c);
                }
                ci += span;
            }
            ri++;
        }
        b.c = tab->lastCursorPosition();
        b.c.movePosition(QTextCursor::NextBlock);
        b.fresh = true;
        Q_UNUSED(outer)
    }

    KZip &zip;
    Builder b;
    PageSetup *page;
    QHash<QString, QString> rels;
    QHash<QString, Node> styles;
    QHash<QString, QHash<int, QString>> numbers;
    QString normal, major = "Calibri", minor = "Calibri";
    QTextCharFormat base;
    QTextBlockFormat baseBlock;
};

static bool writeDocx(const QString &file, const QTextDocument *doc, const PageSetup &page)
{
    QByteArray xml;
    QXmlStreamWriter x(&xml);
    const QString W = "http://schemas.openxmlformats.org/wordprocessingml/2006/main", R = "http://schemas.openxmlformats.org/officeDocument/2006/relationships", WP = "http://schemas.openxmlformats.org/drawingml/2006/wordprocessingDrawing", A = "http://schemas.openxmlformats.org/drawingml/2006/main", PIC = "http://schemas.openxmlformats.org/drawingml/2006/picture";
    x.writeStartDocument("1.0", true);
    x.writeNamespace(W, "w"), x.writeNamespace(R, "r"), x.writeNamespace(WP, "wp"), x.writeNamespace(A, "a"), x.writeNamespace(PIC, "pic");
    QList<QPair<QString, QByteArray>> media;
    QStringList links;
    QList<const QTextList *> lists;
    const QFont base = doc->defaultFont();
    const auto tag = [&](const QString &n, const QString &v = {}) { x.writeStartElement(W, n); if (!v.isNull()) x.writeAttribute(W, "val", v); x.writeEndElement(); };
    const auto tw = [](qreal p) { return QString::number(qRound(pt(p) * 20)); };
    const auto props = [&](const QTextCharFormat &c) {
        x.writeStartElement(W, "rPr");
        const QString fam = c.hasProperty(QTextFormat::FontFamilies) ? c.fontFamilies().toStringList().value(0, base.family()) : base.family();
        x.writeStartElement(W, "rFonts"), x.writeAttribute(W, "ascii", fam), x.writeAttribute(W, "hAnsi", fam), x.writeAttribute(W, "cs", fam), x.writeEndElement();
        if (c.fontWeight() >= QFont::DemiBold) tag("b");
        if (c.fontItalic()) tag("i");
        if (c.fontStrikeOut()) tag("strike");
        if (c.hasProperty(QTextFormat::ForegroundBrush)) tag("color", c.foreground().color().name().mid(1));
        const QString s = QString::number(qRound((c.fontPointSize() > 0 ? c.fontPointSize() : base.pointSizeF()) * 2));
        tag("sz", s), tag("szCs", s);
        if (c.fontUnderline()) tag("u", "single");
        if (c.hasProperty(QTextFormat::BackgroundBrush)) { x.writeStartElement(W, "shd"); x.writeAttribute(W, "val", "clear"), x.writeAttribute(W, "color", "auto"), x.writeAttribute(W, "fill", c.background().color().name().mid(1)); x.writeEndElement(); }
        if (c.verticalAlignment() == QTextCharFormat::AlignSuperScript) tag("vertAlign", "superscript");
        if (c.verticalAlignment() == QTextCharFormat::AlignSubScript) tag("vertAlign", "subscript");
        x.writeEndElement();
    };
    const auto block = [&](const QTextBlock &b) {
        const QTextBlockFormat f = b.blockFormat();
        x.writeStartElement(W, "p");
        x.writeStartElement(W, "pPr");
        if (f.pageBreakPolicy() & QTextFormat::PageBreak_AlwaysBefore) tag("pageBreakBefore");
        if (const QTextList *l = b.textList()) {
            if (!lists.contains(l)) lists << l;
            x.writeStartElement(W, "numPr");
            tag("ilvl", QString::number(qBound(0, l->format().indent() - 1, 8))), tag("numId", QString::number(lists.indexOf(l) + 1));
            x.writeEndElement();
        }
        x.writeStartElement(W, "spacing");
        x.writeAttribute(W, "before", tw(f.topMargin())), x.writeAttribute(W, "after", tw(f.bottomMargin()));
        x.writeAttribute(W, "line", QString::number(f.lineHeightType() == QTextBlockFormat::ProportionalHeight && f.lineHeight() > 0 ? qRound(f.lineHeight() * 2.4) : 240)), x.writeAttribute(W, "lineRule", "auto");
        x.writeEndElement();
        if (!b.textList() && (f.leftMargin() || f.rightMargin() || f.textIndent() || f.indent())) {
            x.writeStartElement(W, "ind");
            x.writeAttribute(W, "left", tw(f.leftMargin() + f.indent() * 48)), x.writeAttribute(W, "right", tw(f.rightMargin()));
            f.textIndent() < 0 ? x.writeAttribute(W, "hanging", tw(-f.textIndent())) : x.writeAttribute(W, "firstLine", tw(f.textIndent()));
            x.writeEndElement();
        }
        const Qt::Alignment a = f.alignment() & Qt::AlignHorizontal_Mask;
        tag("jc", a == Qt::AlignHCenter ? "center" : a == Qt::AlignRight ? "right" : a == Qt::AlignJustify ? "both" : "left");
        x.writeEndElement();
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextCharFormat c = it.fragment().charFormat();
            if (c.isImageFormat()) {
                const QTextImageFormat im = c.toImageFormat();
                QImage img;
                const QByteArray d = imageData(doc, im.name(), &img);
                const QString name = QString("image%1.%2").arg(media.size() + 1).arg(d.startsWith("\xFF\xD8") ? "jpg" : "png"), id = QString("img%1").arg(media.size() + 1), n = QString::number(media.size() + 1);
                media << qMakePair(name, d);
                const QString cx = QString::number(qRound((im.width() > 0 ? im.width() : img.width()) * 9525)), cy = QString::number(qRound((im.height() > 0 ? im.height() : img.height()) * 9525));
                x.writeStartElement(W, "r"), x.writeStartElement(W, "drawing"), x.writeStartElement(WP, "inline");
                x.writeEmptyElement(WP, "extent"), x.writeAttribute("cx", cx), x.writeAttribute("cy", cy);
                x.writeEmptyElement(WP, "docPr"), x.writeAttribute("id", n), x.writeAttribute("name", "Picture " + n);
                x.writeStartElement(A, "graphic"), x.writeStartElement(A, "graphicData"), x.writeAttribute("uri", PIC), x.writeStartElement(PIC, "pic");
                x.writeStartElement(PIC, "nvPicPr"), x.writeEmptyElement(PIC, "cNvPr"), x.writeAttribute("id", n), x.writeAttribute("name", name), x.writeEmptyElement(PIC, "cNvPicPr"), x.writeEndElement();
                x.writeStartElement(PIC, "blipFill"), x.writeEmptyElement(A, "blip"), x.writeAttribute(R, "embed", id), x.writeStartElement(A, "stretch"), x.writeEmptyElement(A, "fillRect"), x.writeEndElement(), x.writeEndElement();
                x.writeStartElement(PIC, "spPr"), x.writeStartElement(A, "xfrm"), x.writeEmptyElement(A, "off"), x.writeAttribute("x", "0"), x.writeAttribute("y", "0"), x.writeEmptyElement(A, "ext"), x.writeAttribute("cx", cx), x.writeAttribute("cy", cy), x.writeEndElement();
                x.writeStartElement(A, "prstGeom"), x.writeAttribute("prst", "rect"), x.writeEmptyElement(A, "avLst"), x.writeEndElement(), x.writeEndElement();
                for (int k = 0; k < 6; k++) x.writeEndElement();
                continue;
            }
            const bool link = c.isAnchor() && !c.anchorHref().isEmpty();
            if (link) { links << c.anchorHref(); x.writeStartElement(W, "hyperlink"); x.writeAttribute(R, "id", QString("lnk%1").arg(links.size())); }
            x.writeStartElement(W, "r");
            props(c);
            QString part;
            const auto out = [&] { if (!part.isEmpty()) { x.writeStartElement(W, "t"); x.writeAttribute("xml:space", "preserve"); x.writeCharacters(part); x.writeEndElement(); part.clear(); } };
            for (QChar ch : it.fragment().text()) {
                if (ch == '\t') out(), tag("tab");
                else if (ch == QChar::LineSeparator || ch == '\n') out(), tag("br");
                else if (ch.unicode() >= 32) part += ch;
            }
            out();
            x.writeEndElement();
            if (link) x.writeEndElement();
        }
        x.writeEndElement();
    };
    x.writeStartElement(W, "document"), x.writeStartElement(W, "body");
    for (auto it = doc->rootFrame()->begin(); !it.atEnd(); ++it) {
        if (auto t = qobject_cast<QTextTable *>(it.currentFrame())) {
            x.writeStartElement(W, "tbl"), x.writeStartElement(W, "tblPr");
            x.writeStartElement(W, "tblW"), x.writeAttribute(W, "w", "5000"), x.writeAttribute(W, "type", "pct"), x.writeEndElement();
            x.writeStartElement(W, "tblBorders");
            for (const char *e : {"top", "left", "bottom", "right", "insideH", "insideV"}) x.writeStartElement(W, e), x.writeAttribute(W, "val", "single"), x.writeAttribute(W, "sz", "4"), x.writeAttribute(W, "color", "auto"), x.writeEndElement();
            x.writeEndElement(), x.writeEndElement();
            x.writeStartElement(W, "tblGrid");
            for (int c = 0; c < t->columns(); c++) x.writeStartElement(W, "gridCol"), x.writeAttribute(W, "w", QString::number(9000 / t->columns())), x.writeEndElement();
            x.writeEndElement();
            for (int r = 0; r < t->rows(); r++) {
                x.writeStartElement(W, "tr");
                for (int c = 0; c < t->columns();) {
                    const QTextTableCell cell = t->cellAt(r, c);
                    x.writeStartElement(W, "tc"), x.writeStartElement(W, "tcPr");
                    if (cell.columnSpan() > 1) tag("gridSpan", QString::number(cell.columnSpan()));
                    if (cell.rowSpan() > 1) tag("vMerge", cell.row() == r ? "restart" : "continue");
                    x.writeEndElement();
                    if (cell.row() == r) { for (auto k = cell.begin(); !k.atEnd(); ++k) if (k.currentBlock().isValid()) block(k.currentBlock()); }
                    else x.writeEmptyElement(W, "p");
                    x.writeEndElement();
                    c = cell.column() + cell.columnSpan();
                }
                x.writeEndElement();
            }
            x.writeEndElement();
        } else if (it.currentBlock().isValid())
            block(it.currentBlock());
    }
    const auto tp = [](qreal p) { return QString::number(qRound(p * 20)); };
    x.writeStartElement(W, "sectPr");
    x.writeStartElement(W, "pgSz"), x.writeAttribute(W, "w", tp(page.size.width())), x.writeAttribute(W, "h", tp(page.size.height()));
    if (page.size.width() > page.size.height()) x.writeAttribute(W, "orient", "landscape");
    x.writeEndElement();
    x.writeStartElement(W, "pgMar"), x.writeAttribute(W, "top", tp(page.margins.top())), x.writeAttribute(W, "right", tp(page.margins.right())), x.writeAttribute(W, "bottom", tp(page.margins.bottom())), x.writeAttribute(W, "left", tp(page.margins.left())), x.writeAttribute(W, "header", "708"), x.writeAttribute(W, "footer", "708"), x.writeAttribute(W, "gutter", "0"), x.writeEndElement();
    x.writeEndDocument();

    QString num = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?><w:numbering xmlns:w=\"" + W + "\">", nums;
    for (int i = 0; i < lists.size(); i++) {
        num += QString("<w:abstractNum w:abstractNumId=\"%1\"><w:multiLevelType w:val=\"hybridMultilevel\"/>").arg(i);
        for (int l = 0; l < 9; l++)
            num += isNumbered(lists[i]) ? QString("<w:lvl w:ilvl=\"%1\"><w:start w:val=\"1\"/><w:numFmt w:val=\"decimal\"/><w:lvlText w:val=\"%%2.\"/><w:lvlJc w:val=\"left\"/><w:pPr><w:ind w:left=\"%3\" w:hanging=\"360\"/></w:pPr></w:lvl>").arg(l).arg(l + 1).arg(720 * (l + 1))
                                        : QString("<w:lvl w:ilvl=\"%1\"><w:start w:val=\"1\"/><w:numFmt w:val=\"bullet\"/><w:lvlText w:val=\"%2\"/><w:lvlJc w:val=\"left\"/><w:pPr><w:ind w:left=\"%3\" w:hanging=\"360\"/></w:pPr></w:lvl>").arg(l).arg(QChar(l % 2 ? 0x25E6 : 0x2022)).arg(720 * (l + 1));
        num += "</w:abstractNum>";
        nums += QString("<w:num w:numId=\"%1\"><w:abstractNumId w:val=\"%2\"/></w:num>").arg(i + 1).arg(i);
    }
    num += nums + "</w:numbering>";
    QString rel = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?><Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\"><Relationship Id=\"num\" Type=\"" + R + "/numbering\" Target=\"numbering.xml\"/>";
    for (int i = 0; i < media.size(); i++) rel += QString("<Relationship Id=\"img%1\" Type=\"%2/image\" Target=\"media/%3\"/>").arg(i + 1).arg(R, media[i].first);
    for (int i = 0; i < links.size(); i++) rel += QString("<Relationship Id=\"lnk%1\" Type=\"%2/hyperlink\" Target=\"%3\" TargetMode=\"External\"/>").arg(i + 1).arg(R, links[i].toHtmlEscaped());
    rel += "</Relationships>";
    QBuffer buf;
    KZip z(&buf);
    if (!z.open(QIODevice::WriteOnly))
        return false;
    z.writeFile("[Content_Types].xml", QByteArray("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?><Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\"><Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/><Default Extension=\"xml\" ContentType=\"application/xml\"/><Default Extension=\"png\" ContentType=\"image/png\"/><Default Extension=\"jpg\" ContentType=\"image/jpeg\"/><Override PartName=\"/word/document.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml\"/><Override PartName=\"/word/numbering.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.numbering+xml\"/></Types>"));
    z.writeFile("_rels/.rels", QByteArray("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?><Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\"><Relationship Id=\"doc\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"word/document.xml\"/></Relationships>"));
    z.writeFile("word/document.xml", xml);
    z.writeFile("word/numbering.xml", num.toUtf8());
    z.writeFile("word/_rels/document.xml.rels", rel.toUtf8());
    for (const auto &m : media)
        z.writeFile("word/media/" + m.first, m.second);
    z.close();
    QSaveFile f(file);
    f.setDirectWriteFallback(true);
    return f.open(QFile::WriteOnly) && f.write(buf.data()) == buf.size() && f.commit();
}

// ---------------------------------------------------------------- OpenDocument

class OdtReader
{
public:
    OdtReader(KZip &z, QTextDocument *d, PageSetup *p) : zip(z), b(d), page(p) {}
    bool read()
    {
        const Node st = tree(entry(zip, "styles.xml")), co = tree(entry(zip, "content.xml"));
        for (const Node *n : {&st, &co})
            for (const char *part : {"styles", "automatic-styles"})
                if (const Node *s = n->find(part))
                    for (const Node &k : s->c) {
                        if (k.name == "style") styles[k.a["family"] + "/" + k.a["name"]] = k;
                        else if (k.name == "default-style") styles[k.a["family"] + "/"] = k;
                        else if (k.name == "list-style") lists[k.a["name"]] = k.find("list-level-style-number") != nullptr;
                        else if (k.name == "page-layout") if (const Node *p = k.find("page-layout-properties")) {
                            const QSizeF s(len(p->a["page-width"]), len(p->a["page-height"]));
                            if (s.width() > 100 && s.height() > 100) page->size = QSizeF(pt(s.width()), pt(s.height()));
                            const qreal all = len(p->a["margin"]);
                            const auto m = [&](const char *k) { return pt(p->a.contains(k) ? len(p->a[k]) : all); };
                            page->margins = QMarginsF(m("margin-left"), m("margin-top"), m("margin-right"), m("margin-bottom"));
                        }
                    }
        const Node *body = co.find("body");
        const Node *text = body ? body->find("text") : nullptr;
        if (!text)
            return false;
        content(*text, 0, false);
        return true;
    }

private:
    static qreal len(const QString &s)
    {
        qsizetype i = 0;
        while (i < s.size() && (s[i].isDigit() || s[i] == '.' || s[i] == '-')) i++;
        const qreal v = s.left(i).toDouble();
        const QString u = s.mid(i);
        return u == "cm" ? v * 96 / 2.54 : u == "mm" ? v * 96 / 25.4 : u == "in" ? v * 96 : u == "pt" ? px(v) : u == "px" ? v : 0;
    }
    void apply(const QString &family, const QString &name, QTextBlockFormat &bf, QTextCharFormat &cf, int depth = 0) const
    {
        const auto it = styles.constFind(family + "/" + name);
        if (it == styles.cend() || depth > 12)
            return;
        if (!name.isEmpty())
            apply(family, it->a.value("parent-style-name"), bf, cf, depth + 1);
        if (const Node *p = it->find("paragraph-properties")) {
            const auto &a = p->a;
            const QString t = a.value("text-align");
            if (!t.isEmpty()) bf.setAlignment(t == "center" ? Qt::AlignHCenter : t == "end" || t == "right" ? Qt::AlignRight : t == "justify" ? Qt::AlignJustify : Qt::AlignLeft);
            if (a.contains("margin-left")) bf.setLeftMargin(len(a["margin-left"]));
            if (a.contains("margin-right")) bf.setRightMargin(len(a["margin-right"]));
            if (a.contains("margin-top")) bf.setTopMargin(len(a["margin-top"]));
            if (a.contains("margin-bottom")) bf.setBottomMargin(len(a["margin-bottom"]));
            if (a.contains("text-indent")) bf.setTextIndent(len(a["text-indent"]));
            if (a.value("line-height").endsWith('%')) bf.setLineHeight(a["line-height"].chopped(1).toDouble(), QTextBlockFormat::ProportionalHeight);
            if (a.value("break-before") == "page") bf.setPageBreakPolicy(QTextFormat::PageBreak_AlwaysBefore);
        }
        if (const Node *p = it->find("text-properties")) {
            const auto &a = p->a;
            const QString f = a.value("font-family", a.value("font-name"));
            if (!f.isEmpty()) cf.setFontFamilies({QString(f).remove('\'').remove('"')});
            if (a.value("font-size").endsWith("pt")) cf.setFontPointSize(a["font-size"].chopped(2).toDouble());
            if (a.contains("font-weight")) cf.setFontWeight(a["font-weight"] == "bold" || a["font-weight"].toInt() >= 600 ? QFont::Bold : QFont::Normal);
            if (a.contains("font-style")) cf.setFontItalic(a["font-style"] != "normal");
            if (a.contains("text-underline-style")) cf.setFontUnderline(a["text-underline-style"] != "none");
            if (a.contains("text-line-through-style")) cf.setFontStrikeOut(a["text-line-through-style"] != "none");
            if (a.contains("text-line-through-type")) cf.setFontStrikeOut(a["text-line-through-type"] != "none");
            if (a.contains("color") && a.value("use-window-font-color") != "true") cf.setForeground(QColor(a["color"]));
            if (a.contains("background-color")) a["background-color"] == "transparent" ? cf.clearBackground() : cf.setBackground(QColor(a["background-color"]));
            if (a.value("text-position").startsWith("super")) cf.setVerticalAlignment(QTextCharFormat::AlignSuperScript);
            if (a.value("text-position").startsWith("sub")) cf.setVerticalAlignment(QTextCharFormat::AlignSubScript);
        }
    }
    void content(const Node &n, int level, bool numbered, const QString &list = {})
    {
        for (const Node &c : n.c) {
            if (c.name == "p" || c.name == "h") {
                QTextBlockFormat bf;
                QTextCharFormat cf;
                apply("paragraph", {}, bf, cf);
                apply("paragraph", c.a["style-name"], bf, cf);
                b.paragraph(bf, cf);
                if (level > 0)
                    b.list(list, level - 1, numbered ? QTextListFormat::ListDecimal : level % 3 == 1 ? QTextListFormat::ListDisc : level % 3 == 2 ? QTextListFormat::ListCircle : QTextListFormat::ListSquare);
                spans(c, cf);
            } else if (c.name == "list") {
                const bool num = c.a.contains("style-name") ? lists.value(c.a["style-name"], numbered) : numbered;
                const QString id = level ? list : QString("l%1").arg(++listCount);
                for (const Node &i : c.c)
                    if (i.name == "list-item" || i.name == "list-header")
                        content(i, level + 1, num, id);
            } else if (c.name == "section" || c.name == "index-body" || c.name == "table-of-content")
                content(c, level, numbered, list);
            else if (c.name == "table")
                table(c);
        }
    }
    void spans(const Node &p, const QTextCharFormat &cf)
    {
        for (const Node &c : p.c) {
            if (c.name == "#") { // white space between the tags is only layout
                static const QRegularExpression white("[ \t\r\n]+");
                if (!c.text.trimmed().isEmpty() || !c.text.contains('\n')) b.text(QString(c.text).replace(white, " "), cf);
            }
            else if (c.name == "span") { QTextCharFormat f = cf; QTextBlockFormat none; apply("text", c.a["style-name"], none, f); spans(c, f); }
            else if (c.name == "a") { QTextCharFormat f = cf; f.setAnchor(true), f.setAnchorHref(c.a["href"]), f.setForeground(QColor(0x0066cc)), f.setFontUnderline(true); spans(c, f); }
            else if (c.name == "s") b.text(QString(qMax(1, c.a.value("c", "1").toInt()), ' '), cf);
            else if (c.name == "tab") b.text("\t", cf);
            else if (c.name == "line-break") b.text(QString(QChar(QChar::LineSeparator)), cf);
            else if (c.name == "frame") {
                if (const Node *i = c.find("image")) b.image(entry(zip, i->a["href"]), QSizeF(len(c.a["width"]), len(c.a["height"])), cf);
            } else if (c.name != "note" && c.name != "annotation")
                spans(c, cf);
        }
    }
    void table(const Node &t)
    {
        QList<const Node *> rows;
        std::function<void(const Node &)> collect = [&](const Node &n) { for (const Node &r : n.c) { if (r.name == "table-row") rows << &r; else if (r.name == "table-header-rows" || r.name == "table-rows") collect(r); } };
        collect(t);
        int cols = 0;
        for (const Node *r : rows) {
            int n = 0;
            for (const Node &c : r->c) if (c.name == "table-cell" || c.name == "covered-table-cell") n++;
            cols = qMax(cols, n);
        }
        if (rows.isEmpty() || !cols || rows.size() * cols > 20000)
            return;
        QTextTableFormat f;
        f.setCellSpacing(0), f.setCellPadding(5), f.setBorder(1), f.setBorderCollapse(true), f.setBorderStyle(QTextFrameFormat::BorderStyle_Solid), f.setWidth(QTextLength(QTextLength::PercentageLength, 100));
        QTextTable *tab = b.c.insertTable(rows.size(), cols, f);
        for (int r = 0; r < rows.size(); r++) {
            int ci = 0;
            for (const Node &c : rows[r]->c) {
                if (c.name == "table-cell") {
                    const int cs = c.a.value("number-columns-spanned", "1").toInt(), rs = c.a.value("number-rows-spanned", "1").toInt();
                    if (cs > 1 || rs > 1) tab->mergeCells(r, ci, qMin(rs, int(rows.size()) - r), qMin(cs, cols - ci));
                    b.c = tab->cellAt(r, ci).firstCursorPosition();
                    b.fresh = true;
                    content(c, 0, false);
                }
                if (c.name == "table-cell" || c.name == "covered-table-cell") ci++;
            }
        }
        b.c = tab->lastCursorPosition();
        b.c.movePosition(QTextCursor::NextBlock);
        b.fresh = true;
    }

    KZip &zip;
    Builder b;
    PageSetup *page;
    QHash<QString, Node> styles;
    QHash<QString, bool> lists;
    int listCount = 0;
};

QString readFile(const QString &file, QTextDocument *doc, PageSetup *page)
{
    QFile f(file);
    if (!f.open(QFile::ReadOnly))
        return f.errorString();
    if (f.size() > 200 * 1024 * 1024)
        return "The file is too large.";
    const QByteArray head = f.peek(8);
    if (head.startsWith("PK")) {
        KZip z(file);
        if (!z.open(QIODevice::ReadOnly))
            return "The file is damaged.";
        const bool ok = z.directory()->file("word/document.xml") ? DocxReader(z, doc, page).read() : z.directory()->file("content.xml") ? OdtReader(z, doc, page).read() : false;
        return ok ? QString() : "This kind of file is not supported.";
    }
    if (head.startsWith("\xD0\xCF\x11\xE0"))
        return "This is a document of Word 97-2003. Save it as .docx or .rtf first.";
    const QByteArray data = f.readAll();
    if (data.startsWith("{\\rtf"))
        return RtfReader(data, doc, page).read() ? QString() : "The file is damaged.";
    QString t;
    if (data.startsWith("\xFF\xFE"))
        t = QStringDecoder(QStringDecoder::Utf16LE)(data.mid(2));
    else {
        QStringDecoder d(QStringDecoder::Utf8);
        t = d(data);
        if (d.hasError())
            t = QString::fromLatin1(data);
    }
    const QString s = suffix(file);
    s == "html" || s == "htm" ? doc->setHtml(t) : doc->setPlainText(t.replace("\r\n", "\n"));
    return {};
}

/// Qt writes the text. This mends its line breaks and adds the page size.
static QByteArray writeOdt(const QTextDocument *doc, const PageSetup &page)
{
    const QChar mark(0xF8E0); // stands for a line break, which Qt writes with a tab in front
    std::unique_ptr<QTextDocument> d(doc->clone());
    for (int i = 0, n = d->characterCount(); i < n; i++)
        if (d->characterAt(i) == QChar(QChar::LineSeparator)) {
            QTextCursor c(d.get());
            c.setPosition(i), c.setPosition(i + 1, QTextCursor::KeepAnchor);
            c.insertText(QString(mark), c.charFormat());
        }
    QByteArray raw, out;
    QBuffer in(&raw), to(&out);
    in.open(QBuffer::WriteOnly);
    if (!QTextDocumentWriter(&in, "odf").write(d.get()))
        return {};
    in.close(), in.open(QBuffer::ReadOnly), to.open(QBuffer::WriteOnly);
    KZip a(&in), z(&to);
    if (!a.open(QIODevice::ReadOnly) || !z.open(QIODevice::WriteOnly))
        return {};
    z.setExtraField(KZip::NoExtraField);
    z.setCompression(KZip::NoCompression);
    z.writeFile("mimetype", "application/vnd.oasis.opendocument.text");
    z.setCompression(KZip::DeflateCompression);
    std::function<void(const KArchiveDirectory *, const QString &)> copy = [&](const KArchiveDirectory *dir, const QString &path) {
        for (const QString &n : dir->entries()) {
            const KArchiveEntry *e = dir->entry(n);
            if (e->isDirectory()) {
                copy(static_cast<const KArchiveDirectory *>(e), path + n + '/');
                continue;
            }
            QByteArray b = static_cast<const KArchiveFile *>(e)->data();
            if (path + n == "mimetype" || path + n == "styles.xml")
                continue;
            if (path + n == "content.xml")
                b.replace(QString(mark).toUtf8(), "<text:line-break/>");
            if (path + n == "META-INF/manifest.xml")
                b.replace("</manifest:manifest>", "<manifest:file-entry manifest:media-type=\"text/xml\" manifest:full-path=\"styles.xml\"/></manifest:manifest>");
            z.writeFile(path + n, b);
        }
    };
    copy(a.directory(), {});
    const auto pt = [](qreal v) { return QByteArray::number(v, 'f', 2) + "pt"; };
    z.writeFile("styles.xml", "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<office:document-styles xmlns:office=\"urn:oasis:names:tc:opendocument:xmlns:office:1.0\" xmlns:style=\"urn:oasis:names:tc:opendocument:xmlns:style:1.0\" xmlns:fo=\"urn:oasis:names:tc:opendocument:xmlns:xsl-fo-compatible:1.0\" office:version=\"1.2\"><office:automatic-styles><style:page-layout style:name=\"page\"><style:page-layout-properties fo:page-width=\"" + pt(page.size.width()) + "\" fo:page-height=\"" + pt(page.size.height()) + "\" fo:margin-left=\"" + pt(page.margins.left()) + "\" fo:margin-right=\"" + pt(page.margins.right()) + "\" fo:margin-top=\"" + pt(page.margins.top()) + "\" fo:margin-bottom=\"" + pt(page.margins.bottom()) + "\"/></style:page-layout></office:automatic-styles><office:master-styles><style:master-page style:name=\"Standard\" style:page-layout-name=\"page\"/></office:master-styles></office:document-styles>");
    z.close();
    return out;
}

QString writeFile(const QString &file, const QTextDocument *doc, const PageSetup &page)
{
    const QString s = suffix(file);
    if (s == "docx")
        return writeDocx(file, doc, page) ? QString() : "The file cannot be written.";
    QByteArray d;
    if (s == "odt") {
        d = writeOdt(doc, page);
        if (d.isEmpty())
            return "The file cannot be written.";
    } else if (s == "html" || s == "htm")
        d = doc->toHtml().toUtf8();
    else if (s == "rtf")
        d = writeRtf(doc, page);
    else
        d = doc->toPlainText().toUtf8();
    QSaveFile f(file);
    f.setDirectWriteFallback(true);
    if (!f.open(QFile::WriteOnly) || f.write(d) != d.size() || !f.commit())
        return f.errorString();
    return {};
}
