// SPDX-License-Identifier: GPL-2.0-or-later
// Lin09 Update, its settings and its history
#include "pages.h"
#include "look.h"
#include "system.h"
#include "../updater/updater.h"
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QHeaderView>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QTextBrowser>
#include <QTextList>
#include <QTreeWidget>
#include <QVBoxLayout>

using namespace Lin09;

static QString plural(int n, const QString &one) { return QString("%1 %2%3").arg(n).arg(one, n == 1 ? "" : "s"); }
static QString whenText(const QDateTime &t)
{
    if (!t.isValid())
        return "Never";
    const auto l = t.toLocalTime();
    const auto time = QLocale().toString(l.time(), QLocale::ShortFormat);
    const auto days = l.date().daysTo(QDate::currentDate());
    return days == 0 ? "Today at " + time : days == 1 ? "Yesterday at " + time : dateText(l.date()) + " at " + time;
}

namespace
{
/// The box with the colored strip: how things stand
class StatusBox : public QWidget
{
public:
    enum Level { None, Good, Look, Bad };
    explicit StatusBox(Level l, const QIcon &icon) : m_level(l)
    {
        auto *h = new QHBoxLayout(this);
        h->setContentsMargins(l == None ? 16 : 52, 16, 16, 14);
        h->setSpacing(14);
        auto *pic = new QLabel;
        const int px = l == None ? 40 : 52;
        pic->setPixmap(icon.pixmap(QSize(px, px), qApp->devicePixelRatio()));
        pic->setFixedWidth(px);
        h->addWidget(pic, 0, Qt::AlignTop);
        body = new QVBoxLayout;
        body->setSpacing(7);
        h->addLayout(body, 1);
        setMinimumHeight(118);
    }
    QVBoxLayout *body;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const bool dark = isDark(this);
        p.setPen(dark ? QColor(255, 255, 255, 60) : QColor(0xc3c8ce));
        p.drawRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5));
        if (m_level == None)
            return;
        const QColor a = m_level == Good ? QColor(0x4e9e36) : m_level == Look ? QColor(0xf0ae00) : QColor(0xb4201c);
        const QColor b = m_level == Good ? QColor(0x8fce70) : m_level == Look ? QColor(0xffd25e) : QColor(0xe2625a);
        QLinearGradient g(0, 0, 0, height());
        g.setColorAt(0, a), g.setColorAt(1, b);
        p.fillRect(QRect(1, 1, 35, height() - 2), g);
        QLinearGradient s(1, 0, 36, 0);
        s.setColorAt(0, QColor(255, 255, 255, 70)), s.setColorAt(.4, QColor(255, 255, 255, 0)), s.setColorAt(1, QColor(0, 0, 0, 22));
        p.fillRect(QRect(1, 1, 35, height() - 2), s);
    }

private:
    Level m_level;
};

/// A white note with round corners and a light blue rim
class NoteBox : public QWidget
{
public:
    explicit NoteBox(const QString &text, Link *link)
    {
        auto *h = new QHBoxLayout(this);
        h->setContentsMargins(14, 11, 14, 13);
        h->setSpacing(5);
        auto *l = label(text, 1, {}, false);
        h->addWidget(l);
        link->wrap = false;
        link->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
        h->addWidget(link);
        h->addStretch(1);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const bool dark = isDark(this);
        const QRectF r = QRectF(rect()).adjusted(1.5, .5, -2.5, -3.5);
        for (int i = 3; i > 0; --i) {
            p.setPen(QPen(QColor(dark ? 0x000000 : 0x5aa6d8 & 0xffffff), 1));
            QColor c(dark ? QColor(0, 0, 0) : QColor(0x6db4e2));
            c.setAlpha(70 / i);
            p.setPen(c);
            p.drawRoundedRect(r.translated(0, i - .5).adjusted(-.5, 0, .5, 0), 4, 4);
        }
        p.setPen(dark ? QColor(0x4a7fa8) : QColor(0x9fd0ee));
        p.setBrush(palette().color(QPalette::Base));
        p.drawRoundedRect(r, 4, 4);
    }
};

/// The thin line between the links and the sum
class VLine : public QWidget
{
public:
    VLine() { setFixedWidth(17); }

protected:
    void paintEvent(QPaintEvent *) override { QPainter(this).fillRect(8, 0, 1, height(), isDark(this) ? QColor(255, 255, 255, 60) : QColor(0xbecde0)); }
};

bool flathubThere() { return plainText("flatpak", {"remotes", "--columns=name"}, 1500).split('\n').contains("flathub"); }

// ---------------------------------------------------------------- the main page

