// SPDX-License-Identifier: GPL-2.0-or-later
// Turn Lin09 features on or off: services, large programs that are downloaded first, and Lin09's own programs that somebody can do without
#include "codecs.h"
#include "firewall.h"
#include "pages.h"
#include "../updater/updater.h"
#include "wine.h"
#include <QDBusConnection>
#include <QDBusMessage>
#include <QFileInfo>
#include <QLocale>
#include <QProgressBar>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

using namespace Lin09;

namespace
{
/// @p then gets what went wrong, or nothing
using Then = std::function<void(const QString &error)>;

struct Feature {
    QString group, name, text, unit;
    QStringList packages;
    QString there; ///< a program that is there when the packages are, or the file of a program of Lin09 for the Start menu
    QString service = {}; ///< other computers use it, so the firewall lets it through
    /// In the place of a unit, for what is neither a service nor only a package
    std::function<bool()> state = {};
    std::function<void(QObject *context, bool on, Then then)> turn = {};

    bool ofLin09() const { return there.endsWith(".desktop"); }
    bool isThere() const
    {
        const auto at = [this](const char *folder) { return QFileInfo::exists(folder + there); };
        return there.isEmpty() || (ofLin09() ? at("/usr/share/applications/") : !findProgram(there).isEmpty() || at("/usr/sbin/") || at("/usr/bin/"));
    }
    bool isOn() const { return isThere() && (state ? state() : unit.isEmpty() || Units::enabled(unit) || Units::state(unit) == "active"); }
};

/// A program of Lin09, which has a package of its own. @p more: packages that only it and other optional programs need
Feature program(const QString &group, const QString &id, const QString &name, const QString &text, const QStringList &more = {})
{
    return {group, name, text, {}, QStringList{"lin09-" + id} + more, "org.lin09." + id + ".desktop"};
}

void lookForFirmware(QObject *context, bool on, Then then)
{
    runLater(context, "pkexec", {"/usr/libexec/lin09-settings-helper", "firmware", on ? "yes" : "no"}, [then](int code, const QString &out) {
        // the page of Lin09 Update shows what it found before
        if (auto *u = Updater::self(); !code && u->state() != Updater::Unknown)
            u->check(false);
        then(!code ? QString() : code == 126 || code == 127 || out.isEmpty() ? cancelled : out);
    });
}

const QList<Feature> &features() // keep the texts short: about 50 characters fit beside the longest name
{
    static const QString accessories = "Accessories", games = "Games", media = "Media Features", cards = "lin09-cardgames";
    static const QList<Feature> l{
        program(accessories, "calculator", "Calculator", "Also for scientists, programmers and statistics"),
        program(accessories, "charmap", "Character Map", "All characters of a font, to copy them"),
        program(accessories, "paint", "Paint", "Draws pictures and changes photos"),
        program(accessories, "remotedesktop", "Remote Desktop Connection", "Shows the desktop of another computer in a window"),
        program(accessories, "scan", "Scan", "Gets pictures and documents from a scanner"),
        program(accessories, "snippingtool", "Snipping Tool", "Takes pictures of the screen"),
        program(accessories, "soundrecorder", "Sound Recorder", "Records sound with a microphone"),
        program(accessories, "stickynotes", "Sticky Notes", "Notes on the desktop"),
        program(accessories, "wordpad", "WordPad", "Writes letters and other documents"),
        {{}, "Bluetooth", "Wireless headphones, mice, phones", "bluetooth.service", {}, {}},
        {{}, "Containers (Podman)", "For software developers", {}, {"podman"}, "podman"},
        program({}, "gadgets", "Desktop gadgets", "Clock, weather and other small programs", {"lin09-shell-gadgets"}),
        {{}, "File sharing (Samba)", "Lets Windows computers open folders that you share", "smb.service", {"samba"}, "smbd", "samba"},
        {{}, "Firmware updates", "Lin09 Update also looks for new BIOS and firmware", {}, {"fwupd"}, "fwupdmgr", {}, &Updater::wantsFirmware, &lookForFirmware},
        program(games, "freecell", "FreeCell", "A card game that can almost always be won", {cards}),
        program(games, "minesweeper", "Minesweeper", "Find the mines without stepping on one"),
        program(games, "solitaire", "Solitaire", "The card game that everybody knows", {cards}),
        program(games, "spidersolitaire", "Spider Solitaire", "A card game with two decks", {cards}),
        program(media, "mediaplayer", "Media Player", "Plays music and videos"),
        {media, "More codecs", "H.265 and other videos and music, from RPM Fusion", {}, {}, {}, {}, &Codecs::there, &Codecs::turn},
        program(media, "photoviewer", "Photo Viewer", "Shows, turns and prints pictures"),
        {{}, "Mobile broadband", "Modems and SIM cards", "ModemManager.service", {}, {}},
        {{}, "Network discovery", "Finds printers, computers and shared folders", "avahi-daemon.service", {}, {}, "mdns"},
        {{}, "Printing", "The print service (CUPS)", "cups.service", {}, {}},
        {{}, "Secure Shell server", "Lets other computers sign in with a command line", "sshd.service", {"openssh-server"}, "sshd", "ssh"},
        {{}, "Virtual machines", "Runs other operating systems in a window", {}, {"virt-manager"}, "virt-manager"},
        {{}, "Windows programs (Wine)", "Runs many programs that were made for Windows", {}, {"wine"}, "wine"},
    };
    return l;
}

class Features : public Sheet
{
public:
    /// @p show: "apps" unfolds the groups with the programs of Lin09. The file of a program selects that one.
    Features(Panel *panel, const QString &show)
        : Sheet(panel, "Turn Lin09 features on or off",
                "To turn a feature on, select its check box. To turn a feature off, clear its check box. A filled box means that only part of the feature is turned on.<br><br>"
                "Lin09 deletes a program that you turn off, and downloads it again when you turn it on. Your files and settings stay.")
    {
        m_tree = new QTreeWidget;
        m_tree->setColumnCount(2);
        m_tree->setHeaderLabels({"Feature", "What it does"});
        m_tree->setMinimumHeight(290);
        QHash<QString, QTreeWidgetItem *> groups;
        for (const auto &f : features()) {
            auto *&g = groups[f.group];
            if (!g && !f.group.isEmpty()) {
                g = new QTreeWidgetItem(m_tree, {f.group});
                g->setFlags(g->flags() | Qt::ItemIsUserCheckable | Qt::ItemIsAutoTristate);
                g->setIcon(0, icon("folder"));
            }
            auto *i = g ? new QTreeWidgetItem(g) : new QTreeWidgetItem(m_tree);
            i->setText(0, f.name), i->setText(1, f.text);
            i->setIcon(0, f.ofLin09() ? icon(f.there.chopped(8), f.packages.first()) : icon("folder"));
            const bool on = f.isOn();
            i->setCheckState(0, on ? Qt::Checked : Qt::Unchecked);
            m_rows.push_back({&f, i, on});
            if (f.there == show)
                m_tree->setCurrentItem(i);
        }
        m_tree->expandAll(); // or the names in a folded group don't count for the width
        m_tree->resizeColumnToContents(0);
        auto *shown = m_tree->currentItem();
        for (auto *g : std::as_const(groups))
            if (g)
                g->setExpanded(show == "apps" || (shown && shown->parent() == g));
        if (shown)
            m_tree->scrollToItem(shown, QAbstractItemView::PositionAtCenter);
        body()->addWidget(m_tree, 1);
        m_wait = new QProgressBar;
        m_wait->setTextVisible(false);
        m_what = text({});
        add(m_wait);
        auto *h = static_cast<QHBoxLayout *>(foot()->layout());
        h->addStretch(1);
        m_apply = new QPushButton("Apply");
        m_apply->setMinimumWidth(90);
        m_apply->setIcon(icon("lin09-shield", "security-high"));
        h->addWidget(m_apply);
        connect(m_tree, &QTreeWidget::itemChanged, this, [this] { m_apply->setEnabled(!m_works && std::any_of(m_rows.begin(), m_rows.end(), [](const Row &r) { return r.wanted() != r.was; })); });
        connect(m_apply, &QPushButton::clicked, this, &Features::apply);
        works(false);
    }

private:
    struct Row {
        const Feature *feature;
        QTreeWidgetItem *item;
        bool was; ///< on, as far as this page knows
        bool wanted() const { return item->checkState(0) == Qt::Checked; }
    };
    using Rows = QList<Row *>;

