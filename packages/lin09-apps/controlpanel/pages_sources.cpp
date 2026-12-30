// SPDX-License-Identifier: GPL-2.0-or-later
// Lin09 Update, "Download sources": where updates and programs come from, and which server of a source sends them
#include "pages.h"
#include <KConfig>
#include <KConfigGroup>
#include <KIO/StoredTransferJob>
#include <QComboBox>
#include <QDir>
#include <QHeaderView>
#include <QLocale>
#include <QPushButton>
#include <QRadioButton>
#include <QTimer>
#include <QTreeWidget>
#include <QUrl>
#include <QUrlQuery>
#include <QVBoxLayout>
#include <QXmlStreamReader>

using namespace Lin09;

namespace
{
/// Those that come with Lin09, in this order. All others follow with the names from their files.
struct Known {
    QString id, name, text;
    QString warning = {}; ///< what happens without it
};
const QList<Known> &known()
{
    static const QString stale = "Lin09 then gets no updates for the system and for most programs, not even security updates.", newer = "New versions and security updates", testing = "New versions that are still tested";
    static const QList<Known> l{
        {"lin09", "Lin09", "Lin09's own programs and desktop", "Lin09 then gets no updates for its own programs and its desktop."},
        {"fedora", "Fedora", "The system and thousands of programs", "Lin09 then can't install programs from Fedora, and many updates that need them."},
        {"updates", "Fedora updates", newer, stale},
        {"fedora-cisco-openh264", "Cisco OpenH264", "H.264 videos in Firefox"},
        {"flatpak:flathub", "Flathub", "Programs from many makers"},
        {"rpmfusion-free", "RPM Fusion Free", "Open source programs that Fedora can't include"},
        {"rpmfusion-free-updates", "RPM Fusion Free updates", newer},
        {"rpmfusion-nonfree", "RPM Fusion Nonfree", "Closed source programs and drivers"},
        {"rpmfusion-nonfree-updates", "RPM Fusion Nonfree updates", newer},
        {"rpmfusion-nonfree-nvidia-driver", "NVIDIA graphics driver", "NVIDIA's official driver (RPM Fusion)"},
        {"fedora-nvidia", "NVIDIA graphics driver (negativo17)", "The same driver from another maker of packages"},
        {"fedora-nvidia-580", "NVIDIA graphics driver 580 (negativo17)", "The older long-term version"},
        {"rpmfusion-nonfree-steam", "Steam", "The shop for games (RPM Fusion)"},
        {"google-chrome", "Google Chrome", "The browser from Google"},
        {"updates-testing", "Fedora test updates", testing},
        {"rpmfusion-free-updates-testing", "RPM Fusion Free test updates", testing},
        {"rpmfusion-nonfree-updates-testing", "RPM Fusion Nonfree test updates", testing},
    };
    return l;
}

struct Server {
    QString country, url;
    bool near = false; ///< the source recommends it to this computer
    QString host() const { return QUrl(url).host(); }
};

struct Source {
    QString id, name, text, warning;
    bool on = false, wanted = false;
    bool missing = false;         ///< not on this computer, but Lin09 knows where to get it
    QString server, wantedServer; ///< the one that the user has chosen; empty: automatic
    QString only;                 ///< it has only this one
    QString list;                 ///< address of the list of its servers
    QList<Server> servers;
    enum { Unread, Reading, Read, Failed } state = Unread;
};

class Sources : public Sheet
{
public:
    explicit Sources(Panel *panel)
        : Sheet(panel, "Choose where Lin09 downloads updates and programs", "Lin09 looks for updates and programs in the sources that are selected. When you select a new one, its programs appear in Get Programs.")
    {
        tabs = false;
        left = {{"Check for updates", "update?check"}, {"Change settings", "update/1"}, {"View update history", "update/2"}, {"Get Programs", "run:lin09-getprograms"}, {"Updates: frequently asked questions", "run:lin09-help updates"}};
        m_tree = new QTreeWidget;
        m_tree->setColumnCount(3);
        m_tree->setHeaderLabels({"Source", "What it has", "Server"});
        m_tree->setRootIsDecorated(false);
        m_tree->setUniformRowHeights(true);
        m_tree->setMinimumHeight(230);
        body()->addWidget(m_tree, 1);
        section("Server");
        m_which = text({});
        m_automatic = new QRadioButton("Choose a server automatically (recommended)");
        add(m_automatic, 12);
        m_own = new QRadioButton("Always use this server:");
        m_servers = new QComboBox;
        m_servers->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        m_servers->setMinimumContentsLength(38);
        auto *h = new QHBoxLayout;
        h->setContentsMargins(12, 0, 0, 0);
        h->addWidget(m_own);
        h->addWidget(m_servers);
        h->addStretch(1);
        add(h);
        m_note = text({});
        // the list keeps its size, whatever a source has below it
        m_note->setMinimumHeight(2 * m_note->fontMetrics().lineSpacing());
        m_note->setAlignment(Qt::AlignTop);
        for (QWidget *w : choices()) {
            auto p = w->sizePolicy();
            p.setRetainSizeWhenHidden(true);
            w->setSizePolicy(p);
        }
        auto *f = static_cast<QHBoxLayout *>(foot()->layout());
        f->addStretch(1);
        m_ok = new QPushButton("OK");
        m_ok->setIcon(icon("lin09-shield", "security-high"));
        auto *cancel = new QPushButton("Cancel");
        for (auto *b : {m_ok, cancel})
            b->setMinimumWidth(84), f->addWidget(b);
        connect(cancel, &QPushButton::clicked, this, [this] { m_panel->go("update"); });
        connect(m_ok, &QPushButton::clicked, this, &Sources::save);
        connect(m_tree, &QTreeWidget::currentItemChanged, this, [this] { show(); });
        connect(m_tree, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *i, int column) {
            if (auto *s = at(i); s && column == 0)
                s->wanted = i->checkState(0) == Qt::Checked;
        });
        connect(m_automatic, &QRadioButton::clicked, this, [this] { choose({}); });
        connect(m_own, &QRadioButton::clicked, this, [this] { choose(m_servers->currentData().toString()); });
        connect(m_servers, &QComboBox::activated, this, [this] { choose(m_servers->currentData().toString()); });
        show();
        read();
    }

private:
    Source *at(const QTreeWidgetItem *i) { return i ? &m_all[i->data(0, Qt::UserRole).toInt()] : nullptr; }
    Source *current() { return at(m_tree->currentItem()); }
    QList<QWidget *> choices() const { return {m_automatic, m_own, m_servers}; }

