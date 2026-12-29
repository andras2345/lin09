// SPDX-License-Identifier: GPL-2.0-or-later
// "Region and Language": the formats of dates and numbers, the language of programs, spelling, and the same for the sign-in screen
#include "sheets.h"
#include "system.h"
#include "wizard.h"
#include <QCheckBox>
#include <QCollator>
#include <QComboBox>
#include <QDir>
#include <QGroupBox>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <QTreeWidget>
#include <algorithm>

using namespace Lin09;

namespace
{
/// "hu_HU" and "Hungarian (Hungary)"
struct Place {
    QString id, text;
};

QString plain(QString id) { return id.section('.', 0, 0).section('@', 0, 0); }

const QList<Place> &places()
{
    static const auto all = [] {
        QList<Place> l;
        QSet<QString> seen;
        for (const auto &line : output("locale", {"-a"}).split('\n')) {
            const auto id = line.trimmed();
            if (!id.endsWith(".utf8") || id.contains('@') || !id.contains('_') || seen.contains(plain(id)))
                continue;
            seen << plain(id);
            const QLocale q(plain(id));
            if (q.language() == QLocale::C || q.name() != plain(id))
                continue;
            l << Place{plain(id), QLocale::languageToString(q.language()) + " (" + QLocale::territoryToString(q.territory()) + ")"};
        }
        QCollator order;
        std::sort(l.begin(), l.end(), [&](const auto &a, const auto &b) { return order.compare(a.text, b.text) < 0; });
        return l;
    }();
    return all;
}

QComboBox *placeBox(const QString &now, const QString &first = {})
{
    auto *b = new QComboBox;
    b->setMaxVisibleItems(16);
    if (!first.isEmpty())
        b->addItem(first, QString());
    for (const auto &p : places())
        b->addItem(p.text, p.id);
    b->setCurrentIndex(qMax(0, b->findData(now)));
    return b;
}

/// Which language programs speak, whatever the format of dates is. Some look at one of these settings only, others at the other.
void speakLanguage(const QString &l)
{
    Settings t("plasma-localerc", "Translations");
    t.set("LANGUAGE", l.startsWith("en") ? l : l + ":en_US");
    const auto full = QLocale(l).name();
    if (std::any_of(places().begin(), places().end(), [&](const auto &p) { return p.id == full; }))
        Settings("plasma-localerc", "Formats").set("LC_MESSAGES", full + ".UTF-8");
}

/// The languages that programs of the desktop speak
QList<Place> languages()
{
    QList<Place> l;
    const QDir top("/usr/share/locale");
    for (const auto &d : top.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QLocale q(d);
        if (q.language() == QLocale::C || d.contains('@') || !QFileInfo::exists(top.filePath(d) + "/LC_MESSAGES/plasmashell.mo"))
            continue;
        const bool country = d.contains('_');
        auto own = q.nativeLanguageName();
        if (!own.isEmpty())
            own[0] = own[0].toUpper();
        l << Place{d, (own.isEmpty() ? QLocale::languageToString(q.language()) : own) + (country ? " (" + q.nativeTerritoryName() + ")" : QString())};
    }
    l << Place{"en_US", "English (United States)"};
    std::sort(l.begin(), l.end(), [](const auto &a, const auto &b) { return a.text.localeAwareCompare(b.text) < 0; });
    return l;
}

struct Kind {
    const char *key, *name;
};
const Kind kinds[] = {{"LC_NUMERIC", "Numbers:"}, {"LC_MONETARY", "Currency:"}, {"LC_TIME", "Date and time:"}, {"LC_MEASUREMENT", "Measurement system:"}, {"LC_PAPER", "Paper size:"}, {"LC_ADDRESS", "Addresses:"}, {"LC_TELEPHONE", "Phone numbers:"}, {"LC_NAME", "Names:"}};

QString example(const QString &key, const QLocale &q)
{
    if (key == "LC_NUMERIC")
        return q.toString(123456789.00, 'f', 2);
    if (key == "LC_MONETARY")
        return q.toCurrencyString(1234.5);
    if (key == "LC_TIME")
        return q.toString(QDate(QDate::currentDate().year(), 11, 25), QLocale::ShortFormat);
    if (key == "LC_MEASUREMENT")
        return q.measurementSystem() == QLocale::MetricSystem ? "Metric" : "U.S.";
    if (key == "LC_PAPER")
        return q.territory() == QLocale::UnitedStates || q.territory() == QLocale::Canada || q.territory() == QLocale::Mexico || q.territory() == QLocale::Philippines ? "Letter" : "A4";
    return {};
}

/// "Install or uninstall display languages": the packages that Fedora puts together for a language
class LanguageWizard : public Wizard
{
public:
    explicit LanguageWizard(QWidget *parent) : Wizard("Install or uninstall display languages", icon("lin09-cat-region"), parent)
    {
        setAttribute(Qt::WA_DeleteOnClose);
        start();
    }

private:
    static bool has(const QString &code) { return !output("rpm", {"-q", "langpacks-" + code}).contains("not installed"); }
    void start()
    {
        auto *v = page("Choose to install or uninstall display languages", "A language brings its fonts, its dictionary, and the translations of the programs that you have.");
        auto *in = new CommandLink("&Install display languages", {}), *out = new CommandLink("&Uninstall display languages", {});
        v->addWidget(in), v->addWidget(out);
        v->addStretch(1);
        v->addWidget(new Lin09::Link("How do I use another language?", nullptr, [] { help("language"); }), 0, Qt::AlignLeft);
        connect(in, &QAbstractButton::clicked, this, [this] { choose(true); });
        connect(out, &QAbstractButton::clicked, this, [this] { choose(false); });
        addButton("Cancel", [this] { close(); });
        in->setFocus();
    }
    void choose(bool install)
    {
        static const char codes[] = "af am ar as ast be bg bn bo br bs ca cs cy da de dz el en en_GB eo es et eu fa fi fil fr fur ga gd gl gu he hi hr hu ia id is it ja ka kk km kn ko ku ky lt lv mai mk ml mr ms my nb ne nl nn nr nso oc or pa pl pt pt_BR ro ru si sk sl sq sr ss st sv ta te th tn tr ts uk ur ve vi xh yi zh_CN zh_HK zh_TW zu";
        auto *v = page(install ? "Select the languages to install" : "Select the languages to uninstall");
        auto *list = new QListWidget;
        const auto there = output("rpm", {"-qa", "langpacks-*"});
        QStringList installed;
        for (const auto &line : there.split('\n'))
            if (line.startsWith("langpacks-") && !line.startsWith("langpacks-core") && !line.startsWith("langpacks-fonts"))
                installed << line.mid(10).section('-', 0, -3);
        for (const auto &code : QString(codes).split(' ')) {
            if (installed.contains(code) == install)
                continue;
            const QLocale q(code);
            auto *i = new QListWidgetItem(QLocale::languageToString(q.language()) + (code.contains('_') ? " (" + QLocale::territoryToString(q.territory()) + ")" : QString()) + "  -  " + q.nativeLanguageName(), list);
            i->setData(Qt::UserRole, code);
            i->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
            i->setCheckState(Qt::Unchecked);
        }
        list->sortItems();
        if (!list->count())
            v->addWidget(label("No language has been installed here."));
        v->addWidget(list, 1);
        auto *next = addButton("&Next", [=, this] {
            QStringList names;
            for (int i = 0; i < list->count(); ++i)
                if (list->item(i)->checkState() == Qt::Checked)
                    names << "langpacks-" + list->item(i)->data(Qt::UserRole).toString();
            work(install, names);
        }, true);
        next->setEnabled(false);
        connect(list, &QListWidget::itemChanged, next, [=] {
            bool any = false;
            for (int i = 0; i < list->count(); ++i)
                any |= list->item(i)->checkState() == Qt::Checked;
            next->setEnabled(any);
        });
        addButton("Cancel", [this] { close(); });
        setBack([this] { start(); });
    }
    void work(bool install, const QStringList &names)
    {
        workPage(install ? "Installing languages" : "Uninstalling languages", "This might take several minutes.");
        const auto progress = [this](qreal v, const QString &t) { setProgress(v > 0 ? v : -1, t + "..."); };
        const auto then = [=, this](const QString &e) {
            if (e == cancelled)
                return choose(install);
            page(e.isEmpty() ? (install ? "The languages are installed" : "The languages were uninstalled") : "Lin09 could not complete the change", e.isEmpty() ? (install ? QStringLiteral("Choose the one that programs should use on the page \"Keyboards and Languages\". Their dictionaries are on the page \"Spelling\".") : QString()) : e)->addStretch(1);
            addButton("Close", [this] { close(); }, true);
        };
        install ? installPackages(this, names, progress, then) : removePackages(this, names, progress, then);
    }
};

/// The dictionaries: "en_US" and "English (United States)"
QList<Place> dictionaries()
{
    QList<Place> l;
    QSet<QString> seen;
    for (const char *d : {"/usr/share/hunspell", "/usr/share/myspell"})
        for (const auto &f : QDir(d).entryInfoList({"*.dic"}, QDir::Files)) {
            const auto id = f.completeBaseName();
            const QLocale q(id.section('_', 0, 1));
            if (seen.contains(id) || id.startsWith("hyph") || q.language() == QLocale::C || !QFileInfo::exists(f.path() + "/" + id + ".aff"))
                continue;
            seen << id;
            l << Place{id, QLocale::languageToString(q.language()) + (id.contains('_') ? " (" + QLocale::territoryToString(q.territory()) + ")" : QString())};
        }
    std::sort(l.begin(), l.end(), [](const auto &a, const auto &b) { return a.text.localeAwareCompare(b.text) < 0; });
    return l;
}
}