class UpdateMain : public Sheet
{
public:
    UpdateMain(Panel *panel, bool lookNow) : Sheet(panel, "Lin09 Update"), m_u(Updater::self()), m_flathub(flathubThere())
    {
        tabs = false;
        left = {{"Check for updates", "update?check"}, {"Change settings", "update/1"}, {"View update history", "update/2"}, {"Restore hidden updates", "update?hidden"}, {"More update settings", "update/3"}, {"Updates: frequently asked questions", "run:lin09-help updates"}};
        connect(m_u, &Updater::changed, this, &UpdateMain::build);
        connect(m_u, &Updater::progress, this, &UpdateMain::numbers);
        connect(m_u, &Updater::newKey, this, [this](const QString &source, const QString &owner, const QString &print, const std::function<void(bool)> &answer) {
            answer(ask(m_panel, "Lin09 Update", "Do you trust this publisher?", QString("The updates come from \"%1\" and are signed by:<br><br><b>%2</b><br>%3").arg(source, owner.toHtmlEscaped(), print), {"Trust", "Don't trust"}, 1, icon("security-medium")) == 0);
        }, Qt::QueuedConnection); // not from inside the package manager's own signal
        m_u->lastResult([this](bool, int, const QString &) { build(); });
        build();
        if (lookNow || (m_u->state() == Updater::Unknown && m_u->checked().isValid()))
            m_u->check(lookNow || m_u->checked().secsTo(QDateTime::currentDateTime()) > 6 * 3600);
    }

private:
    QPushButton *button(StatusBox *b, const QString &text, std::function<void()> f, bool first = true)
    {
        if (!m_buttons) {
            m_buttons = new QHBoxLayout;
            m_buttons->setSpacing(8);
            m_buttons->addStretch(1);
            b->body->addStretch(1);
            b->body->addSpacing(6);
            b->body->addLayout(m_buttons);
        }
        auto *p = new QPushButton(text);
        p->setMinimumWidth(112);
        p->setDefault(first);
        p->setAutoDefault(first);
        connect(p, &QPushButton::clicked, this, std::move(f));
        m_buttons->addWidget(p);
        return p;
    }
    void build()
    {
        clear();
        m_bar = nullptr, m_words = nullptr, m_buttons = nullptr, m_stop = nullptr;
        gap(10);
        const auto state = m_u->state();
        const auto small = [](const QString &name) { return icon(name); };
        StatusBox *b = nullptr;
        const auto title = [&](const QString &t) { b->body->addWidget(label(t, 1.28, blue())); };
        const int important = m_u->count(true), optional = m_u->count(false);
        switch (state) {
        case Updater::Unknown:
            b = new StatusBox(StatusBox::Look, small("security-medium"));
            title("Check for updates for your computer");
            b->body->addWidget(label("Always install the latest updates to keep your computer safe and to get new functions."));
            button(b, "Check for updates", [this] { m_u->check(true); });
            break;
        case Updater::Checking:
            b = new StatusBox(StatusBox::None, icon("lin09-update"));
            title(m_u->phase);
            bar(b);
            m_words = label(m_u->note);
            b->body->addWidget(m_words);
            break;
        case Updater::Working:
            b = new StatusBox(StatusBox::None, icon("lin09-update"));
            title("Installing updates...");
            m_words = label({});
            b->body->addWidget(m_words);
            bar(b);
            m_stop = button(b, "Stop download", [this] { m_u->cancel(); });
            numbers();
            break;
        case Updater::UpToDate:
            b = new StatusBox(StatusBox::Good, small("security-high"));
            title("Lin09 is up to date");
            b->body->addWidget(label("There are no new updates available for your computer."));
            b->body->addStretch(1);
            break;
        case Updater::Restart:
            b = new StatusBox(StatusBox::Look, small("security-medium"));
            title("Restart your computer to finish installing updates");
            b->body->addWidget(label("Lin09 can't replace important files and services while the system uses them. Save your files, and then restart the computer."));
            button(b, "Restart now", [this] { m_u->restart(); });
            break;
        case Updater::Failed: {
            b = new StatusBox(StatusBox::Bad, small("security-low"));
            title(m_u->error);
            b->body->addWidget(label("Error found:"));
            auto *t = label({});
            t->setTextFormat(Qt::PlainText);
            t->setText(m_u->errorText.isEmpty() ? QStringLiteral("The update service gave no reason.") : m_u->errorText);
            t->setTextInteractionFlags(Qt::TextSelectableByMouse);
            b->body->addWidget(t);
            auto *l = new Link("Get help with this error", nullptr, [] { help("updates"); });
            l->wrap = false;
            b->body->addWidget(l, 0, Qt::AlignLeft);
            button(b, "Try again", [this] { m_u->check(true); });
            break;
        }
        case Updater::Available: {
            const bool some = important > 0;
            b = new StatusBox(some ? StatusBox::Look : StatusBox::Good, small(some ? "security-medium" : "security-high"));
            title(!some ? "No important updates available" : m_u->prepared() ? "Install updates for your computer" : "Download and install updates for your computer");
            auto *h = new QHBoxLayout;
            h->setSpacing(8);
            auto *links = new QVBoxLayout;
            links->setSpacing(8);
            const auto to = [&](int n, const QString &kind) {
                if (!n)
                    return;
                auto *l = new Link(QString("%1 %2 update%3 available").arg(n).arg(kind, n == 1 ? " is" : "s are"), nullptr, [this, kind] { m_panel->go("update?" + kind); });
                l->setMinimumWidth(170);
                links->addWidget(l);
            };
            to(important, "important");
            to(optional, "optional");
            links->addStretch(1);
            h->addLayout(links, 5);
            h->addWidget(new VLine);
            auto *sum = new QVBoxLayout;
            m_sum = label({}, 1);
            m_sum->setFont(big(1, true));
            sum->addWidget(m_sum);
            m_more = label({});
            sum->addWidget(m_more);
            sum->addStretch(1);
            h->addLayout(sum, 6);
            b->body->addLayout(h);
            m_install = button(b, "Install updates", [this] { m_u->install(); });
            chosen();
            break;
        }
        }
        add(b);
        if (const auto left = m_u->leftOut(); !left.isEmpty() && (state == Updater::Available || state == Updater::Restart)) {
            gap(10);
            add(leftBox(left));
            m_u->leftOutIsNew(); // it is told here, so the taskbar needs no notice
        }
        gap(14);
        auto *g = new QGridLayout;
        g->setHorizontalSpacing(16);
        g->setVerticalSpacing(7);
        g->setColumnStretch(2, 1);
        int row = 0;
        const auto fact = [&](const QString &name, const QString &value, Link *l = nullptr) {
            g->addWidget(label(name, 1, {}, false), row, 0);
            g->addWidget(label(value, 1, {}, false), row, 1);
            if (l)
                l->wrap = false, g->addWidget(l, row, 2, Qt::AlignLeft);
            ++row;
        };
        fact("Most recent check for updates:", whenText(m_u->checked()));
        fact("Updates were installed:", whenText(m_u->installed()) + ".", new Link("View update history", nullptr, [this] { m_panel->go("update/2"); }));
        fact("You receive updates:", m_flathub ? "For Lin09, Fedora and apps from Flathub." : "For Lin09 and Fedora.");
        add(g);
        gap(12);
        if (!m_flathub && !findProgram("flatpak").isEmpty())
            add(new NoteBox("Get apps from Flathub, and updates for them.", new Link("Find out more", nullptr, [this] { flathub(); })));
        stretch();
    }
    /// What could not be downloaded, and why
    StatusBox *leftBox(const QList<Update *> &left)
    {
        const bool security = left.first()->kind == Update::Security;
        auto *b = new StatusBox(security ? StatusBox::Bad : StatusBox::Look, icon(security ? "security-low" : "security-medium"));
        b->body->addWidget(label(Updater::leftOutTitle(left), 1.28, blue()));
        for (const auto *u : left.first(qMin<qsizetype>(left.size(), 3)))
            b->body->addWidget(label("<b>" + u->title().toHtmlEscaped() + "</b><br>" + u->left.toHtmlEscaped()));
        const bool others = std::any_of(m_u->updates.cbegin(), m_u->updates.cend(), [](const Update &u) { return u.left.isEmpty() && !u.hidden; });
        b->body->addWidget(label(QString(others ? "The other updates are not affected. " : "") + "Lin09 tries again at the next check for updates."));
        auto *l = new Link(left.size() > 3 ? QString("Show all %1").arg(plural(left.size(), "update")) : "Show details", nullptr, [this, important = left.first()->important()] { m_panel->go(important ? "update?important" : "update?optional"); });
        l->wrap = false;
        b->body->addWidget(l, 0, Qt::AlignLeft);
        return b;
    }
    void bar(StatusBox *b)
    {
        m_bar = new QProgressBar;
        m_bar->setTextVisible(false);
        m_bar->setFixedHeight(16);
        m_bar->setMaximumWidth(360);
        m_bar->setRange(0, m_u->percent < 0 ? 0 : 100);
        m_bar->setValue(qMax(0, m_u->percent));
        b->body->addWidget(m_bar);
        if (m_u->state() == Updater::Checking)
            b->body->addStretch(1);
    }
    void numbers()
    {
        if (m_bar) {
            m_bar->setRange(0, m_u->percent < 0 ? 0 : 100);
            m_bar->setValue(qMax(0, m_u->percent));
        }
        if (m_words && m_u->state() == Updater::Checking)
            m_words->setText(m_u->note);
        else if (m_words)
            m_words->setText(m_u->phase.startsWith("Downloading") ? QString("Downloading %1 (%2 total%3)").arg(plural(m_u->number, "update"), sizeText(m_u->total), m_u->percent > 0 ? QString(", %1% complete").arg(m_u->percent) : QString()) : m_u->phase);
        if (m_stop)
            m_stop->setEnabled(m_u->canCancel), m_stop->setText(m_u->downloading ? "Stop download" : "Stop installation");
    }
    void chosen()
    {
        int a = 0, o = 0;
        qint64 size = 0;
        bool restart = false;
        const bool ready = m_u->prepared(); // then those that could not be downloaded are not installed now
        for (auto *u : m_u->list(true))
            if (u->chosen && !(ready && !u->left.isEmpty()))
                ++a, size += u->size, restart |= u->restart();
        for (auto *u : m_u->list(false))
            if (u->chosen && !(ready && !u->left.isEmpty()))
                ++o, size += u->size, restart |= u->restart();
        const QString z = ready && !o ? QStringLiteral(", ready to install") : size ? ", " + sizeText(size) : QString();
        m_sum->setText(a + o == 0 ? "No updates selected" : a && o ? QString("%1 important and %2 optional updates selected%3").arg(a).arg(o).arg(z) : QString("%1 %2 update%3 selected%4").arg(a + o).arg(a ? "important" : "optional", a + o == 1 ? "" : "s", z));
        m_more->setText(restart ? "Your computer will need to restart once." : QString());
        m_install->setEnabled(a + o);
    }
    void flathub()
    {
        Dialog d(m_panel, "Lin09 Update");
        d.setInstruction("Do you want to get apps from Flathub?", icon("lin09-update"));
        d.body()->addWidget(label("Flathub is a store with more than 3,000 apps for Linux. You find them in Discover after this. Lin09 Update then looks for updates for these apps too.<br><br>The apps come from their makers, not from Lin09. <a href=\"https://flathub.org\">flathub.org</a>"));
        d.addButton("Turn on Flathub", true);
        d.addButton("Cancel");
        d.setMinimumWidth(430);
        if (d.choose() != 0)
            return;
        runLater(this, "flatpak", {"remote-add", "--if-not-exists", "flathub", "https://dl.flathub.org/repo/flathub.flatpakrepo"}, [this](int code, const QString &out) {
            if (code)
                return error(m_panel, "Lin09 Update", "Flathub could not be turned on", out.trimmed());
            m_flathub = true;
            m_u->check(false);
        });
    }
    Updater *m_u;
    bool m_flathub;
    QProgressBar *m_bar = nullptr;
    QLabel *m_words = nullptr, *m_sum = nullptr, *m_more = nullptr;
    QHBoxLayout *m_buttons = nullptr;
    QPushButton *m_stop = nullptr, *m_install = nullptr;
};