    void works(bool on)
    {
        m_works = on;
        m_tree->setEnabled(!on), m_apply->setEnabled(false);
        m_what->setVisible(on), m_wait->setVisible(on);
    }
    void apply()
    {
        works(true);
        Rows out, in;
        for (auto &r : m_rows) {
            if (r.wanted() == r.was)
                continue;
            if (r.feature->ofLin09())
                (r.was ? out : in) << &r;
            else
                m_steps << [this, r = &r] { turn(r); };
        }
        // the programs of Lin09 go together and come together, so there is one question for the password and one download
        if (!in.isEmpty())
            m_steps.prepend([this, in] { change(in, true); });
        if (!out.isEmpty())
            m_steps.prepend([this, out] { change(out, false); });
        next();
    }
    void next()
    {
        if (m_steps.isEmpty())
            return works(false);
        m_wait->setRange(0, 0);
        m_what->setText(please());
        m_steps.takeFirst()();
    }
    void done(const Rows &rows, const QString &e)
    {
        if (!e.isEmpty() && e != cancelled)
            error(this, "Lin09 Features", names(rows) + " could not be changed", e);
        for (auto *r : rows) {
            r->was = e.isEmpty() && !r->feature->ofLin09() ? r->wanted() : r->feature->isOn();
            r->item->setCheckState(0, r->was ? Qt::Checked : Qt::Unchecked);
        }
        next();
    }
    static QString please() { return "Please wait while Lin09 makes changes to features. This might take several minutes."; }
    static QString names(const Rows &rows)
    {
        QStringList l;
        for (const auto *r : rows)
            l << "\"" + r->feature->name + "\"";
        return l.size() > 3 ? QString("%1 programs").arg(l.size()) : QLocale(QLocale::English).createSeparatedList(l);
    }
    std::function<void(qreal, const QString &)> progress(const Rows &rows)
    {
        return [this, what = names(rows).remove('"')](qreal v, const QString &t) {
            m_wait->setRange(0, v > 0 ? 1000 : 0); // moves while nobody knows how long it takes
            m_wait->setValue(qRound(v * 1000));
            m_what->setText(please() + "<br>" + what + ": " + t + "...");
        };
    }

