// SPDX-License-Identifier: GPL-2.0-or-later
#include "fonts.h"
#include "dialogs.h"
#include "propertysheet.h"
#include "system.h"
#include <KConfigGroup>
#include <KSharedConfig>
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QRawFont>
#include <QStandardPaths>
#include <QStringListModel>
#include <QTimer>
#include <algorithm>

namespace Lin09
{
static KConfigGroup settings()
{
    const auto c = KSharedConfig::openConfig("lin09fontsrc", KConfig::SimpleConfig);
    c->reparseConfiguration();
    return KConfigGroup(c, "Fonts");
}

/// The writing of the user's language
static QFontDatabase::WritingSystem ownWriting()
{
    using F = QFontDatabase;
    switch (QLocale::system().script()) {
    case QLocale::GreekScript: return F::Greek;
    case QLocale::CyrillicScript: return F::Cyrillic;
    case QLocale::ArmenianScript: return F::Armenian;
    case QLocale::HebrewScript: return F::Hebrew;
    case QLocale::ArabicScript: return F::Arabic;
    case QLocale::DevanagariScript: return F::Devanagari;
    case QLocale::BengaliScript: return F::Bengali;
    case QLocale::TamilScript: return F::Tamil;
    case QLocale::ThaiScript: return F::Thai;
    case QLocale::GeorgianScript: return F::Georgian;
    case QLocale::SimplifiedHanScript: return F::SimplifiedChinese;
    case QLocale::TraditionalHanScript: return F::TraditionalChinese;
    case QLocale::JapaneseScript: return F::Japanese;
    case QLocale::KoreanScript: return F::Korean;
    default: return F::Latin;
    }
}

/// The first letters of a font for a script that Qt has no name for, such as the Ethiopic one. Fonts with symbols have none.
static QString ownLetters(const QString &family)
{
    static QHash<QString, QString> known;
    if (const auto i = known.constFind(family); i != known.cend())
        return *i;
    const auto font = QRawFont::fromFont(QFont(family));
    QString s;
    for (char16_t c = 0x530; c < 0xd800 && s.size() < 3; ++c) // after the Greek and Cyrillic letters, which fonts with symbols have too
        if (QChar(c).isLetter() && font.supportsCharacter(QChar(c)))
            s += QChar(c);
    return *known.insert(family, s);
}

static bool isForeign(const QString &family)
{
    static const auto own = ownWriting();
    const auto all = QFontDatabase::writingSystems(family);
    if (all.isEmpty() || all.contains(QFontDatabase::Symbol))
        return !ownLetters(family).isEmpty();
    static const bool eastern = QList{QFontDatabase::SimplifiedChinese, QFontDatabase::TraditionalChinese, QFontDatabase::Japanese, QFontDatabase::Korean}.contains(own);
    return !all.contains(own) || (family.contains("CJK") && !eastern); // these have Latin letters too, but are not made for them
}

bool hidesForeignFonts() { return settings().readEntry("HideForeign", true); }
void setHidesForeignFonts(bool on)
{
    auto g = settings();
    g.writeEntry("HideForeign", on);
    g.config()->syncNow();
}
bool isFontHidden(const QString &family)
{
    const auto g = settings();
    if (g.readEntry("Hidden", QStringList()).contains(family))
        return true;
    return g.readEntry("HideForeign", true) && !g.readEntry("Shown", QStringList()).contains(family) && isForeign(family);
}
void setFontHidden(const QString &family, bool hidden)
{
    auto g = settings();
    auto off = g.readEntry("Hidden", QStringList()), on = g.readEntry("Shown", QStringList());
    off.removeAll(family), on.removeAll(family);
    (hidden ? off : on) << family;
    g.writeEntry("Hidden", off), g.writeEntry("Shown", on);
    g.config()->syncNow();
}
void restoreFonts()
{
    auto g = settings();
    g.deleteGroup();
    g.config()->syncNow();
}

QList<FontFamily> fontFamilies()
{
    QMap<QString, FontFamily> all;
    const auto text = output("fc-list", {"--format", "%{family[0]}\t%{style[0]}\t%{fullname[0]}\t%{index}\t%{file}\n"}, 15000);
    for (const auto &line : text.split('\n', Qt::SkipEmptyParts)) {
        const auto p = line.split('\t');
        if (p.size() < 5 || p[0].startsWith('.'))
            continue;
        auto &f = all[p[0].toLower()];
        f.name = p[0];
        FontFace x{p[4], p[1].isEmpty() ? QStringLiteral("Regular") : p[1], p[2], p[3].toInt()};
        if (x.name.isEmpty())
            x.name = f.name + " " + x.style;
        if (std::none_of(f.faces.begin(), f.faces.end(), [&x](const FontFace &o) { return o.style == x.style; }))
            f.faces << x;
    }
    QList<FontFamily> l;
    const auto g = settings();
    const auto off = g.readEntry("Hidden", QStringList()), on = g.readEntry("Shown", QStringList());
    const bool foreign = g.readEntry("HideForeign", true);
    for (auto &f : all) {
        f.hidden = off.contains(f.name) || (foreign && !on.contains(f.name) && isForeign(f.name));
        std::sort(f.faces.begin(), f.faces.end(), [](const FontFace &a, const FontFace &b) { return a.name < b.name; });
        l << f;
    }
    return l;
}

QString fontSample(const QString &family)
{
    const auto all = QFontDatabase::writingSystems(family);
    if (all.contains(QFontDatabase::Latin) && !family.contains("CJK"))
        return "Abg";
    for (const auto w : {QFontDatabase::Japanese, QFontDatabase::Korean, QFontDatabase::TraditionalChinese, QFontDatabase::SimplifiedChinese})
        if (all.contains(w) && (!family.contains("CJK") || family.contains(w == QFontDatabase::Japanese ? "JP" : w == QFontDatabase::Korean ? "KR" : w == QFontDatabase::SimplifiedChinese ? "SC" : "TC")))
            return w == QFontDatabase::Japanese ? QStringLiteral("あア亜") : w == QFontDatabase::Korean ? QStringLiteral("한글") : w == QFontDatabase::SimplifiedChinese ? QStringLiteral("汉字") : QStringLiteral("漢字");
    if (family.contains("CJK"))
        return "漢字";
    for (const auto w : all)
        if (const auto s = QFontDatabase::writingSystemSample(w); w != QFontDatabase::Symbol && !s.isEmpty())
            return s.left(3);
    if (family.contains("Emoji"))
        return QStringLiteral("\U0001F600");
    const auto own = ownLetters(family);
    return own.isEmpty() ? QStringLiteral("\u2605\u2660\u266b") : own;
}

QStringList designedFor(const QString &family)
{
    QStringList l;
    for (const auto w : QFontDatabase::writingSystems(family))
        if (w != QFontDatabase::Any)
            l << QFontDatabase::writingSystemName(w);
    return l;
}

static QString ownFolder() { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/fonts"; }
bool isOwnFont(const QString &file) { return file.startsWith(QDir::homePath() + "/"); }

QString installFont(const QString &file)
{
    const auto to = ownFolder() + "/" + QFileInfo(file).fileName();
    if (!QDir().mkpath(ownFolder()))
        return "The folder " + ownFolder() + " could not be made.";
    if (QFile::exists(to))
        QFile::remove(to);
    QFile f(file);
    if (!f.copy(to))
        return f.errorString();
    QFile::setPermissions(to, QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);
    output("fc-cache", {ownFolder()}, 20000);
    return {};
}

FontBox::FontBox(QWidget *parent) : QFontComboBox(parent)
{
    const auto filter = [this] {
        auto *m = qobject_cast<QStringListModel *>(model());
        if (!m)
            return;
        const auto now = currentText();
        QStringList l;
        for (const auto &f : m->stringList())
            if (f == now || !isFontHidden(f))
                l << f;
        if (l.size() != m->rowCount()) {
            const QSignalBlocker b(this);
            m->setStringList(l);
            setCurrentIndex(l.indexOf(now));
            setEditText(now);
        }
    };
    filter();
    connect(qGuiApp, &QGuiApplication::fontDatabaseChanged, this, [this, filter] { QTimer::singleShot(0, this, filter); });
}

namespace
{
/// A line to type into with a list below: what is typed is looked up, what is clicked is written above
class Picker : public QVBoxLayout
{
public:
    Picker(const QString &title, int width, const std::function<void()> &changed) : m_changed(changed)
    {
        setSpacing(0);
        edit = new QLineEdit;
        list = new QListWidget;
        list->setFixedHeight(136);
        edit->setFixedWidth(width), list->setFixedWidth(width);
        addWidget(PropertySheet::caption(title, edit)), addSpacing(3), addWidget(edit), addWidget(list);
        list->setFocusPolicy(Qt::ClickFocus);
        QObject::connect(list, &QListWidget::currentItemChanged, list, [this](QListWidgetItem *i) {
            if (i && !m_typing)
                edit->setText(i->text());
            m_changed();
        });
        QObject::connect(edit, &QLineEdit::textEdited, list, [this](const QString &t) {
            m_typing = true;
            const auto exact = list->findItems(t, Qt::MatchFixedString), near = list->findItems(t, Qt::MatchStartsWith);
            if (!exact.isEmpty())
                list->setCurrentItem(exact.first());
            else if (!t.isEmpty() && !near.isEmpty())
                list->setCurrentItem(near.first());
            m_typing = false;
            m_changed();
        });
    }
    void choose(const QString &text)
    {
        const auto l = list->findItems(text, Qt::MatchFixedString);
        list->setCurrentItem(l.isEmpty() ? list->item(0) : l.first());
        if (list->currentItem())
            list->scrollToItem(list->currentItem(), QAbstractItemView::PositionAtTop);
    }
    QString text() const { return list->currentItem() ? list->currentItem()->text() : QString(); }
    QLineEdit *edit;
    QListWidget *list;

private:
    std::function<void()> m_changed;
    bool m_typing = false;
};
}

bool chooseFont(QWidget *parent, QFont &font)
{
    Dialog d(parent, "Font");
    auto *h = new QHBoxLayout;
    h->setSpacing(14);
    Picker *name = nullptr, *style = nullptr, *size = nullptr;
    auto *sample = new QLabel("AaBbYyZz");
    bool ready = false;
    const auto show = [&] {
        if (!ready)
            return;
        auto f = QFontDatabase::font(name->text(), style->text(), 10);
        const double pt = size->edit->text().replace(',', '.').toDouble();
        f.setPointSizeF(qBound(1., pt > 0 ? pt : 10., 400.));
        sample->setFont(f);
    };
    const auto styles = [&] {
        if (!ready)
            return;
        ready = false;
        const auto was = style->text();
        style->list->clear();
        for (const auto &s : QFontDatabase::styles(name->text())) {
            auto *i = new QListWidgetItem(s, style->list);
            auto f = QFontDatabase::font(name->text(), s, 9);
            i->setFont(f);
        }
        style->choose(was);
        style->edit->setText(style->text());
        ready = true;
        show();
    };
    name = new Picker("&Font:", 220, styles), style = new Picker("Font st&yle:", 150, show), size = new Picker("&Size:", 70, show);
    h->addLayout(name), h->addLayout(style), h->addLayout(size);
    d.body()->addLayout(h);
    const auto fill = [&](bool all) {
        ready = false;
        name->list->clear();
        for (const auto &f : QFontDatabase::families())
            if (!QFontDatabase::isPrivateFamily(f) && (all || f == font.family() || !isFontHidden(f)))
                new QListWidgetItem(f, name->list);
        name->choose(QFontInfo(font).family());
        name->edit->setText(name->text());
        ready = true;
        styles();
    };
    for (const int s : {8, 9, 10, 11, 12, 14, 16, 18, 20, 22, 24, 26, 28, 36, 48, 72})
        new QListWidgetItem(QString::number(s), size->list);
    auto *lower = new QHBoxLayout;
    auto *left = new QVBoxLayout;
    auto *more = new Link("Show more fonts", nullptr, [&] { fill(true); });
    more->wrap = false;
    left->addStretch(1), left->addWidget(more);
    lower->addLayout(left), lower->addStretch(1);
    auto *right = new QVBoxLayout;
    auto *box = PropertySheet::box(right, "Sample");
    sample->setAlignment(Qt::AlignCenter);
    sample->setFixedSize(210, 64);
    box->addWidget(sample);
    lower->addLayout(right);
    d.body()->addSpacing(6), d.body()->addLayout(lower);
    fill(isFontHidden(font.family()));
    ready = false;
    style->choose(font.styleName().isEmpty() ? QFontDatabase::styleString(font) : font.styleName());
    size->choose(QString::number(qRound(font.pointSizeF())));
    size->edit->setText(QString::number(font.pointSizeF()));
    ready = true;
    show();
    d.addButton("OK", true);
    d.addButton("Cancel");
    name->edit->setFocus(), name->edit->selectAll();
    if (d.choose() != 0)
        return false;
    font = sample->font();
    return true;
}
}
