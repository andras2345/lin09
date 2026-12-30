// SPDX-License-Identifier: GPL-2.0-or-later
// Get Programs: finds programs in the catalogs of Fedora and Flathub, and installs them
#include "dialogs.h"
#include "file.h"
#include "store.h"
#include "system.h"
#include "window.h"
#include <QAbstractListModel>
#include <QCommandLineParser>
#include <QCloseEvent>
#include <QComboBox>
#include <QDir>
#include <QFormLayout>
#include <QGridLayout>
#include <QListView>
#include <QMimeDatabase>
#include <QNetworkAccessManager>
#include <QNetworkDiskCache>
#include <QNetworkProxyFactory>
#include <QNetworkReply>
#include <QPainter>
#include <QPixmapCache>
#include <QProgressBar>
#include <QPushButton>
#include <QResizeEvent>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QStandardPaths>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QVBoxLayout>

using namespace Lin09;

struct Kind {
    const char *name, *icon, *about;
};
static constexpr Kind kinds[] = {{"Games", "applications-games", "Action, puzzles, racing, strategy"},     {"Internet", "applications-internet", "Browsers, mail, chat, downloads"},
                                 {"Music and Video", "applications-multimedia", "Players, editors, recorders"}, {"Pictures", "applications-graphics", "Painting, photos, 3D, drawing"},
                                 {"Office", "applications-office", "Texts, tables, notes, finances"},        {"Education", "applications-education", "Languages, maths, sky, science"},
                                 {"Programming", "applications-development", "Editors and tools for programmers"}, {"Tools", "applications-utilities", "For files, drives and the computer"}};
/// The programs on the first page. Those that the catalogs don't have are left out.
static const QStringList popular{"org.videolan.VLC", "org.mozilla.Thunderbird", "org.gimp.GIMP", "org.libreoffice.LibreOffice", "org.inkscape.Inkscape", "org.audacityteam.Audacity", "com.valvesoftware.Steam", "com.spotify.Client", "com.discordapp.Discord",
                                 "org.kde.krita", "com.obsproject.Studio", "org.kde.kdenlive", "org.blender.Blender", "org.telegram.desktop", "org.qbittorrent.qBittorrent", "net.supertuxkart.SuperTuxKart", "org.supertuxproject.SuperTux", "com.google.Chrome",
                                 "org.freecad.FreeCAD", "com.visualstudio.code", "org.keepassxc.KeePassXC", "org.prismlauncher.PrismLauncher", "com.usebottles.bottles", "org.gnome.Boxes"};

/// Words from the catalogs, never read as HTML
static QLabel *plain(const QString &text, qreal factor = 1, const QColor &color = {}, bool wrap = true)
{
    auto *l = label({}, factor, color, wrap);
    l->setTextFormat(Qt::PlainText);
    l->setText(text);
    return l;
}

static QPixmap picture(const Program &p, int size, qreal ratio)
{
    const auto key = QStringLiteral("%1@%2@%3").arg(p.id).arg(size).arg(ratio);
    QPixmap r;
    if (QPixmapCache::find(key, &r))
        return r;
    const QIcon i = p.icon.startsWith('/') ? QIcon(p.icon) : icon(p.icon, "application-x-executable");
    r = i.pixmap(QSize(size, size), ratio);
    if (r.isNull())
        r = icon("application-x-executable").pixmap(QSize(size, size), ratio);
    QPixmapCache::insert(key, r);
    return r;
}

