// SPDX-License-Identifier: GPL-2.0-or-later
#include "firewall.h"
#include "panel.h"
#include "look.h"
#include "pages.h"
#include <KCModule>
#include <KCModuleLoader>
#include <KLocalizedQmlContext>
#include <KSharedConfig>
#include <KShell>
#include <KAuth/Action>
#include <QAbstractSpinBox>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QGridLayout>
#include <QKeyEvent>
#include <QMenu>
#include <QPainter>
#include <QProcess>
#include <QPushButton>
#include <QQmlEngine>
#include <QRhiWidget>
#include <QScrollArea>
#include <QScrollBar>
#include <QSlider>
#include <QTimer>
#include <QVBoxLayout>

using namespace Lin09;

static QColor green() { return isDark(nullptr) ? QColor(0x8fd48f) : QColor(0x1b7a1b); }

// ---------------------------------------------------------------- small parts

Flow::Flow(bool lines, QWidget *parent) : QWidget(parent), m_lines(lines)
{
    QSizePolicy p(QSizePolicy::Expanding, QSizePolicy::Preferred);
    p.setHeightForWidth(true);
    setSizePolicy(p);
}
void Flow::add(QWidget *w)
{
    w->setParent(this);
    m_list << w;
    w->show();
}
int Flow::lay(int width, bool move) const
{
    const int gap = m_lines ? 15 : 10;
    int x = 0, y = 0, h = 0;
    for (auto *w : m_list) {
        const QSize s(qMin(w->sizeHint().width(), width), w->sizeHint().height());
        if (x > 0 && x + s.width() > width)
            x = 0, y += h + 2, h = 0;
        if (move)
            w->setGeometry(x, y, s.width(), s.height());
        x += s.width() + gap;
        h = qMax(h, s.height());
    }
    return y + h;
}
void Flow::paintEvent(QPaintEvent *)
{
    if (!m_lines)
        return;
    QPainter p(this);
    p.setPen(Lin09::isDark(this) ? QColor(255, 255, 255, 60) : QColor(0xb8c4d4));
    for (int i = 1; i < m_list.size(); ++i)
        if (m_list[i]->y() == m_list[i - 1]->y())
            p.drawLine(m_list[i]->x() - 8, m_list[i]->y() + 3, m_list[i]->x() - 8, m_list[i]->geometry().bottom() - 2);
}

/// Picture and green name in the view with all items
class IconLink : public QAbstractButton
{
public:
    IconLink(const Item &i, int px, QWidget *parent) : QAbstractButton(parent), m_px(px), m_hover(new Hover(this))
    {
        setText(i.name);
        setIcon(Lin09::icon(i.icon, "preferences-other"));
        setToolTip(i.about);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::TabFocus);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        icon().paint(&p, QRect(2, (height() - m_px) / 2, m_px, m_px));
        QFont f = m_px > 20 ? big(1.06) : font();
        f.setUnderline(underMouse() || hasFocus());
        p.setFont(f);
        p.setPen(underMouse() ? green().lighter(125) : green());
        p.drawText(rect().adjusted(m_px + (m_px > 20 ? 12 : 8), 0, -4, 0), Qt::AlignVCenter | Qt::TextWordWrap, text());
    }

private:
    int m_px;
    Hover *m_hover;
};

class IconGrid : public QWidget
{
public:
    IconGrid(int px, Panel *panel) : m_px(px)
    {
        QList<const Item *> l;
        for (const auto &i : Catalog::items())
            if (Catalog::available(i))
                l << &i;
        std::sort(l.begin(), l.end(), [](auto *a, auto *b) { return a->name.localeAwareCompare(b->name) < 0; });
        for (const auto *i : l) {
            auto *b = new IconLink(*i, px, this);
            QObject::connect(b, &QAbstractButton::clicked, panel, [panel, id = i->id] { panel->go(id); });
            m_list << b;
        }
        QSizePolicy s(QSizePolicy::Expanding, QSizePolicy::Preferred);
        s.setHeightForWidth(true);
        setSizePolicy(s);
    }
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int w) const override
    {
        const int n = columns(w);
        return (m_list.size() + n - 1) / n * rowHeight() + 10;
    }
    QSize sizeHint() const override { return {700, heightForWidth(700)}; }

protected:
    void resizeEvent(QResizeEvent *) override
    {
        const int n = columns(width()), w = width() / n;
        for (int i = 0; i < m_list.size(); ++i)
            m_list[i]->setGeometry(i % n * w, i / n * rowHeight(), w - 6, rowHeight() - 2);
    }

