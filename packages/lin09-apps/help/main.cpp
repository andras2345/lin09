// SPDX-License-Identifier: GPL-2.0-or-later
// Help and Support: short texts about Lin09, with a search
#include "dialogs.h"
#include "look.h"
#include "widgets.h"
#include "window.h"
#include <KConfigGroup>
#include <KOSRelease>
#include <KShell>
#include <KUser>
#include <QAbstractTextDocumentLayout>
#include <QActionGroup>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QKeyEvent>
#include <QPainter>
#include <QPrintDialog>
#include <QPrinter>
#include <QScrollBar>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTextBrowser>
#include <QTextFrame>
#include <QTextTable>
#include <QToolButton>

using namespace Lin09;

namespace
{
const QString Project = "https://github.com/andras2345/lin09";

struct Topic {
    QString id, title, category, words, text;
};

/// The files in /usr/share/lin09/help. The first line is the title, the second one tells the category and more search words.
QList<Topic> readTopics()
{
    QList<Topic> l;
    const QDir d(QStandardPaths::locate(QStandardPaths::GenericDataLocation, "lin09/help", QStandardPaths::LocateDirectory));
    for (const auto &name : d.entryList({"*.md"}, QDir::Files)) {
        QFile f(d.filePath(name));
        if (!f.open(QIODevice::ReadOnly))
            continue;
        const auto all = QString::fromUtf8(f.readAll());
        const auto about = all.section('\n', 1, 1); // <!-- Category: words words -->
        const auto inner = about.section("<!--", 1).section("-->", 0, 0);
        l << Topic{name.chopped(3), all.section('\n', 0, 0).section("# ", 1).trimmed(), inner.section(':', 0, 0).trimmed(), inner.section(':', 1).trimmed(), all.section('\n', 2)};
    }
    std::sort(l.begin(), l.end(), [](const Topic &a, const Topic &b) { return a.title.compare(b.title, Qt::CaseInsensitive) < 0; });
    return l;
}

const QStringList Categories{"Getting started", "Files and folders", "Programs", "Lin09's own programs", "Settings", "Network and internet", "Devices", "Security and maintenance"};

/// The blue band with the search box
class Band : public QWidget
{
public:
    Band() { setFixedHeight(54); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        Look::dark = isDark(this);
        QPainter p(this);
        QLinearGradient g(0, 0, 0, height());
        g.setColorAt(0, Look::c(0xeaf3fd)), g.setColorAt(1, Look::c(0xc9ddf4));
        p.fillRect(rect(), g);
        p.setPen(Look::c(0x9ab7d8));
        p.drawLine(QPointF(0, height() - .5), QPointF(width(), height() - .5));
    }
};

class Help : public Window
{
public:
    Help() : m_topics(readTopics())
    {
        setWindowTitle("Help and Support");
        setStartSize({720, 640});
        auto *bar = new GlassBar;
        auto *h = new QHBoxLayout(bar);
        h->setContentsMargins(4, 1, 6, 6);
        h->setSpacing(3);
        m_back = new OrbButton(true), m_forward = new OrbButton(false);
        m_back->setToolTip("Back"), m_forward->setToolTip("Forward");
        h->addWidget(m_back), h->addWidget(m_forward);
        h->addStretch(1);
        const auto button = [&](const QString &pic, const QString &other, const QString &tip, const QKeySequence &key, std::function<void()> then) {
            auto *b = new QToolButton;
            b->setIcon(icon(pic, other));
            b->setIconSize({22, 22});
            b->setAutoRaise(true);
            b->setToolTip(tip);
            b->setShortcut(key);
            connect(b, &QToolButton::clicked, this, std::move(then));
            h->addWidget(b);
            return b;
        };
        button("go-home", {}, "Help and Support home page", QKeySequence("Alt+Home"), [this] { go("home"); });
        button("document-print", {}, "Print", QKeySequence::Print, [this] { print(); });
        button("lin09-help-browse", "help-contents", "Browse Help", {}, [this] { go("browse"); });
        button("lin09-help-people", "system-help", "Learn about other support options", {}, [this] { go("support"); });
        auto *options = new QToolButton;
        options->setText("&Options");
        options->setAutoRaise(true);
        options->setPopupMode(QToolButton::InstantPopup);
        auto *menu = new QMenu(options);
        menu->addAction("Print...", this, [this] { print(); });
        menu->addAction("Browse Help", this, [this] { go("browse"); });
        menu->addSeparator();
        auto *size = menu->addMenu("Text Size");
        auto *g = new QActionGroup(this);
        const int now = App::config().readEntry("TextSize", 0);
        for (const auto &[name, step] : {std::pair("Largest", 4), std::pair("Larger", 2), std::pair("Medium", 0), std::pair("Smaller", -1)}) {
            auto *a = size->addAction(name, this, [this, step] {
                App::config().writeEntry("TextSize", step);
                load();
            });
            a->setCheckable(true), a->setChecked(step == now);
            g->addAction(a);
        }
        menu->addAction("Find (on this page)...", QKeySequence::Find, this, [this] { find(); });
        menu->addSeparator();
        menu->addAction("About Lin09", this, [this] { version(this); });
        options->setMenu(menu);
        h->addWidget(options);
        setGlassBar(bar);

        auto *w = new QWidget;
        auto *v = new QVBoxLayout(w);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(0);
        auto *band = new Band;
        auto *bh = new QHBoxLayout(band);
        m_search = new SearchBox("Search Help");
        m_search->setFixedWidth(330);
        bh->addStretch(1), bh->addWidget(m_search), bh->addStretch(1);
        v->addWidget(band);
        m_page = new QTextBrowser;
        m_page->setFrameShape(QFrame::NoFrame);
        m_page->setOpenLinks(false);
        m_page->document()->setDocumentMargin(22);
        v->addWidget(m_page, 1);
        auto *foot = new CommandBar;
        auto *more = new QAction(icon("lin09-help-people", "system-help"), "More support options", this);
        connect(more, &QAction::triggered, this, [this] { go("support"); });
        foot->add(more);
        foot->addStretch();
        m_where = new QLabel;
        m_where->setContentsMargins(0, 0, 10, 0);
        foot->addWidget(m_where);
        v->addWidget(foot);
        setCentralWidget(w);
        connect(m_back, &QAbstractButton::clicked, this, [this] { step(-1); });
        connect(m_forward, &QAbstractButton::clicked, this, [this] { step(1); });
        connect(m_search, &QLineEdit::returnPressed, this, [this] {
            if (const auto t = m_search->text().trimmed(); !t.isEmpty())
                go("search:" + t);
        });
        connect(m_page, &QTextBrowser::anchorClicked, this, [this](const QUrl &u) { link(u.toString(QUrl::FullyDecoded)); });
        for (const auto &[key, by] : {std::pair("Alt+Left", -1), std::pair("Alt+Right", 1)}) {
            auto *a = new QAction(this);
            a->setShortcut(QKeySequence(key));
            connect(a, &QAction::triggered, this, [this, by] { step(by); });
            addAction(a);
        }
    }
    void go(QString t)
    {
        if (t.isEmpty() || t == "index")
            t = "home";
        if (m_at >= 0 && m_history[m_at] == t)
            return load();
        if (m_at >= 0)
            m_scroll[m_at] = m_page->verticalScrollBar()->value();
        m_history.resize(m_at + 1), m_scroll.resize(m_at + 1);
        m_history << t, m_scroll << 0;
        ++m_at;
        load();
    }
    void focusSearch() { m_search->setFocus(); }
    /// "Lin09, version 1.0"
    static void version(QWidget *parent)
    {
        const KOSRelease os;
        Dialog d(parent, "About Lin09");
        auto *banner = new QLabel;
        const qreal scale = d.devicePixelRatioF();
        QPixmap x(QSize(460, 84) * scale);
        x.setDevicePixelRatio(scale);
        x.fill(Qt::transparent);
        QPainter p(&x);
        p.setRenderHint(QPainter::Antialiasing);
        icon("lin09-logo-icon", "start-here").paint(&p, QRect(104, 6, 72, 72));
        p.setPen(d.palette().text().color());
        p.setFont(big(3.4));
        p.drawText(QRect(184, 0, 280, 84), Qt::AlignVCenter, os.name());
        p.end();
        banner->setPixmap(x);
        d.body()->addWidget(banner);
        auto *line = new QFrame;
        line->setFrameShape(QFrame::HLine);
        d.body()->addWidget(line);
        const KUser user;
        d.body()->addWidget(label(QString("%1<br>Version %2 (Build %3)<br>Linux %4").arg(os.name(), os.version().toHtmlEscaped(), os.extraValue("LIN09_BUILD").toHtmlEscaped(), QSysInfo::kernelVersion().toHtmlEscaped())));
        d.body()->addWidget(label("Lin09 is free software, made of the work of thousands of people. You may use it for any purpose, look at how it works, change it, and give it to others. It comes without any warranty. It is built from Fedora Linux and KDE Plasma, and is not connected to or supported by either project."));
        auto *licence = label("The licenses of all parts are in the folder <a href=\"file:///usr/share/licenses\">/usr/share/licenses</a>.");
        d.body()->addWidget(licence);
        d.body()->addWidget(label(QString("This computer is used by:<br>&nbsp;&nbsp;&nbsp;%1").arg((user.property(KUser::FullName).toString().isEmpty() ? user.loginName() : user.property(KUser::FullName).toString()).toHtmlEscaped())));
        d.setMinimumWidth(500);
        d.addButton("OK", true);
        d.choose();
    }

protected:
    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::BackButton || e->button() == Qt::ForwardButton)
            step(e->button() == Qt::BackButton ? -1 : 1);
        else
            Window::mousePressEvent(e);
    }

