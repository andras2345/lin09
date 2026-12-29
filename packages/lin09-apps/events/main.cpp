// SPDX-License-Identifier: GPL-2.0-or-later
// Event Viewer: what the system and the programs have reported
#include "dialogs.h"
#include "journal.h"
#include "system.h"
#include "window.h"
#include <QActionGroup>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDateTimeEdit>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QHeaderView>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLinearGradient>
#include <QMenuBar>
#include <QPainter>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QSaveFile>
#include <QScrollArea>
#include <QScrollBar>
#include <QSocketNotifier>
#include <QSplitter>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTabWidget>
#include <QTextBrowser>
#include <QTextStream>
#include <QToolBar>
#include <QTreeView>
#include <QTreeWidget>
#include <QVBoxLayout>

using namespace Lin09;

static QString title(const Filter &f)
{
    static const QHash<QString, QString> names{{"application", "Application"}, {"security", "Security"}, {"setup", "Setup"}, {"system", "System"}, {"kernel", "Kernel"}, {"all", "All Events"}};
    return !f.name.isEmpty() ? f.name : names.value(f.log, f.log.section(".service", 0, 0));
}

/// A blue strip with a title in bold, a text behind it, and perhaps a button at the right
class Band : public QWidget
{
public:
    explicit Band(const QString &title, QWidget *parent = nullptr)
        : QWidget(parent), m_title(title)
    {
        setFixedHeight(fontMetrics().height() + 9);
    }
    void set(const QString &title, const QString &text = {})
    {
        m_title = title, m_text = text;
        update();
    }
    void setButton(QWidget *b)
    {
        auto *l = new QHBoxLayout(this);
        l->setContentsMargins(0, 0, 3, 0);
        l->addStretch(1);
        l->addWidget(b);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const bool dark = isDark(this);
        QLinearGradient g(0, 0, 0, height());
        g.setColorAt(0, dark ? QColor(52, 72, 98) : QColor(214, 229, 245));
        g.setColorAt(1, dark ? QColor(38, 54, 76) : QColor(173, 200, 230));
        p.fillRect(rect(), g);
        p.setPen(dark ? QColor(70, 94, 124) : QColor(142, 172, 206));
        p.drawLine(0, height() - 1, width(), height() - 1);
        p.setPen(palette().color(QPalette::WindowText));
        auto f = font();
        f.setBold(true);
        p.setFont(f);
        const QRect r = rect().adjusted(7, 0, layout() ? -24 : -6, -1);
        const auto name = QFontMetrics(f).elidedText(m_title, Qt::ElideRight, r.width());
        p.drawText(r, Qt::AlignVCenter | Qt::AlignLeft, name);
        const int w = QFontMetrics(f).horizontalAdvance(name) + 18;
        p.setFont(font());
        p.drawText(r.adjusted(w, 0, 0, 0), Qt::AlignVCenter | Qt::AlignLeft, fontMetrics().elidedText(m_text, Qt::ElideRight, r.width() - w));
    }

private:
    QString m_title, m_text;
};

/// What an event says, on the pages "General" and "Details"
class EventView : public QTabWidget
{
    Q_OBJECT
public:
    explicit EventView(QWidget *parent = nullptr)
        : QTabWidget(parent), m_text(new QPlainTextEdit), m_grid(new QGridLayout), m_fields(new QTreeWidget)
    {
        auto *page = new QWidget;
        auto *l = new QVBoxLayout(page);
        m_text->setReadOnly(true);
        m_text->setMinimumHeight(60);
        l->addWidget(m_text, 1);
        m_grid->setHorizontalSpacing(14);
        m_grid->setVerticalSpacing(4);
        m_grid->setColumnStretch(1, 1);
        m_grid->setColumnStretch(3, 1);
        l->addLayout(m_grid);
        addTab(page, "General");
        static const char *const names[] = {"Log Name:", "Source:", "Logged:", "Process ID:", "Task Category:", "Level:", "Computer:", "User:"};
        for (int n = 0; n < 8; ++n) {
            auto *name = new QLabel(names[n]);
            m_values[n] = new QLabel;
            m_values[n]->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
            m_values[n]->setTextFormat(Qt::PlainText);
            m_values[n]->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
            // Log Name has its own row; the others stand in pairs
            const int row = n ? (n + 1) / 2 : 0, column = n && n % 2 == 0 ? 2 : 0;
            m_grid->addWidget(name, row, column);
            m_grid->addWidget(m_values[n], row, column + 1, 1, n ? 1 : 3);
        }
        auto *more = new QLabel("<a href=\"help:events\">Event Viewer Help</a>");
        connect(more, &QLabel::linkActivated, this, [] { help("events"); });
        m_grid->addWidget(new QLabel("More Information:"), 5, 0);
        m_grid->addWidget(more, 5, 1, 1, 3);
        m_fields->setHeaderHidden(true);
        m_fields->setColumnCount(2);
        m_fields->setRootIsDecorated(false);
        m_fields->setUniformRowHeights(true);
        m_fields->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
        auto *second = new QWidget;
        auto *s = new QVBoxLayout(second);
        s->addWidget(m_fields);
        addTab(second, "Details");
    }
    void show(Journal *j, const Event &e, const QString &log)
    {
        QString computer;
        m_fields->clear();
        if (j)
            for (const auto &[name, value] : j->fields(e)) {
                if (name == "_HOSTNAME")
                    computer = value;
                auto *i = new QTreeWidgetItem(m_fields, {name, value.simplified()});
                i->setToolTip(1, value.left(800));
                i->setForeground(0, blue());
            }
        const auto more = j ? j->explanation(e) : QString();
        m_text->setPlainText(more.isEmpty() || e.text.contains(more) ? e.text : e.text + "\n\n" + more);
        const QString values[] = {log, e.source, whenText(e.when()), e.pid ? QString::number(e.pid) : "None", e.service.isEmpty() ? "None" : e.service, levelName(e.level), computer, e.user.isEmpty() ? "N/A" : e.user};
        for (int n = 0; n < 8; ++n) {
            m_values[n]->setText(values[n]);
            m_values[n]->setToolTip(values[n]);
        }
    }
    QString copy() const
    {
        QString r;
        for (int n = 0; n < 8; ++n)
            r += static_cast<QLabel *>(m_grid->itemAtPosition(n ? (n + 1) / 2 : 0, n && n % 2 == 0 ? 2 : 0)->widget())->text().leftJustified(16) + m_values[n]->text() + '\n';
        return r + "Description:\n" + m_text->toPlainText() + '\n';
    }

private:
    QPlainTextEdit *m_text;
    QGridLayout *m_grid;
    QTreeWidget *m_fields;
    QLabel *m_values[8];
};