private:
    int columns(int w) const { return qMax(1, w / (m_px > 20 ? 222 : 205)); }
    int rowHeight() const { return m_px > 20 ? 45 : 25; }
    int m_px;
    QList<QWidget *> m_list;
};

// ---------------------------------------------------------------- pages

PageView::PageView(Panel *panel) : QWidget(panel), m_panel(panel) {}

Sheet::Sheet(Panel *panel, const QString &title, const QString &t) : PageView(panel)
{
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);
    m_area = new QScrollArea;
    m_area->setFrameShape(QFrame::NoFrame);
    m_area->setWidgetResizable(true);
    m_area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *w = new QWidget;
    m_area->setBackgroundRole(QPalette::Base);
    w->setBackgroundRole(QPalette::Base);
    w->setAutoFillBackground(true);
    m_body = new QVBoxLayout(w);
    m_body->setContentsMargins(24, 16, 26, 20);
    m_body->setSpacing(7);
    m_area->setWidget(w);
    v->addWidget(m_area, 1);
    if (!title.isEmpty())
        m_body->addWidget(label(title, 1.32, blue()));
    if (!t.isEmpty())
        m_body->addWidget(label(t));
    if (!title.isEmpty())
        m_body->addSpacing(8);
    m_keep = m_body->count();
}
void Sheet::addGap(int px) { m_body->addSpacing(px); }
QLabel *Sheet::text(const QString &t, qreal factor)
{
    endFacts();
    auto *l = label(t, factor);
    m_body->addWidget(l);
    return l;
}
void Sheet::section(const QString &t)
{
    endFacts();
    if (m_body->count() > m_keep)
        m_body->addSpacing(8);
    m_body->addWidget(new Heading(t));
}
void Sheet::factRow(const QString &name, QWidget *w)
{
    if (!m_facts) {
        m_facts = new QGridLayout;
        m_facts->setContentsMargins(12, 0, 0, 0);
        m_facts->setHorizontalSpacing(16);
        m_facts->setVerticalSpacing(5);
        m_facts->setColumnMinimumWidth(0, 150);
        m_facts->setColumnStretch(1, 1);
        m_body->addLayout(m_facts);
    }
    const int r = m_facts->rowCount();
    auto *n = label(name);
    m_facts->addWidget(n, r, 0, Qt::AlignTop);
    m_facts->addWidget(w, r, 1);
}
QLabel *Sheet::fact(const QString &name, const QString &value)
{
    auto *l = label(value);
    l->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::LinksAccessibleByMouse);
    l->setCursor(Qt::ArrowCursor);
    factRow(name, l);
    return l;
}
Link *Sheet::action(const QString &t, std::function<void()> f, const QIcon &i)
{
    endFacts();
    auto *l = new Link(t, nullptr, std::move(f));
    if (!i.isNull())
        l->setIcon(i);
    l->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
    l->wrap = false;
    auto *h = new QHBoxLayout;
    h->setContentsMargins(12, 0, 0, 0);
    h->addWidget(l);
    h->addStretch(1);
    m_body->addLayout(h);
    return l;
}
Link *Sheet::link(const QString &t, const QString &target, const QIcon &i)
{
    return action(t, [this, target] { m_panel->go(target); }, i);
}
void Sheet::bigLink(const QString &title, const QString &t, const QIcon &i, std::function<void()> f)
{
    endFacts();
    auto *h = new QHBoxLayout;
    h->setContentsMargins(8, 4, 0, 4);
    h->setSpacing(12);
    auto *pic = new QLabel;
    pic->setPixmap(i.pixmap(QSize(32, 32), devicePixelRatio()));
    pic->setFixedWidth(32);
    h->addWidget(pic, 0, Qt::AlignTop);
    auto *v = new QVBoxLayout;
    v->setSpacing(2);
    auto *l = new Link(title, nullptr, std::move(f));
    l->setFont(big(1.12));
    l->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
    l->wrap = false;
    v->addWidget(l, 0, Qt::AlignLeft);
    if (!t.isEmpty())
        v->addWidget(label(t));
    h->addLayout(v, 1);
    m_body->addLayout(h);
}
void Sheet::bigLink(const QString &title, const QString &t, const QString &i, const QString &target)
{
    bigLink(title, t, Lin09::icon(i, "preferences-other"), [this, target] { m_panel->go(target); });
}
void Sheet::add(QWidget *w, int indent, Qt::Alignment side)
{
    endFacts();
    if (!indent)
        return m_body->addWidget(w, 0, side);
    auto *h = new QHBoxLayout;
    h->setContentsMargins(indent, 0, 0, 0);
    h->addWidget(w, 1, side);
    m_body->addLayout(h);
}
void Sheet::add(QLayout *l) { endFacts(), m_body->addLayout(l); }
void Sheet::stretch() { endFacts(), m_body->addStretch(1); }
static void empty(QLayout *l, int keep)
{
    while (l->count() > keep) {
        auto *i = l->takeAt(l->count() - 1);
        if (i->widget())
            i->widget()->hide(), i->widget()->deleteLater();
        if (i->layout())
            empty(i->layout(), 0);
        delete i;
    }
}
void Sheet::clear() { endFacts(), empty(m_body, m_keep); }
QWidget *Sheet::foot()
{
    if (!m_foot) {
        m_foot = new QWidget;
        m_foot->setAutoFillBackground(true);
        auto *h = new QHBoxLayout(m_foot);
        h->setContentsMargins(14, 9, 14, 9);
        layout()->addWidget(m_foot);
    }
    return m_foot;
}