    /// Programs of Lin09
    void change(const Rows &rows, bool on)
    {
        QStringList packages;
        for (const auto *r : rows)
            packages << r->feature->packages;
        packages.removeDuplicates();
        const auto then = [this, rows, packages](const QString &e) {
            if (packages.contains("lin09-gadgets")) // those on the desktop disappear, or come back
                tell("org.kde.plasmashell", "/Gadgets", "org.lin09.Gadgets", "Check");
            done(rows, e);
        };
        if (on)
            return installPackages(this, packages, progress(rows), then);
        for (const auto &r : m_rows) // the other card games need the cards too
            if (r.wanted())
                for (const auto &p : r.feature->packages)
                    packages.removeAll(p);
        removePackages(this, packages, progress(rows), [then, packages](const QString &e) {
            if (e.isEmpty() && packages.contains("lin09-stickynotes")) // the notes would stay on the desktop until the next start
                tell("org.lin09.stickynotes", "/MainApplication", "org.qtproject.Qt.QCoreApplication", "quit");
            then(e);
        });
    }
    /// Calls a program that runs, and does not wait for it
    static void tell(const QString &service, const QString &path, const QString &interface, const QString &method)
    {
        auto m = QDBusMessage::createMethodCall(service, path, interface, method);
        m.setAutoStartService(false);
        QDBusConnection::sessionBus().call(m, QDBus::NoBlock);
    }
    /// A service, programs of others, or a setting
    void turn(Row *row)
    {
        const auto &f = *row->feature;
        const bool on = row->wanted();
        const auto then = [this, row](const QString &e) { done({row}, e); };
        const auto unit = [this, &f, on, then](const QString &wrong) {
            if (wrong.isEmpty() && f.turn)
                return f.turn(this, on, then);
            if (!wrong.isEmpty() || f.unit.isEmpty())
                return then(wrong);
            Units::set(this, f.unit, on, [this, &f, on, then](const QString &e) { !e.isEmpty() || f.service.isEmpty() ? then(e) : Firewall::letThrough(this, f.service, on, then); });
        };
        if (on ? f.isThere() : f.turn || !f.unit.isEmpty() || !f.isThere()) // no packages to download or to remove here
            unit({});
        else if (on && f.there == "wine")
            Wine::install(this, progress({row}), then);
        else
            on ? installPackages(this, f.packages, progress({row}), unit) : removePackages(this, f.packages, progress({row}), unit);
    }

    std::vector<Row> m_rows;
    QList<std::function<void()>> m_steps;
    bool m_works = false;
    QTreeWidget *m_tree;
    QProgressBar *m_wait;
    QLabel *m_what;
    QPushButton *m_apply;
};
}

PageView *featuresPage(Panel *panel, const QString &args) { return new Features(panel, args); }