    // ------------------------------------------------ what is there

    void read()
    {
        m_tree->setEnabled(false), m_ok->setEnabled(false);
        // "dnf5 repo info" knows all this, too, but it downloads the lists of all packages first
        runLater(this, "dnf5", {"--dump-variables", "--dump-repo-config=*"}, [this](int, const QString &out) {
            packages(out);
            others();
            runLater(this, "flatpak", {"remotes", "--system", "--show-disabled", "--columns=name,title,url,options"}, [this](int code, const QString &out) {
                if (!code)
                    apps(out);
                fill();
            });
        });
    }
    /// Puts the values into an address from the file of a source
    QString filled(QString url) const
    {
        const auto names = m_variables.keys();
        for (auto n = names.crbegin(); n != names.crend(); ++n) // "releasever_major" before "releasever"
            url.replace('$' + *n, m_variables[*n]).replace("${" + *n + '}', m_variables[*n]);
        return url;
    }
    /// The other way round, so that a chosen server stays right after the next big update of the system
    QString general(QString url) const
    {
        if (!url.endsWith('/'))
            url += '/';
        for (const auto *name : {"releasever", "basearch"}) {
            const auto value = '/' + m_variables.value(name) + '/';
            if (const auto n = url.lastIndexOf(value); value.size() > 2 && n >= 0)
                url.replace(n, value.size(), QString("/$%1/").arg(name));
        }
        return url;
    }
    /// One paragraph has the variables, and each of the others a source as it is with the user's changes
    void packages(const QString &out)
    {
        QList<std::pair<QString, QMap<QString, QString>>> parts;
        for (const auto &l : out.split('\n', Qt::SkipEmptyParts)) {
            if (l.startsWith("======"))
                parts.append({l.section('"', 1, 1), {}});
            else if (const auto n = l.indexOf(" = "); n > 0 && n + 3 < l.size() && !parts.isEmpty())
                parts.last().second[l.left(n)] = l.mid(n + 3);
        }
        QHash<QString, QString> lists; // from the files, which don't have the user's changes
        for (const auto *folder : {"/etc/yum.repos.d", "/etc/distro.repos.d", "/usr/share/dnf5/repos.d"})
            for (const auto &f : QDir(folder).entryInfoList({"*.repo"}, QDir::Files)) {
                const KConfig config(f.filePath(), KConfig::SimpleConfig);
                for (const auto &id : config.groupList())
                    for (const auto *key : {"mirrorlist", "metalink"})
                        if (const auto url = config.group(id).readEntry(key); !url.isEmpty())
                            lists[id] = url;
            }
        for (const auto &[id, values] : std::as_const(parts)) {
            if (id.isEmpty()) {
                m_variables = values;
                continue;
            }
            Source s;
            s.id = id, s.name = values["name"].remove(" - " + m_variables["basearch"]);
            s.on = s.wanted = values["enabled"] == "1";
            if (!s.on && (id.endsWith("-source") || id.endsWith("-debuginfo"))) // for people who develop these programs
                continue;
            s.list = filled(lists[id]);
            const auto now = values["baseurl"].section(',', 0, 0);
            if (s.list.isEmpty())
                s.only = now;
            else if (values["metalink"].isEmpty() && values["mirrorlist"].isEmpty())
                s.server = s.wantedServer = general(now);
            m_all << s;
        }
    }
    /// RPM Fusion, which has most of what Fedora leaves out
    void others()
    {
        for (const auto *id : {"rpmfusion-free", "rpmfusion-nonfree"}) {
            if (std::any_of(m_all.begin(), m_all.end(), [&](const Source &s) { return s.id == id; }))
                continue;
            Source s;
            s.id = id, s.missing = true;
            m_all << s;
        }
    }
    void apps(const QString &out)
    {
        for (const auto &l : out.split('\n', Qt::SkipEmptyParts)) {
            const auto f = l.split('\t');
            Source s;
            s.id = "flatpak:" + f[0], s.name = f.value(1).isEmpty() ? f[0] : f[1], s.only = f.value(2), s.text = "Programs";
            s.on = s.wanted = !f.value(3).split(',').contains("disabled");
            m_all << s;
        }
    }
    void fill()
    {
        const auto place = [](const Source &s) {
            const auto &l = known();
            return std::find_if(l.begin(), l.end(), [&](const Known &k) { return k.id == s.id; }) - l.begin();
        };
        std::sort(m_all.begin(), m_all.end(), [&](const Source &a, const Source &b) { return std::pair(place(a), a.name) < std::pair(place(b), b.name); });
        for (int n = 0; n < m_all.size(); ++n) {
            auto &s = m_all[n];
            if (const auto k = place(s); k < known().size())
                s.name = known()[k].name, s.text = known()[k].text, s.warning = known()[k].warning;
            auto *i = new QTreeWidgetItem(m_tree, {s.name, s.text});
            i->setData(0, Qt::UserRole, n);
            i->setCheckState(0, s.on ? Qt::Checked : Qt::Unchecked);
            i->setToolTip(0, s.id.section(':', -1));
            showServer(i);
        }
        for (int c = 0; c < 2; ++c)
            m_tree->resizeColumnToContents(c), m_tree->setColumnWidth(c, m_tree->columnWidth(c) + 14);
        m_tree->setEnabled(true), m_ok->setEnabled(!m_all.isEmpty());
        m_tree->setCurrentItem(m_tree->topLevelItem(0));
        if (m_all.isEmpty())
            m_note->setText("The sources can't be read.");
    }
    void showServer(QTreeWidgetItem *i)
    {
        const auto *s = at(i);
        const auto url = s->only.isEmpty() ? s->wantedServer : s->only;
        i->setText(2, url.isEmpty() ? QStringLiteral("Automatic") : QUrl(url).host());
    }