// ---------------------------------------------------------------- the lists

/// The text of an update, which is written in Markdown, for places that show plain text
static QString plain(const QString &markdown)
{
    QTextDocument d;
    d.setMarkdown(markdown);
    QStringList l;
    for (auto b = d.begin(); b.isValid(); b = b.next())
        if (!b.text().isEmpty())
            l << (b.textList() ? QStringLiteral("\u2022 ") : QString()) + b.text();
    return l.join('\n');
}

void showDetails(QWidget *parent, const QString &title, const QString &summary, const QString &text, const QStringList &packages, const QString &facts)
{
    Dialog d(parent, "Update details");
    d.setInstruction(title);
    auto *view = new QTextBrowser;
    view->setFrameShape(QFrame::NoFrame);
    view->setOpenExternalLinks(true);
    view->document()->setDocumentMargin(0);
    view->document()->setIndentWidth(18);
    QTextCursor c(view->document());
    const auto part = [&c] {
        if (!c.atStart())
            c.insertBlock({}, {}), c.insertBlock({}, {});
    };
    if (!summary.isEmpty())
        c.insertText(summary);
    if (!facts.isEmpty())
        part(), c.insertHtml(facts);
    if (!text.isEmpty()) {
        part();
        c.insertMarkdown(text, QTextDocument::MarkdownFeatures(QTextDocument::MarkdownDialectGitHub) | QTextDocument::MarkdownNoHTML);
        // headings are bold, but not larger than the title of the window
        for (auto b = view->document()->begin(); b.isValid(); b = b.next())
            if (b.blockFormat().headingLevel()) {
                QTextCharFormat f;
                f.setProperty(QTextFormat::FontSizeAdjustment, 0);
                QTextCursor h(b);
                h.select(QTextCursor::BlockUnderCursor);
                h.mergeCharFormat(f);
            }
    }
    if (!packages.isEmpty()) {
        part();
        QTextCharFormat bold;
        bold.setFontWeight(QFont::Bold);
        c.insertText(plural(packages.size(), "package"), bold);
        for (const auto &p : packages)
            c.insertBlock({}, {}), c.insertText(p);
    }
    view->moveCursor(QTextCursor::Start);
    d.body()->addWidget(view, 1);
    auto *copy = new QPushButton("Copy details");
    QObject::connect(copy, &QPushButton::clicked, &d, [title, summary, text, packages] { QApplication::clipboard()->setText(title + '\n' + summary + "\n\n" + plain(text) + "\n\n" + packages.join('\n')); });
    d.addFooter(copy);
    d.addButton("Close", true);
    d.resize(560, 420);
    d.setAttribute(Qt::WA_Resized);
    d.choose();
}

