// SPDX-License-Identifier: GPL-2.0-or-later
// "Keyboard Properties" and "Text Services and Input Languages"
#include "look.h"
#include "sheets.h"
#include "system.h"
#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QGroupBox>
#include <QHeaderView>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QRadioButton>
#include <QSlider>
#include <QTimer>
#include <QTreeWidget>
#include <QXmlStreamReader>
#include <algorithm>
#include <xkbcommon/xkbcommon.h>

using namespace Lin09;

// ---------------------------------------------------------------- Keyboard Properties

QDialog *keyboardProperties()
{
    auto *d = new PropertySheet(nullptr, "Keyboard Properties", icon("input-keyboard"));
    const Settings keys("kcminputrc", "Keyboard"), kde("kdeglobals", "KDE");
    const int delayWas = keys.get("RepeatDelay", 600), blinkWas = kde.get("CursorBlinkRate", 1000);
    const double rateWas = keys.get("RepeatRate", 25.0);
    const auto saved = std::make_shared<std::pair<int, double>>(delayWas, rateWas);

    QCheckBox *numbers;
    QSlider *delay, *rate, *blink;
    auto *v = d->page("Speed");
    auto *b = PropertySheet::box(v, "Character repeat");
    delay = PropertySheet::slider(b, "Repeat &delay:", "Long", "Short", 0, 8, qBound(0, (1000 - delayWas) / 100, 8));
    rate = PropertySheet::slider(b, "&Repeat rate:", "Slow", "Fast", 2, 40, qRound(rateWas));
    b->addSpacing(4);
    auto *test = new QLineEdit;
    b->addWidget(PropertySheet::caption("Click here and hold down a key to &test repeat rate:", test));
    test->setProperty("quiet", true);
    test->setMaximumWidth(240);
    b->addWidget(test);
    // the new speed counts at once, so that it can be tested; "Cancel" takes it back
    const auto use = [](int delay, double rate) {
        Settings k("kcminputrc", "Keyboard");
        k.set("RepeatDelay", delay);
        k.set("RepeatRate", rate);
    };
    const auto now = [=] { use(1000 - delay->value() * 100, rate->value()); };
    QObject::connect(delay, &QSlider::valueChanged, d, now);
    QObject::connect(rate, &QSlider::valueChanged, d, now);
    QObject::connect(d, &QDialog::rejected, d, [=] {
        const Settings k("kcminputrc", "Keyboard");
        if (k.get("RepeatDelay", 600) != saved->first || k.get("RepeatRate", 25.0) != saved->second)
            use(saved->first, saved->second);
    });

    b = PropertySheet::box(v, "Cursor blink rate");
    auto *h = new QHBoxLayout;
    auto *cursor = new QFrame;
    cursor->setFixedSize(2, 18);
    cursor->setStyleSheet("background: palette(text)");
    auto *space = new QWidget;
    space->setFixedSize(26, 22);
    cursor->setParent(space);
    cursor->move(12, 2);
    h->addWidget(space);
    auto *right = new QVBoxLayout;
    blink = PropertySheet::slider(right, {}, "None", "Fast", 0, 10, blinkWas > 0 ? qBound(1, (2200 - blinkWas) / 200, 10) : 0);
    blink->setAccessibleName("Cursor blink rate");
    h->addLayout(right, 1);
    b->addLayout(h);
    auto *timer = new QTimer(d);
    QObject::connect(timer, &QTimer::timeout, cursor, [cursor] { cursor->setVisible(!cursor->isVisible()); });
    const auto tick = [=] { blink->value() ? timer->start((2200 - blink->value() * 200) / 2) : (timer->stop(), cursor->show()); };
    QObject::connect(blink, &QSlider::valueChanged, d, tick);
    tick();

    b = PropertySheet::box(v, "Number pad");
    numbers = PropertySheet::check(b, "Turn &Num Lock on when I sign in", keys.get("NumLock", 2) == 0);
    v->addStretch(1);
    PropertySheet::row(v, {new Link("Change keyboards or other input languages", nullptr, [] { run("lin09-properties", {"input"}); }), nullptr});
    d->whenSaved([=] {
        Settings("kdeglobals", "KDE").set("CursorBlinkRate", blink->value() ? 2200 - blink->value() * 200 : 0);
        Settings k("kcminputrc", "Keyboard");
        k.set("NumLock", numbers->isChecked() ? 0 : 1); // KWin's numbers: 0 on, 1 off, 2 as it was
        *saved = {k.get("RepeatDelay", 600), k.get("RepeatRate", 25.0)};
        return true;
    });

    d->addPage("Hardware", hardwarePage({"keyboard"}));
    d->resize(430, 490);
    return d;
}