/// The pane at the right: headings, and links with small pictures below them
class Actions : public QScrollArea
{
    Q_OBJECT
public:
    Actions()
        : m_inside(new QWidget), m_l(new QVBoxLayout(m_inside))
    {
        setFrameShape(QFrame::NoFrame);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setWidgetResizable(true);
        m_l->setContentsMargins(0, 0, 0, 0);
        m_l->setSpacing(0);
        m_l->addStretch(1);
        setWidget(m_inside);
        viewport()->setAutoFillBackground(true);
        viewport()->setBackgroundRole(QPalette::Base);
        m_inside->setAutoFillBackground(false);
    }
    void set(const QList<std::pair<QString, QList<QAction *>>> &sections)
    {
        while (m_l->count() > 1) {
            auto *i = m_l->takeAt(0);
            i->widget()->hide();
            i->widget()->deleteLater();
            delete i;
        }
        for (const auto &[name, actions] : sections) {
            m_l->insertWidget(m_l->count() - 1, new Band(name));
            for (auto *a : actions) {
                if (!a->isVisible())
                    continue;
                auto *b = new QToolButton;
                b->setDefaultAction(a);
                b->setText(a->text().remove('&'));
                b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
                b->setAutoRaise(true);
                b->setIconSize({16, 16});
                b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
                b->setStyleSheet(QStringLiteral("QToolButton{border:1px solid transparent;padding:3px 3px 3px 5px;text-align:left;}"
                                                "QToolButton:hover{border-color:%1;background:%2;}QToolButton:pressed{background:%3;}")
                                     .arg(isDark(this) ? "#4a6a90" : "#b8d6fb", isDark(this) ? "#2b3d55" : "#eaf3fd", isDark(this) ? "#35506f" : "#d4e6fa"));
                if (a->menu())
                    b->setPopupMode(QToolButton::InstantPopup);
                m_l->insertWidget(m_l->count() - 1, b);
            }
        }
    }

private:
    QWidget *m_inside;
    QVBoxLayout *m_l;
};

/// "Overview and Summary": how many bad events there were
class Overview : public QScrollArea
{
    Q_OBJECT
public:
    Overview()
        : m_counts(new QTreeWidget), m_logs(new QTreeWidget), m_when(new QLabel)
    {
        setWidgetResizable(true);
        setFrameShape(QFrame::NoFrame);
        auto *w = new QWidget;
        auto *l = new QVBoxLayout(w);
        l->setSpacing(12);
        auto *head = new QHBoxLayout;
        auto *t = new QLabel("Overview and Summary");
        t->setFont(big(1.35, true));
        head->addWidget(t);
        head->addStretch(1);
        head->addWidget(m_when);
        l->addLayout(head);
        const auto box = [l](const QString &name, QWidget *inside) {
            auto *f = new QFrame;
            f->setFrameShape(QFrame::StyledPanel);
            f->setAutoFillBackground(true);
            f->setBackgroundRole(QPalette::Base);
            auto *b = new QVBoxLayout(f);
            b->setContentsMargins(1, 1, 1, 1);
            b->setSpacing(0);
            b->addWidget(new Band(name));
            b->addWidget(inside);
            l->addWidget(f);
        };
        auto *about = new QLabel("Here you can see what the system and your programs have reported. Choose a log or a custom view at the left. \"Administrative Events\" collects the warnings and errors of all logs. The table below counts them.");
        about->setWordWrap(true);
        about->setMargin(9);
        box("Overview", about);
        m_counts->setHeaderLabels({"Event Type", "Source", "Last hour", "24 hours", "7 days"});
        m_logs->setHeaderLabels({"Log Name", "Size", "Oldest event", "Kept in"});
        for (auto *v : {m_counts, m_logs}) {
            v->setFrameShape(QFrame::NoFrame);
            v->setUniformRowHeights(true);
            v->setAllColumnsShowFocus(true);
        }
        m_logs->setRootIsDecorated(false);
        m_counts->setMinimumHeight(170);
        m_logs->setFixedHeight(84);
        const int a[] = {150, 230, 80, 80, 80}, b[] = {150, 90, 170, 260};
        for (int n = 0; n < 5; ++n)
            m_counts->setColumnWidth(n, a[n]);
        for (int n = 0; n < 4; ++n)
            m_logs->setColumnWidth(n, b[n]);
        box("Summary of Administrative Events", m_counts);
        box("Log Summary", m_logs);
        l->addStretch(1);
        setWidget(w);
        connect(m_counts, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *i) {
            Filter f;
            f.levels = 1 << i->data(0, Qt::UserRole).toInt();
            f.last = 7 * 86400;
            f.source = i->parent() ? i->text(1) : QString();
            Q_EMIT open(f);
        });
        m_timer.setInterval(0);
        connect(&m_timer, &QTimer::timeout, this, &Overview::count);
    }
    void refresh()
    {
        m_when->setText("Last refreshed: " + whenText(QDateTime::currentDateTime()));
        m_found.clear();
        m_journal = std::make_unique<Journal>();
        Filter f;
        f.last = 7 * 86400;
        f.levels = 1 << Critical | 1 << Error | 1 << Warning;
        m_journal->start(f);
        m_timer.start();
        fill();
        m_logs->clear();
        const auto id = [] {
            QFile f("/etc/machine-id");
            return f.open(QIODevice::ReadOnly) ? QString::fromLatin1(f.readAll().trimmed()) : QString();
        }();
        for (const QString base : {"/var/log/journal/", "/run/log/journal/"}) {
            qint64 system = 0, own = 0;
            for (const auto &i : QDir(base + id).entryInfoList({"*.journal", "*.journal~"}, QDir::Files))
                (i.fileName().startsWith("user-") ? own : system) += i.size();
            const auto oldest = m_journal->oldest() ? whenText(QDateTime::fromMSecsSinceEpoch(m_journal->oldest() / 1000)) : QString();
            if (system)
                new QTreeWidgetItem(m_logs, {"System", sizeText(system), oldest, base + id});
            if (own)
                new QTreeWidgetItem(m_logs, {"Users", sizeText(own), oldest, base + id});
        }
    }
    void stop() { m_timer.stop(); }

