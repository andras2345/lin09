// SPDX-License-Identifier: GPL-2.0-or-later
// "Default Programs": which program opens which file, seen from the programs and from the files
#include "../openwith/window.h"
#include "look.h"
#include "pages.h"
#include <KApplicationTrader>
#include <KConfigGroup>
#include <KSharedConfig>
#include <QCheckBox>
#include <QHeaderView>
#include <QMimeDatabase>
#include <QPainter>
#include <QPushButton>
#include <QRegularExpression>
#include <QTimer>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>

using namespace Lin09;

static constexpr QLatin1String protocol("x-scheme-handler/");

namespace
{
/// An ending or a protocol
struct Kind {
    QString name, type, about; ///< ".mp3", "audio/mpeg", "MP3 audio"
};
}

/// The simple endings of a type: "*.mp3"
static QStringList endings(const QMimeType &t)
{
    QStringList l;
    for (const auto &g : t.globPatterns())
        if (g.startsWith("*.") && g.size() < 12 && !g.mid(2).contains(QRegularExpression("[\\[\\]*?A-Z]")))
            l << g.mid(1);
    return l;
}

static Kind protocolKind(const QString &type)
{
    static const QHash<QString, const char *> texts{{"http", "Web pages"}, {"https", "Web pages (secure)"}, {"mailto", "Addresses of messages"}, {"ftp", "Files on a server"}, {"tel", "Telephone numbers"}, {"geo", "Places on a map"}, {"magnet", "Downloads through BitTorrent"},
                                                    {"rdp", "Remote desktops"}, {"vnc", "Remote desktops (VNC)"}, {"webcal", "Calendars on the web"}, {"webcals", "Calendars on the web (secure)"}, {"help", "Pages of Help and Support"}, {"smb", "Shared folders"}, {"sftp", "Files on a server (secure)"}};
    const auto p = type.mid(protocol.size());
    return {p.toUpper(), type, QString(texts.contains(p) ? texts[p] : "URL:" + p.toUpper() + " Protocol")};
}

static QList<Kind> kindsOf(const KService::Ptr &p)
{
    QList<Kind> l;
    QSet<QString> seen;
    QMimeDatabase db;
    for (const auto &t : p->mimeTypes()) {
        if (t.startsWith(protocol)) {
            l << protocolKind(t);
            continue;
        }
        const auto m = db.mimeTypeForName(t);
        if (!m.isValid() || seen.contains(m.name()))
            continue;
        seen << m.name();
        for (const auto &e : endings(m))
            l << Kind{e, m.name(), m.comment()};
    }
    std::sort(l.begin(), l.end(), [](const Kind &a, const Kind &b) { return a.name.compare(b.name, Qt::CaseInsensitive) < 0; });
    return l;
}

static bool isDefault(const KService::Ptr &p, const QString &type)
{
    const auto d = KApplicationTrader::preferredService(type);
    return d && d->storageId() == p->storageId();
}

/// All at once: one after the other would build the menus of programs again each time
static void setDefault(const KService::Ptr &p, const QStringList &types, bool on = true)
{
    const auto c = KSharedConfig::openConfig("mimeapps.list", KConfig::NoGlobals, QStandardPaths::GenericConfigLocation);
    c->reparseConfiguration();
    auto standard = c->group("Default Applications"), added = c->group("Added Associations");
    const auto id = p->storageId();
    for (const auto &t : types) {
        auto l = added.readXdgListEntry(t);
        l.removeAll(id);
        if (on) {
            standard.writeXdgListEntry(t, QStringList{id});
            l.prepend(id);
        } else {
            // the next program that knows this kind takes its place
            const auto all = KApplicationTrader::queryByMimeType(t);
            for (const auto &x : all)
                if (x->storageId() != id) {
                    standard.writeXdgListEntry(t, QStringList{x->storageId()});
                    break;
                }
        }
        if (l.isEmpty())
            added.deleteEntry(t);
        else
            added.writeXdgListEntry(t, l);
    }
    c->syncNow();
    output("kbuildsycoca6", {}, 15000);
}

/// Programs that open files or addresses
static KService::List programs()
{
    auto l = KApplicationTrader::query([](const KService::Ptr &p) {
        if (p->noDisplay() || !p->showInCurrentDesktop() || p->categories().contains("Settings"))
            return false;
        const auto t = p->mimeTypes();
        return std::any_of(t.begin(), t.end(), [](const QString &x) { return !x.startsWith(protocol) || QStringList{"http", "https", "mailto", "tel", "geo", "magnet", "webcal", "ftp", "rdp", "vnc"}.contains(x.mid(protocol.size())); });
    });
    std::sort(l.begin(), l.end(), [](const auto &a, const auto &b) { return a->name().localeAwareCompare(b->name()) < 0; });
    return l;
}

