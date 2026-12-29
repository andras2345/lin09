// SPDX-License-Identifier: GPL-2.0-or-later
// "Indexing Options": what the search of files knows. Baloo keeps the index; "balooctl6" talks to it.
#include "sheets.h"
#include "system.h"
#include <QCheckBox>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDir>
#include <QGroupBox>
#include <QHeaderView>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QStorageInfo>
#include <QTabWidget>
#include <QTimer>
#include <QTreeWidget>

using namespace Lin09;

namespace
{
QString plainPath(QString p)
{
    while (p.size() > 1 && p.endsWith('/'))
        p.chop(1);
    return p;
}

/// Which folders are in the index. A folder that is not named itself is like the one that it is in.
struct Places {
    QStringList in, out;
    static Places now()
    {
        const Settings k("baloofilerc", "General");
        Places p;
        for (const auto &f : k.group.readPathEntry("folders", QStringList{QDir::homePath()}))
            p.in << plainPath(f);
        for (const auto &f : k.group.readPathEntry("exclude folders", QStringList()))
            p.out << plainPath(f);
        return p;
    }
    void save() const
    {
        Settings k("baloofilerc", "General");
        k.group.writePathEntry("folders", in, KConfig::Notify);
        k.group.writePathEntry("exclude folders", out, KConfig::Notify);
        k.config->syncNow();
    }
    static bool inside(const QString &p, const QString &folder) { return folder == "/" || p == folder || p.startsWith(folder + "/"); }
    bool has(const QString &p) const
    {
        qsizetype best = -1;
        bool yes = false;
        for (const auto &f : in)
            if (inside(p, f) && f.size() > best)
                best = f.size(), yes = true;
        for (const auto &f : out)
            if (inside(p, f) && f.size() > best)
                best = f.size(), yes = false;
        return yes;
    }
    void set(const QString &p, bool on)
    {
        const auto below = [&p](const QString &f) { return inside(f, p); };
        in.removeIf(below), out.removeIf(below);
        if (has(p) != on)
            (on ? in : out) << p;
    }
    bool operator==(const Places &) const = default;
};

void refresh() { QDBusConnection::sessionBus().call(QDBusMessage::createMethodCall("org.kde.baloo", "/", "org.kde.baloo.main", "updateConfig"), QDBus::NoBlock); }

QString shownName(const QString &p)
{
    if (p == QDir::homePath())
        return QDir::home().dirName() + " (your files)";
    if (p == "/")
        return "All drives";
    return p.startsWith(QDir::homePath() + "/") ? p.mid(QDir::homePath().size() + 1) : p;
}

// ---------------------------------------------------------------- "Indexed Locations"

class Tree : public QTreeWidget
{
public:
    explicit Tree(Places *p) : m_places(p)
    {
        setHeaderHidden(true);
        setMinimumHeight(230);
        for (const auto &top : roots())
            topLevel(top);
        connect(this, &QTreeWidget::itemExpanded, this, &Tree::fill);
        connect(this, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *i) {
            m_places->set(i->data(0, Qt::UserRole).toString(), i->checkState(0) == Qt::Checked);
            QSignalBlocker b(this);
            mark(i);
            changed();
        });
        topLevelItem(0)->setExpanded(true);
    }
    std::function<void()> changed = [] {};

private:
    static QStringList roots()
    {
        QStringList l{QDir::homePath()};
        for (const auto &s : QStorageInfo::mountedVolumes())
            if (const auto p = s.rootPath(); s.isValid() && s.isReady() && (p.startsWith("/run/media/") || p.startsWith("/mnt/") || p.startsWith("/media/")))
                l << p;
        return l;
    }
    void topLevel(const QString &p)
    {
        QSignalBlocker b(this);
        auto *i = make(p, shownName(p), icon(p == QDir::homePath() ? "user-home" : "drive-harddisk", "folder"));
        addTopLevelItem(i);
    }
    QTreeWidgetItem *make(const QString &p, const QString &name, const QIcon &pic)
    {
        auto *i = new QTreeWidgetItem({name});
        i->setIcon(0, pic);
        i->setData(0, Qt::UserRole, p);
        i->setCheckState(0, m_places->has(p) ? Qt::Checked : Qt::Unchecked);
        if (!QDir(p).entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks).isEmpty())
            i->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
        return i;
    }
    void fill(QTreeWidgetItem *i)
    {
        if (i->childCount())
            return;
        QSignalBlocker b(this);
        const auto p = i->data(0, Qt::UserRole).toString();
        for (const auto &f : QDir(p).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name | QDir::LocaleAware | QDir::IgnoreCase))
            i->addChild(make(f.filePath(), f.fileName(), icon("folder")));
    }
    void mark(QTreeWidgetItem *i)
    {
        for (int k = 0; k < i->childCount(); ++k) {
            auto *c = i->child(k);
            c->setCheckState(0, m_places->has(c->data(0, Qt::UserRole).toString()) ? Qt::Checked : Qt::Unchecked);
            mark(c);
        }
    }
    Places *m_places;
};