/// "Select the updates you want to install" and "Restore hidden updates"
class UpdateList : public PageView
{
public:
    enum What { Important, Optional, Hidden };
    UpdateList(Panel *panel, What what) : PageView(panel), m_u(Updater::self()), m_what(what)
    {
        pane = false;
        setAutoFillBackground(true);
        setBackgroundRole(QPalette::Base);
        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(0);
        auto *top = new QVBoxLayout;
        top->setContentsMargins(20, 14, 20, 10);
        top->addWidget(label(what == Hidden ? "Select hidden updates to restore" : "Select the updates you want to install", 1.32, blue()));
        if (what == Hidden)
            top->addWidget(label("Restored updates are shown in Lin09 Update again."));
        v->addLayout(top);
        auto *h = new QHBoxLayout;
        h->setContentsMargins(0, 0, 0, 0);
        h->setSpacing(0);
        if (what != Hidden) { // Important and Optional
            auto *side = new QVBoxLayout;
            side->setContentsMargins(20, 4, 14, 0);
            side->setSpacing(8);
            const auto tab = [&](What w, const QString &name) {
                const int n = m_u->count(w == Important);
                auto *l = new Link(QString("%1 (%2)").arg(name).arg(n), nullptr, [this, w] { m_panel->go(w == Important ? "update?important" : "update?optional"); });
                l->wrap = false;
                l->setEnabled(n);
                if (w == what)
                    l->setFont(big(1, true));
                side->addWidget(l);
            };
            tab(Important, "Important");
            tab(Optional, "Optional");
            side->addStretch(1);
            h->addLayout(side);
        } else
            h->addSpacing(20);
        m_tree = new QTreeWidget;
        m_tree->setColumnCount(2);
        m_tree->setHeaderLabels({"Name", "Size"});
        m_tree->setIndentation(20);
        m_tree->setRootIsDecorated(false);
        m_tree->setItemsExpandable(false);
        m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
        m_tree->header()->setStretchLastSection(false);
        m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
        m_tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
        m_tree->setTextElideMode(Qt::ElideRight);
        h->addWidget(m_tree, 1);
        auto *area = new QScrollArea;
        area->setWidgetResizable(true);
        area->setFrameShape(QFrame::NoFrame);
        area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        area->setFixedWidth(252);
        auto *in = new QWidget;
        area->setBackgroundRole(QPalette::Base);
        in->setBackgroundRole(QPalette::Base);
        in->setAutoFillBackground(true);
        m_about = new QVBoxLayout(in);
        m_about->setContentsMargins(16, 4, 14, 10);
        m_about->setSpacing(9);
        area->setWidget(in);
        h->addWidget(area);
        v->addLayout(h, 1);
        auto *foot = new QWidget;
        foot->setAutoFillBackground(true);
        auto *f = new QHBoxLayout(foot);
        f->setContentsMargins(16, 9, 14, 9);
        m_sum = label({}, 1, {}, false);
        f->addWidget(m_sum, 1);
        m_ok = new QPushButton(what == Hidden ? "Restore" : "OK");
        auto *cancel = new QPushButton("Cancel");
        for (auto *b : {m_ok, cancel})
            b->setMinimumWidth(84), f->addWidget(b);
        v->addWidget(foot);
        connect(m_ok, &QPushButton::clicked, this, &UpdateList::take);
        connect(cancel, &QPushButton::clicked, this, [this] { m_panel->go("update"); });
        connect(m_tree, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *i, int) {
            if (m_filling)
                return;
            m_filling = true;
            if (i->childCount())
                for (int n = 0; n < i->childCount(); ++n)
                    i->child(n)->setCheckState(0, i->checkState(0));
            else if (auto *p = i->parent()) {
                int on = 0;
                for (int n = 0; n < p->childCount(); ++n)
                    on += p->child(n)->checkState(0) == Qt::Checked;
                p->setCheckState(0, on == 0 ? Qt::Unchecked : on == p->childCount() ? Qt::Checked : Qt::PartiallyChecked);
            }
            m_filling = false;
            sum();
        });
        connect(m_tree, &QTreeWidget::currentItemChanged, this, &UpdateList::about);
        connect(m_tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *i) {
            if (auto *u = at(i))
                details(*u);
        });
        connect(m_tree, &QWidget::customContextMenuRequested, this, [this](const QPoint &p) {
            auto *i = m_tree->itemAt(p);
            auto *u = at(i);
            if (!u)
                return;
            QMenu m;
            m.addAction("View details", this, [this, u] { details(*u); });
            m.addAction("Copy details", this, [u] { QApplication::clipboard()->setText(u->title() + "\n" + u->summary + "\n\n" + plain(u->text) + "\n\n" + u->packages.join('\n')); });
            m.addSeparator();
            m.addAction(m_what == Hidden ? "Restore update" : "Hide update", this, [this, key = u->key] {
                m_u->hide(key, m_what != Hidden);
                fill();
            });
            m.exec(m_tree->viewport()->mapToGlobal(p));
        });
        fill();
        if (m_u->state() == Updater::Unknown && m_u->checked().isValid()) // opened directly
            m_u->check(false);
        connect(m_u, &Updater::changed, this, &UpdateList::fill);
    }