Q_SIGNALS:
    void open(const Filter &f);

private:
    void count()
    {
        const auto now = QDateTime::currentMSecsSinceEpoch() * 1000;
        if (!m_journal->older([&](const Event &e) {
                for (const auto &key : {std::pair(int(levelOf(e.level)), QString()), std::pair(int(levelOf(e.level)), e.source)}) {
                    auto &n = m_found[key];
                    n[2]++;
                    n[1] += now - e.time < 86400ll * 1000000;
                    n[0] += now - e.time < 3600ll * 1000000;
                }
                return true;
            }, 25)) {
            m_timer.stop();
            fill();
        }
    }
    void fill()
    {
        QSet<int> open;
        for (int n = 0; n < m_counts->topLevelItemCount(); ++n)
            if (m_counts->topLevelItem(n)->isExpanded())
                open << n;
        m_counts->clear();
        static const int numbers[] = {2, 3, 4};
        for (int kind : {Critical, Error, Warning}) {
            const auto all = m_found.value({kind, QString()});
            auto *i = new QTreeWidgetItem(m_counts, {levelName(numbers[kind]), "-", QLocale().toString(all[0]), QLocale().toString(all[1]), QLocale().toString(all[2])});
            i->setIcon(0, levelIcon(numbers[kind]));
            i->setData(0, Qt::UserRole, kind);
            QList<QPair<int, QString>> sources;
            for (auto s = m_found.cbegin(); s != m_found.cend(); ++s)
                if (s.key().first == kind && !s.key().second.isEmpty())
                    sources << qMakePair(-s.value()[2], s.key().second);
            std::sort(sources.begin(), sources.end());
            for (const auto &s : std::as_const(sources)) {
                const auto n = m_found.value({kind, s.second});
                auto *c = new QTreeWidgetItem(i, {QString(), s.second, QLocale().toString(n[0]), QLocale().toString(n[1]), QLocale().toString(n[2])});
                c->setData(0, Qt::UserRole, kind);
            }
            i->setExpanded(open.contains(kind));
        }
    }
    QTreeWidget *m_counts, *m_logs;
    QLabel *m_when;
    QTimer m_timer;
    std::unique_ptr<Journal> m_journal;
    QMap<std::pair<int, QString>, std::array<int, 3>> m_found;
};

/// The window "Filter Current Log", also for custom views
static bool editFilter(QWidget *parent, Filter *f, bool view, const QStringList &sources)
{
    Dialog d(parent, !view ? "Filter Current Log" : f->name.isEmpty() ? "Create Custom View" : "Custom View Properties");
    auto *form = new QFormLayout;
    form->setHorizontalSpacing(16);
    form->setVerticalSpacing(9);
    auto *name = new QLineEdit(f->name), *about = new QLineEdit(f->about);
    auto *log = new QComboBox;
    if (view) {
        form->addRow("Name:", name);
        form->addRow("Description:", about);
        for (const auto *l : {"all", "application", "security", "setup", "system", "kernel"}) {
            Filter n;
            n.log = l;
            log->addItem(title(n), l);
        }
        if (log->findData(f->log) < 0)
            log->addItem(f->log, f->log);
        log->setCurrentIndex(log->findData(f->log));
        form->addRow("By log:", log);
    }
    auto *when = new QComboBox;
    static const std::pair<const char *, int> times[] = {{"Any time", 0}, {"Last hour", 3600}, {"Last 12 hours", 43200}, {"Last 24 hours", 86400}, {"Last 7 days", 604800}, {"Last 30 days", 2592000}, {"Custom range...", -1}};
    for (const auto &[text, s] : times)
        when->addItem(text, s);
    when->setCurrentIndex(f->from.isValid() || f->to.isValid() ? when->count() - 1 : qMax(0, when->findData(f->last)));
    form->addRow("Logged:", when);
    auto *range = new QWidget;
    auto *r = new QHBoxLayout(range);
    r->setContentsMargins(0, 0, 0, 0);
    auto *from = new QDateTimeEdit(f->from.isValid() ? f->from : QDateTime::currentDateTime().addDays(-1)), *to = new QDateTimeEdit(f->to.isValid() ? f->to : QDateTime::currentDateTime());
    for (auto *e : {from, to})
        e->setCalendarPopup(true);
    r->addWidget(from, 1);
    r->addWidget(new QLabel("to"));
    r->addWidget(to, 1);
    form->addRow("", range);
    const auto showRange = [&] {
        form->setRowVisible(range, when->currentData().toInt() < 0);
        d.adjustSize();
    };
    QObject::connect(when, &QComboBox::activated, &d, showRange);
    auto *levels = new QGridLayout;
    QCheckBox *boxes[5];
    static const int order[] = {Critical, Warning, Verbose, Error, Information}, numbers[] = {2, 3, 4, 6, 7};
    for (int n = 0; n < 5; ++n) {
        boxes[order[n]] = new QCheckBox(levelName(numbers[order[n]]));
        boxes[order[n]]->setChecked(f->levels >> order[n] & 1);
        levels->addWidget(boxes[order[n]], n / 3, n % 3);
    }
    form->addRow("Event level:", levels);
    auto *source = new QComboBox;
    typeInto(source);
    source->addItem(QString());
    source->addItems(sources);
    source->setCurrentText(f->source);
    source->lineEdit()->setPlaceholderText("All sources");
    form->addRow("Event source:", source);
    auto *words = new QLineEdit(f->words), *user = new QLineEdit(f->user);
    form->addRow("Keywords:", words);
    user->setPlaceholderText("All users");
    form->addRow("User:", user);
    d.body()->addLayout(form);
    d.setMinimumWidth(460);
    showRange();
    auto *clear = new QPushButton("Clear");
    QObject::connect(clear, &QPushButton::clicked, &d, [&] {
        when->setCurrentIndex(0);
        for (auto *b : boxes)
            b->setChecked(false);
        source->setCurrentText({});
        words->clear(), user->clear();
        showRange();
    });
    d.addFooter(clear);
    d.addButton("OK", true);
    d.addButton("Cancel");
    while (d.choose() == 0) {
        if (view && name->text().trimmed().isEmpty()) {
            message(&d, "Create Custom View", "Enter a name for the view");
            continue;
        }
        if (when->currentData().toInt() < 0 && from->dateTime() >= to->dateTime()) {
            message(&d, "Custom range", "The first time has to be before the second one");
            continue;
        }
        const auto s = when->currentData().toInt();
        f->last = qMax(0, s);
        f->from = s < 0 ? from->dateTime() : QDateTime();
        f->to = s < 0 ? to->dateTime() : QDateTime();
        f->levels = 0;
        for (int n = 0; n < 5; ++n)
            f->levels |= boxes[n]->isChecked() << n;
        if (f->levels == 31)
            f->levels = 0;
        f->source = source->currentText().trimmed();
        f->words = words->text().trimmed();
        f->user = user->text().trimmed();
        if (view) {
            f->name = name->text().trimmed();
            f->about = about->text().trimmed();
            f->log = log->currentData().toString();
        }
        return true;
    }
    return false;
}