QWidget *block(Panel *panel, const QString &pic, int px, const QString &name, const QString &target, const QList<Task> &tasks, bool under)
{
    auto *w = new QWidget;
    auto *h = new QHBoxLayout(w);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(under ? 14 : 12);
    auto *i = new QLabel;
    i->setPixmap(Lin09::icon(pic, "preferences-other").pixmap(QSize(px, px), panel->devicePixelRatio()));
    i->setFixedWidth(px);
    h->addWidget(i, 0, Qt::AlignTop);
    auto *v = new QVBoxLayout;
    v->setSpacing(under ? 2 : 3);
    auto *t = new Link(name, nullptr, [panel, target] { panel->go(target); });
    t->color = green();
    t->setFont(big(under ? 1.22 : 1.15));
    t->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
    t->wrap = false;
    v->addWidget(t, 0, Qt::AlignLeft);
    Flow *flow = under ? nullptr : new Flow(true);
    for (const auto &x : tasks) {
        if (!Panel::isPage(x.target))
            continue;
        auto *l = new Link(x.text, nullptr, [panel, x] { panel->go(x.target); });
        l->wrap = false;
        l->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
        if (flow)
            flow->add(l);
        else
            v->addWidget(l, 0, Qt::AlignLeft);
    }
    if (flow)
        v->addWidget(flow);
    v->addStretch(1);
    h->addLayout(v, 1);
    return w;
}