/// Pictures with a name and a line below it, as in Explorer's view "Tiles"
class Tiles : public QListView
{
    Q_OBJECT
    class Model : public QAbstractListModel
    {
    public:
        using QAbstractListModel::QAbstractListModel;
        QList<const Program *> list;
        int rowCount(const QModelIndex &p = {}) const override { return p.isValid() ? 0 : list.size(); }
        QVariant data(const QModelIndex &i, int role) const override
        {
            const auto &p = *list[i.row()];
            return role == Qt::DisplayRole || role == Qt::AccessibleTextRole ? QVariant(p.name) : role == Qt::ToolTipRole || role == Qt::AccessibleDescriptionRole ? QVariant(p.summary) : QVariant();
        }
        void set(const QList<const Program *> &l)
        {
            beginResetModel();
            list = l;
            endResetModel();
        }
    };
    class Look : public QStyledItemDelegate
    {
    public:
        using QStyledItemDelegate::QStyledItemDelegate;
        QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override { return static_cast<Tiles *>(parent())->gridSize(); }
        void paint(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i) const override
        {
            const auto &x = *static_cast<const Model *>(i.model())->list[i.row()];
            QStyleOptionViewItem s(o);
            s.rect = o.rect.adjusted(2, 2, -2, -2);
            s.viewItemPosition = QStyleOptionViewItem::OnlyOne;
            o.widget->style()->drawPrimitive(QStyle::PE_PanelItemViewItem, &s, p, o.widget);
            const auto r = s.rect.adjusted(8, 0, -6, 0);
            p->drawPixmap(r.left(), r.top() + (r.height() - 48) / 2, picture(x, 48, o.widget->devicePixelRatioF()));
            const int h = o.fontMetrics.height(), left = r.left() + 58, w = r.right() - left;
            int y = r.top() + (r.height() - 3 * h) / 2;
            const auto line = [&](const QString &t, const QColor &c) {
                p->setPen(c);
                p->drawText(QRect(left, y, w, h), Qt::AlignLeft | Qt::AlignVCenter, o.fontMetrics.elidedText(t, Qt::ElideRight, w));
                y += h;
            };
            const auto gray = o.palette.color(QPalette::PlaceholderText);
            line(x.name, o.palette.color(QPalette::Text));
            line(x.summary, gray);
            if (const auto *work = Store::self()->work(x.id))
                line(work->text + (work->percent > 0 ? QStringLiteral(" %1%").arg(work->percent) : QString()), linkBlue());
            else if (x.installed())
                line("Installed", isDark(o.widget) ? QColor(120, 200, 110) : QColor(40, 120, 30));
            else {
                QStringList from;
                for (const auto &s : x.sources)
                    from << s.text();
                line(from.join(", "), gray);
            }
        }
    };

public:
    explicit Tiles(bool scrolls)
        : m_model(new Model(this)), m_scrolls(scrolls)
    {
        setModel(m_model);
        setItemDelegate(new Look(this));
        setFrameShape(QFrame::NoFrame);
        setViewMode(QListView::IconMode);
        setMovement(QListView::Static);
        setResizeMode(QListView::Adjust);
        setUniformItemSizes(true);
        setMouseTracking(true);
        viewport()->setAutoFillBackground(false);
        setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        if (!scrolls)
            setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        connect(this, &QListView::clicked, this, [this](const QModelIndex &i) { Q_EMIT chosen(m_model->list[i.row()]->id); });
        connect(this, &QListView::activated, this, [this](const QModelIndex &i) { Q_EMIT chosen(m_model->list[i.row()]->id); });
        connect(Store::self(), &Store::changed, viewport(), qOverload<>(&QWidget::update));
        lay(600);
    }
    void set(const QList<const Program *> &l)
    {
        m_model->set(l);
        lay(width());
    }
    int count() const { return m_model->rowCount(); }

Q_SIGNALS:
    void chosen(const QString &id);

protected:
    void resizeEvent(QResizeEvent *e) override
    {
        lay(e->size().width());
        QListView::resizeEvent(e);
    }

private:
    void lay(int w)
    {
        const int columns = qMax(1, w / 270), h = qMax(68, fontMetrics().height() * 3 + 16);
        setGridSize({qMax(200, (w - 2) / columns), h});
        if (!m_scrolls)
            setFixedHeight((m_model->rowCount() + columns - 1) / columns * h + 4);
    }
    Model *m_model;
    bool m_scrolls;
};

