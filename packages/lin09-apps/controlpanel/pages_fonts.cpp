// SPDX-License-Identifier: GPL-2.0-or-later
// "Fonts": a folder with a page of paper for every font, "Font settings", and how smooth text is
#include "fonts.h"
#include "look.h"
#include "pages.h"
#include "propertysheet.h"
#include <KConfigGroup>
#include <KSharedConfig>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFontDatabase>
#include <QKeyEvent>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

using namespace Lin09;

namespace
{
constexpr int Hidden = Qt::UserRole + 1, Count = Qt::UserRole + 2, Style = Qt::UserRole + 3;

/// One or more pages of paper with three letters in the font
class PaperDelegate : public QStyledItemDelegate
{
public:
    PaperDelegate(QObject *parent, int paper) : QStyledItemDelegate(parent), m_paper(paper) {}
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override { return {m_paper + 42, m_paper + 46}; }
    void paint(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i) const override
    {
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        Look::dark = isDark(o.widget);
        const bool on = o.state & QStyle::State_Selected, hot = o.state & QStyle::State_MouseOver;
        if (on || hot) {
            QLinearGradient g(o.rect.topLeft(), o.rect.bottomLeft());
            g.setColorAt(0, on ? QColor(0xdc, 0xeb, 0xfc, Look::dark ? 60 : 255) : QColor(0xf4, 0xf9, 0xff, Look::dark ? 30 : 255));
            g.setColorAt(1, on ? QColor(0xc1, 0xdb, 0xfc, Look::dark ? 70 : 255) : QColor(0xe6, 0xf1, 0xfd, Look::dark ? 40 : 255));
            p->setBrush(g);
            p->setPen(on ? Look::c(0x7da2ce) : Look::c(0xb8d6fb));
            p->drawRoundedRect(QRectF(o.rect).adjusted(1.5, 1.5, -1.5, -1.5), 3, 3);
        }
        const bool pale = i.data(Hidden).toBool(), many = i.data(Count).toInt() > 1;
        const QRectF paper(o.rect.x() + (o.rect.width() - m_paper) / 2., o.rect.y() + 6, m_paper, m_paper * .84);
        p->setOpacity(pale ? .42 : 1);
        for (int k = many ? 2 : 0; k >= 0; --k) {
            const auto r = paper.translated(k * -2.5, k * -2.5).adjusted(many ? 4 : 0, many ? 4 : 0, 0, 0);
            const qreal fold = m_paper * .17;
            QPainterPath s;
            s.moveTo(r.topLeft());
            s.lineTo(r.right() - fold, r.top()), s.lineTo(r.right(), r.top() + fold), s.lineTo(r.bottomRight()), s.lineTo(r.bottomLeft());
            s.closeSubpath();
            p->fillPath(s.translated(1, 1.4), QColor(0, 0, 0, 45));
            QLinearGradient g(r.topLeft(), r.bottomRight());
            g.setColorAt(0, Qt::white), g.setColorAt(1, QColor(0xe9, 0xec, 0xf0));
            p->setBrush(g);
            p->setPen(QPen(QColor(0xa3, 0xaa, 0xb3), 1));
            p->drawPath(s);
            QPainterPath corner;
            corner.moveTo(r.right() - fold, r.top()), corner.lineTo(r.right() - fold, r.top() + fold), corner.lineTo(r.right(), r.top() + fold), corner.closeSubpath();
            p->setBrush(QColor(0xdd, 0xe2, 0xe8));
            p->drawPath(corner);
            if (k)
                continue;
            QFont f = i.data(Style).toString().isEmpty() ? QFont(i.data(Qt::UserRole).toString()) : QFontDatabase::font(i.data(Qt::UserRole).toString(), i.data(Style).toString(), 10);
            f.setPixelSize(int(m_paper * .31));
            p->setFont(f);
            p->setPen(QColor(0x15, 0x15, 0x15));
            const auto text = i.data(Qt::ToolTipRole).toString().section('\n', 1, 1);
            while (QFontMetrics(f).horizontalAdvance(text) > r.width() - 6 && f.pixelSize() > 8)
                f.setPixelSize(f.pixelSize() - 1), p->setFont(f);
            p->setClipRect(r);
            p->drawText(r.adjusted(0, m_paper * .1, 0, 0), Qt::AlignCenter, text);
            p->setClipping(false);
        }
        p->setOpacity(pale ? .6 : 1);
        p->setFont(o.font);
        p->setPen(o.palette.color(QPalette::Text));
        const QRect below(o.rect.x() + 3, int(paper.bottom()) + 5, o.rect.width() - 6, o.rect.bottom() - int(paper.bottom()) - 5);
        // two lines, the second with dots when the name goes on
        const auto name = i.data(Qt::DisplayRole).toString();
        const auto words = name.split(' ');
        const QFontMetrics m(o.font);
        QString first;
        int n = 0;
        while (n < words.size() && m.horizontalAdvance(first + (n ? " " : "") + words[n]) <= below.width())
            first += (n ? " " : "") + words[n], ++n;
        if (!n)
            first = m.elidedText(words[n++], Qt::ElideRight, below.width());
        p->drawText(below, Qt::AlignHCenter | Qt::AlignTop, first);
        if (n < words.size())
            p->drawText(below.adjusted(0, m.height(), 0, 0), Qt::AlignHCenter | Qt::AlignTop, m.elidedText(words.mid(n).join(' '), Qt::ElideRight, below.width()));
        p->restore();
    }

private:
    int m_paper;
};

class FontsPage : public PageView
{
public:
    FontsPage(Panel *panel, const QString &family) : PageView(panel), m_family(family)
    {
        tabs = false;
        search = family.isEmpty() ? QStringLiteral("Search Fonts") : "Search " + family;
        left = {{"Font settings", "fonts/1"}, {"Get more fonts", "run:lin09-getprograms --search font"}, {"Adjust text smoothing", "fonts/1"}, {"Find a character", "run:lin09-charmap"}, {"Change font size", "display"}};
        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(0);
        auto *top = new QVBoxLayout;
        top->setContentsMargins(22, 16, 22, 12);
        top->setSpacing(6);
        top->addWidget(label(family.isEmpty() ? "Preview, delete, or show and hide the fonts installed on your computer" : "Font family details", 1.32, blue()));
        if (!family.isEmpty())
            top->addWidget(label("Preview, delete, or show and hide the individual fonts in this font family."));
        v->addLayout(top);
        auto *bar = new CommandBar;
        auto *menu = new QMenu(this);
        const auto action = [&](const QString &name, std::function<void()> f) {
            auto *a = new QAction(name, this);
            connect(a, &QAction::triggered, this, [f = std::move(f)] { f(); });
            menu->addAction(a);
            return a;
        };
        m_preview = action("&Preview", [this] { open(); });
        m_hide = action("&Hide", [this] { hideOrShow(); });
        m_delete = action("&Delete", [this] { remove(); });
        menu->addSeparator();
        action("&Install New Font...", [this] { install(); });
        bar->addMenu("Organize", menu);
        m_buttons = {bar->add(m_preview), bar->add(m_delete), bar->add(m_hide)};
        bar->addStretch();
        bar->addHelp("personalization");
        v->addWidget(bar);
        m_list = new QListWidget;
        m_list->setFrameShape(QFrame::NoFrame);
        m_list->setViewMode(QListView::IconMode);
        m_list->setMovement(QListView::Static);
        m_list->setResizeMode(QListView::Adjust);
        m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
        m_list->setSpacing(2);
        m_list->setUniformItemSizes(true);
        m_list->setMouseTracking(true);
        m_list->setItemDelegate(new PaperDelegate(m_list, family.isEmpty() ? 54 : 104));
        m_list->setContextMenuPolicy(Qt::CustomContextMenu);
        m_list->setAcceptDrops(true);
        v->addWidget(m_list, 1);
        m_details = new DetailsPane;
        v->addWidget(m_details);
        connect(m_list, &QListWidget::itemSelectionChanged, this, [this] { selected(); });
        connect(m_list, &QListWidget::itemActivated, this, [this] { open(); });
        connect(m_list, &QListWidget::customContextMenuRequested, this, [this](const QPoint &at) {
            QMenu m;
            if (m_list->itemAt(at)) {
                m.addAction(m_preview);
                m.setDefaultAction(m_preview);
                m.addSeparator();
                m.addAction(m_hide), m.addAction(m_delete);
            } else
                m.addAction("&Install New Font...", this, [this] { install(); });
            m.exec(m_list->viewport()->mapToGlobal(at));
        });
        setFocusProxy(m_list);
        fill();
    }
    void filter(const QString &words) override
    {
        for (int i = 0; i < m_list->count(); ++i)
            m_list->item(i)->setHidden(!m_list->item(i)->text().contains(words, Qt::CaseInsensitive));
    }

protected:
    void keyPressEvent(QKeyEvent *e) override
    {
        if (e->key() == Qt::Key_Delete)
            remove();
        else
            PageView::keyPressEvent(e);
    }

private:
    const FontFamily &family(const QListWidgetItem *i) const { return m_all[i->data(Qt::UserRole + 4).toInt()]; }
    void fill()
    {
        m_all = fontFamilies();
        m_list->clear();
        for (int k = 0; k < m_all.size(); ++k) {
            const auto &f = m_all[k];
            const auto add = [&](const QString &name, const QString &style, int count) {
                auto *i = new QListWidgetItem(name, m_list);
                i->setData(Qt::UserRole, f.name);
                i->setData(Hidden, f.hidden);
                i->setData(Count, count);
                i->setData(Style, style);
                i->setData(Qt::UserRole + 4, k);
                i->setToolTip(name + "\n" + fontSample(f.name));
            };
            if (m_family.isEmpty())
                add(f.faces.size() == 1 && f.faces[0].style != "Regular" ? f.faces[0].name : f.name, f.faces.size() == 1 ? f.faces[0].style : QString(), f.faces.size());
            else if (f.name == m_family)
                for (const auto &x : f.faces)
                    add(x.name.endsWith(x.style) ? x.name : x.name + " " + x.style, x.style, 1);
        }
        selected();
    }
    void selected()
    {
        const auto l = m_list->selectedItems();
        for (auto *b : m_buttons)
            b->setVisible(!l.isEmpty());
        for (auto *a : {m_preview, m_hide, m_delete})
            a->setEnabled(!l.isEmpty());
        if (l.isEmpty()) {
            m_details->show(icon("lin09-fonts").pixmap(QSize(48, 48), devicePixelRatio()), QString("%1 items").arg(m_list->count()), {}, {});
            return;
        }
        const auto &f = family(l.first());
        const bool one = l.first()->data(Count).toInt() < 2;
        m_preview->setText(one ? "&Preview" : "&Open");
        m_hide->setText(f.hidden ? "&Show" : "&Hide");
        QStringList styles;
        for (const auto &x : f.faces)
            styles << x.style;
        auto made = designedFor(f.name);
        if (made.size() > 6)
            made = made.mid(0, 6) << "...";
        QPixmap pic(QSize(48, 48) * devicePixelRatio());
        pic.setDevicePixelRatio(devicePixelRatio());
        pic.fill(Qt::transparent);
        {
            QPainter p(&pic);
            QStyleOptionViewItem o;
            o.initFrom(this);
            o.rect = {-18, -6, 84, 88};
            o.state = QStyle::State_None;
            PaperDelegate(nullptr, 44).paint(&p, o, m_list->indexFromItem(l.first()));
        }
        if (l.size() > 1)
            m_details->show(icon("lin09-fonts").pixmap(QSize(48, 48), devicePixelRatio()), QString("%1 items selected").arg(l.size()), {}, {});
        else
            m_details->show(pic, l.first()->text(), one ? QStringLiteral("Font file") : QString("Font family, %1 fonts").arg(f.faces.size()),
                            {{"Font style", m_family.isEmpty() ? styles.mid(0, 6).join("; ") + (styles.size() > 6 ? "; ..." : "") : l.first()->data(Style).toString()}, {"Show/hide", f.hidden ? "Hide" : "Show"}, {"Designed for", made.join("; ")}, {"File name", QFileInfo(f.faces[0].file).fileName()}});
    }
    void open()
    {
        const auto l = m_list->selectedItems();
        if (l.isEmpty())
            return;
        const auto &f = family(l.first());
        if (l.first()->data(Count).toInt() > 1)
            return m_panel->go("fonts/2?" + f.name);
        const auto style = l.first()->data(Style).toString();
        for (const auto &x : f.faces)
            if (style.isEmpty() || x.style == style)
                return void(run("lin09-fontviewer", {x.file, QString::number(x.number), f.name, x.style}));
    }
    void hideOrShow()
    {
        const auto l = m_list->selectedItems();
        if (l.isEmpty())
            return;
        const bool hide = !family(l.first()).hidden;
        QStringList names;
        for (auto *i : l)
            names << family(i).name;
        names.removeDuplicates();
        for (const auto &n : std::as_const(names))
            setFontHidden(n, hide);
        for (auto &f : m_all)
            if (names.contains(f.name))
                f.hidden = hide;
        for (int i = 0; i < m_list->count(); ++i)
            m_list->item(i)->setData(Hidden, family(m_list->item(i)).hidden);
        selected();
    }
    void remove()
    {
        const auto l = m_list->selectedItems();
        if (l.isEmpty())
            return;
        QStringList files, names;
        for (auto *i : l) {
            const auto &f = family(i);
            for (const auto &x : f.faces)
                if (i->data(Style).toString().isEmpty() || x.style == i->data(Style).toString()) {
                    if (!isOwnFont(x.file))
                        return error(this, "Fonts", QString("%1 is a protected system font and cannot be deleted").arg(i->text().toHtmlEscaped()), "Other users and programs of this computer need it. If you don't want to see it in lists of fonts, click Hide.");
                    if (!files.contains(x.file))
                        files << x.file;
                }
            names << i->text();
        }
        if (ask(this, "Delete Font", names.size() == 1 ? QString("Are you sure you want to delete the font %1 permanently?").arg(names.first().toHtmlEscaped()) : QString("Are you sure you want to delete these %1 fonts permanently?").arg(names.size()),
                "Programs can no longer use it. Text that was written with it is shown in another font.", {"&Yes", "&No"}, 1, icon("dialog-warning")) != 0)
            return;
        for (const auto &f : std::as_const(files))
            if (QFile x(f); !x.remove())
                error(this, "Fonts", "The font could not be deleted", x.errorString().toHtmlEscaped());
        output("fc-cache", {}, 20000);
        fill();
    }
    void install()
    {
        const auto l = QFileDialog::getOpenFileNames(this, "Install New Font", QStandardPaths::writableLocation(QStandardPaths::DownloadLocation), "Fonts (*.ttf *.otf *.ttc *.otc *.pfb)");
        for (const auto &f : l)
            if (const auto e = installFont(f); !e.isEmpty())
                error(this, "Fonts", QString("%1 could not be installed").arg(QFileInfo(f).fileName().toHtmlEscaped()), e.toHtmlEscaped());
        if (!l.isEmpty())
            fill();
    }