private:
    Update *at(QTreeWidgetItem *i) const { return i && i->data(0, Qt::UserRole).isValid() ? &m_u->updates[i->data(0, Qt::UserRole).toInt()] : nullptr; }
    void details(const Update &u)
    {
        QStringList f;
        if (!u.left.isEmpty())
            f << "<b>This update was left out.</b> " + u.left.toHtmlEscaped();
        if (u.date.isValid())
            f << "Published: " + dateText(u.date);
        if (u.size)
            f << "Size: " + sizeText(u.size);
        showDetails(m_panel, u.title(), u.summary, u.text, u.packages, f.join("<br>"));
    }
    void fill()
    {
        m_filling = true;
        m_tree->clear();
        QHash<QString, QTreeWidgetItem *> groups;
        for (int n = 0; n < m_u->updates.size(); ++n) {
            const auto &u = m_u->updates[n];
            if (m_what == Hidden ? !u.hidden : u.hidden || u.important() != (m_what == Important))
                continue;
            auto *&g = groups[u.group()];
            if (!g) {
                g = new QTreeWidgetItem(m_tree);
                g->setFont(0, big(1, true));
                g->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
            }
            auto *i = new QTreeWidgetItem(g, {u.title(), u.size ? sizeText(u.size) : QString()});
            i->setData(0, Qt::UserRole, n);
            i->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable | Qt::ItemNeverHasChildren);
            i->setCheckState(0, m_what != Hidden && u.chosen ? Qt::Checked : Qt::Unchecked);
            i->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
            i->setToolTip(0, u.title() + (u.left.isEmpty() ? QString() : "\n" + u.left));
            if (!u.left.isEmpty())
                i->setIcon(0, icon(u.kind == Update::Security ? "security-low" : "security-medium"));
        }
        for (auto i = groups.cbegin(); i != groups.cend(); ++i) {
            auto *g = i.value();
            int on = 0;
            for (int n = 0; n < g->childCount(); ++n)
                on += g->child(n)->checkState(0) == Qt::Checked;
            g->setText(0, QString("%1 (%2)").arg(i.key()).arg(g->childCount()));
            g->setCheckState(0, on == 0 ? Qt::Unchecked : on == g->childCount() ? Qt::Checked : Qt::PartiallyChecked);
        }
        m_tree->expandAll();
        m_filling = false;
        if (m_tree->topLevelItemCount())
            m_tree->setCurrentItem(m_tree->topLevelItem(0)->child(0));
        else
            about(nullptr);
        sum();
    }
    void sum()
    {
        int n = 0;
        qint64 size = 0;
        for (int g = 0; g < m_tree->topLevelItemCount(); ++g)
            for (int i = 0; i < m_tree->topLevelItem(g)->childCount(); ++i)
                if (auto *x = m_tree->topLevelItem(g)->child(i); x->checkState(0) == Qt::Checked)
                    ++n, size += at(x)->size;
        m_sum->setText(m_u->state() == Updater::Checking ? QStringLiteral("Checking for updates...") : !m_tree->topLevelItemCount() ? (m_what == Hidden ? "There are no hidden updates." : "There are no updates of this kind.") : QString("Total selected: %1%2").arg(plural(n, "update"), size ? ", " + sizeText(size) : QString()));
        m_ok->setEnabled(m_what == Hidden ? n > 0 : true);
    }
    void about(QTreeWidgetItem *i)
    {
        while (auto *x = m_about->takeAt(0)) {
            if (x->widget())
                x->widget()->hide(), x->widget()->deleteLater();
            delete x;
        }
        const auto *u = at(i);
        if (!u) {
            m_about->addWidget(label(m_tree->topLevelItemCount() ? "Select an update to see what it does." : ""));
            m_about->addStretch(1);
            return;
        }
        m_about->addWidget(label(u->title(), 1.1, blue()));
        if (!u->left.isEmpty()) {
            auto *h = new QHBoxLayout;
            h->setSpacing(7);
            auto *sign = new QLabel;
            sign->setPixmap(icon(u->kind == Update::Security ? "security-low" : "security-medium").pixmap(QSize(16, 16), qApp->devicePixelRatio()));
            h->addWidget(sign, 0, Qt::AlignTop);
            h->addWidget(label("<b>This update was left out.</b><br>" + u->left.toHtmlEscaped() + "<br>Lin09 tries again at the next check for updates."), 1);
            auto *w = new QWidget;
            h->setContentsMargins(0, 0, 0, 0);
            w->setLayout(h);
            m_about->addWidget(w);
        }
        QString t = plain(u->text);
        if (t.size() > 700)
            t = t.left(700).section(' ', 0, -2) + "...";
        for (const auto &x : {u->summary, t})
            if (!x.isEmpty()) {
                auto *l = label({});
                l->setTextFormat(Qt::PlainText);
                l->setText(x);
                m_about->addWidget(l);
            }
        if (u->date.isValid())
            m_about->addWidget(label("Published: " + dateText(u->date)));
        if (u->restart())
            m_about->addWidget(label("You need to restart your computer to install this update."));
        const auto link = [&](const QString &name, std::function<void()> f) {
            auto *l = new Link(name, nullptr, std::move(f));
            l->wrap = false;
            m_about->addWidget(l, 0, Qt::AlignLeft);
        };
        link("Show all details", [this, u = *u] { details(u); });
        if (!u->links.isEmpty())
            link("More information", [a = u->links.first()] { run("xdg-open", {a}); });
        m_about->addStretch(1);
    }
    void take()
    {
        QStringList back;
        for (int g = 0; g < m_tree->topLevelItemCount(); ++g)
            for (int i = 0; i < m_tree->topLevelItem(g)->childCount(); ++i) {
                auto *x = m_tree->topLevelItem(g)->child(i);
                const bool on = x->checkState(0) == Qt::Checked;
                if (m_what != Hidden)
                    at(x)->chosen = on;
                else if (on)
                    back << at(x)->key;
            }
        for (const auto &k : back)
            m_u->hide(k, false);
        m_panel->go("update");
    }
    Updater *m_u;
    What m_what;
    QTreeWidget *m_tree;
    QVBoxLayout *m_about;
    QLabel *m_sum;
    QPushButton *m_ok;
    bool m_filling = false;
};