    // ------------------------------------------------ the server of the selected source

    void show()
    {
        auto *s = current();
        for (QWidget *w : choices())
            w->setVisible(s && s->only.isEmpty() && !s->missing);
        m_note->clear();
        m_which->setText(!s ? QString() : s->only.isEmpty() ? "<b>" + s->name.toHtmlEscaped() + "</b>" : "<b>" + s->name.toHtmlEscaped() + "</b> has only one server: " + QUrl(s->only).host().toHtmlEscaped());
        if (s && s->missing)
            m_note->setText("When this source is turned on, you can choose a server for it here.");
        if (!s || !s->only.isEmpty() || s->missing)
            return;
        if (s->state == Source::Unread)
            readServers(s->id);
        m_servers->clear();
        const auto put = [&](const Server &x) { m_servers->addItem((x.country.isEmpty() ? QString() : x.country + ": ") + x.host(), x.url); };
        if (!s->wantedServer.isEmpty() && std::none_of(s->servers.begin(), s->servers.end(), [&](const Server &x) { return x.url == s->wantedServer; }))
            put({{}, s->wantedServer});
        for (const bool near : {true, false}) {
            if (!near && m_servers->count())
                m_servers->insertSeparator(m_servers->count());
            for (const auto &x : std::as_const(s->servers))
                if (x.near == near)
                    put(x);
        }
        m_servers->setCurrentIndex(qMax(0, m_servers->findData(s->wantedServer)));
        m_automatic->setChecked(s->wantedServer.isEmpty());
        m_own->setChecked(!s->wantedServer.isEmpty());
        const bool any = m_servers->count() > 0;
        m_own->setEnabled(any), m_servers->setEnabled(any);
        m_note->setText(s->state == Source::Reading ? QStringLiteral("Looking for servers...")
                        : s->state == Source::Failed ? QStringLiteral("The list of servers could not be downloaded. Check the internet connection and open this page again.")
                                                     : QStringLiteral("Lin09 finds a server that is near and up to date by itself. A server that you choose can be late with new updates. The first servers in the list are recommended for your computer."));
    }
    void choose(const QString &url)
    {
        auto *s = current();
        if (!s)
            return;
        s->wantedServer = url;
        m_automatic->setChecked(url.isEmpty()), m_own->setChecked(!url.isEmpty());
        showServer(m_tree->currentItem());
    }
    void readServers(const QString &id)
    {
        const auto source = [this, id]() -> Source & { return *std::find_if(m_all.begin(), m_all.end(), [&](const Source &s) { return s.id == id; }); };
        source().state = Source::Reading;
        // the servers for this computer, and then those of the whole world
        const QUrl near(source().list);
        QUrl all = near;
        QUrlQuery q(near);
        q.addQueryItem("country", "global");
        all.setQuery(q);
        fetch(near, [this, source, all](const QList<Server> &first) {
            source().servers = first;
            for (auto &x : source().servers)
                x.near = true;
            fetch(all, [this, source](QList<Server> rest) {
                auto &s = source();
                rest.removeIf([&](const Server &x) { return std::any_of(s.servers.begin(), s.servers.end(), [&](const Server &y) { return y.url == x.url; }); });
                std::sort(rest.begin(), rest.end(), [](const Server &a, const Server &b) { return std::pair(a.country, a.host()) < std::pair(b.country, b.host()); });
                s.servers << rest;
                s.state = s.servers.isEmpty() ? Source::Failed : Source::Read;
                if (s.servers.size() == 1 && s.wantedServer.isEmpty())
                    s.only = s.servers[0].url;
                for (int i = 0; i < m_tree->topLevelItemCount(); ++i)
                    showServer(m_tree->topLevelItem(i));
                if (current() == &s)
                    show();
            });
        });
    }
    /// A list of servers of Fedora or RPM Fusion ("metalink")
    void fetch(const QUrl &from, std::function<void(const QList<Server> &)> then)
    {
        auto *job = KIO::storedGet(from, KIO::Reload, KIO::HideProgressInfo);
        QTimer::singleShot(20000, job, [job] { job->kill(KJob::EmitResult); });
        connect(job, &KJob::result, this, [this, job, then] {
            QList<Server> l;
            QXmlStreamReader x(job->data());
            while (!x.atEnd()) {
                if (x.readNext() != QXmlStreamReader::StartElement || x.name() != u"url" || x.attributes().value("protocol") != u"https")
                    continue;
                const auto country = x.attributes().value("location").toString();
                auto url = x.readElementText().trimmed();
                if (!url.endsWith("/repodata/repomd.xml"))
                    continue;
                l << Server{QLocale::territoryToString(QLocale::codeToTerritory(country)), general(url.chopped(19))};
            }
            then(l);
        });
    }