/// A picture of the screen from the internet. Shown small; a click shows it large.
class Shot : public QAbstractButton
{
public:
    Shot(const QString &small, const QString &large)
        : m_large(large)
    {
        setFixedSize(224, 126);
        setCursor(Qt::PointingHandCursor);
        setAccessibleName("Picture of the program");
        fetch(small, this, [this](const QPixmap &p) { m_picture = p, update(); });
        connect(this, &QAbstractButton::clicked, this, [this] {
            auto *d = new Dialog(window(), "Picture");
            d->setAttribute(Qt::WA_DeleteOnClose);
            auto *l = new QLabel("Loading...");
            l->setAlignment(Qt::AlignCenter);
            l->setMinimumSize(640, 360);
            d->body()->addWidget(l);
            d->addButton("Close", true);
            d->show();
            fetch(m_large, l, [l, d](const QPixmap &p) {
                const auto most = d->screen()->availableSize() - QSize(160, 220);
                l->setPixmap(p.width() > most.width() || p.height() > most.height() ? p.scaled(most, Qt::KeepAspectRatio, Qt::SmoothTransformation) : p);
                QTimer::singleShot(0, d, [d] { d->adjustSize(); });
            });
        });
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.fillRect(rect(), palette().alternateBase());
        if (!m_picture.isNull()) {
            const auto s = m_picture.size().scaled(size(), Qt::KeepAspectRatio);
            p.drawPixmap(QRect(QPoint((width() - s.width()) / 2, (height() - s.height()) / 2), s), m_picture);
        }
        p.setPen(underMouse() || hasFocus() ? linkBlue() : palette().color(QPalette::Mid));
        p.drawRect(rect().adjusted(0, 0, -1, -1));
    }
    void enterEvent(QEnterEvent *) override { update(); }
    void leaveEvent(QEvent *) override { update(); }

private:
    static void fetch(const QString &url, QObject *context, std::function<void(const QPixmap &)> then)
    {
        static auto *net = [] {
            auto *n = new QNetworkAccessManager(qApp);
            auto *c = new QNetworkDiskCache(n);
            c->setCacheDirectory(QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/pictures");
            c->setMaximumCacheSize(60 << 20);
            n->setCache(c);
            return n;
        }();
        QNetworkRequest r{QUrl(url)};
        r.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::PreferCache);
        auto *a = net->get(r);
        QObject::connect(a, &QNetworkReply::finished, context, [a, then] {
            QPixmap p;
            if (a->error() == QNetworkReply::NoError && p.loadFromData(a->readAll()))
                then(p);
            a->deleteLater();
        });
        QObject::connect(context, &QObject::destroyed, a, &QNetworkReply::abort);
    }
    QString m_large;
    QPixmap m_picture;
};

/// White, and scrolls only up and down
class Page : public QScrollArea
{
public:
    Page()
        : body(new QVBoxLayout)
    {
        setFrameShape(QFrame::NoFrame);
        setWidgetResizable(true);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        auto *w = new QWidget;
        w->setLayout(body);
        body->setContentsMargins(24, 14, 24, 18);
        body->setSpacing(8);
        setWidget(w);
        w->setAutoFillBackground(false);
        viewport()->setAutoFillBackground(true);
        viewport()->setBackgroundRole(QPalette::Base);
    }
    QVBoxLayout *body;
};