// ---------------------------------------------------------------- history

class History : public PageView
{
public:
    explicit History(Panel *panel) : PageView(panel)
    {
        pane = false;
        setAutoFillBackground(true);
        setBackgroundRole(QPalette::Base);
        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(20, 14, 20, 14);
        v->setSpacing(7);
        v->addWidget(label("Review your update history", 1.32, blue()));
        v->addWidget(label("Make sure that all important updates have been installed on your computer."));
        auto *h = new QHBoxLayout;
        auto *l = new Link("Find and fix problems with updates", nullptr, [] { run("lin09-troubleshoot", {"update"}); });
        l->wrap = false;
        h->addWidget(l);
        h->addStretch(1);
        v->addLayout(h);
        v->addSpacing(4);
        m_tree = new QTreeWidget;
        m_tree->setColumnCount(4);
        m_tree->setHeaderLabels({"Name", "Status", "Importance", "Date Installed"});
        m_tree->setRootIsDecorated(false);
        m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
        m_tree->header()->setStretchLastSection(false);
        m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
        m_tree->setUniformRowHeights(true);
        v->addWidget(m_tree, 1);
        m_wait = label("Reading the history...");
        v->addWidget(m_wait);
        auto *f = new QHBoxLayout;
        f->addStretch(1);
        auto *ok = new QPushButton("OK");
        ok->setMinimumWidth(84);
        connect(ok, &QPushButton::clicked, this, [this] { m_panel->go("update"); });
        f->addWidget(ok);
        v->addLayout(f);
        const auto show = [this](QTreeWidgetItem *i) {
            if (!i)
                return;
            const auto o = i->data(0, Qt::UserRole).toJsonObject();
            QStringList p;
            for (const auto &x : o["packages"].toArray())
                p << x.toString();
            QString facts = "Status: " + i->text(1) + "<br>Date: " + i->text(3);
            if (!o["error"].toString().isEmpty())
                facts += "<br>Error: " + o["error"].toString().toHtmlEscaped();
            if (const auto a = o["links"].toArray().first().toString().toHtmlEscaped(); !a.isEmpty())
                facts += "<br>More information: <a href=\"" + a + "\">" + a + "</a>";
            showDetails(m_panel, i->text(0), o["summary"].toString(), o["text"].toString(), p, facts);
        };
        connect(m_tree, &QTreeWidget::itemDoubleClicked, this, show);
        connect(m_tree, &QWidget::customContextMenuRequested, this, [this, show](const QPoint &p) {
            auto *i = m_tree->itemAt(p);
            if (!i)
                return;
            QMenu m;
            m.addAction("View details", this, [show, i] { show(i); });
            m.addAction("Copy", this, [i] { QApplication::clipboard()->setText(QStringList{i->text(0), i->text(1), i->text(2), i->text(3)}.join('\t')); });
            m.exec(m_tree->viewport()->mapToGlobal(p));
        });
        // the changelogs of Lin09's packages tell which update each version of them belongs to
        runLater(this, "rpm", {"-qa", "--qf", "[%{=NAME}\\t%{CHANGELOGNAME}\\t%{CHANGELOGTEXT}\\f]", "vendor=Lin09"}, [this](int, const QString &out) {
            for (const auto &x : out.split('\f', Qt::SkipEmptyParts)) {
                const auto l = x.split('\t');
                m_numbers.insert(l[0] + ' ' + l.value(1).section(" - ", -1), Updater::kbNumber({l.value(2)}));
            }
            read();
        });
    }

private:
    void read()
    {
        runLater(this, "dnf5", {"history", "list", "--json"}, [this](int, const QString &out) {
            // the times when packages were updated, newest first
            QStringList ids;
            for (const auto &x : QJsonDocument::fromJson(out.toUtf8()).array())
                if (const auto o = x.toObject(); o["actions"].toArray().contains("Upgrade"))
                    ids << QString::number(o["id"].toInt());
            if (ids.isEmpty())
                return fill({});
            runLater(this, "dnf5", QStringList{"history", "info", "--json"} + ids.mid(0, 60), [this](int, const QString &o) { fill(QJsonDocument::fromJson(o.toUtf8()).array()); });
        });
    }
    /// The number of the update of Lin09 that brought these packages ("lin09-apps 1.0-3.fc45")
    QString kbNumber(const QJsonArray &packages) const
    {
        static const QRegularExpression system("\\.fc\\d+$");
        QStringList l;
        for (const auto &p : packages)
            l << m_numbers.value(p.toString().remove(system));
        return Updater::kbNumber(l);
    }
    static QString numbered(const QString &number) { return QString("Update for Lin09 (%1)").arg(number); }
    void row(const QString &name, const QString &state, const QString &importance, const QDateTime &t, const QJsonObject &more)
    {
        auto *i = new QTreeWidgetItem(m_tree, {name, state, importance, state == "Pending restart" ? QString() : dateText(t)});
        i->setIcon(0, icon(state == "Failed" ? "security-low" : state == "Pending restart" ? "security-medium" : "lin09-update"));
        i->setData(0, Qt::UserRole, more);
        i->setData(3, Qt::UserRole, t);
    }
    void fill(const QJsonArray &system)
    {
        const auto own = Updater::log();
        static const QRegularExpression nevra("^(.*)-(?:\\d+:)?([^-]+)-([^-]+)\\.([^.]+)$");
        // Right after the restart our own list still says "waiting", until somebody has asked the service how it went.
        QHash<QString, QDateTime> there;
        for (const auto &x : system)
            if (const auto o = x.toObject(); o["status"] == "Ok")
                for (const auto &y : o["packages"].toArray())
                    if (const auto m = nevra.match(y.toObject()["nevra"].toString()); y.toObject()["action"] == "Upgrade")
                        there.insert(m.captured(1) + ' ' + m.captured(2) + '-' + m.captured(3), QDateTime::fromSecsSinceEpoch(o["end_time"].toInteger()));
        // our own list has the better names; times from the system fill in what other programs did
        QList<QDateTime> known;
        struct Row {
            QDateTime t;
            QJsonObject o;
        };
        QList<Row> rows;
        for (const auto &x : own) {
            auto o = x.toObject();
            auto t = QDateTime::fromString(o["time"].toString(), Qt::ISODate);
            if (const auto at = there.value(o["packages"].toArray().first().toString()); o["state"] == "waiting" && at > t)
                o["state"] = "done", t = at;
            // written down before Lin09 Update knew the numbers
            if (const auto kb = kbNumber(o["packages"].toArray()); o["title"] == "Update for Lin09" && !kb.isEmpty())
                o["title"] = numbered(kb);
            rows << Row{t, o};
            if (o["kind"].toInt() < Update::App && o["state"] == "done")
                known << t;
        }
        for (const auto &x : system) {
            const auto o = x.toObject();
            const auto t = QDateTime::fromSecsSinceEpoch(o["end_time"].toInteger());
            if (std::any_of(known.begin(), known.end(), [&](const QDateTime &k) { return qAbs(k.secsTo(t)) < 900; }))
                continue;
            const auto add = [&](const QString &title, const QString &source, const QJsonArray &packages) {
                rows << Row{t, {{"title", title}, {"state", o["status"] == "Ok" ? "done" : "failed"}, {"kind", 99}, {"summary", "Source: " + source}, {"packages", packages}}};
            };
            QMap<QString, QJsonArray> parts; // the packages of an update of Lin09 are one row
            for (const auto &y : o["packages"].toArray()) {
                const auto p = y.toObject();
                if (p["action"] != "Upgrade")
                    continue;
                const auto m = nevra.match(p["nevra"].toString());
                const QJsonArray package{m.captured(1) + ' ' + m.captured(2) + '-' + m.captured(3)};
                if (const auto kb = kbNumber(package); !kb.isEmpty())
                    parts[kb] << package.first();
                else
                    add(QString("Update for %1 (%2)").arg(m.captured(1), m.captured(2)), p["repository"].toString(), {p["nevra"].toString()});
            }
            for (auto i = parts.cbegin(); i != parts.cend(); ++i)
                add(numbered(i.key()), "lin09", i.value());
        }
        std::stable_sort(rows.begin(), rows.end(), [](const Row &a, const Row &b) { return a.t > b.t; });
        for (const auto &r : rows) {
            const auto s = r.o["state"].toString();
            row(r.o["title"].toString(), s == "waiting" ? "Pending restart" : s == "failed" ? "Failed" : "Successful", r.o["kind"].toInt() == 99 ? "" : r.o["important"].toBool() ? "Important" : "Optional", r.t, r.o);
        }
        for (int c = 1; c < 4; ++c)
            m_tree->resizeColumnToContents(c), m_tree->setColumnWidth(c, m_tree->columnWidth(c) + 18);
        m_wait->setText("No updates have been installed yet.");
        m_wait->setVisible(rows.isEmpty());
    }
    QTreeWidget *m_tree;
    QLabel *m_wait;
    QHash<QString, QString> m_numbers; // "lin09-apps 1.0-3" and "KB1001001"
};
}