namespace
{
/// "Adjust your computer's settings"
class Home : public Sheet
{
public:
    Home(Panel *panel, const QString &how) : Sheet(panel)
    {
        pane = false;
        body()->setContentsMargins(22, 14, 22, 16);
        auto *top = new QHBoxLayout;
        top->addWidget(label("Adjust your computer's settings", 1.32, blue(), false));
        top->addStretch(1);
        top->addWidget(label("View by:", 1, {}, false));
        auto *b = new QToolButton;
        b->setAutoRaise(true);
        b->setText(how == "large" ? "Large icons" : how == "small" ? "Small icons" : "Category");
        b->setPopupMode(QToolButton::InstantPopup);
        QPalette p = b->palette();
        p.setColor(QPalette::ButtonText, linkBlue());
        b->setPalette(p);
        auto *m = new QMenu(b);
        for (const auto &[id, name] : {std::pair{"category", "Category"}, {"large", "Large icons"}, {"small", "Small icons"}}) {
            auto *a = m->addAction(name, this, [this, id] {
                auto c = App::config();
                c.writeEntry("ViewBy", id);
                c.config()->syncNow();
                m_panel->go(QString(id) == "category" ? "home" : "all");
            });
            a->setCheckable(true);
            a->setChecked(how == id);
        }
        b->setMenu(m);
        top->addWidget(b);
        add(top);
        auto *line = new QFrame;
        line->setFrameShape(QFrame::HLine);
        line->setForegroundRole(QPalette::Midlight);
        add(line);
        gap(10);
        if (how != "category") {
            add(new IconGrid(how == "large" ? 32 : 16, panel));
            stretch();
            return;
        }
        auto *g = new QGridLayout;
        g->setHorizontalSpacing(30);
        g->setVerticalSpacing(20);
        g->setContentsMargins(26, 0, 0, 0);
        g->setColumnStretch(0, 1);
        g->setColumnStretch(1, 1);
        const auto &l = Catalog::categories();
        for (int i = 0; i < l.size(); ++i) {
            auto tasks = l[i].tasks;
            g->addWidget(block(panel, l[i].icon, 48, l[i].name, "cat:" + l[i].id, tasks, true), i % 4, i / 4);
        }
        add(g);
        stretch();
    }
};

class CategoryPage : public Sheet
{
public:
    CategoryPage(Panel *panel, const QString &id) : Sheet(panel)
    {
        for (const auto &i : Catalog::items())
            if (i.categories.contains(id) && Catalog::available(i)) {
                add(block(panel, i.icon, 32, i.name, i.id, i.tasks, false));
                gap(5);
            }
        stretch();
    }
};

class SearchPage : public Sheet
{
public:
    SearchPage(Panel *panel, const QString &words) : Sheet(panel)
    {
        const auto hits = Catalog::search(words);
        for (const auto &h : hits) {
            add(block(panel, h.item->icon, 32, h.item->name, h.item->id, h.tasks, false));
            gap(5);
        }
        if (hits.isEmpty()) {
            text(QString("No items match your search for \"%1\".").arg(words.toHtmlEscaped()));
            gap(6);
        }
        gap(8);
        action("Search Help and Support for \"" + words + "\"", [words] { run("lin09-help", {"--search", words}); }, Lin09::icon("help-browser"));
        stretch();
    }
};

/// Says that a service runs which nobody can reach through the firewall. It looks again every two seconds.
class FirewallBar : public QWidget
{
public:
    /// @p path is the unit of the service in systemd's list for this user
    FirewallBar(const QString &name, const QString &service, const QString &path, QWidget *parent) : QWidget(parent)
    {
        setAutoFillBackground(true);
        setBackgroundRole(QPalette::ToolTipBase);
        auto *h = new QHBoxLayout(this);
        h->setContentsMargins(24, 7, 14, 7);
        h->setSpacing(10);
        auto *picture = new QLabel;
        picture->setPixmap(icon("security-medium").pixmap(QSize(24, 24), devicePixelRatio()));
        auto *b = new QPushButton(icon("lin09-shield", "security-high"), "Allow " + name);
        h->addWidget(picture), h->addWidget(label("Other computers can't connect yet, because the firewall blocks " + name + "."), 1), h->addWidget(b);
        connect(b, &QPushButton::clicked, this, [=, this] {
            b->setEnabled(false);
            Firewall::letThrough(this, service, true, [=, this](const QString &) { b->setEnabled(true), look(service, path); });
        });
        auto *t = new QTimer(this);
        connect(t, &QTimer::timeout, this, [=, this] { look(service, path); });
        t->start(2000);
        hide();
        look(service, path);
    }

private:
    void look(const QString &service, const QString &path)
    {
        auto m = QDBusMessage::createMethodCall("org.freedesktop.systemd1", path, "org.freedesktop.DBus.Properties", "Get");
        m << QStringLiteral("org.freedesktop.systemd1.Unit") << QStringLiteral("ActiveState");
        auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [=, this] {
            w->deleteLater();
            const QDBusPendingReply<QDBusVariant> r = *w;
            setVisible(r.isValid() && r.value().variant().toString() == "active" && !Firewall::passes(service));
        });
    }
};

/// The engine that KDE's pages share. A part of their texts comes from its root context, and without one those stay empty.
static std::shared_ptr<QQmlEngine> pageEngine()
{
    static std::weak_ptr<QQmlEngine> shared;
    auto engine = shared.lock();
    if (!engine) {
        engine = std::make_shared<QQmlEngine>();
        KLocalization::setupLocalizedContext(engine.get());
        shared = engine;
    }
    return engine;
}