class ProgramPage : public Page
{
    Q_OBJECT
public:
    explicit ProgramPage(const Program &p)
        : m_p(p), m_source(p.source())
    {
        auto *top = new QHBoxLayout;
        top->setSpacing(18);
        auto *i = new QLabel;
        i->setPixmap(picture(p, 96, devicePixelRatioF()));
        i->setFixedSize(96, 96);
        top->addWidget(i, 0, Qt::AlignTop);
        auto *t = new QVBoxLayout;
        t->setSpacing(4);
        t->addWidget(plain(p.name, 1.7, blue()));
        if (!p.maker.isEmpty())
            t->addWidget(plain(p.maker, 1, palette().color(QPalette::PlaceholderText)));
        t->addWidget(plain(p.summary));
        auto *row = new QHBoxLayout;
        row->setSpacing(8);
        for (auto *b : {m_install, m_open, m_remove, m_cancel}) {
            b->setMinimumSize(96, 26);
            row->addWidget(b);
        }
        m_bar->setFixedWidth(220);
        m_bar->setTextVisible(false);
        row->addWidget(m_bar);
        row->addWidget(m_state);
        row->addStretch(1);
        t->addSpacing(6);
        t->addLayout(row);
        t->addStretch(1);
        top->addLayout(t, 1);
        body->addLayout(top);

        auto *facts = new QFormLayout;
        facts->setHorizontalSpacing(18);
        facts->setVerticalSpacing(4);
        const auto fact = [&](const QString &name, QWidget *w) {
            auto *n = new QLabel(name);
            n->setForegroundRole(QPalette::PlaceholderText);
            facts->addRow(n, w);
        };
        if (p.sources.size() > 1) {
            auto *c = new QComboBox;
            for (const auto &s : p.sources)
                c->addItem(s.text() + (s.version.isEmpty() ? QString() : "  (" + s.version + ")"));
            c->setCurrentIndex(m_source);
            c->setMaximumWidth(260);
            connect(c, &QComboBox::activated, this, [this](int n) { m_source = n, showSource(); });
            fact("Comes from:", c);
        } else {
            fact("Comes from:", new QLabel(p.sources.value(0).text()));
        }
        fact("Version:", m_version);
        fact("Size:", m_size);
        fact("License:", plain((p.free ? "Free and open source" : "Not open source") + (p.license.isEmpty() || p.license.startsWith("LicenseRef") ? QString() : " (" + p.license + ")")));
        if (!p.web.isEmpty())
            fact("Website:", new Lin09::Link(p.web, nullptr, [w = p.web] { run("xdg-open", {w}); }));
        body->addSpacing(4);
        body->addLayout(facts);
        if (!p.pictures.isEmpty()) {
            body->addWidget(new Heading("Pictures"));
            auto *strip = new QScrollArea;
            strip->setFrameShape(QFrame::NoFrame);
            strip->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
            auto *w = new QWidget;
            auto *l = new QHBoxLayout(w);
            l->setContentsMargins(0, 0, 0, 0);
            l->setSpacing(10);
            for (const auto &[small, large] : p.pictures.mid(0, 8))
                l->addWidget(new Shot(small, large));
            strip->setWidget(w);
            strip->viewport()->setAutoFillBackground(false);
            w->setAutoFillBackground(false);
            strip->setFixedHeight(126 + strip->horizontalScrollBar()->sizeHint().height() + 2);
            body->addWidget(strip);
        }
        body->addWidget(new Heading("Description"));
        auto *d = label(p.description.isEmpty() ? p.summary.toHtmlEscaped() : p.description);
        d->setTextInteractionFlags(Qt::TextSelectableByMouse);
        body->addWidget(d);
        body->addStretch(1);

        connect(m_install, &QPushButton::clicked, this, [this] { Store::self()->add(m_p, m_source, false); });
        connect(m_cancel, &QPushButton::clicked, this, [this] { Store::self()->cancel(m_p.id); });
        connect(m_open, &QPushButton::clicked, this, [this] {
            const auto &s = m_p.sources[m_source];
            launch(s.kind == Source::Flatpak ? s.name : m_p.launch.isEmpty() ? m_p.id : m_p.launch);
        });
        connect(m_remove, &QPushButton::clicked, this, [this] {
            const auto &s = m_p.sources[m_source];
            if (s.kind == Source::Package) // Programs and Features looks first what else would go with it
                return void(run("lin09-controlpanel", {"programs", s.name}));
            if (ask(window(), "Get Programs", "Do you want to uninstall " + m_p.name + "?", "Your settings and files of this app stay on the computer.", {"Uninstall", "Cancel"}, 0) == 0)
                Store::self()->add(m_p, m_source, true);
        });
        connect(Store::self(), &Store::changed, this, &ProgramPage::showState);
        showSource();
    }

private:
    void showSource()
    {
        const auto s = m_p.sources[m_source];
        m_version->setText(s.version.isEmpty() ? QString("Newest") : s.version);
        m_size->setText("Asking...");
        Store::self()->size(s, this, [this, n = m_source](qint64 down, qint64 there) {
            if (n == m_source)
                m_size->setText(!down && !there ? QString("Unknown") : !down ? sizeText(there) : !there ? sizeText(down) + " to download" : sizeText(down) + " to download, " + sizeText(there) + " on the drive");
        });
        showState();
    }
    void showState()
    {
        if (const auto *now = Store::self()->find(m_p.id))
            m_p.sources = now->sources;
        m_source = qMin<int>(m_source, m_p.sources.size() - 1);
        const auto *w = Store::self()->work(m_p.id);
        const bool there = m_p.sources[m_source].installed;
        m_install->setVisible(!w && !there);
        m_open->setVisible(!w && there);
        m_remove->setVisible(!w && there);
        m_cancel->setVisible(w);
        m_bar->setVisible(w);
        m_state->setVisible(w);
        if (w) {
            m_bar->setRange(0, w->percent < 0 ? 0 : 100);
            m_bar->setValue(qMax(0, w->percent));
            m_state->setText(w->text);
        }
    }
    Program m_p;
    int m_source;
    QPushButton *m_install = new QPushButton("Install"), *m_open = new QPushButton("Open"), *m_remove = new QPushButton("Uninstall"), *m_cancel = new QPushButton("Cancel");
    QProgressBar *m_bar = new QProgressBar;
    QLabel *m_state = new QLabel, *m_version = new QLabel, *m_size = new QLabel;
};

