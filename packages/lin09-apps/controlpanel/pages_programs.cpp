// SPDX-License-Identifier: GPL-2.0-or-later
// Programs and Features: what is installed, and how to get rid of it
#include "pages.h"
#include "system.h"
#include "windowsfile.h"
#include "wine.h"
#include <KConfig>
#include <KConfigGroup>
#include <PackageKit/Daemon>
#include <PackageKit/Transaction>
#include <QClipboard>
#include <QDir>
#include <QFileInfo>
#include <QHeaderView>
#include <QLocale>
#include <QMenu>
#include <QProgressBar>
#include <QPushButton>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

using namespace Lin09;
using PackageKit::Daemon;
using PackageKit::Transaction;

namespace
{
struct Program {
    QString name, icon, publisher, version, about, web;
    QString package; ///< of rpm; empty for an app from Flathub
    QString app;     ///< Flatpak's reference
    Wine::Program windows; ///< a program for Windows has a key here
    QIcon picture;   ///< its own icon
    QString arch, release;
    QDateTime date;
    qint64 size = 0;
};

/// The package of "Lin09 Apps". This entry also stands for the programs of Lin09 that have packages of their own.
constexpr char lin09Apps[] = "lin09-apps";

/// Calls @p then once the package manager has finished and tidied up. A question must not be opened from inside its own signal.
void after(Transaction *t, QObject *context, std::function<void(bool good, const QString &why)> then)
{
    auto why = std::make_shared<QString>();
    QObject::connect(t, &Transaction::errorCode, context, [why](Transaction::Error, const QString &d) { *why = d; });
    QObject::connect(t, &Transaction::finished, context, [context, why, then](Transaction::Exit e) {
        QMetaObject::invokeMethod(context, [e, why, then] { then(e == Transaction::ExitSuccess, *why); }, Qt::QueuedConnection);
    });
}

/// Sorts sizes and dates by their value
class Row : public QTreeWidgetItem
{
public:
    using QTreeWidgetItem::QTreeWidgetItem;
    bool operator<(const QTreeWidgetItem &o) const override
    {
        const int c = treeWidget()->sortColumn();
        const auto a = data(c, Qt::UserRole + 1), b = o.data(c, Qt::UserRole + 1);
        return a.isValid() ? a.toLongLong() < b.toLongLong() : text(c).localeAwareCompare(o.text(c)) < 0;
    }
};

/// Fedora builds everything, so "who made it" has to come from the web address
QString publisher(const QString &package, const QString &vendor, const QString &web)
{
    if (package.startsWith("lin09"))
        return "Lin09";
    static const QList<QPair<QString, QString>> known{{"kde.org", "KDE"}, {"mozilla", "Mozilla"}, {"gnome.org", "GNOME"}, {"freedesktop.org", "freedesktop.org"}, {"videolan", "VideoLAN"}, {"libreoffice", "The Document Foundation"}, {"flatpak", "Flatpak"}, {"cockpit", "Cockpit"}, {"fedora", "Fedora Project"}, {"github.com", ""}, {"gitlab", ""}};
    for (const auto &[part, who] : known)
        if (web.contains(part)) {
            if (!who.isEmpty())
                return who;
            const auto p = web.section("//", 1).section('/', 1, 1); // the owner of the project there
            return p.isEmpty() ? vendor : p;
        }
    return vendor;
}

class Programs : public PageView
{
public:
    /// @p remove is the package to uninstall at once, after the usual question
    explicit Programs(Panel *panel, const QString &remove) : PageView(panel), m_unwanted(remove)
    {
        tabs = false;
        search = "Search Programs and Features";
        left = {{"View installed updates", "update/2"}, {"Turn Lin09 features on or off", "features"}, {"Get new programs", "run:lin09-getprograms"}};
        setAutoFillBackground(true);
        setBackgroundRole(QPalette::Base);
        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(0);
        auto *top = new QVBoxLayout;
        top->setContentsMargins(20, 14, 20, 12);
        top->setSpacing(6);
        top->addWidget(label("Uninstall or change a program", 1.32, blue()));
        top->addWidget(label("To uninstall a program, select it from the list and then click Uninstall, Change or Repair."));
        v->addLayout(top);
        m_bar = new CommandBar;
        auto *organize = new QMenu(this);
        auto *layout = organize->addMenu("Layout");
        m_showPane = layout->addAction("Details pane", this, [this](bool on) {
            m_pane->setVisible(on);
            App::config("Programs").writeEntry("DetailsPane", on);
        });
        m_showPane->setCheckable(true);
        organize->addSeparator();
        m_copy = organize->addAction(icon("edit-copy"), "Copy", QKeySequence::Copy, this, [this] { copy(); });
        organize->addAction(icon("view-refresh"), "Refresh", QKeySequence::Refresh, this, [this] { load(); });
        organize->addSeparator();
        organize->addAction(icon("window-close"), "Close", panel, &QWidget::close);
        m_bar->addMenu("Organize", organize);
        m_remove = new QAction("Uninstall", this);
        m_repair = new QAction("Repair", this);
        m_start = new QAction("Open", this);
        connect(m_remove, &QAction::triggered, this, &Programs::uninstall);
        connect(m_repair, &QAction::triggered, this, &Programs::repair);
        connect(m_start, &QAction::triggered, this, [this] {
            if (const auto *p = current())
                launch(p->package.isEmpty() ? p->app.section('/', 0, 0) : p->app);
        });
        for (auto *a : {m_remove, m_repair, m_start})
            m_buttons << m_bar->add(a);
        m_bar->addStretch();
        m_bar->addHelp("programs");
        v->addWidget(m_bar);
        m_tree = new QTreeWidget;
        m_tree->setFrameShape(QFrame::NoFrame);
        m_tree->setColumnCount(5);
        m_tree->setHeaderLabels({"Name", "Publisher", "Installed On", "Size", "Version"});
        m_tree->setRootIsDecorated(false);
        m_tree->setSortingEnabled(true);
        m_tree->setUniformRowHeights(true);
        m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
        m_tree->setTextElideMode(Qt::ElideRight);
        m_tree->sortByColumn(0, Qt::AscendingOrder);
        m_tree->header()->setStretchLastSection(true);
        v->addWidget(m_tree, 1);
        m_pane = new DetailsPane;
        v->addWidget(m_pane);
        const bool on = App::config("Programs").readEntry("DetailsPane", true);
        m_showPane->setChecked(on);
        m_pane->setVisible(on);
        connect(m_tree, &QTreeWidget::itemSelectionChanged, this, &Programs::selected);
        connect(m_tree, &QTreeWidget::itemActivated, this, &Programs::uninstall);
        connect(m_tree, &QWidget::customContextMenuRequested, this, [this](const QPoint &p) {
            const auto *x = m_tree->itemAt(p) ? current() : nullptr;
            if (!x)
                return;
            QMenu m;
            auto *first = m.addAction(m_remove->text(), this, &Programs::uninstall);
            first->setEnabled(m_remove->isEnabled());
            m.setDefaultAction(first);
            if (m_repair->isVisible())
                m.addAction("Repair", this, &Programs::repair);
            if (m_start->isVisible())
                m.addAction("Open", m_start, &QAction::trigger);
            m.addSeparator();
            m.addAction("Copy", this, [this] { copy(); });
            if (!x->web.isEmpty())
                m.addAction("Website", this, [w = x->web] { run("xdg-open", {w}); });
            m.exec(m_tree->viewport()->mapToGlobal(p));
        });
        selected();
        load();
    }
    void filter(const QString &words) override
    {
        m_words = words;
        for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
            auto *x = m_tree->topLevelItem(i);
            bool fits = true;
            const auto all = x->text(0) + "\n" + x->text(1) + "\n" + at(x)->about + "\n" + at(x)->package;
            for (const auto &w : words.split(' ', Qt::SkipEmptyParts))
                fits &= all.contains(w, Qt::CaseInsensitive);
            x->setHidden(!fits);
        }
        selected();
    }

private:
    const Program *at(const QTreeWidgetItem *i) const { return i ? &m_all[i->data(0, Qt::UserRole).toInt()] : nullptr; }
    static QIcon pictureOf(const Program &p) { return p.picture.isNull() ? icon(p.icon, "application-x-executable") : p.picture; }
    const Program *current() const { return at(m_tree->selectedItems().value(0)); }
    void copy()
    {
        QStringList l;
        for (auto *i : m_tree->selectedItems())
            l << QStringList{i->text(0), i->text(1), i->text(2), i->text(3).trimmed(), i->text(4)}.join('\t');
        QApplication::clipboard()->setText(l.join('\n'));
    }