/// A settings module of KDE with the usual buttons under it
class ModulePage : public PageView
{
public:
    ModulePage(Panel *panel, const Tab &tab, const QStringList &args) : PageView(panel)
    {
        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(0);
        const auto meta = Catalog::module(tab.module);
        setAutoFillBackground(true);
        setBackgroundRole(QPalette::Base);
        QVariantList a;
        for (const auto &x : args)
            a << x;
        m_module = meta.isValid() ? KCModuleLoader::loadModule(meta, this, a, pageEngine()) : nullptr;
        if (!m_module || !m_module->widget()) {
            v->setContentsMargins(24, 16, 24, 16);
            v->addWidget(label(tab.text, 1.32, blue()));
            v->addWidget(label("This page is not installed."));
            v->addStretch(1);
            return;
        }
        m_shows = m_module->metaData().fileName().contains("/kinfocenter/");
        auto *w = m_module->widget();
        const bool qml = w->inherits("QQuickWidget") || w->findChild<QWidget *>() == nullptr || w->findChildren<QWidget *>().first()->inherits("QQuickWidget");
        if (tab.module == "kcm_krdpserver")
            v->addWidget(new FirewallBar("Remote Desktop", "rdp", "/org/freedesktop/systemd1/unit/app_2dorg_2ekde_2ekrdpserver_2eservice", this));
        if (!qml) {
            auto *top = new QVBoxLayout;
            top->setContentsMargins(24, 14, 24, 8);
            top->addWidget(label(tab.text, 1.32, blue()));
            v->addLayout(top);
            w->setContentsMargins(18, 0, 18, 12);
        }
        v->addWidget(w, 1);
        m_foot = new QWidget;
        m_foot->setAutoFillBackground(true);
        auto *h = new QHBoxLayout(m_foot);
        h->setContentsMargins(14, 9, 14, 9);
        m_help = new QPushButton("Help");
        m_defaults = new QPushButton("Restore Defaults");
        m_ok = new QPushButton("OK");
        m_cancel = new QPushButton("Cancel");
        m_apply = new QPushButton("Apply");
        h->addWidget(m_defaults);
        h->addWidget(m_help);
        h->addStretch(1);
        for (auto *b : {m_ok, m_cancel, m_apply}) {
            b->setMinimumWidth(82);
            h->addWidget(b);
        }
        v->addWidget(m_foot);
        connect(m_help, &QPushButton::clicked, this, [] { help("settings"); });
        connect(m_defaults, &QPushButton::clicked, m_module, [this] { m_module->defaults(); });
        connect(m_apply, &QPushButton::clicked, this, &ModulePage::save);
        connect(m_ok, &QPushButton::clicked, this, [this] {
            save();
            if (!m_module->needsSave())
                m_panel->step(-1);
        });
        connect(m_cancel, &QPushButton::clicked, this, [this] {
            m_module->load();
            m_module->setNeedsSave(false);
            m_panel->step(-1);
        });
        for (auto s : {&KCModule::needsSaveChanged, &KCModule::representsDefaultsChanged, &KCModule::buttonsChanged, &KCModule::authActionNameChanged})
            connect(m_module, s, this, &ModulePage::buttons);
        m_module->load();
        m_module->setNeedsSave(false);
        buttons();
    }
    bool leave() override
    {
        if (!m_module || !m_module->needsSave())
            return true;
        switch (ask(m_panel, "Control Panel", "Do you want to keep your changes?", "The settings on this page have been changed.", {"Apply", "Discard", "Cancel"}, 0, icon("dialog-question"))) {
        case 0: save(); return !m_module->needsSave();
        case 1: return true;
        default: return false;
        }
    }
    void refresh() override
    {
        if (m_module)
            m_module->load();
    }

private:
    void save()
    {
        m_module->save();
        buttons();
    }
    void buttons()
    {
        const auto b = m_shows ? KCModule::Buttons() : m_module->buttons();
        m_apply->setVisible(b & KCModule::Apply);
        m_ok->setVisible(b & KCModule::Apply);
        m_cancel->setVisible(b & KCModule::Apply);
        m_defaults->setVisible(b & KCModule::Default);
        m_help->setVisible(b & KCModule::Help);
        m_apply->setEnabled(m_module->needsSave());
        m_defaults->setEnabled(!m_module->representsDefaults());
        m_apply->setIcon(m_module->needsAuthorization() ? icon("lin09-shield", "security-high") : QIcon());
        m_foot->setVisible(b & (KCModule::Apply | KCModule::Default));
    }
    KCModule *m_module = nullptr;
    bool m_shows = false; // information, nothing to set
    QWidget *m_foot = nullptr;
    QPushButton *m_help = nullptr, *m_defaults = nullptr, *m_ok = nullptr, *m_cancel = nullptr, *m_apply = nullptr;
};
}

// ---------------------------------------------------------------- the window

namespace
{
/// The wheel moves the page, and not a value that happens to be under the pointer. It changes only what was clicked before.
class WheelGuard : public QObject
{
public:
    using QObject::QObject;
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (e->type() != QEvent::Wheel || !(qobject_cast<QComboBox *>(o) || qobject_cast<QAbstractSpinBox *>(o) || qobject_cast<QSlider *>(o)) || static_cast<QWidget *>(o)->hasFocus())
            return false;
        e->ignore(); // it goes on to the page
        return true;
    }
};
}