class Viewer : public Window
{
    Q_OBJECT
public:
    explicit Viewer(const QString &file)
    {
        setAttribute(Qt::WA_DeleteOnClose);
        setWindowTitle("Event Viewer");
        makeActions();
        makeTree();

        auto *middle = new QWidget;
        auto *m = new QVBoxLayout(middle);
        m->setContentsMargins(0, 0, 0, 0);
        m->setSpacing(0);
        m->addWidget(m_head);
        m_list->setModel(m_events);
        m_list->setRootIsDecorated(false);
        m_list->setUniformRowHeights(true);
        m_list->setAllColumnsShowFocus(true);
        m_list->setSortingEnabled(true);
        m_list->sortByColumn(Events::Time, Qt::DescendingOrder);
        m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
        m_list->setContextMenuPolicy(Qt::CustomContextMenu);
        m_list->header()->setStretchLastSection(true);
        const int widths[] = {110, 170, 170, 80, 160};
        for (int n = 0; n < 5; ++n)
            m_list->setColumnWidth(n, widths[n]);
        auto *details = new QWidget;
        auto *dl = new QVBoxLayout(details);
        dl->setContentsMargins(0, 0, 0, 0);
        dl->setSpacing(0);
        dl->addWidget(m_eventHead);
        auto *shut = new QToolButton;
        shut->setAutoRaise(true);
        shut->setIcon(icon("window-close"));
        shut->setIconSize({12, 12});
        shut->setToolTip("Hide the preview pane");
        connect(shut, &QToolButton::clicked, this, [this] { a_preview->setChecked(false); });
        m_eventHead->setButton(shut);
        auto *inside = new QVBoxLayout;
        inside->setContentsMargins(6, 6, 6, 6);
        inside->addWidget(m_view);
        dl->addLayout(inside, 1);
        m_details = details;
        auto *split = new QSplitter(Qt::Vertical);
        split->addWidget(m_list);
        split->addWidget(details);
        split->setSizes({260, 290});
        split->setChildrenCollapsible(false);
        m->addWidget(split, 1);
        m_pages->addWidget(m_overview);
        m_pages->addWidget(middle);

        auto *right = new QWidget;
        auto *rl = new QVBoxLayout(right);
        rl->setContentsMargins(0, 0, 0, 0);
        rl->setSpacing(0);
        auto *heading = new QLabel("Actions");
        heading->setMargin(4);
        rl->addWidget(heading);
        rl->addWidget(m_actions, 1);
        auto *all = new QSplitter;
        all->addWidget(m_tree);
        all->addWidget(m_pages);
        all->addWidget(right);
        all->setStretchFactor(1, 1);
        all->setSizes({232, 640, 214});
        all->setChildrenCollapsible(false);
        setCentralWidget(all);

        auto *bar = addToolBar("Tools");
        bar->setMovable(false);
        bar->setIconSize({16, 16});
        bar->setToolButtonStyle(Qt::ToolButtonIconOnly);
        bar->addActions({a_back, a_next});
        bar->addSeparator();
        bar->addActions({a_treePane, a_properties, a_refresh});
        bar->addSeparator();
        bar->addActions({a_help, a_actionsPane});
        connect(a_treePane, &QAction::toggled, m_tree, &QWidget::setVisible);
        connect(a_actionsPane, &QAction::toggled, right, &QWidget::setVisible);
        connect(a_preview, &QAction::toggled, details, &QWidget::setVisible);
        setContextMenuPolicy(Qt::NoContextMenu);
        makeMenus();
        statusBar()->addWidget(m_state, 1);

        connect(m_tree, &QTreeWidget::currentItemChanged, this, &Viewer::openNode);
        connect(m_events, &Events::progress, this, &Viewer::showProgress);
        connect(m_list->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &Viewer::showEvent_);
        connect(m_list, &QTreeView::activated, this, &Viewer::openEvent);
        connect(m_list, &QWidget::customContextMenuRequested, this, [this](const QPoint &p) {
            if (m_list->indexAt(p).isValid())
                eventMenu()->exec(m_list->viewport()->mapToGlobal(p));
        });
        connect(m_overview, &Overview::open, this, [this](const Filter &f) {
            m_filter = f; // opens with it
            m_tree->setCurrentItem(m_admin);
        });
        setStartSize({1110, 680});
        if (!file.isEmpty())
            openFile(file);
        else
            m_tree->setCurrentItem(m_root);
    }

private:
    QAction *action(const QString &pic, const QString &text, const QKeySequence &key, std::function<void()> then)
    {
        auto *a = new QAction(icon(pic), text, this);
        a->setIconText(text); // with the dots
        a->setShortcut(key);
        a->setShortcutVisibleInContextMenu(false);
        connect(a, &QAction::triggered, this, then);
        addAction(a);
        return a;
    }
    QAction *pane(const QString &pic, const QString &text)
    {
        auto *a = action(pic, text, {}, [] {});
        a->setCheckable(true);
        a->setChecked(true);
        return a;
    }