    // ------------------------------------------------ OK

    void save()
    {
        QStringList changes;
        for (const auto &s : std::as_const(m_all)) {
            if (s.on && !s.wanted && !s.warning.isEmpty() && ask(m_panel, "Lin09 Update", "Do you want to turn off \"" + s.name + "\"?", s.warning, {"Turn off", "Cancel"}, 1, icon("security-low")) != 0)
                return;
            if (s.on != s.wanted)
                changes << s.id + (s.missing ? "=add" : s.wanted ? "=on" : "=off");
            if (s.server != s.wantedServer)
                changes << s.id + '=' + (s.wantedServer.isEmpty() ? QStringLiteral("auto") : s.wantedServer);
        }
        if (changes.isEmpty())
            return m_panel->go("update");
        m_ok->setEnabled(false), m_tree->setEnabled(false);
        m_note->setText("Please wait while Lin09 changes the sources...");
        runLater(this, "pkexec", QStringList{"/usr/libexec/lin09-settings-helper", "sources"} + changes, [this](int code, const QString &out) {
            if (!code)
                return m_panel->go("update?check");
            m_ok->setEnabled(true), m_tree->setEnabled(true);
            show();
            if (code != 126 && code != 127) // no password was given
                error(m_panel, "Lin09 Update", "The sources could not be changed", out.trimmed());
        });
    }

    QList<Source> m_all;
    QMap<QString, QString> m_variables; ///< of the package manager: "releasever", "basearch"
    QTreeWidget *m_tree;
    QLabel *m_which, *m_note;
    QRadioButton *m_automatic, *m_own;
    QComboBox *m_servers;
    QPushButton *m_ok;
};
}

PageView *updateSourcesPage(Panel *panel, const QString &) { return new Sources(panel); }