Panel::Panel()
{
    setWindowTitle("Control Panel");
    setWindowIcon(icon("org.lin09.controlpanel", "systemsettings"));
    setFrame(false, false);
    setStartSize({1010, 690});
    qApp->installEventFilter(new WheelGuard(this));
    // KDE's pages draw with the graphics card. Qt makes a window anew when the first part of that kind comes into it, and it
    // would vanish and come back. With this part, which nobody sees, the window is ready for them from the start.
    (new QRhiWidget(this))->hide();
    auto *bar = new GlassBar;
    auto *h = new QHBoxLayout(bar);
    h->setContentsMargins(4, 1, 6, 8);
    h->setSpacing(1);
    m_back = new OrbButton(true);
    m_forward = new OrbButton(false);
    m_back->setToolTip("Back");
    m_forward->setToolTip("Forward");
    m_address = new AddressBar;
    m_search = new SearchBox("Search Control Panel");
    m_search->setFixedWidth(240);
    h->addWidget(m_back);
    h->addWidget(m_forward);
    h->addSpacing(8);
    h->addWidget(m_address, 1);
    h->addSpacing(7);
    h->addWidget(m_search);
    setGlassBar(bar);
    auto *w = new QWidget;
    m_middle = new QHBoxLayout(w);
    m_middle->setContentsMargins(0, 0, 0, 0);
    m_middle->setSpacing(0);
    m_pane = new TaskPane;
    m_pane->setMinimumWidth(0);
    m_pane->setMaximumWidth(208);
    m_paneArea = new QScrollArea; // a long list must not make the window taller
    m_paneArea->setFrameShape(QFrame::NoFrame);
    m_paneArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_paneArea->setWidgetResizable(true);
    m_paneArea->setFixedWidth(208);
    m_paneArea->setWidget(m_pane);
    m_middle->addWidget(m_paneArea);
    setCentralWidget(w);
    connect(m_back, &QAbstractButton::clicked, this, [this] { step(-1); });
    connect(m_forward, &QAbstractButton::clicked, this, [this] { step(1); });
    connect(m_address, &AddressBar::go, this, [this](const QVariant &d) { go(d.toString()); });
    connect(m_address, &AddressBar::refresh, this, [this] {
        if (m_page && m_page->leave())
            load(at());
    });
    connect(m_address, &AddressBar::typed, this, [this](const QString &t) {
        const auto name = t.section('\\', -1).section('/', -1).trimmed();
        for (const auto &c : Catalog::categories())
            if (!c.name.compare(name, Qt::CaseInsensitive))
                return go("cat:" + c.id);
        for (const auto &i : Catalog::items())
            if (!i.name.compare(name, Qt::CaseInsensitive) || !i.id.compare(name, Qt::CaseInsensitive))
                return go(i.id);
        if (name.compare("Control Panel", Qt::CaseInsensitive) == 0)
            return go("home");
        run("lin09-explorer", {t});
    });
    m_address->fillMenu = [this](const QVariant &d, QMenu *m) {
        const auto t = d.toString();
        if (t.isEmpty() || t == "home")
            for (const auto &c : Catalog::categories())
                m->addAction(icon(c.icon), c.name, this, [this, c] { go("cat:" + c.id); });
        if (t == "home")
            m->addAction(icon("org.lin09.controlpanel", "systemsettings"), "All Control Panel Items", this, [this] { go("all"); });
        QString cat = t.startsWith("cat:") ? t.mid(4) : QString();
        if (!cat.isEmpty() || t == "all") {
            QList<const Item *> l;
            for (const auto &i : Catalog::items())
                if ((cat.isEmpty() || i.categories.contains(cat)) && Catalog::available(i))
                    l << &i;
            if (cat.isEmpty())
                std::sort(l.begin(), l.end(), [](auto *a, auto *b) { return a->name < b->name; });
            for (const auto *i : std::as_const(l))
                m->addAction(icon(i->icon, "preferences-other"), i->name, this, [this, i] { go(i->id); });
        } else if (const auto *i = Catalog::item(t.section('/', 0, 0)))
            for (int n = 0; n < i->tabs.size(); ++n)
                m->addAction(i->tabs[n].text, this, [this, i, n] { go(i->id + "/" + QString::number(n)); });
    };
    m_later = new QTimer(this);
    m_later->setSingleShot(true);
    m_later->setInterval(180);
    connect(m_later, &QTimer::timeout, this, [this] {
        const auto t = m_search->text().trimmed();
        if (m_page && !m_page->search.isEmpty())
            return m_page->filter(t);
        const bool searching = at().startsWith("search:");
        if (t.isEmpty()) {
            if (searching)
                step(-1);
            return;
        }
        if (searching)
            m_history[m_at] = "search:" + t, load(at());
        else
            go("search:" + t);
        m_search->setFocus();
    });
    connect(m_search, &QLineEdit::textEdited, m_later, qOverload<>(&QTimer::start));
}

void Panel::start(const QString &command)
{
    auto l = KShell::splitArgs(command);
    if (!l.isEmpty())
        run(l.takeFirst(), l);
}

bool Panel::isPage(const QString &target)
{
    if (target.startsWith("run:"))
        return !findProgram(target.mid(4).section(' ', 0, 0)).isEmpty();
    const auto t = target.section('?', 0, 0);
    if (t.contains(':') || t == "home" || t == "all")
        return true;
    const auto *i = Catalog::item(t.section('/', 0, 0));
    if (!i || !Catalog::available(*i))
        return false;
    if (!i->run.isEmpty())
        return true;
    const auto m = i->tabs.value(t.section('/', 1, 1).toInt()).module;
    return m.startsWith("own:") || Catalog::module(m).isValid();
}