QDialog *regionAndLanguage()
{
    auto *d = new PropertySheet(nullptr, "Region and Language", icon("lin09-cat-region"));
    const Settings formats("plasma-localerc", "Formats"), words("plasma-localerc", "Translations");
    const auto parts = std::make_shared<QMap<QString, QString>>(); // where they are not those of the format
    const auto main = plain(formats.get("LANG", qEnvironmentVariable("LANG", "en_US.UTF-8")));
    for (const auto &k : kinds)
        if (const auto x = plain(formats.get(k.key, QString())); !x.isEmpty() && x != main)
            (*parts)[k.key] = x;

    // ---- Formats
    auto *format = placeBox(main);
    const auto later = [d] {
        // programs read this when they start, and the desktop does when somebody signs in
        if (ask(d, "Region and Language", "You must log off to apply these changes", "Before you log off, save any open files and close all programs. Programs that you start from now on may show the old settings until then.", {"&Log off now", "Log off &later"}, 1) == 0)
            Bus{"org.kde.LogoutPrompt", "/LogoutPrompt", true}.call("org.kde.LogoutPrompt", "promptLogout");
        return true;
    };
    auto *v = d->page("Formats");
    auto *name = label("&Format:");
    name->setBuddy(format);
    v->addWidget(name);
    v->addWidget(format);
    v->addSpacing(8);
    auto *b = PropertySheet::box(v, "Examples");
    auto *g = new QGridLayout;
    g->setVerticalSpacing(7);
    g->setHorizontalSpacing(16);
    g->setColumnStretch(1, 1);
    QList<QLabel *> examples;
    for (const auto *t : {"Short date:", "Long date:", "Short time:", "Long time:", "First day of week:", "Numbers:", "Currency:", "Measurement:"}) {
        g->addWidget(label(t, 1, {}, false), examples.size(), 0);
        examples << label({}, 1, {}, false);
        g->addWidget(examples.last(), examples.size() - 1, 1);
    }
    b->addLayout(g);
    const auto show = [=] {
        const auto of = [&](const char *key) { return QLocale(parts->value(key, format->currentData().toString())); };
        const auto now = QDateTime::currentDateTime();
        const auto t = of("LC_TIME");
        auto date = t.dateFormat(QLocale::ShortFormat);
        if (!date.contains("yyyy"))
            date.replace("yy", "yyyy"); // as everywhere in Lin09
        examples[0]->setText(t.toString(now.date(), date));
        examples[1]->setText(t.toString(now.date(), QLocale::LongFormat));
        examples[2]->setText(t.toString(now.time(), QLocale::ShortFormat));
        examples[3]->setText(t.toString(now.time(), t.timeFormat(QLocale::ShortFormat).replace("mm", "mm:ss")));
        examples[4]->setText(QLocale(QLocale::English).standaloneDayName(t.firstDayOfWeek()));
        examples[5]->setText(example("LC_NUMERIC", of("LC_NUMERIC")));
        examples[6]->setText(example("LC_MONETARY", of("LC_MONETARY")));
        examples[7]->setText(example("LC_MEASUREMENT", of("LC_MEASUREMENT")));
    };
    QObject::connect(format, &QComboBox::currentIndexChanged, d, show);
    show();
    PropertySheet::row(v, {nullptr, PropertySheet::button("A&dditional settings...", [=] {
        Dialog c(d, "Customize Format");
        c.setWindowIcon(icon("lin09-cat-region"));
        c.body()->addWidget(label("Each kind of format can come from another region."));
        auto *grid = new QGridLayout;
        grid->setHorizontalSpacing(12);
        QList<QComboBox *> boxes;
        for (const auto &k : kinds) {
            const int row = boxes.size();
            auto *box = placeBox(parts->value(k.key), "As chosen: " + format->currentText());
            auto *eg = label({}, 1, {}, false);
            const auto tell = [=] { eg->setText(example(k.key, QLocale(box->currentData().toString().isEmpty() ? format->currentData().toString() : box->currentData().toString()))); };
            tell();
            QObject::connect(box, &QComboBox::currentIndexChanged, eg, tell);
            grid->addWidget(label(k.name, 1, {}, false), row, 0);
            grid->addWidget(box, row, 1);
            grid->addWidget(eg, row, 2);
            boxes << box;
        }
        grid->setColumnMinimumWidth(2, 110);
        c.body()->addLayout(grid);
        c.addButton("OK", true);
        c.addButton("Cancel");
        auto *reset = PropertySheet::button("&Reset", [boxes] {
            for (auto *b : boxes)
                b->setCurrentIndex(0);
        });
        c.addFooter(reset);
        if (c.choose() != 0)
            return;
        parts->clear();
        for (int i = 0; i < boxes.size(); ++i)
            if (const auto x = boxes[i]->currentData().toString(); !x.isEmpty())
                (*parts)[kinds[i].key] = x;
        show();
        d->setChanged(format);
    })});
    v->addStretch(1);
    d->whenSaved([=] {
        Settings f("plasma-localerc", "Formats");
        f.set("LANG", format->currentData().toString() + ".UTF-8");
        for (const auto &k : kinds)
            parts->contains(k.key) ? f.set(k.key, parts->value(k.key) + ".UTF-8") : f.reset(k.key);
        const auto l = Settings("plasma-localerc", "Translations").get("LANGUAGE", QString()).section(':', 0, 0);
        speakLanguage(l.isEmpty() ? QStringLiteral("en_US") : l);
        return later();
    });

    // ---- Keyboards and Languages
    auto *speak = new QComboBox;
    v = d->page("Keyboards and Languages");
    b = PropertySheet::box(v, "Keyboards and other input languages");
    b->addWidget(label("To change your keyboard or input language click Change keyboards."));
    PropertySheet::row(b, {nullptr, PropertySheet::button("&Change keyboards...", [d] { inputLanguages(d)->open(); })});
    b = PropertySheet::box(v, "Display language");
    b->addWidget(label("Install or uninstall languages that Lin09 can use to display text."));
    PropertySheet::row(b, {nullptr, PropertySheet::button("&Install/uninstall languages...", [d] {
        auto *w = new LanguageWizard(d);
        w->setWindowModality(Qt::WindowModal);
        w->show();
    }, true)});
    b->addSpacing(4);
    b->addWidget(label("Choose a display language:"));
    const auto spoken = words.get("LANGUAGE", QString()).section(':', 0, 0);
    for (const auto &l : languages())
        speak->addItem(l.text, l.id);
    speak->setCurrentIndex(qMax(0, speak->findData(spoken.isEmpty() ? QStringLiteral("en_US") : spoken)));
    speak->setMaxVisibleItems(16);
    PropertySheet::row(b, {speak, nullptr});
    b->addWidget(label("The windows of Lin09 are in English. Firefox and other programs follow this setting when they have the language."));
    v->addStretch(1);
    v->addWidget(new Link("How can I install additional languages?", nullptr, [] { help("language"); }), 0, Qt::AlignLeft);
    d->whenSaved([=] {
        speakLanguage(speak->currentData().toString());
        return later();
    });

    // ---- Spelling
    const Settings speller("KDE/Sonnet.conf", "General");
    const auto dicts = dictionaries();
    auto *dictionary = new QComboBox;
    QCheckBox *asType, *guess;
    v = d->page("Spelling");
    b = PropertySheet::box(v, "Dictionary");
    b->addWidget(label("Choose the language that programs check your spelling in."));
    for (const auto &x : dicts)
        dictionary->addItem(x.text, x.id);
    const auto usual = speller.get("defaultLanguage", main);
    for (int i = 0; i < dicts.size(); ++i)
        if (dicts[i].id == usual || dicts[i].id.section('_', 0, 1) == usual)
            dictionary->setCurrentIndex(i);
    PropertySheet::row(b, {dictionary, nullptr});
    guess = PropertySheet::check(b, "&Find out the language of the text by itself", speller.get("autodetectLanguage", true));
    b = PropertySheet::box(v, "Checking");
    asType = PropertySheet::check(b, "Check spelling as I &type", speller.get("checkerEnabledByDefault", false));
    v->addWidget(label("A dictionary for another language comes with the language: click Install/uninstall languages on the page \"Keyboards and Languages\"."));
    v->addStretch(1);
    d->whenSaved([=] {
        Settings s("KDE/Sonnet.conf", "General");
        s.set("defaultLanguage", dictionary->currentData().toString());
        s.set("checkerEnabledByDefault", asType->isChecked());
        s.set("autodetectLanguage", guess->isChecked());
        return true;
    });

    // ---- Administrative
    v = d->page("Administrative");
    b = PropertySheet::box(v, "Sign-in screen and new user accounts");
    b->addWidget(label("View and copy your international settings to the sign-in screen, system accounts and new user accounts."));
    b->addSpacing(8);
    const Bus locale{"org.freedesktop.locale1", "/org/freedesktop/locale1"};
    auto *now = label({});
    const auto told = [=] {
        QString lang;
        for (const auto &x : locale.get("org.freedesktop.locale1", "Locale").toStringList())
            if (x.startsWith("LANG="))
                lang = plain(x.mid(5));
        const auto layout = locale.get("org.freedesktop.locale1", "X11Layout").toString();
        const QLocale q(lang.isEmpty() ? QStringLiteral("en_US") : lang);
        now->setText("Format: " + QLocale::languageToString(q.language()) + " (" + QLocale::territoryToString(q.territory()) + ")\nInput language: " + (layout.isEmpty() ? QStringLiteral("us") : layout).toUpper().replace(",", ", "));
    };
    told();
    b->addWidget(now);
    PropertySheet::row(b, {nullptr, PropertySheet::button("C&opy settings...", [=] {
        const auto failed = [=](const QDBusMessage &m) {
            const bool bad = m.type() == QDBusMessage::ErrorMessage;
            if (bad && !m.errorName().contains("Authoriz") && !m.errorName().contains("AccessDenied"))
                error(d, "Region and Language", "Lin09 could not copy the settings", m.errorMessage());
            told();
            return bad;
        };
        QStringList l{"LANG=" + format->currentData().toString() + ".UTF-8"};
        for (auto i = parts->cbegin(); i != parts->cend(); ++i)
            l << i.key() + "=" + i.value() + ".UTF-8";
        const Settings k("kxkbrc", "Layout");
        const auto layouts = k.get("LayoutList", QStringList{"us"}).join(','), variants = k.get("VariantList", QStringList()).join(',');
        locale.later(d, "org.freedesktop.locale1", "SetLocale", {l, true}, [=](const QDBusMessage &m) {
            if (!failed(m))
                locale.later(d, "org.freedesktop.locale1", "SetX11Keyboard", {layouts, QString("pc105"), variants, QString(), true, true}, failed);
        });
    }, true)});
    v->addStretch(1);
    d->resize(478, 520);
    return d;
}