static QTreeWidget *table(const QStringList &columns)
{
    auto *t = new QTreeWidget;
    t->setHeaderLabels(columns);
    t->setIndentation(0);
    t->setRootIsDecorated(false);
    t->setUniformRowHeights(true);
    t->setAllColumnsShowFocus(true);
    t->header()->setStretchLastSection(true);
    t->header()->resizeSection(0, 170);
    t->header()->resizeSection(1, 270);
    return t;
}
static QTreeWidgetItem *group(QTreeWidget *t, const QString &name)
{
    auto *g = new QTreeWidgetItem(t, {name});
    g->setFirstColumnSpanned(true);
    g->setFlags(Qt::ItemIsEnabled);
    g->setForeground(0, blue());
    QFont f = t->font();
    f.setBold(true);
    g->setFont(0, f);
    g->setExpanded(true);
    return g;
}

// ---------------------------------------------------------------- the first page

PageView *defaultsPage(Panel *panel, const QString &)
{
    auto *s = new Sheet(panel, "Choose the programs that Lin09 uses by default");
    s->tabs = false;
    s->body()->setSpacing(10);
    s->bigLink("Set your default programs", "Make a program the default for all file types and protocols it can open.", "lin09-defaults", "defaults/1");
    s->bigLink("Associate a file type or protocol with a program", "Make a file type or protocol (such as .mp3 or http://) always open in a specific program.", "lin09-filetypes", "defaults/2");
    s->bigLink("Change AutoPlay settings", "Play CDs or other media automatically.", "lin09-autoplay", "autoplay");
    if (Panel::isPage("windowsprograms"))
        s->bigLink("Programs made for Windows", "Run them on this computer, and see what is installed.", "lin09-windowsprograms", "windowsprograms");
    s->stretch();
    return s;
}

// ---------------------------------------------------------------- Set your default programs