QString Panel::resolved(QString t)
{
    if (t.startsWith("kcm:")) {
        int tab = 0;
        const auto name = t.mid(4).section('?', 0, 0), what = t.section('?', 1); // "what" is for the page, for example which connection
        const auto own = Catalog::replacement(name);
        const auto *i = Catalog::itemOf(name, &tab);
        t = !own.isEmpty() ? own : i ? i->id + "/" + QString::number(tab) + (what.isEmpty() ? QString() : "?" + what) : QStringLiteral("home");
    }
    // "mouse/2" of an item that is a window of its own: the third page of that window
    if (const auto *i = Catalog::item(t.section('?', 0, 0).section('/', 0, 0)); i && !i->run.isEmpty())
        t = i->run.startsWith("own:") ? i->run.mid(4) : "run:" + i->run + (t.contains('/') ? " " + t.section('/', 1, 1) : QString());
    return t;
}

void Panel::go(const QString &raw, bool newOne)
{
    QString t = resolved(raw);
    if (t.startsWith("run:"))
        return start(t.mid(4));
    if (t == "home" && App::config().readEntry("ViewBy", "category") != "category" && at() != "all" && m_at < 0)
        t = "all";
    if (t == "all" && App::config().readEntry("ViewBy", "category") == "category") {
        auto c = App::config();
        c.writeEntry("ViewBy", "large");
    }
    if (const auto *i = Catalog::item(t)) {
        if (!isPage(t)) // the first page that exists
            for (int n = 0; n < i->tabs.size(); ++n)
                if (isPage(i->id + "/" + QString::number(n))) {
                    t = i->id + "/" + QString::number(n);
                    break;
                }
    }
    if (m_page && !m_page->leave())
        return;
    if (m_at >= 0 && t != at())
        playSound("navigation-start");
    if (newOne && t != at()) {
        m_history.resize(m_at + 1);
        m_history << t;
        m_at = m_history.size() - 1;
    }
    load(t);
}

void Panel::step(int by)
{
    if (m_at + by < 0)
        return go("home");
    if (m_at + by >= m_history.size() || (m_page && !m_page->leave()))
        return;
    playSound("navigation-start");
    m_at += by;
    load(at());
}

PageView *Panel::make(const QString &t)
{
    if (t == "home" || t == "all")
        return new Home(this, t == "home" ? QStringLiteral("category") : App::config().readEntry("ViewBy", "large"));
    if (t.startsWith("cat:"))
        return new CategoryPage(this, t.mid(4));
    if (t.startsWith("search:"))
        return new SearchPage(this, t.mid(7));
    const auto path = t.section('?', 0, 0);
    const auto *i = Catalog::item(path.section('/', 0, 0));
    if (!i)
        return new Home(this, "category");
    const auto tab = i->tabs.value(path.section('/', 1, 1).toInt());
    if (tab.module.startsWith("own:"))
        if (auto *p = ownPage(tab.module.mid(4), this, t.section('?', 1)))
            return p;
    return new ModulePage(this, tab, t.section('?', 1).split(' ', Qt::SkipEmptyParts));
}

void Panel::load(const QString &t)
{
    QApplication::setOverrideCursor(Qt::BusyCursor);
    auto *p = make(t);
    if (m_page) {
        m_page->hide();
        m_page->deleteLater();
    }
    m_page = p;
    m_middle->addWidget(p, 1);
    m_paneArea->setVisible(p->pane);
    fillPane(t);
    crumbs(t);
    m_back->setEnabled(m_at > 0);
    m_forward->setEnabled(m_at + 1 < m_history.size());
    if (!t.startsWith("search:") && !m_search->text().isEmpty())
        m_search->clear();
    if (t.startsWith("search:") && m_search->text().trimmed() != t.mid(7))
        m_search->setText(t.mid(7));
    m_search->setPlaceholderText(p->search.isEmpty() ? QStringLiteral("Search Control Panel") : p->search);
    p->show();
    if (!t.startsWith("search:"))
        p->setFocus();
    QApplication::restoreOverrideCursor();
}