    void makeActions()
    {
        a_back = action("go-previous", "Back", QKeySequence::Back, [this] { step(-1); });
        a_next = action("go-next", "Forward", QKeySequence::Forward, [this] { step(1); });
        a_open = action("document-open", "Open Saved Log...", QKeySequence::Open, [this] {
            const auto f = QFileDialog::getOpenFileName(this, "Open Saved Log", {}, "Journal files (*.journal *.journal~);;All files (*)");
            if (!f.isEmpty())
                openFile(f);
        });
        a_create = action("view-filter", "Create Custom View...", {}, [this] {
            Filter f = m_filter;
            f.name.clear(), f.about.clear();
            if (f.log.startsWith('/'))
                f.log = "all";
            if (editFilter(this, &f, true, sources()))
                saveView(f, {});
        });
        a_save = action("document-save", "Save All Events As...", QKeySequence::Save, [this] { save(false); });
        a_saveSome = action("document-save", "Save Selected Events...", {}, [this] { save(true); });
        a_filter = action("view-filter", "Filter Current Log...", {}, [this] {
            auto f = m_filter;
            if (editFilter(this, &f, false, sources()))
                load(f);
        });
        a_unfilter = action("edit-clear", "Clear Filter", {}, [this] { load(base(m_tree->currentItem())); });
        a_clear = action("edit-delete", "Clear Log...", {}, [this] { clear(); });
        a_properties = action("document-properties", "Properties", {}, [this] { properties(); });
        a_find = action("edit-find", "Find...", QKeySequence::Find, [this] { find(true); });
        a_findNext = action("edit-find", "Find Next", QKeySequence::FindNext, [this] { find(false); });
        a_refresh = action("view-refresh", "Refresh", QKeySequence("F5"), [this] { refresh(); });
        a_help = action("help-contents", "Help", QKeySequence::HelpContents, [] { help("events"); });
        a_event = action("document-properties", "Event Properties", QKeySequence("Alt+Return"), [this] { openEvent(); });
        a_copy = action("edit-copy", "Copy", QKeySequence::Copy, [this] { copy(); });
        a_delete = action("edit-delete", "Delete", {}, [this] { deleteView(); });
        a_treePane = pane("view-sidetree", "Console Tree");
        a_actionsPane = pane("view-right-new", "Action Pane");
        a_preview = pane("view-split-top-bottom", "Preview Pane");
    }

    void makeMenus()
    {
        auto *file = menuBar()->addMenu("&File");
        file->addAction(a_open);
        file->addAction(a_save);
        file->addSeparator();
        file->addAction("E&xit", this, &QWidget::close);
        auto *act = menuBar()->addMenu("&Action");
        connect(act, &QMenu::aboutToShow, this, [this, act] {
            act->clear();
            for (const auto &[name, list] : m_sections) {
                act->addActions(list);
                act->addSeparator();
            }
        });
        auto *view = menuBar()->addMenu("&View");
        view->addActions({a_treePane, a_preview, a_actionsPane});
        view->addSeparator();
        view->addAction(a_refresh);
        auto *h = menuBar()->addMenu("&Help");
        h->addAction(a_help);
        h->addAction("About Event Viewer", this, [this] { about(this); });
    }

    QMenu *eventMenu()
    {
        if (!m_menu)
            m_menu = new QMenu(this);
        m_menu->clear();
        m_menu->addAction(a_event);
        m_menu->addSeparator();
        m_menu->addActions({a_copy, a_saveSome});
        m_menu->addSeparator();
        m_menu->addAction(a_refresh);
        m_menu->setDefaultAction(a_event);
        return m_menu;
    }

    QTreeWidgetItem *node(QTreeWidgetItem *parent, const QString &name, const QString &pic, const Filter *f = nullptr)
    {
        auto *i = parent ? new QTreeWidgetItem(parent, {name}) : new QTreeWidgetItem(m_tree, {name});
        i->setIcon(0, icon(pic, "text-x-log"));
        if (f)
            i->setData(0, Qt::UserRole, QVariant::fromValue(int(m_filters.size()))), m_filters << *f;
        return i;
    }

    void makeTree()
    {
        m_tree->setHeaderHidden(true);
        m_tree->setIndentation(16);
        m_tree->setUniformRowHeights(true);
        m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(m_tree, &QWidget::customContextMenuRequested, this, [this](const QPoint &p) {
            auto *i = m_tree->itemAt(p);
            if (!i)
                return;
            m_tree->setCurrentItem(i);
            QMenu m;
            m.addActions(m_sections.isEmpty() ? QList<QAction *>() : m_sections.first().second);
            m.exec(m_tree->viewport()->mapToGlobal(p));
        });
        m_root = node(nullptr, "Event Viewer (Local)", "org.lin09.events");
        m_views = node(m_root, "Custom Views", "folder");
        Filter admin;
        admin.name = "Administrative Events";
        admin.about = "Critical, Error and Warning events from all logs";
        admin.levels = 1 << Critical | 1 << Error | 1 << Warning;
        m_admin = node(m_views, admin.name, "view-filter", &admin);
        const auto c = App::config("Views");
        for (const auto &key : c.keyList())
            node(m_views, key, "view-filter", nullptr)->setData(0, Qt::UserRole, addFilter(fromText(key, c.readEntry(key))));
        auto *logs = node(m_root, "Lin09 Logs", "folder");
        for (const auto *l : {"application", "security", "setup", "system"}) {
            Filter f;
            f.log = l;
            node(logs, title(f), "text-x-log", &f);
        }
        m_services = node(m_root, "Applications and Services Logs", "folder");
        Filter kernel;
        kernel.log = "kernel";
        node(m_services, "Kernel", "text-x-log", &kernel);
        connect(m_tree, &QTreeWidget::itemExpanded, this, [this](QTreeWidgetItem *i) {
            if (i != m_services || i->childCount() > 1)
                return;
            for (const auto &s : Journal().services()) {
                Filter f;
                f.log = s;
                node(m_services, title(f), "text-x-log", &f);
            }
        });
        m_root->setExpanded(true);
        m_views->setExpanded(true);
        logs->setExpanded(true);
    }