PageView *defaultProgramsPage(Panel *panel, const QString &args)
{
    auto *s = new Sheet(panel, "Set your default programs", "To set a program as the default for all file types and protocols it can open, click the program and then click Set as default.");
    s->pane = false;
    s->body()->setContentsMargins(22, 16, 22, 10);
    auto *h = new QHBoxLayout;
    h->setSpacing(16);
    auto *left = new QVBoxLayout;
    auto *list = new QListWidget;
    list->setIconSize({16, 16});
    list->setFixedWidth(220);
    list->setMinimumHeight(300);
    left->addWidget(label("Programs", 1, {}, false)), left->addWidget(list, 1);
    auto *right = new QVBoxLayout;
    right->setSpacing(8);
    auto *top = new QHBoxLayout;
    auto *pic = new QLabel;
    pic->setFixedSize(48, 48);
    auto *name = label({}, 1.15);
    auto *maker = label({});
    auto *names = new QVBoxLayout;
    names->setSpacing(2);
    names->addWidget(name), names->addWidget(maker), names->addStretch(1);
    top->addWidget(pic), top->addSpacing(6), top->addLayout(names, 1);
    auto *text = label({});
    text->setAlignment(Qt::AlignTop);
    text->setMargin(8);
    text->setMinimumHeight(76);
    text->setObjectName("about");
    text->setStyleSheet(QString("QLabel#about { border: 1px solid %1; }").arg(Look::c(0xabadb3).name()));
    auto *state = label({});
    auto *all = new CommandLink("Set this program as default", "Use this program to open all file types and protocols it can open by default.");
    auto *some = new CommandLink("Choose defaults for this program", "Choose which file types and protocols this program opens by default.");
    right->addLayout(top), right->addWidget(text), right->addWidget(state), right->addWidget(all), right->addWidget(some), right->addStretch(1);
    h->addLayout(left), h->addLayout(right, 1);
    s->body()->addLayout(h, 1);

    const auto l = programs();
    for (const auto &p : l) {
        auto *i = new QListWidgetItem(QIcon::fromTheme(p->icon(), icon("application-x-executable")), p->name(), list);
        i->setData(Qt::UserRole, p->storageId());
        if (p->storageId() == args)
            list->setCurrentItem(i);
    }
    const auto one = [list] { return KService::serviceByStorageId(list->currentItem() ? list->currentItem()->data(Qt::UserRole).toString() : QString()); };
    const auto show = [=] {
        const auto p = one();
        if (!p)
            return;
        pic->setPixmap(QIcon::fromTheme(p->icon(), icon("application-x-executable")).pixmap(QSize(48, 48), panel->devicePixelRatio()));
        name->setText(p->name());
        const auto link = p->property<QString>("X-Lin09-Publisher");
        maker->setText(p->storageId().startsWith("org.lin09.") ? QStringLiteral("Lin09") : link.isEmpty() ? p->genericName() : link);
        text->setText(p->comment().isEmpty() ? p->genericName() : p->comment());
        QStringList types;
        for (const auto &k : kindsOf(p))
            if (!types.contains(k.type))
                types << k.type;
        const auto n = std::count_if(types.begin(), types.end(), [&p](const QString &t) { return isDefault(p, t); });
        state->setText(n == types.size() ? QStringLiteral("This program has all its defaults") : QString("This program has %1 out of %2 defaults").arg(n).arg(types.size()));
        all->setEnabled(n < types.size());
        some->setEnabled(!types.isEmpty());
    };
    QObject::connect(list, &QListWidget::currentItemChanged, s, show);
    QObject::connect(all, &QAbstractButton::clicked, s, [=] {
        const auto p = one();
        if (!p)
            return;
        QApplication::setOverrideCursor(Qt::BusyCursor);
        QStringList types;
        for (const auto &k : kindsOf(p))
            if (!types.contains(k.type))
                types << k.type;
        setDefault(p, types);
        QApplication::restoreOverrideCursor();
        show();
    });
    QObject::connect(some, &QAbstractButton::clicked, s, [=] {
        if (const auto p = one())
            panel->go("defaults/3?" + p->storageId());
    });
    auto *foot = static_cast<QHBoxLayout *>(s->foot()->layout());
    foot->addStretch(1);
    auto *ok = new QPushButton("OK");
    ok->setMinimumWidth(84);
    foot->addWidget(ok);
    QObject::connect(ok, &QPushButton::clicked, s, [panel] { panel->go("defaults"); });
    if (!list->currentItem())
        list->setCurrentRow(0);
    show();
    s->setFocusProxy(list);
    return s;
}

// ---------------------------------------------------------------- Set associations for a program