class Browser : public Window
{
    Q_OBJECT
public:
    explicit Browser(const QString &first)
    {
        setAttribute(Qt::WA_DeleteOnClose);
        setWindowTitle("Get Programs");
        setFrame(false, false);
        auto *bar = new GlassBar;
        auto *h = new QHBoxLayout(bar);
        h->setContentsMargins(4, 1, 6, 8);
        h->setSpacing(1);
        m_back->setToolTip("Back"), m_next->setToolTip("Forward");
        m_search->setFixedWidth(240);
        m_address->setEditable(false);
        h->addWidget(m_back);
        h->addWidget(m_next);
        h->addSpacing(8);
        h->addWidget(m_address, 1);
        h->addSpacing(7);
        h->addWidget(m_search);
        setGlassBar(bar);
        auto *w = new QWidget;
        m_middle = new QHBoxLayout(w);
        m_middle->setContentsMargins(0, 0, 0, 0);
        m_middle->setSpacing(0);
        m_pane->setFixedWidth(196);
        m_middle->addWidget(m_pane);
        setCentralWidget(w);
        connect(m_back, &QAbstractButton::clicked, this, [this] { step(-1); });
        connect(m_next, &QAbstractButton::clicked, this, [this] { step(1); });
        connect(m_address, &AddressBar::go, this, [this](const QVariant &d) { go(d.toString()); });
        connect(m_address, &AddressBar::refresh, this, [] { Store::self()->load(); });
        m_address->fillMenu = [this](const QVariant &d, QMenu *m) {
            if (d.toString() == "home")
                for (const auto &k : kinds)
                    m->addAction(icon(k.icon), k.name, this, [this, k] { go(QStringLiteral("kind:") + k.name); });
        };
        m_later.setSingleShot(true);
        m_later.setInterval(200);
        connect(&m_later, &QTimer::timeout, this, [this] {
            const auto t = m_search->text().trimmed();
            const bool searching = at().startsWith("search:");
            if (t.isEmpty())
                return searching ? step(-1) : void();
            if (searching)
                m_past[m_at] = "search:" + t, show_();
            else
                go("search:" + t);
            m_search->setFocus();
        });
        connect(m_search, &QLineEdit::textEdited, &m_later, qOverload<>(&QTimer::start));
        connect(Store::self(), &Store::loaded, this, &Browser::show_);
        connect(Store::self(), &Store::failed, this, [this](const QString &name, bool remove, const QString &why) { error(this, "Get Programs", name + (remove ? " could not be removed" : " could not be installed"), why); });
        connect(Store::self(), &Store::finished, this, [this](const QString &, bool) {
            if (at() == "mine")
                show_();
        });
        setStartSize({980, 680});
        go(first);
        Store::self()->load();
    }
    void open(const QString &where)
    {
        go(where);
        raise();
        activateWindow();
    }

protected:
    void closeEvent(QCloseEvent *e) override
    {
        if (!Store::self()->works().isEmpty() && ask(this, "Get Programs", "Programs are still being installed", "They are not finished when you close this window now.", {"Close", "Cancel"}, 1, icon("dialog-warning")) != 0)
            return e->ignore();
        Window::closeEvent(e);
    }

private:
    QString at() const { return m_past.value(m_at); }
    void go(const QString &where)
    {
        if (where != at()) {
            m_past = m_past.mid(0, m_at + 1);
            m_past << where;
            m_at = m_past.size() - 1;
        }
        show_();
    }
    void step(int by)
    {
        if (m_at + by < 0 || m_at + by >= m_past.size())
            return;
        m_at += by;
        show_();
    }