    int addFilter(const Filter &f)
    {
        m_filters << f;
        return m_filters.size() - 1;
    }
    Filter base(QTreeWidgetItem *i) const { return i && i->data(0, Qt::UserRole).isValid() ? m_filters[i->data(0, Qt::UserRole).toInt()] : Filter(); }

    static QString toText(const Filter &f)
    {
        return QString::fromUtf8(QJsonDocument(QJsonObject{{"about", f.about}, {"log", f.log}, {"levels", f.levels}, {"last", f.last}, {"from", f.from.toString(Qt::ISODate)}, {"to", f.to.toString(Qt::ISODate)}, {"source", f.source}, {"user", f.user}, {"words", f.words}}).toJson(QJsonDocument::Compact));
    }
    static Filter fromText(const QString &name, const QString &text)
    {
        const auto o = QJsonDocument::fromJson(text.toUtf8()).object();
        Filter f;
        f.name = name;
        f.about = o["about"].toString();
        f.log = o["log"].toString("all");
        f.levels = o["levels"].toInt();
        f.last = o["last"].toInteger();
        f.from = QDateTime::fromString(o["from"].toString(), Qt::ISODate);
        f.to = QDateTime::fromString(o["to"].toString(), Qt::ISODate);
        f.source = o["source"].toString();
        f.user = o["user"].toString();
        f.words = o["words"].toString();
        return f;
    }
    void saveView(const Filter &f, const QString &before)
    {
        auto c = App::config("Views");
        if (!before.isEmpty() && before != f.name)
            c.deleteEntry(before);
        c.writeEntry(f.name, toText(f));
        c.syncNow();
        QTreeWidgetItem *i = nullptr;
        for (int n = 1; n < m_views->childCount(); ++n)
            if (m_views->child(n)->text(0) == f.name || m_views->child(n)->text(0) == before)
                i = m_views->child(n);
        if (!i)
            i = node(m_views, f.name, "view-filter");
        i->setText(0, f.name);
        i->setData(0, Qt::UserRole, addFilter(f));
        if (m_tree->currentItem() == i)
            load(f);
        else
            m_tree->setCurrentItem(i);
    }
    void deleteView()
    {
        auto *i = m_tree->currentItem();
        if (!own(i) || ask(this, "Event Viewer", "Do you want to delete the view \"" + i->text(0) + "\"?", "The events themselves stay in the logs.", {"Delete", "Cancel"}, 0) != 0)
            return;
        auto c = App::config("Views");
        c.deleteEntry(i->text(0));
        c.syncNow();
        m_past.removeAll(i);
        m_at = qMin<int>(m_at, m_past.size() - 1);
        m_tree->setCurrentItem(m_admin);
        delete i;
    }
    bool own(QTreeWidgetItem *i) const { return i && i->parent() == m_views && i != m_admin; }

    void openFile(const QString &file)
    {
        auto j = std::make_shared<Journal>(file);
        if (!j->there())
            return error(this, "Open Saved Log", QFileInfo(file).fileName() + " can't be opened", j->problem());
        if (!m_saved)
            m_saved = node(m_root, "Saved Logs", "folder");
        Filter f;
        f.name = QFileInfo(file).fileName();
        auto *i = node(m_saved, f.name, "text-x-log", &f);
        i->setData(0, Qt::UserRole + 1, QFileInfo(file).absoluteFilePath());
        m_saved->setExpanded(true);
        m_tree->setCurrentItem(i);
    }

    void openNode(QTreeWidgetItem *i)
    {
        if (!i)
            return;
        if (!m_stepping) {
            m_past = m_past.mid(0, m_at + 1);
            m_past << i;
            m_at = m_past.size() - 1;
        }
        a_back->setEnabled(m_at > 0);
        a_next->setEnabled(m_at + 1 < m_past.size());
        if (!i->data(0, Qt::UserRole).isValid()) {
            m_events->show({}, {});
            m_pages->setCurrentWidget(m_overview);
            m_state->clear();
            m_overview->refresh();
            m_filter = {};
            return showActions();
        }
        m_overview->stop();
        // from the overview with the kind of events that was clicked there
        const auto asked = m_filter;
        load(i == m_admin && asked.last && asked.name.isEmpty() && asked.log == "all" ? [&] { auto f = asked; f.name = base(i).name; return f; }() : base(i));
    }
    void step(int by)
    {
        m_at = qBound(0, m_at + by, int(m_past.size()) - 1);
        m_stepping = true;
        m_tree->setCurrentItem(m_past[m_at]);
        m_stepping = false;
    }

    void load(const Filter &f)
    {
        m_filter = f;
        m_pages->setCurrentIndex(1);
        m_journal = std::make_shared<Journal>(m_tree->currentItem()->data(0, Qt::UserRole + 1).toString());
        m_reader = std::make_shared<Journal>(m_tree->currentItem()->data(0, Qt::UserRole + 1).toString());
        m_news = false;
        delete m_watch;
        if (m_reader->fd() >= 0) {
            m_reader->hasNews();
            m_watch = new QSocketNotifier(m_reader->fd(), QSocketNotifier::Read, this);
            connect(m_watch, &QSocketNotifier::activated, this, [this] {
                if (m_reader->hasNews() && !m_news) {
                    m_news = true;
                    m_watch->setEnabled(false);
                    showProgress();
                }
            });
        }
        m_first = true;
        m_events->show(m_journal, f);
        showEvent_();
        showActions();
        if (!m_journal->there())
            error(this, "Event Viewer", "The log can't be opened", m_journal->problem());
    }
    void refresh()
    {
        if (m_pages->currentIndex() == 0)
            m_overview->refresh();
        else
            load(m_filter);
    }