void fillPlaces(QTreeWidget *t, const Places &p)
{
    t->clear();
    for (const auto &f : p.in) {
        QStringList without;
        for (const auto &x : p.out)
            if (Places::inside(x, f))
                without << (f == "/" ? x : x.mid(f.size() + 1));
        auto *i = new QTreeWidgetItem(t, {shownName(f), without.join("; ")});
        i->setIcon(0, icon(f == QDir::homePath() ? "user-home" : "folder"));
        i->setToolTip(0, f), i->setToolTip(1, without.join("\n"));
    }
}

QTreeWidget *placesList()
{
    auto *t = new QTreeWidget;
    t->setHeaderLabels({"Included Locations", "Exclude"});
    t->setRootIsDecorated(false);
    t->setSelectionMode(QAbstractItemView::NoSelection);
    t->header()->resizeSection(0, 190);
    return t;
}

bool modify(QWidget *window)
{
    const auto old = Places::now();
    auto p = old;
    Dialog d(window, "Indexed Locations");
    auto *t = new Tree(&p);
    d.body()->addWidget(PropertySheet::caption("&Change selected locations", t));
    d.body()->addWidget(t, 1);
    auto *sum = placesList();
    sum->setFixedHeight(110);
    d.body()->addWidget(PropertySheet::caption("S&ummary of selected locations", sum));
    d.body()->addWidget(sum);
    fillPlaces(sum, p);
    t->changed = [&] { fillPlaces(sum, p); };
    d.addButton("OK", true);
    d.addButton("Cancel");
    d.setMinimumWidth(430);
    if (d.choose() != 0 || p == old)
        return false;
    p.save();
    refresh();
    runLater(window, "balooctl6", {"check"});
    return true;
}

// ---------------------------------------------------------------- "Advanced Options"

/// Names of files that nobody searches for. Baloo has the same list built in; once it is changed it stands in the settings.
QStringList usualFilters()
{
    return {"*~", "*.part", "*.o", "*.la", "*.lo", "*.loT", "*.moc", "moc_*.cpp", "qrc_*.cpp", "ui_*.h", "cmake_install.cmake", "CMakeCache.txt", "CTestTestfile.cmake", "libtool", "config.status", "confdefs.h", "autom4te", "conftest", "confstat", "Makefile.am",
            "*.gcode", ".ninja_deps", ".ninja_log", "build.ninja", "*.csproj", "*.m4", "*.rej", "*.gmo", "*.pc", "*.omf", "*.aux", "*.tmp", "*.po", "*.vm*", "*.nvram", "*.rcore", "*.swp", "*.swap", "lzo", "litmain.sh", "*.orig", ".histfile.*", ".xsession-errors*",
            "*.map", "*.so", "*.a", "*.db", "*.qrc", "*.ini", "*.init", "*.img", "*.vdi", "*.vbox*", "vbox.log", "*.qcow2", "*.vmdk", "*.vhd", "*.vhdx", "*.sql", "*.sql.gz", "*.ytdl", "*.tfstate*", "*.class", "*.pyc", "*.pyo", "*.elc", "*.qmlc", "*.jsc", "*.fastq",
            "*.fq", "*.gb", "*.fasta", "*.fna", "*.gbff", "*.faa", "po", "CVS", ".svn", ".git", "_darcs", ".bzr", ".hg", "CMakeFiles", "CMakeTmp", "CMakeTmpQmake", ".moc", ".obj", ".pch", ".uic", ".npm", ".yarn", ".yarn-cache", "__pycache__", "node_modules", "node_packages",
            "nbproject", ".terraform", ".venv", "venv", "core-dumps", "lost+found"};
}