// ---------------------------------------------------------------- the layouts of xkb

namespace
{
struct Layout {
    QString name, variant, text, code;
    bool operator==(const Layout &o) const { return name == o.name && variant == o.variant; }
};

/// All keyboards of the world, those of one language after the other. The first of a group is the usual one.
const QList<QList<Layout>> &allLayouts()
{
    static const auto all = [] {
        QList<QList<Layout>> l;
        QFile f("/usr/share/X11/xkb/rules/evdev.xml");
        if (!f.open(QIODevice::ReadOnly))
            return l;
        QXmlStreamReader x(&f);
        bool layouts = false, variant = false;
        Layout now;
        while (!x.atEnd()) {
            x.readNext();
            const auto n = x.name();
            if (x.isStartElement()) {
                if (n == QLatin1String("layoutList"))
                    layouts = true;
                else if (n == QLatin1String("variant"))
                    variant = true, now.variant.clear();
                else if (n == QLatin1String("layout"))
                    variant = false, now = {};
                else if (layouts && n == QLatin1String("name"))
                    (variant ? now.variant : now.name) = x.readElementText();
                else if (layouts && n == QLatin1String("shortDescription")) {
                    if (const auto t = x.readElementText(); !variant)
                        now.code = t.toUpper();
                } else if (layouts && n == QLatin1String("description"))
                    now.text = x.readElementText();
            } else if (x.isEndElement()) {
                if (n == QLatin1String("layoutList"))
                    break;
                if (layouts && n == QLatin1String("configItem")) {
                    if (!variant)
                        l << QList<Layout>{};
                    if (!l.isEmpty())
                        l.last() << now;
                }
            }
        }
        std::sort(l.begin(), l.end(), [](const auto &a, const auto &b) { return a.first().text.localeAwareCompare(b.first().text) < 0; });
        return l;
    }();
    return all;
}

Layout find(const QString &name, const QString &variant)
{
    for (const auto &g : allLayouts())
        for (const auto &l : g)
            if (l.name == name && l.variant == variant)
                return l;
    return {name, variant, name + (variant.isEmpty() ? QString() : " (" + variant + ")"), name.left(2).toUpper()};
}

/// The keys with their letters
class KeyboardPicture : public QWidget
{
public:
    explicit KeyboardPicture(const Layout &l)
    {
        setFixedSize(15 * 40 + 1, 5 * 40 + 1);
        auto *context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
        const auto name = l.name.toUtf8(), variant = l.variant.toUtf8();
        const xkb_rule_names names{"evdev", "pc105", name.constData(), variant.constData(), ""};
        auto *map = context ? xkb_keymap_new_from_names(context, &names, XKB_KEYMAP_COMPILE_NO_FLAGS) : nullptr;
        if (map) {
            static const QList<QList<int>> rows{{49, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21}, {24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35}, {38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 51}, {94, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61}};
            static const qreal starts[] = {0, 1.5, 1.75, 1.25};
            for (int r = 0; r < rows.size(); ++r)
                for (int i = 0; i < rows[r].size(); ++i) {
                    Key k;
                    k.rect = QRectF((starts[r] + i) * 40, r * 40, 40, 40);
                    const auto key = xkb_keycode_t(rows[r][i]);
                    const auto levels = xkb_keymap_num_levels_for_key(map, key, 0);
                    for (int level = 0; level < 3; ++level) {
                        const xkb_keysym_t *syms = nullptr;
                        if (level < int(levels) && xkb_keymap_key_get_syms_by_level(map, key, 0, level, &syms) == 1)
                            k.text[level] = sign(syms[0]);
                    }
                    m_keys << k;
                }
            const auto wide = [&](qreal x, int row, qreal w, const QString &t) { m_keys << Key{QRectF(x * 40, row * 40, w * 40, 40), {{}, {}, {}}, t}; };
            wide(13, 0, 2, "Backspace"), wide(0, 1, 1.5, "Tab"), wide(13.5, 1, 1.5, "Enter"), wide(0, 2, 1.75, "Caps Lock"), wide(13.75, 2, 1.25, ""), wide(0, 3, 1.25, "Shift"), wide(12.25, 3, 2.75, "Shift");
            wide(0, 4, 1.5, "Ctrl"), wide(1.5, 4, 1.25, "Lin09"), wide(2.75, 4, 1.25, "Alt"), wide(4, 4, 6, ""), wide(10, 4, 1.25, "Alt Gr"), wide(11.25, 4, 1.25, "Lin09"), wide(12.5, 4, 1, "Menu"), wide(13.5, 4, 1.5, "Ctrl");
            xkb_keymap_unref(map);
        }
        if (context)
            xkb_context_unref(context);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        for (const auto &k : std::as_const(m_keys)) {
            const auto r = k.rect.adjusted(1.5, 1.5, -1.5, -1.5);
            QLinearGradient g(r.topLeft(), r.bottomLeft());
            g.setColorAt(0, Look::c(0xffffff)), g.setColorAt(1, Look::c(0xe4e9f0));
            p.setBrush(g);
            p.setPen(Look::c(0x9aa5b4));
            p.drawRoundedRect(r, 3, 3);
            const auto t = r.adjusted(5, 2, -5, -2);
            p.setPen(palette().text().color());
            if (!k.name.isNull()) {
                p.setFont(big(.82));
                p.drawText(t, Qt::AlignVCenter | Qt::AlignLeft, k.name);
                continue;
            }
            p.setFont(font());
            if (k.text[1].toLower() == k.text[0] && k.text[0].size() == 1) { // one letter is enough
                p.drawText(t, Qt::AlignTop | Qt::AlignLeft, k.text[1]);
            } else {
                p.drawText(t, Qt::AlignBottom | Qt::AlignLeft, k.text[0]);
                p.drawText(t, Qt::AlignTop | Qt::AlignLeft, k.text[1]);
            }
            if (k.text[2] != k.text[0]) {
                p.setPen(linkBlue());
                p.drawText(t, Qt::AlignBottom | Qt::AlignRight, k.text[2]);
            }
        }
    }

private:
    struct Key {
        QRectF rect;
        QString text[3]; ///< alone, with Shift, with Alt Gr
        QString name;
    };
    static QString sign(xkb_keysym_t s)
    {
        static const QHash<QString, QString> dead{{"dead_grave", "`"}, {"dead_acute", "´"}, {"dead_circumflex", "^"}, {"dead_tilde", "~"}, {"dead_diaeresis", "¨"}, {"dead_caron", "ˇ"}, {"dead_breve", "˘"}, {"dead_abovering", "°"}, {"dead_ogonek", "˛"}, {"dead_abovedot", "˙"}, {"dead_doubleacute", "˝"}, {"dead_cedilla", "¸"}, {"dead_macron", "¯"}, {"dead_belowdot", "."}};
        char t[64] = "";
        xkb_keysym_to_utf8(s, t, sizeof t);
        if (uchar(t[0]) > 32 && uchar(t[0]) != 127)
            return QString::fromUtf8(t);
        xkb_keysym_get_name(s, t, sizeof t);
        return dead.value(t);
    }
    QList<Key> m_keys;
};

void showLayout(QWidget *parent, const Layout &l)
{
    Dialog d(parent, l.text);
    d.body()->addWidget(new KeyboardPicture(l));
    d.body()->addWidget(label("A blue sign needs the Alt Gr key at the right of the space bar.", .92, Look::c(0x6d6d6d)));
    d.addButton("Close", true);
    d.choose();
}

/// "Add Input language"
QList<Layout> chooseLayouts(QWidget *parent, const QList<Layout> &there)
{
    Dialog d(parent, "Add Input language");
    d.body()->addWidget(label("Select the language to add using the checkboxes below."));
    auto *filter = new SearchBox("Search languages");
    d.body()->addWidget(filter);
    auto *tree = new QTreeWidget;
    tree->setHeaderHidden(true);
    tree->setMinimumSize(400, 330);
    const auto &all = allLayouts();
    for (int g = 0; g < all.size(); ++g) {
        auto *top = new QTreeWidgetItem(tree, {all[g].first().text});
        auto *keyboard = new QTreeWidgetItem(top, {"Keyboard"});
        for (int i = 0; i < all[g].size(); ++i) {
            auto *x = new QTreeWidgetItem(keyboard, {all[g][i].text});
            x->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
            const bool has = there.contains(all[g][i]);
            x->setCheckState(0, has ? Qt::Checked : Qt::Unchecked);
            x->setDisabled(has);
            x->setData(0, Qt::UserRole, QPoint(g, i));
        }
        keyboard->setExpanded(true);
    }
    d.body()->addWidget(tree, 1);
    QObject::connect(filter, &QLineEdit::textChanged, tree, [tree](const QString &t) {
        for (int i = 0; i < tree->topLevelItemCount(); ++i) {
            auto *top = tree->topLevelItem(i), *keyboard = top->child(0);
            bool any = false;
            const bool name = top->text(0).contains(t, Qt::CaseInsensitive);
            for (int k = 0; k < keyboard->childCount(); ++k) {
                const bool fits = name || keyboard->child(k)->text(0).contains(t, Qt::CaseInsensitive);
                keyboard->child(k)->setHidden(!fits);
                any |= fits;
            }
            top->setHidden(!any);
            top->setExpanded(!t.isEmpty() && any);
        }
    });
    auto *ok = d.addButton("OK", true);
    d.addButton("Cancel");
    auto *view = PropertySheet::button("&Preview...", [&] {
        if (const auto at = tree->currentItem() ? tree->currentItem()->data(0, Qt::UserRole) : QVariant(); at.isValid())
            showLayout(&d, all[at.toPoint().x()][at.toPoint().y()]);
    });
    d.addFooter(view);
    view->setEnabled(false);
    ok->setEnabled(false);
    QObject::connect(tree, &QTreeWidget::currentItemChanged, view, [view](QTreeWidgetItem *i) { view->setEnabled(i && i->data(0, Qt::UserRole).isValid()); });
    QList<Layout> chosen;
    QObject::connect(tree, &QTreeWidget::itemChanged, ok, [&](QTreeWidgetItem *i) {
        const auto at = i->data(0, Qt::UserRole);
        if (!at.isValid() || i->isDisabled())
            return;
        const auto &l = all[at.toPoint().x()][at.toPoint().y()];
        i->checkState(0) == Qt::Checked ? chosen.append(l) : void(chosen.removeAll(l));
        ok->setEnabled(!chosen.isEmpty());
    });
    return d.choose() == 0 ? chosen : QList<Layout>();
}

QIcon codeIcon(const QString &code)
{
    QPixmap p(QSize(20, 16) * qApp->devicePixelRatio());
    p.setDevicePixelRatio(qApp->devicePixelRatio());
    p.fill(Qt::transparent);
    QPainter q(&p);
    q.fillRect(QRect(0, 0, 20, 16), QColor(0x3a6ea5));
    q.setPen(Qt::white);
    q.setFont(big(.84));
    q.drawText(QRect(0, 0, 20, 16), Qt::AlignCenter, code.left(2));
    return p;
}
}