    void showProgress()
    {
        const int n = m_events->rowCount();
        auto text = (m_events->reading() ? "Reading... " : "Number of events: ") + QLocale().toString(n) + (m_events->all() || m_events->reading() ? "" : " (more when you scroll down)");
        if (!same(m_filter, base(m_tree->currentItem())))
            text = "Filtered.  " + text;
        if (m_news)
            text += "   (!) New events available";
        m_head->set(title(m_filter), text);
        m_state->setText(m_filter.about);
        if (m_first && n) {
            m_first = false;
            m_list->setCurrentIndex(m_events->index(0, 0));
            m_list->scrollToTop();
        }
        a_save->setEnabled(n && !m_events->reading());
        if (!m_events->reading())
            showActions();
    }
    static bool same(const Filter &a, const Filter &b) { return toText(a) == toText(b); }

    const Event *current() const
    {
        const auto i = m_list->currentIndex();
        return i.isValid() && i.row() < m_events->rowCount() ? &m_events->at(i.row()) : nullptr;
    }
    void showEvent_()
    {
        const auto *e = current();
        m_eventHead->set(e ? "Event from " + e->source + (e->pid ? QStringLiteral(" (%1)").arg(e->pid) : QString()) : QString());
        m_view->setVisible(e);
        if (e)
            m_view->show(m_reader.get(), *e, title(m_filter));
        for (auto *a : {a_event, a_copy, a_saveSome})
            a->setEnabled(e);
        showActions();
    }

    /// The links at the right for what is chosen at the left and in the list
    void showActions()
    {
        auto *i = m_tree->currentItem();
        const bool log = m_pages->currentIndex() == 1, filtered = log && !same(m_filter, base(i)), saved = i && i->data(0, Qt::UserRole + 1).isValid();
        QList<std::pair<QString, QList<QAction *>>> s;
        QList<QAction *> first{a_open, a_create};
        if (log) {
            if (own(i))
                first << a_delete;
            else if (i != m_admin && !saved)
                first << a_clear;
            first << a_filter;
            if (filtered)
                first << a_unfilter;
            first << a_properties << a_find << a_save;
        }
        first << a_refresh << a_help;
        s << std::pair(log ? title(base(i)) : i ? i->text(0) : QString(), first);
        const auto *e = log ? current() : nullptr;
        if (e)
            s << std::pair("Event from " + e->source, QList<QAction *>{a_event, a_copy, a_saveSome});
        a_properties->setEnabled(log);
        a_find->setEnabled(log && m_events->rowCount());
        a_filter->setEnabled(log);
        if (s == m_sections)
            return;
        m_sections = s;
        m_actions->set(s);
    }

    void openEvent()
    {
        if (!current())
            return;
        auto *d = new Dialog(this, "Event Properties - " + current()->source);
        d->setAttribute(Qt::WA_DeleteOnClose);
        auto *view = new EventView;
        auto *up = new QToolButton, *down = new QToolButton;
        up->setIcon(icon("go-up")), down->setIcon(icon("go-down"));
        up->setToolTip("Previous event"), down->setToolTip("Next event");
        auto *side = new QVBoxLayout;
        side->addStretch(1);
        side->addWidget(up);
        side->addWidget(down);
        side->addStretch(1);
        auto *row = new QHBoxLayout;
        row->addWidget(view, 1);
        row->addLayout(side);
        d->body()->addLayout(row);
        const auto load = [this, d, view, up, down] {
            const auto *e = current();
            if (!e)
                return;
            d->setWindowTitle("Event Properties - " + e->source);
            view->show(m_reader.get(), *e, title(m_filter));
            up->setEnabled(m_list->currentIndex().row() > 0);
            down->setEnabled(m_list->currentIndex().row() + 1 < m_events->rowCount());
        };
        const auto go = [this, load](int by) {
            m_list->setCurrentIndex(m_events->index(m_list->currentIndex().row() + by, 0));
            load();
        };
        connect(up, &QToolButton::clicked, d, [go] { go(-1); });
        connect(down, &QToolButton::clicked, d, [go] { go(1); });
        load();
        auto *copy = new QPushButton("Copy");
        connect(copy, &QPushButton::clicked, view, [view] { QGuiApplication::clipboard()->setText(view->copy()); });
        d->addFooter(copy);
        d->addButton("Close", true);
        d->resize(640, 480);
        d->show();
    }

    void copy()
    {
        QString r;
        const auto rows = m_list->selectionModel()->selectedRows();
        for (const auto &i : rows) {
            EventView v;
            v.show(m_reader.get(), m_events->at(i.row()), title(m_filter));
            r += (r.isEmpty() ? "" : "\n") + v.copy();
            if (r.size() > 4 << 20)
                break;
        }
        if (!r.isEmpty())
            QGuiApplication::clipboard()->setText(r);
    }