void advanced(QWidget *window, const std::function<void()> &then)
{
    PropertySheet d(window, "Advanced Options");
    Settings k("baloofilerc", "General"), basic("baloofilerc", "Basic Settings");
    auto *v = d.page("Index Settings");
    auto *b = PropertySheet::box(v, "File Settings");
    auto *on = PropertySheet::check(b, "&Index files on this computer", basic.get("Indexing-Enabled", true));
    auto *hidden = PropertySheet::check(b, "Index &hidden files and folders", k.get("index hidden folders", false));
    QObject::connect(on, &QCheckBox::toggled, hidden, &QWidget::setEnabled);
    hidden->setEnabled(on->isChecked());
    b = PropertySheet::box(v, "Troubleshooting");
    PropertySheet::row(b, {label("Delete and rebuild index", 1, {}, false), nullptr, PropertySheet::button("&Rebuild", [&d, then] {
        if (ask(&d, "Rebuild Index", "Do you want to rebuild the index?", "Rebuilding the index might take a long time. Some views and search results might be incomplete until rebuilding is finished.", {"OK", "Cancel"}) != 0)
            return;
        runLater(&d, "balooctl6", {"purge"}, [then](int, const QString &) { then(); });
    })});
    auto *more = new Link("Troubleshoot search and indexing", nullptr, [] { run("lin09-troubleshoot", {"search"}); });
    more->wrap = false;
    b->addWidget(more, 0, Qt::AlignLeft);
    b = PropertySheet::box(v, "Index location");
    b->addWidget(label("Current location:"));
    const auto place = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/baloo";
    b->addWidget(label(place + "\nSize: " + sizeText(QFileInfo(place + "/index").size())));
    v->addStretch(1);
    d.whenSaved([=] {
        Settings("baloofilerc", "General").set("index hidden folders", hidden->isChecked());
        refresh();
        if (on->isChecked() != Settings("baloofilerc", "Basic Settings").get("Indexing-Enabled", true))
            runLater(window, "balooctl6", {on->isChecked() ? "enable" : "disable"}, [then](int, const QString &) { then(); });
        else
            runLater(window, "balooctl6", {"check"});
        return true;
    });

    v = d.page("File Types");
    auto *l = new QListWidget;
    l->setMinimumHeight(170);
    l->addItems(k.get("exclude filters", usualFilters()));
    v->addWidget(PropertySheet::caption("Files and folders with these &names are not in the index:", l));
    v->addWidget(l, 1);
    auto *name = new QLineEdit;
    name->setPlaceholderText("*.tmp");
    auto *add = PropertySheet::button("&Add", [=, &d] {
        if (const auto t = name->text().trimmed(); !t.isEmpty() && l->findItems(t, Qt::MatchExactly).isEmpty())
            l->addItem(t), l->scrollToBottom(), name->clear(), d.setChanged(l);
    });
    auto *remove = PropertySheet::button("Remo&ve", [=, &d] {
        delete l->currentItem();
        d.setChanged(l);
    });
    remove->setEnabled(false);
    QObject::connect(l, &QListWidget::currentRowChanged, remove, [remove](int r) { remove->setEnabled(r >= 0); });
    PropertySheet::row(v, {name, add, remove});
    b = PropertySheet::box(v, "How should files be indexed?");
    const bool names = k.get("only basic indexing", false);
    PropertySheet::radio(b, "Index &Properties Only", names);
    auto *contents = PropertySheet::radio(b, "Index Properties and File &Contents", !names);
    d.whenSaved([=] {
        Settings s("baloofilerc", "General");
        QStringList now;
        for (int i = 0; i < l->count(); ++i)
            now << l->item(i)->text();
        if (now != s.get("exclude filters", usualFilters()))
            s.set("exclude filters", now);
        s.set("only basic indexing", !contents->isChecked());
        refresh();
        runLater(window, "balooctl6", {"check"});
        return true;
    });
    d.setFixedWidth(410);
    d.exec();
}
}