private:
    void step(int by)
    {
        if (m_at + by < 0 || m_at + by >= m_history.size())
            return;
        m_scroll[m_at] = m_page->verticalScrollBar()->value();
        m_at += by;
        load();
    }
    void link(const QString &u)
    {
        const auto kind = u.section(':', 0, 0), what = u.section(':', 1);
        if (kind == "topic")
            go(what);
        else if (kind == "settings")
            run("lin09-controlpanel", {what});
        else if (kind == "run")
            start(KShell::splitArgs(what));
        else
            QDesktopServices::openUrl(QUrl(u));
    }
    void start(QStringList command)
    {
        const auto program = command.isEmpty() ? QString() : command.takeFirst();
        // some programs of Lin09 can be turned off. The card games are one program, but each has its own box.
        const bool cards = program == "lin09-solitaire";
        const auto file = "org.lin09." + (!cards ? program.section('-', 1) : command.contains("freecell") ? "freecell" : command.contains("spider") ? "spidersolitaire" : "solitaire") + ".desktop";
        const bool off = cards && QStandardPaths::locate(QStandardPaths::ApplicationsLocation, file).isEmpty();
        if (!off && run(program, command))
            return;
        if (!program.startsWith("lin09-"))
            return message(this, windowTitle(), "This program is not installed", "It may have been removed.");
        if (ask(this, windowTitle(), "This program is turned off", "You can turn it on again in Lin09 Features.", {"Open Lin09 Features", "Cancel"}) == 0)
            run("lin09-controlpanel", {"features?" + file});
    }
    const Topic *topic(const QString &id) const
    {
        const auto i = std::find_if(m_topics.begin(), m_topics.end(), [&](const Topic &t) { return t.id == id; });
        return i == m_topics.end() ? nullptr : &*i;
    }
    static QString item(const Topic &t) { return QString("- [%1](topic:%2)\n").arg(t.title, t.id); }
    QString home() const
    {
        return "# Find an answer quickly\n\nEnter a few words in the search box above.\n\n"
               "# Not sure where to start?\n\n"
               "- [How to get started with your computer](topic:start)\n"
               "- [Coming from Windows: where things are](topic:windows)\n"
               "- [Learn the basics: desktop, taskbar and Start menu](topic:desktop)\n"
               "- [Keyboard shortcuts](topic:keyboard)\n"
               "- [Browse Help topics](topic:browse)\n\n"
               "# More on the Lin09 page\n\n"
               "Look at the [Lin09 project page](" + Project + ") for news, downloads and the source code.\n";
    }
    QString browse() const
    {
        QString s = "# All Help topics\n\n";
        for (const auto &c : Categories) {
            s += "\n## " + c + "\n\n";
            for (const auto &t : m_topics)
                if (t.category == c)
                    s += item(t);
        }
        return s;
    }
    QString support() const
    {
        return "# More support options\n\n"
               "If you can't find an answer in Help, these places can.\n\n"
               "## Let Lin09 look for the problem\n\n"
               "- [Click to open Troubleshooting](settings:troubleshooting)\n"
               "- [Click to open the Action Center](settings:actioncenter)\n\n"
               "## Ask other people\n\n"
               "- [Lin09 project page](" + Project + "/issues): report a problem or ask about Lin09 itself.\n"
               "- [Ask Fedora](https://ask.fedoraproject.org): Lin09 is built from Fedora, so most answers fit.\n"
               "- [KDE forum](https://discuss.kde.org): about the desktop and its settings.\n\n"
               "## What to write\n\n"
               "Tell what you did, what happened and what you expected. Add the version of Lin09, which is on the page [System](settings:system).\n";
    }
    QString found(const QString &words) const
    {
        const auto w = words.toLower().split(QRegularExpression("[^\\p{L}\\p{N}+]+"), Qt::SkipEmptyParts);
        static const QSet<QString> small{"a", "an", "the", "to", "of", "in", "on", "my", "i", "how", "do", "does", "is", "can", "and", "or", "for", "with", "what", "it", "from"};
        QList<std::pair<int, const Topic *>> hits;
        for (const auto &t : m_topics) {
            const auto title = t.title.toLower(), more = t.words.toLower(), text = t.text.toLower();
            int score = 0, missing = 0;
            for (const auto &x : w) {
                if (small.contains(x) && w.size() > 1)
                    continue;
                // "printers" also finds "printer"
                const auto stem = x.size() > 4 && x.endsWith('s') ? x.chopped(1) : x;
                const int s = title.contains(stem) * 12 + more.contains(stem) * 8 + qMin<qsizetype>(4, text.count(stem));
                s ? score += s : ++missing;
            }
            if (score > 0)
                hits << std::pair(score / (1 + 2 * missing), &t);
        }
        std::stable_sort(hits.begin(), hits.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
        const auto shown = QString(words).toHtmlEscaped();
        if (hits.isEmpty())
            return "# No results for \"" + shown + "\"\n\nTry other or fewer words, for example the name of a program.\n\n- [Browse Help topics](topic:browse)\n- [More support options](topic:support)\n";
        int n = 1; // only what is about as good as the first one
        while (n < qMin<qsizetype>(hits.size(), 20) && hits[n].first * 6 >= hits[0].first)
            ++n;
        QString s = n == 1 ? "# 1 result for \"" + shown + "\"\n\n" : QString("# %1 best results for \"%2\"\n\n").arg(n).arg(shown);
        for (int i = 0; i < n; ++i)
            s += QString("%1. [%2](topic:%3)\n").arg(i + 1).arg(hits[i].second->title, hits[i].second->id);
        return s;
    }
    void load()
    {
        const auto t = m_history[m_at];
        QString text, where = "Help and Support";
        if (t == "home")
            text = home();
        else if (t == "browse")
            text = browse();
        else if (t == "support")
            text = support();
        else if (t.startsWith("search:"))
            text = found(t.mid(7)), where = "Search results";
        else if (const auto *x = topic(t)) {
            text = "# " + x->title + "\n\n" + x->text, where = x->category;
            QString more;
            for (const auto &o : m_topics) // the neighbours
                if (o.category == x->category && o.id != x->id && more.count('\n') < 6)
                    more += item(o);
            if (!text.contains("## See also") && x->category != "Lin09's own programs" && !more.isEmpty())
                text += "\n\n## See also\n\n" + more;
        } else
            text = "# This topic is missing\n\nThere is no Help topic with the name \"" + t.toHtmlEscaped() + "\" yet.\n\n- [Browse Help topics](topic:browse)\n";
        m_where->setText(where);
        m_search->setText(t.startsWith("search:") ? t.mid(7) : QString());
        QFont f = font();
        f.setPointSizeF(f.pointSizeF() * 1.05 + App::config().readEntry("TextSize", 0));
        m_text = text;
        m_page->document()->setDefaultFont(f);
        m_page->setMarkdown(text);
        dress(m_page->document(), isDark(this));
        m_page->verticalScrollBar()->setValue(m_scroll[m_at]);
        m_back->setEnabled(m_at > 0), m_forward->setEnabled(m_at + 1 < m_history.size());
    }
    /// Blue headings, room between the lines, quiet tables
    static void dress(QTextDocument *doc, bool dark)
    {
        const qreal size = doc->defaultFont().pointSizeF();
        doc->setDocumentMargin(22);
        QTextCursor c(doc);
        for (auto b = doc->begin(); b.isValid(); b = b.next()) {
            c.setPosition(b.position());
            QTextBlockFormat bf = b.blockFormat();
            const int level = bf.headingLevel();
            bf.setLineHeight(118, QTextBlockFormat::ProportionalHeight);
            if (level) {
                bf.setTopMargin(b == doc->begin() ? 0 : level == 1 ? 26 : 18);
                bf.setBottomMargin(level == 1 ? 8 : 5);
                c.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
                QTextCharFormat cf; // a new one, because Markdown's headings have a relative size that would win
                cf.setForeground(dark ? qApp->palette().link().color() : QColor(0x003399));
                cf.setFontPointSize(size * (level == 1 ? 1.55 : 1.18));
                c.setCharFormat(cf);
                c.setPosition(b.position());
            } else if (!c.currentTable())
                bf.setBottomMargin(b.textList() ? 4 : 9);
            c.setBlockFormat(bf);
        }
        for (auto *frame : doc->rootFrame()->childFrames())
            if (auto *t = qobject_cast<QTextTable *>(frame)) {
                auto tf = t->format();
                tf.setCellPadding(5), tf.setCellSpacing(0);
                tf.setBorder(1);
                tf.setBorderCollapse(true);
                tf.setBorderBrush(QColor(dark ? 0x56606e : 0xc9d5e4));
                tf.setTopMargin(8), tf.setBottomMargin(12);
                tf.setWidth(QTextLength(QTextLength::PercentageLength, 100));
                QList<QTextLength> widths(t->columns(), QTextLength(QTextLength::PercentageLength, 100. / t->columns()));
                tf.setColumnWidthConstraints(widths);
                t->setFormat(tf);
                for (int i = 0; i < t->columns(); ++i) {
                    auto cell = t->cellAt(0, i).format();
                    cell.setBackground(dark ? QColor(0x2c3644) : QColor(0xe6eff9));
                    t->cellAt(0, i).setFormat(cell);
                }
            }
    }
    void print()
    {
        const auto topic = m_page->document()->firstBlock().text();
        QPrinter p(QPrinter::HighResolution);
        p.setDocName(topic);
        QPrintDialog d(&p, this);
        d.setProperty("document", topic);
        d.setWindowTitle("Print Help topic");
        if (d.exec() != QDialog::Accepted)
            return;
        QTextDocument paper; // white, also in the dark theme
        paper.setDefaultFont(m_page->document()->defaultFont());
        paper.setMarkdown(m_text);
        dress(&paper, false);
        QTextCharFormat link;
        link.setForeground(QColor(0x0066cc));
        for (auto b = paper.begin(); b.isValid(); b = b.next())
            for (const auto &range : b.textFormats())
                if (range.format.isAnchor()) {
                    QTextCursor c(b);
                    c.setPosition(b.position() + range.start);
                    c.setPosition(b.position() + range.start + range.length, QTextCursor::KeepAnchor);
                    c.mergeCharFormat(link);
                }
        paper.print(&p);
    }
    void find()
    {
        Dialog d(this, "Find");
        auto *what = new QLineEdit(m_page->textCursor().selectedText());
        d.body()->addWidget(new QLabel("Find on this page:"));
        d.body()->addWidget(what);
        d.addButton("Find Next", true), d.addButton("Close");
        d.setMinimumWidth(320);
        what->setFocus();
        while (d.choose() == 0) {
            if (what->text().isEmpty() || m_page->find(what->text()))
                continue;
            m_page->moveCursor(QTextCursor::Start); // from the top again
            if (!m_page->find(what->text()))
                message(&d, "Find", "Nothing found", QString("\"%1\" is not on this page.").arg(what->text().toHtmlEscaped()));
        }
    }

    QList<Topic> m_topics;
    OrbButton *m_back, *m_forward;
    SearchBox *m_search;
    QTextBrowser *m_page;
    QLabel *m_where;
    QString m_text; ///< the topic in Markdown
    QStringList m_history;
    QList<int> m_scroll;
    int m_at = -1;
};
}

int main(int argc, char **argv)
{
    const QByteArray first = argc > 1 ? argv[1] : "";
    App app(argc, argv, {"help", "Help and Support", "Finds answers about Lin09 and its programs.", first != "--about" && first != "--topics"});
    if (first == "--about") {
        Help::version(nullptr);
        return 0;
    }
    if (first == "--topics") { // for scripts/check-image.sh
        for (const auto &t : readTopics())
            printf("%s\t%s\t%s\n", qPrintable(t.id), qPrintable(t.category), qPrintable(t.title));
        return 0;
    }
    auto *w = new Help;
    const auto open = [w](const QStringList &a) { w->go(a.value(0) == "--search" ? "search:" + a.mid(1).join(' ') : a.value(0)); };
    open(app.arguments().mid(1));
    QObject::connect(&app, &App::started, w, [w, open](const QStringList &a) {
        open(a), w->show(), w->raise(), w->activateWindow();
    });
    w->show();
    w->focusSearch();
    return app.exec();
}