    void load()
    {
        if (const auto *p = current())
            m_was = p->name;
        m_all.clear();
        m_tree->clear();
        const QDir dir("/usr/share/applications");
        QStringList files;
        for (const auto &f : dir.entryList({"*.desktop"}, QDir::Files, QDir::Name)) {
            if (QFileInfo::exists("/usr/share/lin09/hidden/applications/" + f))
                continue; // a part of the desktop that is not in the Start menu either
            const KConfig c(dir.filePath(f), KConfig::SimpleConfig);
            const auto g = c.group("Desktop Entry");
            const auto only = g.readXdgListEntry("OnlyShowIn"), notIn = g.readXdgListEntry("NotShowIn");
            if (g.readEntry("Type") == "Application" && !g.readEntry("NoDisplay", false) && !g.readEntry("Hidden", false) && (only.isEmpty() || only.contains("KDE")) && !notIn.contains("KDE"))
                files << dir.filePath(f);
        }
        runLater(this, "rpm", {"-q", "--whatprovides", "lin09-program", "--qf", "%{NAME}-%{VERSION}-%{RELEASE}.%{ARCH}\\t%{SIZE}\\n"}, [this, files](int code, const QString &out) {
            m_parts.clear(), m_partsSize = 0;
            if (!code)
                for (const auto &l : out.split('\n', Qt::SkipEmptyParts))
                    m_parts << l.section('\t', 0, 0), m_partsSize += l.section('\t', 1).toLongLong();
            loadPackages(files);
        });
        if (Wine::there())
            for (const auto &w : Wine::programs()) {
                Program p;
                p.name = w.name, p.publisher = w.publisher, p.version = w.version, p.about = w.about.isEmpty() ? QStringLiteral("Made for Windows") : w.about, p.web = w.web;
                p.date = w.date, p.size = w.size, p.windows = w, p.icon = "application-x-ms-dos-executable";
                p.picture = w.icon.endsWith(".ico", Qt::CaseInsensitive) ? QIcon(w.icon) : w.icon.isEmpty() ? QIcon() : WindowsFile::read(w.icon).icon;
                m_all << p;
            }
        if (findProgram("flatpak").isEmpty())
            return;
        runLater(this, "flatpak", {"list", "--app", "--columns=ref,name,version,size,origin,description,application,installation"}, [this](int, const QString &out) {
            for (const auto &x : out.split('\n', Qt::SkipEmptyParts)) {
                const auto f = x.split('\t');
                if (f.size() < 8)
                    continue;
                Program p;
                p.name = f[1], p.icon = f[6], p.version = f[2], p.app = f[0], p.publisher = f[4] == "flathub" ? QStringLiteral("Flathub") : f[4], p.about = f[5];
                p.web = f[4] == "flathub" ? "https://flathub.org/apps/" + f[6] : QString();
                const auto n = f[3].split(QChar(0xa0));
                const double v = n.value(0).toDouble();
                const auto unit = n.value(1).toUpper();
                p.size = qint64(v * (unit.startsWith('G') ? 1e9 : unit.startsWith('M') ? 1e6 : unit.startsWith('K') ? 1e3 : 1));
                const QFileInfo a(QString(f[7] == "user" ? QDir::homePath() + "/.local/share/flatpak" : QStringLiteral("/var/lib/flatpak")) + "/app/" + f[6]);
                p.date = a.lastModified();
                m_all << p;
            }
            fill();
        });
    }
    /// The packages that these files of the Start menu belong to
    void loadPackages(const QStringList &files)
    {
        runLater(this, "rpm", QStringList{"-qf", "--qf", "%{NAME}\\t%{VERSION}\\t%{RELEASE}\\t%{ARCH}\\t%{SIZE}\\t%{INSTALLTIME}\\t%{VENDOR}\\t%{URL}\\t%{SUMMARY}\\n"} + files, [this, files](int, const QString &out) {
            const auto l = out.split('\n');
            QHash<QString, int> seen;
            for (int i = 0; i < files.size() && i < l.size(); ++i) {
                const auto f = l[i].split('\t');
                if (f.size() < 9 || (f[0].startsWith("lin09-") && f[0] != lin09Apps))
                    continue;
                const KConfig c(files[i], KConfig::SimpleConfig);
                const auto g = c.group("Desktop Entry");
                const auto id = QFileInfo(files[i]).completeBaseName();
                // a package with several programs is listed once, with the name of the one that is named like it
                const bool main = id.section('.', -1).compare(f[0], Qt::CaseInsensitive) == 0 || id.compare(f[0], Qt::CaseInsensitive) == 0;
                if (seen.contains(f[0]) && !main)
                    continue;
                Program p;
                p.name = g.readEntry("Name"), p.icon = g.readEntry("Icon"), p.app = files[i];
                p.package = f[0], p.version = f[1], p.release = f[2], p.arch = f[3], p.size = f[4].toLongLong(), p.date = QDateTime::fromSecsSinceEpoch(f[5].toLongLong()), p.web = f[7], p.about = f[8];
                if (f[0] == lin09Apps)
                    p.name = "Lin09 Apps", p.icon = "org.lin09.programs", p.size += m_partsSize;
                p.publisher = publisher(f[0], f[6], f[7]);
                if (seen.contains(f[0]))
                    m_all[seen[f[0]]] = p;
                else
                    seen.insert(f[0], m_all.size()), m_all << p;
            }
            fill();
        });
    }
    void fill()
    {
        m_tree->clear();
        for (int n = 0; n < m_all.size(); ++n) {
            const auto &p = m_all[n];
            auto *i = new Row({p.name, p.publisher, dateText(p.date.date()), (p.size ? sizeText(p.size) : QString()) + "  ", p.version});
            i->setIcon(0, pictureOf(p));
            i->setData(0, Qt::UserRole, n);
            i->setData(2, Qt::UserRole + 1, p.date.toSecsSinceEpoch());
            i->setData(3, Qt::UserRole + 1, p.size);
            i->setTextAlignment(3, Qt::AlignRight | Qt::AlignVCenter);
            i->setToolTip(0, p.about);
            m_tree->addTopLevelItem(i);
            if (p.name == m_was || (!m_unwanted.isEmpty() && p.package == m_unwanted))
                m_tree->setCurrentItem(i);
        }
        if (const auto *p = current(); p && !m_unwanted.isEmpty() && p->package == m_unwanted) {
            m_unwanted.clear();
            QTimer::singleShot(0, this, &Programs::uninstall);
        }
        const int room = m_tree->viewport()->width();
        m_tree->setColumnWidth(0, qMax(200, room * 34 / 100));
        m_tree->setColumnWidth(1, qMax(120, room * 24 / 100));
        m_tree->setColumnWidth(2, 88), m_tree->setColumnWidth(3, 78);
        filter(m_words);
    }
    void selected()
    {
        const auto *p = current();
        for (auto *b : std::as_const(m_buttons))
            b->setVisible(p);
        m_copy->setEnabled(p);
        m_repair->setVisible(p && !p->package.isEmpty());
        m_start->setVisible(p && p->package != lin09Apps && p->windows.key.isEmpty()); // many programs in one entry, or none that is known
        m_remove->setText(p && p->package == lin09Apps ? "Change" : "Uninstall");
        if (p)
            m_buttons[1]->setVisible(!p->package.isEmpty()), m_buttons[2]->setVisible(m_start->isVisible());
        const qreal r = devicePixelRatio();
        if (p)
            return m_pane->show(pictureOf(*p).pixmap(QSize(48, 48), r), p->name, p->publisher, {{"Product version", p->version}, {"Size", p->size ? sizeText(p->size) : QString()}, {"Installed on", dateText(p->date.date())}, {"Comments", p->about}, {"Package", !p->windows.key.isEmpty() ? QString() : p->package.isEmpty() ? p->app : p->package}});
        qint64 all = 0;
        int n = 0;
        for (int i = 0; i < m_tree->topLevelItemCount(); ++i)
            if (!m_tree->topLevelItem(i)->isHidden())
                ++n, all += at(m_tree->topLevelItem(i))->size;
        m_pane->show(icon("org.lin09.programs").pixmap(QSize(48, 48), r), "Currently installed programs", {}, {{"Total size", sizeText(all)}, {"Programs", QString::number(n)}});
    }