    void show_()
    {
        const auto kind = at().section(':', 0, 0), what = at().section(':', 1);
        const int down = m_page && m_shown == at() ? m_scroll() : 0;
        delete m_page;
        auto *s = Store::self();
        QList<Crumb> crumbs{{"Get Programs", "home"}};
        if (kind == "search") {
            crumbs << Crumb{"Search Results", at()};
            m_page = list(QStringLiteral("Search results for \"%1\"").arg(what), s->search(what), "No program fits these words.");
        } else if (kind == "type") {
            crumbs << Crumb{"Programs for a File", at()};
            const auto t = QMimeDatabase().mimeTypeForName(what);
            m_page = list("Programs that open files of the type \"" + (t.isValid() ? t.comment() : what) + "\"", s->opening(what), "The catalogs have no program for this kind of file. Try a search at the top.");
        } else if (kind == "kind") {
            crumbs << Crumb{what, at()};
            m_page = list(what, s->category(what), "No programs are in this list.");
        } else if (kind == "mine") {
            crumbs << Crumb{"Installed", at()};
            QList<const Program *> l;
            for (const auto &p : s->all())
                if (p.installed())
                    l << &p;
            m_page = list("Installed programs", l, "No programs are in this list.");
        } else if (kind == "program" && s->find(what)) {
            const auto &p = *s->find(what);
            crumbs << Crumb{p.name, at()};
            m_page = new ProgramPage(p);
        } else if (kind == "program" && !s->loading()) {
            m_page = list("The program was not found", {}, "The catalogs have no program with the name \"" + what + "\". Search for it at the top.");
        } else {
            m_page = s->loading() || s->all().isEmpty() ? wait() : home();
        }
        m_shown = at();
        m_middle->addWidget(m_page, 1);
        if (down)
            QTimer::singleShot(0, m_page, [this, down] {
                if (auto *a = m_page->findChild<QAbstractScrollArea *>())
                    a->verticalScrollBar()->setValue(down);
            });
        m_address->setCrumbs(icon("org.lin09.getprograms"), crumbs);
        m_back->setEnabled(m_at > 0);
        m_next->setEnabled(m_at + 1 < m_past.size());
        if (kind != "search" && !m_search->hasFocus())
            m_search->clear();
        fillPane();
    }
    int m_scroll() const
    {
        auto *a = qobject_cast<QAbstractScrollArea *>(m_page);
        if (!a)
            a = m_page->findChild<QAbstractScrollArea *>();
        return a ? a->verticalScrollBar()->value() : 0;
    }