PageView *defaultsOfPage(Panel *panel, const QString &id)
{
    const auto p = KService::serviceByStorageId(id);
    if (!p)
        return defaultProgramsPage(panel, {});
    auto *s = new Sheet(panel, "Set associations for a program", "Select the extensions you want this program to open by default, and then click Save.");
    s->pane = false;
    s->body()->setContentsMargins(22, 16, 22, 10);
    auto *top = new QHBoxLayout;
    auto *pic = new QLabel;
    pic->setPixmap(QIcon::fromTheme(p->icon()).pixmap(QSize(48, 48), panel->devicePixelRatio()));
    auto *names = new QVBoxLayout;
    names->addWidget(label(p->name(), 1.15)), names->addWidget(label(p->comment())), names->addStretch(1);
    top->addWidget(pic), top->addSpacing(6), top->addLayout(names, 1);
    s->body()->addLayout(top);
    auto *all = new QCheckBox("Select &All");
    s->body()->addWidget(all);
    auto *t = table({"Name", "Description", "Current Default"});
    t->setMinimumHeight(220);
    s->body()->addWidget(t, 1);
    QTreeWidgetItem *files = nullptr, *protocols = nullptr;
    QMimeDatabase db;
    for (const auto &k : kindsOf(p)) {
        const bool web = k.type.startsWith(protocol);
        auto *&g = web ? protocols : files;
        if (!g)
            g = group(t, web ? "Protocols" : "Extensions");
        const auto now = KApplicationTrader::preferredService(k.type);
        auto *i = new QTreeWidgetItem(g, {k.name, k.about, now ? now->name() : QStringLiteral("Unknown application")});
        i->setIcon(0, web ? icon("lin09-internet", "internet-web-browser") : QIcon::fromTheme(db.mimeTypeForName(k.type).iconName(), icon("unknown")));
        i->setData(0, Qt::UserRole, k.type);
        i->setCheckState(0, now && now->storageId() == id ? Qt::Checked : Qt::Unchecked);
        i->setData(0, Qt::UserRole + 1, i->checkState(0));
    }
    const auto each = [t](const std::function<void(QTreeWidgetItem *)> &f) {
        for (int g = 0; g < t->topLevelItemCount(); ++g)
            for (int i = 0; i < t->topLevelItem(g)->childCount(); ++i)
                f(t->topLevelItem(g)->child(i));
    };
    const auto look = [=] {
        int on = 0, n = 0;
        each([&](QTreeWidgetItem *i) { n++, on += i->checkState(0) == Qt::Checked; });
        const QSignalBlocker b(all);
        all->setTristate(on && on < n);
        all->setCheckState(on == n ? Qt::Checked : on ? Qt::PartiallyChecked : Qt::Unchecked);
    };
    look();
    // several endings can belong to one kind of file: they change together
    QObject::connect(t, &QTreeWidget::itemChanged, s, [=](QTreeWidgetItem *i) {
        const QSignalBlocker b(t);
        each([i](QTreeWidgetItem *x) {
            if (x->data(0, Qt::UserRole) == i->data(0, Qt::UserRole))
                x->setCheckState(0, i->checkState(0));
        });
        look();
    });
    QObject::connect(all, &QCheckBox::clicked, s, [=] {
        const auto to = all->checkState() == Qt::Unchecked ? Qt::Unchecked : Qt::Checked;
        const QSignalBlocker b(t);
        each([to](QTreeWidgetItem *x) { x->setCheckState(0, to); });
        look();
    });
    auto *foot = static_cast<QHBoxLayout *>(s->foot()->layout());
    foot->addStretch(1);
    auto *save = new QPushButton("&Save"), *cancel = new QPushButton("Cancel");
    for (auto *b : {save, cancel})
        b->setMinimumWidth(84), foot->addWidget(b);
    QObject::connect(cancel, &QPushButton::clicked, s, [=] { panel->go("defaults/1?" + id); });
    QObject::connect(save, &QPushButton::clicked, s, [=] {
        QStringList on, off;
        each([&](QTreeWidgetItem *x) {
            const auto type = x->data(0, Qt::UserRole).toString();
            if (x->checkState(0) != x->data(0, Qt::UserRole + 1).toInt())
                (x->checkState(0) == Qt::Checked ? on : off) << type;
        });
        on.removeDuplicates(), off.removeDuplicates();
        QApplication::setOverrideCursor(Qt::BusyCursor);
        if (!on.isEmpty())
            setDefault(p, on);
        if (!off.isEmpty())
            setDefault(p, off, false);
        QApplication::restoreOverrideCursor();
        panel->go("defaults/1?" + id);
    });
    s->setFocusProxy(t);
    return s;
}

// ---------------------------------------------------------------- Associate a file type or protocol with a program