void Panel::crumbs(const QString &t)
{
    QList<Crumb> c{{"Control Panel", "home"}};
    QIcon i = icon("org.lin09.controlpanel", "systemsettings");
    QString title = "Control Panel";
    if (t == "all")
        c << Crumb{"All Control Panel Items", "all"}, title = c.last().text;
    else if (t.startsWith("cat:")) {
        if (const auto *k = Catalog::category(t.mid(4)))
            c << Crumb{k->name, t}, title = k->name, i = icon(k->icon);
    } else if (t.startsWith("search:"))
        title = t.mid(7) + " - Control Panel";
    else if (const auto *it = Catalog::item(t.section('?', 0, 0).section('/', 0, 0))) {
        // through the category that the user came from
        QString cat = it->categories.value(0);
        const auto before = m_history.value(m_at - 1);
        if (before.startsWith("cat:") && it->categories.contains(before.mid(4)))
            cat = before.mid(4);
        if (it->categories.isEmpty() || App::config().readEntry("ViewBy", "category") != "category")
            c << Crumb{"All Control Panel Items", "all"};
        else if (const auto *k = Catalog::category(cat))
            c << Crumb{k->name, "cat:" + k->id};
        c << Crumb{it->name, it->id};
        const int n = t.section('?', 0, 0).section('/', 1, 1).toInt();
        title = it->name;
        if (n > 0)
            c << Crumb{it->tabs.value(n).text, t}, title = it->tabs.value(n).text;
        i = icon(it->icon, "preferences-other");
    }
    m_address->setCrumbs(i, c);
    setWindowTitle(title);
}

void Panel::fillPane(const QString &t)
{
    m_pane->clear();
    if (!m_page->pane)
        return;
    const auto here = [this](const QString &text) { // the page that is shown now
        auto *l = label(text);
        QFont f = l->font();
        f.setBold(true);
        l->setFont(f);
        m_pane->addWidget(l);
    };
    m_pane->add("Control Panel Home", [this] { go(App::config().readEntry("ViewBy", "category") == "category" ? "home" : "all"); });
    m_pane->addGap(12);
    if (t.startsWith("cat:")) {
        for (const auto &c : Catalog::categories())
            if ("cat:" + c.id == t)
                here(c.name);
            else
                m_pane->add(c.name, [this, c] { go("cat:" + c.id); });
        m_pane->addStretch();
        return;
    }
    const auto *i = Catalog::item(t.section('?', 0, 0).section('/', 0, 0));
    if (!i) {
        m_pane->addStretch();
        return;
    }
    const int n = t.section('?', 0, 0).section('/', 1, 1).toInt();
    int pages = 0;
    for (const auto &x : i->tabs)
        pages += x.module.startsWith("own:") || Catalog::module(x.module).isValid();
    if (pages > 1 && m_page->tabs)
        for (int k = 0; k < i->tabs.size(); ++k) {
            const auto target = i->id + "/" + QString::number(k);
            if (!isPage(target))
                continue;
            if (k == n)
                here(i->tabs[k].text);
            else
                m_pane->add(i->tabs[k].text, [this, i, k, target] { go(k ? target : i->id); });
        }
    for (const auto &x : std::as_const(m_page->left))
        if (isPage(x.target))
            m_pane->add(x.text, [this, x] { go(x.target); });
    m_pane->addStretch();
    if (!i->also.isEmpty()) {
        m_pane->addHeading("See also");
        for (const auto &x : i->also)
            if (isPage(x.target))
                m_pane->add(x.text, [this, x] { go(x.target); });
    }
}

void Panel::keyPressEvent(QKeyEvent *e)
{
    if (e->matches(QKeySequence::Back) || (e->key() == Qt::Key_Left && e->modifiers() == Qt::AltModifier) || e->key() == Qt::Key_Backspace)
        step(-1);
    else if (e->matches(QKeySequence::Forward) || (e->key() == Qt::Key_Right && e->modifiers() == Qt::AltModifier))
        step(1);
    else if (e->key() == Qt::Key_Up && e->modifiers() == Qt::AltModifier)
        go("home");
    else if (e->key() == Qt::Key_F5)
        reload();
    else if ((e->modifiers() == Qt::ControlModifier && (e->key() == Qt::Key_E || e->key() == Qt::Key_F)) || e->key() == Qt::Key_F3)
        m_search->setFocus();
    else if (e->key() == Qt::Key_W && e->modifiers() == Qt::ControlModifier)
        close();
    else if (e->key() == Qt::Key_F1)
        help("settings");
    else if (e->key() == Qt::Key_F11)
        toggleFullScreen();
    else
        Window::keyPressEvent(e);
}
void Panel::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::BackButton)
        step(-1);
    else if (e->button() == Qt::ForwardButton)
        step(1);
    else
        Window::mousePressEvent(e);
}
void Panel::closeEvent(QCloseEvent *e)
{
    if (m_page && !m_page->leave())
        return e->ignore();
    Window::closeEvent(e);
}