QDialog *indexingOptions()
{
    auto *d = new Dialog(nullptr, "Indexing Options");
    d->setWindowIcon(icon("lin09-search"));
    auto *h = new QHBoxLayout;
    auto *pic = new QLabel;
    pic->setPixmap(icon("lin09-search", "edit-find").pixmap(QSize(32, 32), qApp->devicePixelRatio()));
    h->addWidget(pic, 0, Qt::AlignTop), h->addSpacing(8);
    auto *count = label("Asking the index..."), *state = label({});
    auto *words = new QVBoxLayout;
    words->addWidget(count), words->addWidget(state);
    h->addLayout(words, 1);
    d->body()->addLayout(h);
    d->body()->addSpacing(8);
    auto *t = placesList();
    t->setMinimumHeight(190);
    d->body()->addWidget(PropertySheet::caption("&Index these locations:", t));
    d->body()->addWidget(t, 1);
    fillPlaces(t, Places::now());

    auto *pause = new QPushButton("&Pause");
    const auto look = [=] {
        runLater(d, "balooctl6", {"status"}, [=](int code, const QString &out) {
            static const QRegularExpression number("Total files indexed: ([\\d,. ]+)"), doing("Indexer state: ([^\\n]+)");
            const bool runs = code == 0 && !out.contains("not running") && !out.contains("disabled");
            const auto n = number.match(out).captured(1).remove(QRegularExpression("\\D")).toLongLong();
            const auto s = doing.match(out).captured(1).trimmed();
            const bool on = Settings("baloofilerc", "Basic Settings").get("Indexing-Enabled", true);
            count->setText(on ? QLocale().toString(n) + (n == 1 ? " item indexed" : " items indexed") : "Indexing is turned off");
            const bool paused = s.contains("Suspended");
            state->setText(!on ? "The search looks through the files themselves. That takes longer." : !runs ? "Indexing is not running." : paused ? "Indexing is paused." : s.startsWith("Idle") ? "Indexing complete." : "Indexing in progress. Search results might not be complete during this time.");
            pause->setEnabled(on && runs);
            pause->setText(paused ? "&Resume" : "&Pause");
        });
    };
    auto *change = new QPushButton("&Modify"), *more = new QPushButton("A&dvanced");
    PropertySheet::row(d->body(), {change, more, pause, nullptr});
    QObject::connect(change, &QPushButton::clicked, d, [=] {
        if (modify(d))
            fillPlaces(t, Places::now()), look();
    });
    QObject::connect(more, &QPushButton::clicked, d, [=] { advanced(d, look), look(); });
    QObject::connect(pause, &QPushButton::clicked, d, [=] {
        pause->setEnabled(false);
        runLater(d, "balooctl6", {pause->text() == "&Resume" ? "resume" : "suspend"}, [look](int, const QString &) { look(); });
    });
    d->body()->addSpacing(6);
    for (const auto &[text, f] : {std::pair<QString, std::function<void()>>{"How does indexing affect searches?", [] { run("lin09-help", {"search"}); }}, {"Troubleshoot search and indexing", [] { run("lin09-troubleshoot", {"search"}); }}}) {
        auto *l = new Link(text, nullptr, f);
        l->wrap = false;
        d->body()->addWidget(l, 0, Qt::AlignLeft);
    }
    d->addButton("Close", true);
    auto *timer = new QTimer(d);
    QObject::connect(timer, &QTimer::timeout, d, look);
    timer->start(3000);
    look();
    d->setMinimumWidth(430);
    return d;
}
