// SPDX-License-Identifier: GPL-2.0-or-later
// Character Map: all characters of a font, to copy into other programs
#include "dialogs.h"
#include "look.h"
#include "widgets.h"
#include "window.h"
#include "fonts.h"
#include <KConfigGroup>
#include <QAbstractScrollArea>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QGridLayout>
#include <QKeyEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRawFont>
#include <QRegularExpression>
#include <QScrollBar>
#include <QStatusBar>
#include <unicode/uchar.h>
#include <unicode/uscript.h>

using namespace Lin09;

static QString glyph(char32_t c) { return QString::fromUcs4(&c, 1); }
static QString nameOf(char32_t c)
{
    char b[200];
    UErrorCode e = U_ZERO_ERROR;
    if (u_charName(UChar32(c), U_EXTENDED_CHAR_NAME, b, sizeof b, &e) <= 0 || U_FAILURE(e))
        return {};
    QString s = QString::fromLatin1(b);
    if (!s.startsWith('<')) { // "LATIN SMALL LETTER A" reads better as "Latin Small Letter A"
        s = s.toLower();
        for (int i = 0; i < s.size(); ++i)
            if (!i || s[i - 1] == ' ' || s[i - 1] == '-')
                s[i] = s[i].toUpper();
    }
    return s;
}
static QString blockName(int block)
{
    return QString::fromLatin1(u_getPropertyValueName(UCHAR_BLOCK, block, U_LONG_PROPERTY_NAME)).replace('_', ' ');
}