    // ------------------------------------------------ removing

    struct Job : Dialog {
        Job(QWidget *parent, const QString &text) : Dialog(parent, "Programs and Features")
        {
            setInstruction(text, icon("org.lin09.programs"));
            bar = new QProgressBar;
            bar->setRange(0, 0);
            bar->setTextVisible(false);
            body()->addWidget(bar);
            setMinimumWidth(400);
            setWindowModality(Qt::WindowModal);
        }
        void reject() override {} // it can't be stopped half way
        QProgressBar *bar;
    };
    void fail(const QString &what, const QString &text) { error(m_panel, "Programs and Features", what, text); }

    void uninstall()
    {
        const auto *c = current();
        if (!c)
            return;
        const Program p = *c;
        if (p.package == lin09Apps) // some of them can be turned off
            return m_panel->go("features?apps");
        if (!p.windows.key.isEmpty()) {
            // the program brings its own uninstaller, which asks. A package has none.
            if (p.windows.package && ask(m_panel, "Programs and Features", "Are you sure you want to uninstall " + p.name + "?", {}, {"Yes", "No"}, 0, pictureOf(p)) != 0)
                return;
            auto *job = new Job(m_panel, "Please wait until " + p.name + " is uninstalled or changed");
            job->show();
            Wine::uninstall(this, p.windows, [this, job, p](const QString &e) {
                job->deleteLater();
                if (!e.isEmpty())
                    fail(p.name + " could not be removed", e);
                load();
                // many uninstallers go on by themselves after that
                auto *t = new QTimer(this);
                connect(t, &QTimer::timeout, this, [this, t, key = p.windows.key, n = 0, gone = false]() mutable {
                    if (!gone) {
                        const auto l = Wine::programs();
                        gone = std::none_of(l.begin(), l.end(), [&](const auto &x) { return x.key == key; });
                        if (gone)
                            load();
                        else if (++n > 150)
                            t->deleteLater();
                        return;
                    }
                    // a moment later the uninstaller has done the rest as well
                    t->deleteLater();
                    Wine::tidyMenu(this);
                });
                t->start(2000);
            });
            return;
        }
        if (p.package.isEmpty()) {
            if (ask(m_panel, "Programs and Features", "Do you want to uninstall " + p.name + "?", "Your settings and files of this app stay on the computer.", {"Uninstall", "Cancel"}, 0, icon(p.icon)) != 0)
                return;
            auto *job = new Job(m_panel, "Please wait while " + p.name + " is removed");
            job->show();
            // without "--noninteractive", which would also keep back the question for the password of an administrator
            runLater(this, "flatpak", {"uninstall", "-y", p.app}, [this, job, p](int code, const QString &out) {
                if (code) {
                    job->deleteLater();
                    if (!noPassword(out))
                        fail(p.name + " could not be removed", out.trimmed().section('\n', -1));
                    return load();
                }
                // what only this app needed can be larger than the app
                runLater(this, "flatpak", {"uninstall", "--unused", "-y", "--noninteractive"}, [this, job](int, const QString &) {
                    job->deleteLater();
                    load();
                });
            });
            return;
        }
        if (isNeeded(p, {p.package}))
            return;
        QApplication::setOverrideCursor(Qt::BusyCursor);
        whatGoes(p);
    }
    /// Asks the package manager what else would go with a package, and then the user
    void whatGoes(const Program &p)
    {
        auto *t = Daemon::resolve(p.package, Transaction::FilterInstalled);
        auto found = std::make_shared<QString>();
        connect(t, &Transaction::package, this, [found, p](Transaction::Info, const QString &i, const QString &) {
            if (Daemon::packageName(i) == p.package)
                *found = i;
        });
        after(t, this, [this, found, p](bool, const QString &) {
            if (found->isEmpty() && packagesInWork()) {
                QApplication::restoreOverrideCursor();
                return fail(p.name + " could not be removed", atWork);
            }
            if (found->isEmpty())
                return wakePackageKit(this, {}, [this, p](bool again) {
                    if (again)
                        return whatGoes(p);
                    QApplication::restoreOverrideCursor();
                    fail(p.name + " was not found", "The list is read again.");
                    load();
                });
            auto *s = Daemon::removePackages({*found}, true, false, Transaction::TransactionFlagSimulate);
            auto also = std::make_shared<QStringList>();
            connect(s, &Transaction::package, this, [also, p](Transaction::Info i, const QString &x, const QString &) {
                if ((i == Transaction::InfoRemoving || i == Transaction::InfoRemove) && Daemon::packageName(x) != p.package)
                    *also << Daemon::packageName(x);
            });
            after(s, this, [this, found, p, also](bool good, const QString &why) {
                QApplication::restoreOverrideCursor();
                reallyRemove(p, *found, *also, good ? QString() : why.isEmpty() ? QStringLiteral("The package manager refuses to remove it.") : plainError(why));
            });
        });
    }
    /// Says that Lin09 needs one of these packages. False if it needs none of them.
    bool isNeeded(const Program &p, const QStringList &packages)
    {
        static const QStringList needed{"lin09-", "plasma-workspace", "plasma-desktop", "kwin", "kernel", "systemd", "dnf5", "NetworkManager", "PackageKit", "plasma-login", "xdg-desktop-portal-kde", "sudo", "bash", "glibc"};
        for (const auto &n : packages)
            if (std::any_of(needed.begin(), needed.end(), [&n](const QString &x) { return n.startsWith(x); })) {
                message(m_panel, "Programs and Features", p.name + " is a part of Lin09", n == p.package ? QStringLiteral("Lin09 needs it, so it can't be uninstalled.") : "Lin09 needs it, so it can't be uninstalled. \"" + n + "\" would stop working.");
                return true;
            }
        return false;
    }
    void reallyRemove(const Program &p, const QString &id, const QStringList &also, const QString &problem)
    {
        if (isNeeded(p, also))
            return;
        if (!problem.isEmpty())
            return fail(p.name + " can't be removed", problem);
        QString text = "Your settings and files of this program stay on the computer.";
        if (!also.isEmpty())
            text = QString(also.size() == 1 ? "This package goes with it, because it needs it or nothing else uses it:" : "These %1 packages go with it, because they need it or nothing else uses them:").replace("%1", QString::number(also.size())) + "<br>" + QStringList(also.mid(0, 12)).join(", ") + (also.size() > 12 ? ", ..." : "") + "<br><br>" + text;
        if (ask(m_panel, "Programs and Features", "Do you want to uninstall " + p.name + "?", text, {"Uninstall", "Cancel"}, 0, icon(p.icon, "org.lin09.programs")) != 0)
            return;
        work("Please wait while " + p.name + " is removed", p.name + " could not be removed", [id] { return Daemon::removePackages({id}, true, true); });
    }
    void repair()
    {
        const auto *c = current();
        if (!c || c->package.isEmpty())
            return;
        const Program p = *c;
        if (ask(m_panel, "Programs and Features", "Do you want to repair " + p.name + "?", "Lin09 downloads the program again and replaces its files. Your settings and documents are not changed.", {"Repair", "Cancel"}, 0, icon(p.icon)) != 0)
            return;
        auto *job = new Job(m_panel, "Please wait while " + p.name + " is repaired");
        job->show();
        // PackageKit can't put the same version in again, so its own tool does it
        const auto all = QStringList{p.package + "-" + p.version + "-" + p.release + "." + p.arch} + (p.package == lin09Apps ? m_parts : QStringList());
        runLater(this, "pkexec", QStringList{"/usr/bin/dnf5", "reinstall", "-y"} + all, [this, job, p](int code, const QString &out) {
            job->deleteLater();
            if (code == 126 || code == 127) // no password was given
                return;
            if (code)
                fail(p.name + " can't be repaired", out.contains("not available") ? QStringLiteral("This version is no longer offered for download. Install the newest updates, and then try again.") : out.trimmed().section('\n', -3));
            load();
        });
    }
    void work(const QString &text, const QString &failed, const std::function<Transaction *()> &start)
    {
        auto *job = new Job(m_panel, text);
        job->show();
        packagesMayAsk();
        auto *t = start();
        connect(t, &Transaction::percentageChanged, job, [job, t] {
            job->bar->setRange(0, t->percentage() > 100 ? 0 : 100);
            job->bar->setValue(int(t->percentage()));
        });
        after(t, this, [this, job, failed](bool good, const QString &why) {
            job->deleteLater();
            if (!good && !noPassword(why))
                fail(failed, plainError(why));
            load();
        });
    }

    QList<Program> m_all;
    QString m_words, m_was, m_unwanted; ///< in the search box; the program that was selected; the package to uninstall at once
    QStringList m_parts; ///< packages that belong to "Lin09 Apps"
    qint64 m_partsSize = 0;
    CommandBar *m_bar;
    QAction *m_remove, *m_repair, *m_start, *m_copy, *m_showPane;
    QList<QToolButton *> m_buttons;
    QTreeWidget *m_tree;
    DetailsPane *m_pane;
};
}

PageView *programsPage(Panel *panel, const QString &args) { return new Programs(panel, args); }