    void fillPane()
    {
        m_pane->clear();
        m_pane->add("Get Programs Home", [this] { go("home"); });
        m_pane->addGap();
        for (const auto &k : kinds) {
            auto *l = m_pane->add(k.name, [this, k] { go(QStringLiteral("kind:") + k.name); });
            if (at() == QStringLiteral("kind:") + k.name) {
                auto f = l->font();
                f.setBold(true);
                l->setFont(f);
                l->color = palette().color(QPalette::WindowText);
            }
        }
        m_pane->addGap();
        m_pane->add("Installed programs", [this] { go("mine"); });
        m_pane->addStretch();
        m_pane->addHeading("See also");
        m_pane->add("Programs and Features", [] { run("lin09-controlpanel", {"programs"}); });
        m_pane->add("Lin09 Update", [] { run("lin09-controlpanel", {"update"}); });
        m_pane->add("Download sources", [] { run("lin09-controlpanel", {"update/3"}); });
        m_pane->add("Device Drivers", [] { run("lin09-controlpanel", {"drivers"}); });
        m_pane->add("Help", [] { help("programs"); });
    }

    QWidget *wait()
    {
        auto *w = new Page;
        w->body->addStretch(1);
        auto *l = label("Reading the catalogs of programs...", 1.15, blue());
        l->setAlignment(Qt::AlignCenter);
        w->body->addWidget(l);
        auto *b = new QProgressBar;
        b->setRange(0, 0);
        b->setTextVisible(false);
        b->setFixedWidth(240);
        w->body->addWidget(b, 0, Qt::AlignHCenter);
        w->body->addStretch(2);
        return w;
    }

    QWidget *list(const QString &title, const QList<const Program *> &programs, const QString &none)
    {
        if (programs.isEmpty() && (Store::self()->loading() || Store::self()->all().isEmpty()))
            return wait();
        auto *w = new QWidget;
        w->setAutoFillBackground(true);
        w->setBackgroundRole(QPalette::Base);
        auto *l = new QVBoxLayout(w);
        l->setContentsMargins(20, 14, 0, 0);
        l->setSpacing(8);
        auto *top = new QHBoxLayout;
        top->setContentsMargins(4, 0, 20, 0);
        top->addWidget(plain(title, 1.35, blue()), 1);
        top->addWidget(label(programs.size() == 1 ? QString("1 program") : QLocale().toString(programs.size()) + " programs", 1, palette().color(QPalette::PlaceholderText), false));
        l->addLayout(top);
        if (programs.isEmpty()) {
            l->addWidget(plain(none));
            l->addStretch(1);
            return w;
        }
        auto *t = new Tiles(true);
        connect(t, &Tiles::chosen, this, [this](const QString &id) { go("program:" + id); }, Qt::QueuedConnection);
        l->addWidget(t, 1);
        t->set(programs);
        return w;
    }