/// The squares with the characters. A pressed one is shown big.
class Chart : public QAbstractScrollArea
{
    Q_OBJECT
public:
    static constexpr int Columns = 20, Side = 26;
    Chart()
    {
        setFocusPolicy(Qt::StrongFocus);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
        setFixedWidth(Columns * Side + 1 + 2 * frameWidth() + verticalScrollBar()->sizeHint().width());
        setMinimumHeight(6 * Side + 1 + 2 * frameWidth());
        connect(verticalScrollBar(), &QScrollBar::valueChanged, viewport(), qOverload<>(&QWidget::update));
    }
    void show(const QList<char32_t> &all, const QFont &f)
    {
        const auto old = current();
        m_all = all, m_font = f, m_big = false;
        m_now = qMax<qsizetype>(0, m_all.indexOf(old));
        range();
        look();
        viewport()->update();
        Q_EMIT chosen(current());
    }
    char32_t current() const { return m_now < m_all.size() ? m_all[m_now] : 0; }
    void select(int i)
    {
        if (i < 0 || i >= m_all.size())
            return;
        m_now = i;
        look();
        viewport()->update();
        Q_EMIT chosen(current());
    }
    bool go(char32_t c)
    {
        const int i = m_all.indexOf(c);
        if (i >= 0)
            select(i);
        return i >= 0;
    }
    QSize sizeHint() const override { return {width(), 10 * Side + 1 + 2 * frameWidth()}; }

Q_SIGNALS:
    void chosen(char32_t c);
    void picked(char32_t c);

protected:
    void resizeEvent(QResizeEvent *) override { range(); }
    void paintEvent(QPaintEvent *) override
    {
        Look::dark = isDark(this);
        QPainter p(viewport());
        p.setRenderHint(QPainter::Antialiasing);
        QFont f = m_font;
        f.setPixelSize(16);
        const int first = verticalScrollBar()->value();
        const QPen line(Look::c(0xd0d7e0));
        for (int row = 0; row * Side < viewport()->height(); ++row)
            for (int x = 0; x < Columns; ++x) {
                const int i = (first + row) * Columns + x;
                const QRectF r(x * Side + .5, row * Side + .5, Side, Side);
                p.setPen(line);
                p.setBrush(Qt::NoBrush);
                p.drawRect(r);
                if (i >= m_all.size())
                    continue;
                if (i == m_now && !m_big)
                    p.fillRect(r.adjusted(.5, .5, -.5, -.5), hasFocus() ? palette().highlight() : QBrush(Look::c(0xd9d9d9)));
                p.setFont(f);
                p.setPen(i == m_now && !m_big && hasFocus() ? palette().highlightedText().color() : palette().text().color());
                p.drawText(r, Qt::AlignCenter, glyph(m_all[i]));
            }
        if (!m_big || m_now >= m_all.size())
            return;
        const QRectF at(m_now % Columns * Side, (m_now / Columns - first) * Side, Side, Side);
        QRectF b(0, 0, 58, 58);
        b.moveCenter(at.center());
        b.moveLeft(qBound(2., b.x(), viewport()->width() - b.width() - 5)), b.moveTop(qBound(2., b.y(), viewport()->height() - b.height() - 5));
        p.setPen(Qt::NoPen);
        for (int i = 5; i > 0; --i)
            p.setBrush(QColor(0, 0, 0, 18)), p.drawRoundedRect(b.adjusted(-i + 2, -i + 3, i + 1, i + 2), 4, 4);
        p.setPen(Look::c(0x7a8698));
        p.setBrush(palette().base());
        p.drawRoundedRect(b, 3, 3);
        f.setPixelSize(36);
        p.setFont(f);
        p.setPen(palette().text().color());
        p.drawText(b, Qt::AlignCenter, glyph(current()));
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::LeftButton)
            press(e->position());
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (e->buttons() & Qt::LeftButton)
            press(e->position());
    }
    void mouseReleaseEvent(QMouseEvent *) override { m_big = false, viewport()->update(); }
    void mouseDoubleClickEvent(QMouseEvent *) override
    {
        if (current())
            Q_EMIT picked(current());
    }
    void focusInEvent(QFocusEvent *) override { viewport()->update(); }
    void focusOutEvent(QFocusEvent *) override { m_big = false, viewport()->update(); }
    void keyPressEvent(QKeyEvent *e) override
    {
        const int page = qMax(1, viewport()->height() / Side) * Columns, n = m_all.size();
        int to = m_now;
        switch (e->key()) {
        case Qt::Key_Left: --to; break;
        case Qt::Key_Right: ++to; break;
        case Qt::Key_Up: to -= Columns; break;
        case Qt::Key_Down: to += Columns; break;
        case Qt::Key_PageUp: to = qMax(m_now % Columns, m_now - page); break;
        case Qt::Key_PageDown: to = qMin(n - 1, m_now + page); break;
        case Qt::Key_Home: to = e->modifiers() & Qt::ControlModifier ? 0 : m_now - m_now % Columns; break;
        case Qt::Key_End: to = e->modifiers() & Qt::ControlModifier ? n - 1 : qMin(n - 1, m_now - m_now % Columns + Columns - 1); break;
        case Qt::Key_Return:
        case Qt::Key_Enter:
            if (current())
                Q_EMIT picked(current());
            return;
        case Qt::Key_Space: m_big = !m_big, viewport()->update(); return;
        default: return QAbstractScrollArea::keyPressEvent(e);
        }
        select(to);
    }

private:
    void range()
    {
        const int shown = viewport()->height() / Side, rows = (m_all.size() + Columns - 1) / Columns;
        verticalScrollBar()->setRange(0, qMax(0, rows - shown));
        verticalScrollBar()->setPageStep(shown);
    }
    void look() ///< the chosen one comes into view
    {
        const int row = m_now / Columns, shown = viewport()->height() / Side;
        auto *b = verticalScrollBar();
        b->setValue(row < b->value() ? row : row >= b->value() + shown ? row - shown + 1 : b->value());
    }
    void press(const QPointF &p)
    {
        const int x = p.x() / Side, y = p.y() / Side;
        if (x < 0 || x >= Columns || p.y() < 0)
            return;
        const int i = (y + verticalScrollBar()->value()) * Columns + x;
        if (i < m_all.size())
            m_big = true, select(i);
    }
    QList<char32_t> m_all;
    QFont m_font;
    int m_now = 0;
    bool m_big = false;
};