PageView *fileTypesPage(Panel *panel, const QString &)
{
    auto *s = new Sheet(panel, "Associate a file type or protocol with a specific program", "Click on an extension to view the program that currently opens it by default. To change the default program, click Change program.");
    s->pane = false;
    s->search = "Search File Types";
    s->body()->setContentsMargins(22, 16, 22, 10);
    auto *top = new QHBoxLayout;
    auto *pic = new QLabel;
    pic->setFixedSize(32, 32);
    auto *name = label({}), *program = label({});
    auto *names = new QVBoxLayout;
    names->setSpacing(1);
    names->addWidget(name), names->addWidget(program);
    auto *change = new QPushButton("&Change program...");
    top->addWidget(pic), top->addSpacing(4), top->addLayout(names, 1), top->addWidget(change, 0, Qt::AlignBottom);
    s->body()->addLayout(top);
    auto *t = table({"Name", "Description", "Current Default"});
    t->setMinimumHeight(260);
    s->body()->addWidget(t, 1);

    QMimeDatabase db;
    QList<Kind> all, web;
    for (const auto &m : db.allMimeTypes())
        for (const auto &e : endings(m))
            all << Kind{e, m.name(), m.comment()};
    std::sort(all.begin(), all.end(), [](const Kind &a, const Kind &b) { return a.name < b.name; });
    // an ending can stand for several kinds: the one that the computer takes counts
    all.erase(std::unique(all.begin(), all.end(), [](const Kind &a, const Kind &b) { return a.name == b.name; }), all.end());
    QSet<QString> schemes;
    KApplicationTrader::query([&schemes](const KService::Ptr &p) {
        for (const auto &x : p->mimeTypes())
            if (x.startsWith(protocol))
                schemes << x;
        return false;
    });
    for (const auto &x : schemes)
        web << protocolKind(x);
    std::sort(web.begin(), web.end(), [](const Kind &a, const Kind &b) { return a.name < b.name; });
    const auto known = std::make_shared<QHash<QString, QString>>(); // kind -> name of its program
    const auto fill = [known](QTreeWidgetItem *i) {
        const auto type = i->data(0, Qt::UserRole).toString();
        if (!known->contains(type)) {
            const auto p = KApplicationTrader::preferredService(type);
            known->insert(type, p ? p->name() : QStringLiteral("Unknown application"));
        }
        i->setText(2, known->value(type));
    };
    t->setUpdatesEnabled(false);
    auto *files = group(t, "Extensions");
    for (auto &k : all) {
        const auto m = db.mimeTypeForFile("x" + k.name, QMimeDatabase::MatchExtension);
        if (!m.isDefault())
            k.type = m.name(), k.about = m.comment();
        auto *i = new QTreeWidgetItem(files, {k.name, k.about});
        i->setIcon(0, QIcon::fromTheme(db.mimeTypeForName(k.type).iconName(), icon("unknown")));
        i->setData(0, Qt::UserRole, k.type);
    }
    auto *protocols = group(t, "Protocols");
    for (const auto &k : std::as_const(web)) {
        auto *i = new QTreeWidgetItem(protocols, {k.name, k.about});
        i->setIcon(0, icon("lin09-internet", "internet-web-browser"));
        i->setData(0, Qt::UserRole, k.type);
    }
    t->setUpdatesEnabled(true);
    const auto show = [=] {
        auto *i = t->currentItem();
        const bool one = i && i->parent();
        change->setEnabled(one);
        if (!one)
            return;
        pic->setPixmap(i->icon(0).pixmap(QSize(32, 32), panel->devicePixelRatio()));
        name->setText(QString("<b>%1</b> &nbsp; %2").arg(i->text(0).toHtmlEscaped(), i->text(1).toHtmlEscaped()));
        program->setText(i->text(2));
    };
    QObject::connect(t, &QTreeWidget::currentItemChanged, s, show);
    const auto choose = [=] {
        auto *i = t->currentItem();
        if (!i || !i->parent())
            return;
        const auto type = i->data(0, Qt::UserRole).toString();
        if (!OpenWith::chooseDefault(type, i->text(0), s))
            return;
        known->remove(type);
        for (int g = 0; g < t->topLevelItemCount(); ++g)
            for (int n = 0; n < t->topLevelItem(g)->childCount(); ++n)
                if (auto *x = t->topLevelItem(g)->child(n); x->data(0, Qt::UserRole) == type)
                    fill(x);
        show();
    };
    QObject::connect(change, &QPushButton::clicked, s, choose);
    QObject::connect(t, &QTreeWidget::itemDoubleClicked, s, choose);
    t->setCurrentItem(files->child(0));
    // to look up the programs of more than a thousand kinds takes a few seconds: they appear while the page is already there
    auto *later = new QTimer(s);
    QObject::connect(later, &QTimer::timeout, s, [=, at = std::make_shared<QTreeWidgetItemIterator>(t)] {
        for (int n = 0; n < 15; ++n, ++*at) {
            if (!**at)
                return later->stop();
            if ((**at)->parent())
                fill(**at);
            if (**at == t->currentItem())
                show();
        }
    });
    later->start(0);
    s->onFilter = [=](const QString &words) {
        for (int g = 0; g < t->topLevelItemCount(); ++g) {
            int n = 0;
            for (int i = 0; i < t->topLevelItem(g)->childCount(); ++i) {
                auto *x = t->topLevelItem(g)->child(i);
                const bool hit = words.isEmpty() || x->text(0).contains(words, Qt::CaseInsensitive) || x->text(1).contains(words, Qt::CaseInsensitive) || x->text(2).contains(words, Qt::CaseInsensitive);
                x->setHidden(!hit), n += hit;
            }
            t->topLevelItem(g)->setHidden(!n);
        }
    };
    auto *foot = static_cast<QHBoxLayout *>(s->foot()->layout());
    foot->addStretch(1);
    auto *close = new QPushButton("Close");
    close->setMinimumWidth(84);
    foot->addWidget(close);
    QObject::connect(close, &QPushButton::clicked, s, [panel] { panel->go("defaults"); });
    s->setFocusProxy(t);
    return s;
}