    QWidget *home()
    {
        const auto &all = Store::self()->all();
        const bool others = std::any_of(all.begin(), all.end(), [](const Program &p) { return std::any_of(p.sources.begin(), p.sources.end(), [](const Source &x) { return !x.origin.isEmpty(); }); });
        auto *w = new Page;
        w->body->addWidget(label("Get a program from the internet", 1.35, blue()));
        w->body->addWidget(label("All programs here are free of charge to download. They come from Fedora, which Lin09 is built on, and from Flathub, where many makers offer their programs themselves. Lin09 Update keeps them up to date." + QString(others ? " Programs from the download sources that you have selected are here too." : "")));
        w->body->addWidget(new Heading("Categories"));
        auto *g = new QGridLayout;
        g->setHorizontalSpacing(18);
        g->setVerticalSpacing(12);
        int n = 0;
        for (const auto &k : kinds) {
            auto *row = new QHBoxLayout;
            row->setSpacing(10);
            auto *i = new QLabel;
            i->setPixmap(icon(k.icon).pixmap(QSize(48, 48), devicePixelRatioF()));
            i->setFixedSize(48, 48);
            row->addWidget(i, 0, Qt::AlignTop);
            auto *t = new QVBoxLayout;
            t->setSpacing(1);
            auto *l = new Lin09::Link(k.name, nullptr, [this, k] { go(QStringLiteral("kind:") + k.name); });
            l->setFont(big(1.2));
            l->color = isDark(this) ? QColor(130, 200, 110) : QColor(0x1c, 0x6b, 0x1c);
            t->addWidget(l);
            t->addWidget(label(k.about));
            t->addStretch(1);
            row->addLayout(t, 1);
            g->addLayout(row, n / 2, n % 2);
            ++n;
        }
        w->body->addLayout(g);
        QList<const Program *> some;
        for (const auto &id : popular)
            if (const auto *p = Store::self()->find(id); p && !some.contains(p))
                some << p;
        if (!some.isEmpty()) {
            w->body->addWidget(new Heading("Popular programs"));
            auto *t = new Tiles(false);
            connect(t, &Tiles::chosen, this, [this](const QString &id) { go("program:" + id); }, Qt::QueuedConnection);
            w->body->addWidget(t);
            t->set(some);
        }
        if (!Store::self()->flathub())
            w->body->addWidget(label("The list of Flathub is not here yet. Lin09 fetches it when there is an internet connection.", 1, palette().color(QPalette::PlaceholderText)));
        w->body->addStretch(1);
        return w;
    }

    OrbButton *m_back = new OrbButton(true), *m_next = new OrbButton(false);
    AddressBar *m_address = new AddressBar;
    SearchBox *m_search = new SearchBox("Search programs");
    TaskPane *m_pane = new TaskPane;
    QHBoxLayout *m_middle;
    QPointer<QWidget> m_page;
    QTimer m_later;
    QStringList m_past;
    QString m_shown;
    int m_at = -1;
};

int main(int argc, char **argv)
{
    App app(argc, argv, {"getprograms", "Get Programs", "Finds programs on the internet and installs them.", true});
    QNetworkProxyFactory::setUseSystemConfiguration(true);
    static QPointer<Browser> window;
    const auto start = [](const QStringList &args, const QString &dir) {
        QCommandLineParser p;
        p.addOption({"category", "Shows a list of programs, for example Games", "name"});
        p.addOption({"program", "Shows one program", "id"});
        p.addOption({"search", "Searches for programs", "words"});
        p.addOption({"type", "Shows the programs that open a kind of file, for example application/pdf", "type"});
        p.addPositionalArgument("file", "A package (.rpm), a .flatpakref file or an address such as appstream://org.kde.krita");
        p.parse(QStringList{"lin09-getprograms"} + args);
        for (auto f : p.positionalArguments()) {
            if (f.startsWith("appstream:"))
                f = "program:" + f.section(':', 1).remove('/');
            else {
                installFile(f.startsWith("file:") ? QUrl(f).toLocalFile() : f.startsWith('/') ? f : dir + '/' + f);
                continue;
            }
            window ? window->open(f) : (window = new Browser(f))->show();
        }
        if (!p.positionalArguments().isEmpty())
            return;
        const auto where = p.isSet("category") ? "kind:" + p.value("category") : p.isSet("program") ? "program:" + p.value("program") : p.isSet("search") ? "search:" + p.value("search") : p.isSet("type") ? "type:" + p.value("type") : QString("home");
        window ? window->open(where) : (window = new Browser(where))->show();
    };
    QObject::connect(&app, &App::started, start);
    start(app.arguments().mid(1), QDir::currentPath());
    return app.exec();
}
#include "main.moc"