class CharMap : public Window
{
public:
    CharMap()
    {
        auto *w = new QWidget;
        auto *g = new QGridLayout(w);
        g->setContentsMargins(12, 12, 12, 10);
        g->setVerticalSpacing(8);
        m_fonts = new FontBox;
        m_fonts->setEditable(false);
        auto *l = new QLabel("&Font:");
        l->setBuddy(m_fonts);
        auto *top = new QHBoxLayout;
        top->setSpacing(8);
        top->addWidget(l), top->addWidget(m_fonts, 1);
        auto *q = new QPushButton("&Help");
        connect(q, &QPushButton::clicked, this, [] { help("charmap"); });
        q->setShortcut(QKeySequence(Qt::Key_F1));
        top->addWidget(q);
        g->addLayout(top, 0, 0, 1, 4);
        m_chart = new Chart;
        g->addWidget(m_chart, 1, 0, 1, 4);
        g->setRowStretch(1, 1);
        l = new QLabel("Ch&aracters to copy:");
        m_text = new QLineEdit;
        l->setBuddy(m_text);
        auto *select = new QPushButton("&Select");
        m_copy = new QPushButton("&Copy");
        m_copy->setEnabled(false);
        g->addWidget(l, 2, 0), g->addWidget(m_text, 2, 1), g->addWidget(select, 2, 2), g->addWidget(m_copy, 2, 3);
        auto *more = new QCheckBox("Ad&vanced view");
        g->addWidget(more, 3, 0, 1, 4);
        m_more = new QWidget;
        auto *m = new QGridLayout(m_more);
        m->setContentsMargins(0, 0, 0, 0);
        m_blocks = new QComboBox;
        m_blocks->setMaxVisibleItems(18);
        m_blocks->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        m_blocks->setMinimumContentsLength(16);
        l = new QLabel("&Group:");
        l->setBuddy(m_blocks);
        m->addWidget(l, 0, 0), m->addWidget(m_blocks, 0, 1);
        m_code = new QLineEdit;
        m_code->setPlaceholderText("20AC");
        m_code->setMaxLength(8);
        m_code->setFixedWidth(m_code->fontMetrics().horizontalAdvance("U+0000000"));
        l = new QLabel("Go to &Unicode:");
        l->setBuddy(m_code);
        m->addWidget(l, 0, 2), m->addWidget(m_code, 0, 3);
        m_search = new QLineEdit;
        l = new QLabel("S&earch for:");
        l->setBuddy(m_search);
        m->addWidget(l, 1, 0), m->addWidget(m_search, 1, 1);
        m_find = new QPushButton("Searc&h");
        m->addWidget(m_find, 1, 2);
        m->setColumnStretch(1, 1);
        g->addWidget(m_more, 4, 0, 1, 4);
        setCentralWidget(w);
        m_status = new QLabel;
        m_status->setContentsMargins(8, 0, 8, 0);
        statusBar()->addWidget(m_status, 1);
        statusBar()->setSizeGripEnabled(false);

        connect(m_fonts, &QFontComboBox::currentFontChanged, this, [this] { fontChanged(); });
        connect(m_blocks, &QComboBox::activated, this, [this] { m_found.clear(), m_find->setText("Searc&h"), fill(); });
        connect(m_chart, &Chart::chosen, this, [this](char32_t c) {
            m_status->setText(c ? QString("U+%1: %2").arg(uint(c), 4, 16, QChar('0')).arg(nameOf(c)).replace(QRegularExpression("^U\\+[0-9a-f]+"), QString("U+%1").arg(uint(c), 4, 16, QChar('0')).toUpper()) : QString("Nothing found"));
        });
        connect(m_chart, &Chart::picked, this, [this](char32_t c) { m_text->insert(glyph(c)); });
        connect(select, &QPushButton::clicked, this, [this] {
            if (m_chart->current())
                m_text->insert(glyph(m_chart->current()));
        });
        connect(m_text, &QLineEdit::textChanged, m_copy, [this](const QString &t) { m_copy->setEnabled(!t.isEmpty()); });
        connect(m_copy, &QPushButton::clicked, this, [this] { QApplication::clipboard()->setText(m_text->text()); });
        connect(m_code, &QLineEdit::textEdited, this, [this](const QString &t) {
            bool ok;
            const uint c = QString(t).remove(QRegularExpression("^[Uu]\\+")).toUInt(&ok, 16);
            if (ok && t.size() >= 2 && !m_chart->go(c) && m_all.contains(c))
                m_blocks->setCurrentIndex(0), m_found.clear(), fill(), m_chart->go(c);
        });
        connect(m_search, &QLineEdit::returnPressed, m_find, &QPushButton::click);
        connect(m_find, &QPushButton::clicked, this, [this] { search(); });
        const auto expand = [this](bool on) {
            m_more->setVisible(on);
            App::config().writeEntry("Advanced", on);
            if (!on && (m_blocks->currentIndex() || !m_found.isEmpty()))
                m_blocks->setCurrentIndex(0), m_found.clear(), m_find->setText("Searc&h"), fill();
            QMetaObject::invokeMethod(this, [this] { setFixedSize(layout()->totalSizeHint()); }, Qt::QueuedConnection);
        };
        connect(more, &QCheckBox::toggled, this, expand);
        const auto c = App::config();
        const auto family = c.readEntry("Font", QString());
        m_fonts->setCurrentFont(QFont(family.isEmpty() ? font().family() : family));
        fontChanged();
        more->setChecked(c.readEntry("Advanced", false));
        expand(more->isChecked());
        setWindowTitle("Character Map");
        m_chart->setFocus();
    }

private:
    void fontChanged()
    {
        QFont f = m_fonts->currentFont();
        f.setPixelSize(16);
        App::config().writeEntry("Font", f.family());
        const auto raw = QRawFont::fromFont(f);
        m_all.clear();
        QList<int> blocks;
        for (char32_t c = 0x21; c < 0x20000; ++c) {
            if (c == 0x7f)
                c = 0xa0;
            else if (c == 0xd800)
                c = 0xe000;
            if (!raw.supportsCharacter(uint(c)) || !u_isgraph(UChar32(c)) || u_hasBinaryProperty(UChar32(c), UCHAR_DEFAULT_IGNORABLE_CODE_POINT))
                continue;
            m_all << c;
            if (const int b = ublock_getCode(UChar32(c)); blocks.isEmpty() || blocks.last() != b)
                blocks << b;
        }
        const auto old = m_blocks->currentText();
        m_blocks->clear();
        m_blocks->addItem("All", -1);
        for (const int b : blocks)
            m_blocks->addItem(blockName(b), b);
        m_blocks->setCurrentIndex(qMax(0, m_blocks->findText(old)));
        m_found.clear(), m_find->setText("Searc&h");
        fill();
    }
    void fill()
    {
        QFont f = m_fonts->currentFont();
        f.setStyleStrategy(QFont::NoFontMerging);
        const int b = m_blocks->currentData().toInt();
        QList<char32_t> l;
        if (!m_found.isEmpty())
            l = m_found;
        else if (b < 0)
            l = m_all;
        else
            for (const char32_t c : std::as_const(m_all))
                if (ublock_getCode(UChar32(c)) == b)
                    l << c;
        m_chart->show(l, f);
    }
    void search()
    {
        if (!m_found.isEmpty()) { // the button says "Reset" now
            m_found.clear(), m_search->clear(), m_find->setText("Searc&h");
            return fill();
        }
        const auto words = m_search->text().simplified().toUpper().split(' ', Qt::SkipEmptyParts);
        if (words.isEmpty())
            return;
        QApplication::setOverrideCursor(Qt::WaitCursor);
        for (const char32_t c : std::as_const(m_all)) {
            const auto name = nameOf(c).toUpper();
            if (std::all_of(words.begin(), words.end(), [&](const QString &w) { return name.contains(w); }) || glyph(c) == m_search->text().trimmed())
                m_found << c;
        }
        QApplication::restoreOverrideCursor();
        if (m_found.isEmpty())
            return message(this, "Character Map", "No character has this name", "Try a word such as \"arrow\", \"euro\" or \"greek\", or choose another font.");
        m_find->setText("&Reset");
        fill();
    }
    QFontComboBox *m_fonts;
    Chart *m_chart;
    QLineEdit *m_text, *m_code, *m_search;
    QPushButton *m_copy, *m_find;
    QWidget *m_more;
    QComboBox *m_blocks;
    QLabel *m_status;
    QList<char32_t> m_all, m_found;
};

int main(int argc, char **argv)
{
    App app(argc, argv, {"charmap", "Character Map", "Selects special characters and copies them to your document.", true});
    auto *w = new CharMap;
    QObject::connect(&app, &App::started, w, [w] { w->showNormal(), w->raise(), w->activateWindow(); });
    w->show();
    return app.exec();
}
#include "main.moc"