PageView *updatePage(Panel *panel, const QString &args)
{
    if (args == "important" || args == "optional" || args == "hidden")
        return new UpdateList(panel, args == "important" ? UpdateList::Important : args == "optional" ? UpdateList::Optional : UpdateList::Hidden);
    return new UpdateMain(panel, args == "check");
}

PageView *updateHistoryPage(Panel *panel, const QString &) { return new History(panel); }

PageView *updateSettingsPage(Panel *panel, const QString &)
{
    auto *s = new Sheet(panel, "Choose how Lin09 can install updates", "When your computer is online, Lin09 can look for updates by itself and install them with these settings. Updates for the system are installed while the computer restarts.");
    s->tabs = false;
    s->left = {{"Check for updates", "update?check"}, {"View update history", "update/2"}, {"More update settings", "update/3"}, {"Updates: frequently asked questions", "run:lin09-help updates"}};
    using namespace UpdateSettings;
    s->section("Important updates");
    auto *h = new QHBoxLayout;
    h->setContentsMargins(12, 2, 0, 0);
    h->setSpacing(12);
    auto *shield = new QLabel;
    shield->setFixedSize(36, 36);
    h->addWidget(shield, 0, Qt::AlignTop);
    auto *v = new QVBoxLayout;
    v->setSpacing(6);
    auto *how = new QComboBox;
    how->addItems({"Install updates automatically", "Download updates but let me choose whether to install them", "Check for updates but let me choose whether to download and install them", "Never check for updates (not recommended)"});
    how->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    v->addWidget(how, 0, Qt::AlignLeft);
    auto *words = label({});
    v->addWidget(words);
    auto *days = new QComboBox;
    for (const auto &[n, t] : {std::pair{1, "every day"}, {7, "every week"}, {30, "every month"}})
        days->addItem(t, n);
    auto *look = new QHBoxLayout;
    look->addWidget(label("Look for updates:", 1, {}, false));
    look->addWidget(days);
    look->addStretch(1);
    v->addLayout(look);
    h->addLayout(v, 1);
    s->add(h);
    const auto say = [how, words, shield, days] {
        static const char *t[] = {"Lin09 downloads new updates in the background. They are installed the next time you restart.", "Lin09 downloads new updates in the background and tells you when they are ready.", "Lin09 tells you when there are new updates. Nothing is downloaded before you say so.",
                                  "You have to look for updates yourself. Without the latest updates your computer is less safe."};
        words->setText(t[how->currentIndex()]);
        shield->setPixmap(icon(how->currentIndex() == 3 ? "security-low" : how->currentIndex() == 2 ? "security-medium" : "security-high").pixmap(QSize(36, 36), qApp->devicePixelRatio()));
        days->setEnabled(how->currentIndex() != 3);
    };
    how->setCurrentIndex(mode());
    days->setCurrentIndex(qMax(0, days->findData(UpdateSettings::days())));
    say();
    QObject::connect(how, &QComboBox::currentIndexChanged, s, say);
    const auto check = [&](const QString &heading, const QString &text, const QString &name) {
        s->section(heading);
        auto *c = new QCheckBox(text);
        c->setChecked(flag(name));
        s->add(c, 12);
        return c;
    };
    auto *recommended = check("Recommended updates", "Give me new versions of programs the same way I receive important updates", "Recommended");
    auto *apps = check("Apps from Flathub", "Update apps from Flathub together with important updates", "Apps");
    auto *notices = check("Notices", "Show a notice in the taskbar when new updates are available", "Notices");
    s->gap(6);
    s->text("Lin09 Update can also install new firmware of devices. These updates are always optional.");
    s->stretch();
    auto *foot = static_cast<QHBoxLayout *>(s->foot()->layout());
    foot->addStretch(1);
    auto *ok = new QPushButton("OK"), *cancel = new QPushButton("Cancel");
    for (auto *b : {ok, cancel})
        b->setMinimumWidth(84), foot->addWidget(b);
    QObject::connect(ok, &QPushButton::clicked, s, [=] {
        setMode(Mode(how->currentIndex()));
        if (how->currentIndex() != 3)
            setDays(days->currentData().toInt());
        setFlag("Recommended", recommended->isChecked());
        setFlag("Apps", apps->isChecked());
        setFlag("Notices", notices->isChecked());
        panel->go("update");
    });
    QObject::connect(cancel, &QPushButton::clicked, s, [panel] { panel->go("update"); });
    return s;
}