    QString m_family;
    QList<FontFamily> m_all;
    QListWidget *m_list;
    DetailsPane *m_details;
    QAction *m_preview, *m_hide, *m_delete;
    QList<QToolButton *> m_buttons;
};
}

PageView *fontsPage(Panel *panel, const QString &) { return new FontsPage(panel, {}); }
PageView *fontFamilyPage(Panel *panel, const QString &family) { return new FontsPage(panel, family); }

// ---------------------------------------------------------------- Font settings

PageView *fontSettingsPage(Panel *panel, const QString &)
{
    auto *s = new Sheet(panel, "Font settings");
    s->pane = false;
    s->body()->setContentsMargins(60, 20, 60, 14);
    const auto conf = KSharedConfig::openConfig("kdeglobals");
    conf->reparseConfiguration();
    const auto g = conf->group("General");
    auto *foot = static_cast<QHBoxLayout *>(s->foot()->layout());
    foot->addStretch(1);
    auto *ok = new QPushButton("OK"), *cancel = new QPushButton("Cancel");
    ok->setMinimumWidth(84), cancel->setMinimumWidth(84);
    ok->setEnabled(false);
    foot->addWidget(ok), foot->addWidget(cancel);
    const auto touched = [ok] { ok->setEnabled(true); };

    s->section("Show and hide fonts (These settings might not apply to all of your programs)");
    auto *v = new QVBoxLayout;
    v->setContentsMargins(16, 0, 0, 6);
    v->setSpacing(7);
    v->addWidget(label("Lin09 can hide fonts that are not designed for your language settings. If you choose this option, only fonts that are designed for your language settings will be listed in the programs of Lin09."));
    auto *foreign = PropertySheet::check(v, "&Hide fonts based on language settings", hidesForeignFonts(), 14);
    PropertySheet::row(v, {PropertySheet::button("&Restore default font settings", [=] { restoreFonts(), foreign->setChecked(true); }), nullptr}, 14);
    s->add(v);

    s->section("Fonts of windows");
    auto *f = new QGridLayout;
    f->setContentsMargins(16, 0, 0, 6);
    f->setHorizontalSpacing(12);
    f->setColumnStretch(3, 1);
    struct Use {
        const char *name, *group, *key;
        bool fixed;
    };
    static const Use uses[] = {{"&Windows, menus and buttons:", "General", "font", false}, {"&Title bars:", "WM", "activeFont", false}, {"Text of the same width &everywhere:", "General", "fixed", true}};
    struct Row {
        QFontComboBox *name;
        QSpinBox *size;
        QFont was;
    };
    const auto rows = std::make_shared<QList<Row>>();
    int n = 0;
    for (const auto &u : uses) {
        QFont now = u.fixed ? QFontDatabase::systemFont(QFontDatabase::FixedFont) : QApplication::font();
        now = conf->group(u.group).readEntry(u.key, now);
        auto *name = new FontBox;
        if (u.fixed)
            name->setFontFilters(QFontComboBox::MonospacedFonts);
        name->setCurrentFont(now);
        name->setEditable(false);
        name->setMinimumWidth(220);
        auto *size = new QSpinBox;
        size->setRange(6, 32);
        size->setMinimumWidth(56);
        size->setValue(now.pointSize());
        f->addWidget(PropertySheet::caption(u.name, name), n, 0);
        f->addWidget(name, n, 1), f->addWidget(size, n++, 2);
        QObject::connect(name, &QFontComboBox::currentFontChanged, s, touched);
        QObject::connect(size, &QSpinBox::valueChanged, s, touched);
        *rows << Row{name, size, now};
    }
    s->add(f);

    s->section("Text smoothing");
    v = new QVBoxLayout;
    v->setContentsMargins(16, 0, 0, 6);
    v->setSpacing(7);
    auto *smooth = PropertySheet::check(v, "&Smooth edges of screen fonts", g.readEntry("XftAntialias", true));
    auto *order = new QComboBox;
    for (const auto &[id, name] : {std::pair{"rgb", "Red, green, blue (most flat screens)"}, {"bgr", "Blue, green, red"}, {"vrgb", "Red above blue"}, {"vbgr", "Blue above red"}, {"none", "Off (gray edges only)"}})
        order->addItem(name, id);
    order->setCurrentIndex(qMax(0, order->findData(g.readEntry("XftSubPixel", "rgb"))));
    auto *hint = new QComboBox;
    for (const auto &[id, name] : {std::pair{"hintnone", "None: true to the shape"}, {"hintslight", "Slight"}, {"hintmedium", "Medium"}, {"hintfull", "Full: sharpest lines"}})
        hint->addItem(name, id);
    hint->setCurrentIndex(qMax(0, hint->findData(g.readEntry("XftHintStyle", "hintslight"))));
    auto *t = new QGridLayout;
    t->setContentsMargins(22, 0, 0, 0);
    t->setColumnStretch(2, 1);
    t->addWidget(PropertySheet::caption("Uses the &colors of the screen's dots:", order), 0, 0), t->addWidget(order, 0, 1);
    t->addWidget(PropertySheet::caption("&Letters follow the dots of the screen:", hint), 1, 0), t->addWidget(hint, 1, 1);
    v->addLayout(t);
    v->addWidget(label("Programs that are open use a change after their next start."));
    s->add(v);
    s->stretch();
    const auto enable = [=] { order->setEnabled(smooth->isChecked()), hint->setEnabled(smooth->isChecked()); };
    enable();
    QObject::connect(smooth, &QCheckBox::toggled, s, [=] { enable(), touched(); });
    QObject::connect(foreign, &QCheckBox::toggled, s, touched);
    for (auto *b : {order, hint})
        QObject::connect(b, &QComboBox::activated, s, touched);
    QObject::connect(cancel, &QPushButton::clicked, s, [panel] { panel->go("fonts"); });
    QObject::connect(ok, &QPushButton::clicked, s, [=] {
        setHidesForeignFonts(foreign->isChecked());
        auto g = conf->group("General");
        bool fonts = false;
        for (int i = 0; i < rows->size(); ++i) {
            const auto &r = rows->at(i);
            if (r.name->currentFont().family() == r.was.family() && r.size->value() == r.was.pointSize())
                continue;
            QFont x = r.was;
            x.setFamilies({r.name->currentFont().family()});
            x.setPointSize(r.size->value());
            conf->group(uses[i].group).writeEntry(uses[i].key, x, KConfig::Notify);
            if (i == 0) {
                for (const char *also : {"menuFont", "toolBarFont"})
                    g.writeEntry(also, x, KConfig::Notify);
                x.setPointSize(qMax(6, r.size->value() - 1));
                g.writeEntry("smallestReadableFont", x, KConfig::Notify);
            }
            fonts = true;
        }
        const auto subpixel = order->currentData().toString();
        const bool edges = g.readEntry("XftAntialias", true) != smooth->isChecked() || g.readEntry("XftSubPixel", "rgb") != subpixel || g.readEntry("XftHintStyle", "hintslight") != hint->currentData().toString();
        if (edges) {
            g.writeEntry("XftAntialias", smooth->isChecked());
            g.writeEntry("XftSubPixel", subpixel);
            g.writeEntry("XftHintStyle", hint->currentData().toString());
            // programs that don't belong to the desktop read it here
            const auto dir = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/fontconfig/conf.d";
            QDir().mkpath(dir);
            QFile x(dir + "/60-lin09-smoothing.conf");
            if (x.open(QIODevice::WriteOnly))
                x.write(QString("<?xml version=\"1.0\"?>\n<!DOCTYPE fontconfig SYSTEM \"urn:fontconfig:fonts.dtd\">\n<!-- written by the Control Panel, Fonts, Font settings -->\n<fontconfig>\n  <match target=\"font\">\n"
                                "    <edit name=\"antialias\" mode=\"assign\"><bool>%1</bool></edit>\n    <edit name=\"rgba\" mode=\"assign\"><const>%2</const></edit>\n    <edit name=\"hinting\" mode=\"assign\"><bool>%3</bool></edit>\n"
                                "    <edit name=\"hintstyle\" mode=\"assign\"><const>%4</const></edit>\n  </match>\n</fontconfig>\n")
                            .arg(smooth->isChecked() ? "true" : "false", subpixel, hint->currentData() == "hintnone" ? "false" : "true", hint->currentData().toString()).toUtf8());
        }
        conf->syncNow();
        if (fonts || edges)
            QDBusConnection::sessionBus().send([] {
                auto m = QDBusMessage::createSignal("/KDEPlatformTheme", "org.kde.KDEPlatformTheme", "refreshFonts");
                return m;
            }());
        panel->go("fonts");
    });
    return s;
}