QDialog *inputLanguages(QWidget *parent)
{
    auto *d = new PropertySheet(parent, "Text Services and Input Languages", icon("input-keyboard"));
    const Settings now("kxkbrc", "Layout");
    const auto list = std::make_shared<QList<Layout>>();
    const auto names = now.get("LayoutList", QStringList{"us"}), variants = now.get("VariantList", QStringList());
    for (int i = 0; i < names.size(); ++i)
        *list << find(names[i], variants.value(i));
    const auto options = now.get("Options", QStringList());
    const auto option = [options](const QString &group) {
        for (const auto &o : options)
            if (o.startsWith(group + ":"))
                return o;
        return QString();
    };
    const auto keys = std::make_shared<QString>(option("grp"));

    // ---- General
    auto *first = new QComboBox;
    auto *tree = new QTreeWidget;
    QCheckBox *each;
    QRadioButton *shift;
    auto *v = d->page("General");
    auto *b = PropertySheet::box(v, "Default input &language");
    b->addWidget(label("Select one of the installed input languages to use as the default for all input fields."));
    b->addWidget(first);
    b = PropertySheet::box(v, "&Installed services");
    b->addWidget(label("Select the services that you want for each input language shown in the list. Use the Add and Remove buttons to modify this list."));
    auto *h = new QHBoxLayout;
    tree->setHeaderHidden(true);
    tree->setMinimumHeight(170);
    tree->setIndentation(18);
    h->addWidget(tree, 1);
    auto *buttons = new QVBoxLayout;
    const auto fill = [=](int select) {
        d->quietly([&] {
            const int was = qMax(0, first->currentIndex());
            first->clear();
            for (const auto &x : *list)
                first->addItem(x.text);
            first->setCurrentIndex(qMin(was, int(list->size()) - 1));
        });
        tree->clear();
        QHash<QString, QTreeWidgetItem *> tops;
        for (int i = 0; i < list->size(); ++i) {
            const auto &x = (*list)[i];
            auto *&top = tops[x.name];
            if (!top) {
                top = new QTreeWidgetItem(tree, {find(x.name, {}).text});
                top->setIcon(0, codeIcon(x.code));
                auto *k = new QTreeWidgetItem(top, {"Keyboard"});
                k->setIcon(0, icon("input-keyboard"));
                k->setFlags(Qt::ItemIsEnabled);
            }
            auto *item = new QTreeWidgetItem(top->child(0), {"• " + x.text});
            item->setData(0, Qt::UserRole, i);
            if (i == select)
                tree->setCurrentItem(item);
        }
        tree->expandAll();
    };
    const auto at = [tree] {
        auto *i = tree->currentItem();
        while (i && !i->data(0, Qt::UserRole).isValid())
            i = i->child(0);
        return i ? i->data(0, Qt::UserRole).toInt() : -1;
    };
    auto *add = PropertySheet::button("A&dd...", [=] {
        if (const auto l = chooseLayouts(d, *list); !l.isEmpty()) {
            *list << l;
            fill(list->size() - 1);
            d->setChanged(tree);
        }
    });
    auto *remove = PropertySheet::button("&Remove", [=] {
        if (const int i = at(); i >= 0 && list->size() > 1) {
            list->removeAt(i);
            fill(qMin(i, int(list->size()) - 1));
            d->setChanged(tree);
        }
    });
    auto *view = PropertySheet::button("&Properties...", [=] {
        if (const int i = at(); i >= 0)
            showLayout(d, (*list)[i]);
    });
    const auto move = [=](int by) {
        if (const int i = at(); i >= 0 && i + by >= 0 && i + by < list->size()) {
            const auto chosen = list->value(first->currentIndex());
            list->move(i, i + by);
            fill(i + by);
            d->quietly([&] { first->setCurrentIndex(qMax(0, int(list->indexOf(chosen)))); });
            d->setChanged(tree);
        }
    };
    auto *up = PropertySheet::button("Move &Up", [=] { move(-1); }), *down = PropertySheet::button("Move D&own", [=] { move(1); });
    buttons->addWidget(add), buttons->addWidget(remove), buttons->addWidget(view), buttons->addStretch(1), buttons->addWidget(up), buttons->addWidget(down);
    h->addLayout(buttons);
    b->addLayout(h, 1);
    QObject::connect(tree, &QTreeWidget::currentItemChanged, d, [=] {
        const int i = at();
        remove->setEnabled(i >= 0 && list->size() > 1), view->setEnabled(i >= 0), up->setEnabled(i > 0), down->setEnabled(i >= 0 && i < list->size() - 1);
    });
    fill(0);

    // ---- Advanced Key Settings
    v = d->page("Advanced Key Settings");
    b = PropertySheet::box(v, "To turn off Caps Lock");
    auto *lock = new QRadioButton("Press the CAPS &LOCK key");
    shift = new QRadioButton("Press the &SHIFT key");
    (options.contains("shift:breaks_caps") ? shift : lock)->setChecked(true);
    PropertySheet::row(b, {lock, shift, nullptr});
    b = PropertySheet::box(v, "Hot keys for input languages");
    auto *table = new QTreeWidget;
    table->setHeaderLabels({"Action", "Key sequence"});
    table->setRootIsDecorated(false);
    table->setMinimumHeight(110);
    table->header()->resizeSection(0, 230);
    static const QList<std::pair<QString, QString>> sequences{{"", "(None)"}, {"grp:lctrl_lshift_toggle", "Left Ctrl + Shift"}, {"grp:lalt_lshift_toggle", "Left Alt + Shift"}, {"grp:alt_shift_toggle", "Alt + Shift"}, {"grp:ctrl_shift_toggle", "Ctrl + Shift"}, {"grp:shifts_toggle", "Both Shift keys together"}, {"grp:rctrl_toggle", "Right Ctrl"}, {"grp:menu_toggle", "Menu key"}};
    const auto text = [](const QString &o) {
        for (const auto &[option, name] : sequences)
            if (option == o)
                return name;
        return o;
    };
    auto *between = new QTreeWidgetItem(table, {"Between input languages", text(*keys)});
    new QTreeWidgetItem(table, {"To the next input language", "Windows key + Alt + K"});
    table->setCurrentItem(between);
    b->addWidget(table, 1);
    PropertySheet::row(b, {nullptr, PropertySheet::button("&Change Key Sequence...", [=] {
        Dialog c(d, "Change Key Sequence");
        auto *in = PropertySheet::box(c.body(), "Switch Input Language");
        QList<QRadioButton *> all;
        for (const auto &[option, name] : sequences)
            all << PropertySheet::radio(in, option.isEmpty() ? QStringLiteral("&Not Assigned") : name, option == *keys);
        c.addButton("OK", true);
        c.addButton("Cancel");
        if (c.choose() != 0)
            return;
        for (int i = 0; i < all.size(); ++i)
            if (all[i]->isChecked())
                *keys = sequences[i].first;
        between->setText(1, text(*keys));
        d->setChanged(table);
    })});
    b = PropertySheet::box(v, "Windows");
    each = PropertySheet::check(b, "Remember the input language of each &window", now.get("SwitchMode", QStringLiteral("Global")) == "Window");
    PropertySheet::row(v, {new Link("Show or hide the language sign near the clock", nullptr, [] { run("lin09-controlpanel", {"trayicons/1"}); }), nullptr});
    v->addStretch(1);
    d->resize(500, 520);

    const auto save = [=] {
        QStringList n, v, o;
        // the default language comes first
        auto l = *list;
        if (const int i = first->currentIndex(); i > 0 && i < l.size())
            l.move(i, 0);
        for (const auto &x : l)
            n << x.name, v << x.variant;
        for (const auto &x : options)
            if (!x.startsWith("grp:") && x != "shift:breaks_caps")
                o << x;
        if (!keys->isEmpty())
            o << *keys;
        if (shift->isChecked())
            o << "shift:breaks_caps";
        Settings s("kxkbrc", "Layout");
        s.set("LayoutList", n);
        s.set("VariantList", v);
        s.set("DisplayNames", QStringList(n.size(), QString()));
        s.set("Options", o);
        s.set("ResetOldOptions", true);
        s.set("Use", true);
        s.set("SwitchMode", QString(each->isChecked() ? "Window" : "Global"));
        QDBusConnection::sessionBus().send(QDBusMessage::createSignal("/Layouts", "org.kde.keyboard", "reloadConfig"));
        return true;
    };
    d->whenSaved(save, 0);
    d->whenSaved(save, 1);
    return d;
}