    void save(bool some)
    {
        QList<int> rows;
        if (some)
            for (const auto &i : m_list->selectionModel()->selectedRows())
                rows << i.row();
        else
            for (int n = 0; n < m_events->rowCount(); ++n)
                rows << n;
        std::sort(rows.begin(), rows.end());
        QFileDialog d(this, "Save As", QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation), "Text (Tab delimited) (*.txt);;CSV (Comma separated) (*.csv)");
        d.setAcceptMode(QFileDialog::AcceptSave);
        d.setDefaultSuffix("txt");
        connect(&d, &QFileDialog::filterSelected, &d, [&d](const QString &f) { d.setDefaultSuffix(f.contains("csv") ? "csv" : "txt"); });
        d.selectFile(title(m_filter) + ".txt");
        if (d.exec() != QDialog::Accepted || d.selectedFiles().isEmpty())
            return;
        const auto name = d.selectedFiles().first();
        const bool csv = name.endsWith(".csv", Qt::CaseInsensitive);
        QSaveFile f(name);
        if (f.open(QIODevice::WriteOnly)) {
            QTextStream t(&f);
            const auto line = [&](QStringList words) {
                for (auto &w : words)
                    w = csv ? '"' + w.replace('"', "\"\"") + '"' : w.simplified();
                t << words.join(csv ? ',' : '\t') << '\n';
            };
            line({"Level", "Date and Time", "Source", "Process ID", "Task Category", "User", "Description"});
            for (int n : std::as_const(rows)) {
                const auto &e = m_events->at(n);
                line({levelName(e.level), e.when().toString(Qt::ISODate), e.source, QString::number(e.pid), e.service, e.user, e.text});
            }
        }
        if (!f.commit())
            error(this, "Save As", QFileInfo(name).fileName() + " can't be saved", f.errorString());
    }

    void clear()
    {
        if (ask(this, "Event Viewer", "Do you want to clear the logs?", "The journal of this computer is one store. Clearing removes the old events of all logs, not only those of \"" + title(m_filter) + "\". Save them first if you still need them.", {"Clear", "Cancel"}, 1, icon("dialog-warning")) != 0)
            return;
        auto *p = processOf(this);
        connect(p, &QProcess::finished, this, [this, p](int code) {
            if (code == 0)
                refresh();
            else if (code != 126 && code != 127) // the password was not given
                error(this, "Event Viewer", "The logs were not cleared", QString::fromLocal8Bit(p->readAllStandardError()).trimmed());
            p->deleteLater();
        });
        p->start("pkexec", {"journalctl", "--rotate", "--vacuum-time=1s"});
    }

    void properties()
    {
        auto *i = m_tree->currentItem();
        if (own(i)) {
            auto f = base(i);
            const auto before = f.name;
            if (editFilter(this, &f, true, sources()))
                saveView(f, before);
            return;
        }
        Dialog d(this, "Log Properties - " + title(m_filter));
        auto *form = new QFormLayout;
        form->setHorizontalSpacing(18);
        const auto row = [&](const QString &name, const QString &value) {
            auto *l = new QLabel(value);
            l->setTextInteractionFlags(Qt::TextSelectableByMouse);
            l->setWordWrap(true);
            form->addRow(name, l);
        };
        QStringList files;
        qint64 size = 0;
        const auto file = i->data(0, Qt::UserRole + 1).toString();
        if (file.isEmpty()) {
            QFile id("/etc/machine-id");
            const auto name = id.open(QIODevice::ReadOnly) ? QString::fromLatin1(id.readAll().trimmed()) : QString();
            for (const QString b : {"/var/log/journal/", "/run/log/journal/"})
                for (const auto &e : QDir(b + name).entryInfoList(QDir::Files))
                    size += e.size(), files << b + name;
            files.removeDuplicates();
        } else {
            files << file;
            size = QFileInfo(file).size();
        }
        row("Full name:", title(m_filter));
        if (!m_filter.about.isEmpty())
            row("Description:", m_filter.about);
        row("Log path:", files.join('\n'));
        row("Log size:", sizeText(size) + " (" + QLocale().toString(size) + " bytes)" + (file.isEmpty() ? ", all logs together" : ""));
        if (m_journal->oldest())
            row("Oldest event:", whenText(QDateTime::fromMSecsSinceEpoch(m_journal->oldest() / 1000)));
        if (m_journal->newest())
            row("Newest event:", whenText(QDateTime::fromMSecsSinceEpoch(m_journal->newest() / 1000)));
        if (file.isEmpty())
            row("Old events:", "Lin09 overwrites the oldest events when the logs need more than a tenth of the drive or 4 GB.");
        d.body()->addLayout(form);
        d.setMinimumWidth(480);
        d.addButton("OK", true);
        d.choose();
    }

    void find(bool ask_)
    {
        if (ask_ || m_word.isEmpty()) {
            Dialog d(this, "Find");
            auto *w = new QLineEdit(m_word);
            w->selectAll();
            auto *form = new QFormLayout;
            form->addRow("Find what:", w);
            d.body()->addLayout(form);
            d.setMinimumWidth(380);
            d.addButton("Find Next", true);
            d.addButton("Cancel");
            if (d.choose() != 0 || w->text().trimmed().isEmpty())
                return;
            m_word = w->text().trimmed();
        }
        const int from = m_list->currentIndex().row(), all = m_events->rowCount();
        for (int n = 1; n <= all; ++n) {
            const int row = (from + n + all) % all;
            const auto &e = m_events->at(row);
            if (e.text.contains(m_word, Qt::CaseInsensitive) || e.source.contains(m_word, Qt::CaseInsensitive) || e.service.contains(m_word, Qt::CaseInsensitive)) {
                m_list->setCurrentIndex(m_events->index(row, 0));
                m_list->scrollTo(m_events->index(row, 0), QAbstractItemView::PositionAtCenter);
                return;
            }
        }
        message(this, "Event Viewer", "No event contains \"" + m_word + "\"");
    }

    QStringList sources() const
    {
        QSet<QString> s;
        for (int n = 0; n < m_events->rowCount(); ++n)
            s << m_events->at(n).source;
        s.remove(QString());
        auto l = s.values();
        l.sort(Qt::CaseInsensitive);
        return l;
    }

    QTreeWidget *m_tree = new QTreeWidget;
    QStackedWidget *m_pages = new QStackedWidget;
    Overview *m_overview = new Overview;
    Band *m_head = new Band({}), *m_eventHead = new Band({});
    Events *m_events = new Events(this);
    QTreeView *m_list = new QTreeView;
    EventView *m_view = new EventView;
    Actions *m_actions = new Actions;
    QWidget *m_details = nullptr;
    QLabel *m_state = new QLabel;
    QMenu *m_menu = nullptr;
    QTreeWidgetItem *m_root, *m_views, *m_admin, *m_services, *m_saved = nullptr;
    QAction *a_back, *a_next, *a_open, *a_create, *a_save, *a_saveSome, *a_filter, *a_unfilter, *a_clear, *a_properties, *a_find, *a_findNext, *a_refresh, *a_help, *a_event, *a_copy, *a_delete, *a_treePane, *a_actionsPane, *a_preview;
    QList<std::pair<QString, QList<QAction *>>> m_sections;
    QList<Filter> m_filters;
    Filter m_filter;
    std::shared_ptr<Journal> m_journal, m_reader; // one goes through the list, the other fetches single events and waits for new ones
    QPointer<QSocketNotifier> m_watch;
    QList<QTreeWidgetItem *> m_past;
    QString m_word;
    int m_at = -1;
    bool m_stepping = false, m_first = false, m_news = false;
};

int main(int argc, char **argv)
{
    App app(argc, argv, {"events", "Event Viewer", "Shows what programs and the system have reported."});
    const auto files = app.files(app.arguments().mid(1));
    (new Viewer(files.value(0)))->show();
    return app.exec();
}
#include "main.moc"
