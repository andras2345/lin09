// SPDX-License-Identifier: GPL-2.0-or-later
// Command Prompt: KDE's terminal in the clothes of the Windows one
#include "dialogs.h"
#include "look.h"
#include "system.h"
#include "window.h"
#include <KConfig>
#include <KConfigGroup>
#include <KParts/ReadOnlyPart>
#include <KPluginFactory>
#include <KPluginMetaData>
#include <KXMLGUIClient>
#include <QButtonGroup>
#include <QCheckBox>
#include <QCloseEvent>
#include <QContextMenuEvent>
#include <QCryptographicHash>
#include <QDir>
#include <QFontDatabase>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QRadioButton>
#include <QScrollBar>
#include <QSpinBox>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <kde_terminal_interface.h>

using namespace Lin09;

namespace
{
const char *const sixteen[] = {"#000000", "#000080", "#008000", "#008080", "#800000", "#800080", "#808000", "#c0c0c0", "#808080", "#0000ff", "#00ff00", "#00ffff", "#ff0000", "#ff00ff", "#ffff00", "#ffffff"};

struct Style {
    QString font = "DejaVu Sans Mono";
    int size = 10, cursor = 2, lines = 9000, columns = 80, rows = 25;
    bool quick = false;
    QColor text{"#c0c0c0"}, back{"#000000"};

    static Style saved()
    {
        Style s;
        const auto c = App::config("Properties");
        s.font = c.readEntry("Font", QFontDatabase::hasFamily(s.font) ? s.font : QFontDatabase::systemFont(QFontDatabase::FixedFont).family());
        s.size = c.readEntry("Size", s.size), s.cursor = c.readEntry("Cursor", s.cursor), s.lines = c.readEntry("Lines", s.lines);
        s.columns = c.readEntry("Columns", s.columns), s.rows = c.readEntry("Rows", s.rows), s.quick = c.readEntry("QuickEdit", s.quick);
        s.text = c.readEntry("Text", s.text), s.back = c.readEntry("Background", s.back);
        return s;
    }
    void save() const
    {
        auto c = App::config("Properties");
        c.writeEntry("Font", font), c.writeEntry("Size", size), c.writeEntry("Cursor", cursor), c.writeEntry("Lines", lines);
        c.writeEntry("Columns", columns), c.writeEntry("Rows", rows), c.writeEntry("QuickEdit", quick);
        c.writeEntry("Text", text), c.writeEntry("Background", back);
    }
    /// The terminal reads its settings from files. It reads each file only once, so other settings are another file.
    QString profile() const
    {
        const auto shared = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/konsole";
        const bool usual = text == Style().text && back == Style().back;
        const auto tag = [](const QString &s) { return QString::fromLatin1(QCryptographicHash::hash(s.toUtf8(), QCryptographicHash::Md5).toHex().left(8)); };
        QString colors = "Lin09";
        if (!usual) {
            colors = "Command Prompt " + tag(text.name() + back.name());
            for (const auto &old : QDir(shared).entryList({"Command Prompt *.colorscheme"}))
                if (old != colors + ".colorscheme")
                    QFile::remove(shared + "/" + old);
            QDir().mkpath(shared);
            const auto from = QStandardPaths::locate(QStandardPaths::GenericDataLocation, "konsole/Lin09.colorscheme"), to = shared + "/" + colors + ".colorscheme";
            QFile::copy(from, to);
            KConfig f(to, KConfig::SimpleConfig);
            f.group("General").writeEntry("Description", "Command Prompt");
            f.group("Background").writeEntry("Color", back), f.group("BackgroundIntense").writeEntry("Color", back);
            f.group("Foreground").writeEntry("Color", text), f.group("ForegroundIntense").writeEntry("Color", text.lighter(133));
            f.syncNow();
        }
        QFont f(font, size);
        const auto dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
        QDir().mkpath(dir);
        const auto path = QString("%1/%2.profile").arg(dir, tag(f.toString() + colors + QString("%1 %2 %3 %4").arg(cursor).arg(lines).arg(columns).arg(rows)));
        for (const auto &old : QDir(dir).entryInfoList({"*.profile"}))
            if (old.filePath() != path)
                QFile::remove(old.filePath());
        KConfig p(path, KConfig::SimpleConfig);
        auto g = p.group("General");
        g.writeEntry("Name", "Command Prompt"), g.writeEntry("Parent", "FALLBACK/"), g.writeEntry("TerminalColumns", columns), g.writeEntry("TerminalRows", rows), g.writeEntry("TerminalMargin", 3), g.writeEntry("ShowTerminalSizeHint", false);
        g = p.group("Appearance");
        g.writeEntry("Font", f), g.writeEntry("ColorScheme", colors), g.writeEntry("BoldIntense", true);
        g = p.group("Cursor Options");
        g.writeEntry("CursorShape", cursor);
        g = p.group("Scrolling");
        g.writeEntry("HistoryMode", 1), g.writeEntry("HistorySize", lines), g.writeEntry("ScrollBarPosition", 1), g.writeEntry("HighlightScrolledLines", false);
        g = p.group("Terminal Features");
        g.writeEntry("BlinkingCursorEnabled", true);
        g = p.group("Interaction Options");
        g.writeEntry("ClearSelectionOnCopy", true); // so that the next right click in QuickEdit mode pastes
        p.syncNow();
        return path;
    }
};

/// A piece of the terminal in the chosen font and colours
class Sample : public QWidget
{
public:
    Sample(const Style *s, bool selected) : m_style(s), m_selected(selected) { setMinimumSize(200, 64); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), m_style->back);
        p.setPen(QColor(0x8e969f));
        p.drawRect(rect().adjusted(0, 0, -1, -1));
        p.setPen(m_style->text);
        QFont f(m_style->font, m_style->size);
        p.setFont(f);
        const int h = QFontMetrics(f).height();
        const QStringList lines{"~> dir", "SYSTEM       <DIR>", "NOTES.TXT      1,204", "README.TXT     3,310"};
        for (int i = 0; i < lines.size(); ++i)
            p.drawText(6, 5 + h * i + QFontMetrics(f).ascent(), lines[i]);
    }

private:
    const Style *m_style;
    bool m_selected;
};

/// The sixteen colours
class Palette : public QWidget
{
public:
    explicit Palette(std::function<void(const QColor &)> then) : m_then(std::move(then)) { setFixedSize(16 * 21 + 1, 22); }
    QColor now;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        for (int i = 0; i < 16; ++i) {
            const QRect r(i * 21, 0, 20, 21);
            p.fillRect(r, QColor(sixteen[i]));
            p.setPen(QColor(0x6f7780));
            p.drawRect(r);
            if (now == QColor(sixteen[i])) {
                p.setPen(QPen(i == 0 || i == 1 ? Qt::white : Qt::black, 1, Qt::DotLine));
                p.drawRect(r.adjusted(2, 2, -2, -2));
            }
        }
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        const int i = qBound(0, int(e->position().x()) / 21, 15);
        now = QColor(sixteen[i]);
        update();
        m_then(now);
    }

private:
    std::function<void(const QColor &)> m_then;
};

/// The program that has the terminal of this shell right now. The part of Konsole must not be asked for it: it crashes when
/// its session has ended and it still exists itself.
QString inFront(int shell)
{
    QFile about(QString("/proc/%1/stat").arg(shell));
    if (!shell || !about.open(QIODevice::ReadOnly))
        return {};
    const auto all = about.readAll();
    const auto group = all.mid(all.lastIndexOf(')') + 2).split(' ').value(5).toInt(); // state, parent, group, session, terminal, group in front
    QFile name(QString("/proc/%1/comm").arg(group));
    return group > 0 && group != shell && name.open(QIODevice::ReadOnly) ? QString::fromUtf8(name.readAll()).trimmed() : QString();
}
}

class Prompt : public Window
{
public:
    Prompt(const QStringList &command, const QString &dir, bool admin) : m_style(Style::saved()), m_admin(admin)
    {
        setAttribute(Qt::WA_DeleteOnClose);
        m_name = admin ? "Administrator: Command Prompt" : "Command Prompt";
        setWindowTitle(m_name);
        QDir::setCurrent(dir.isEmpty() || !QDir(dir).exists() ? QDir::homePath() : dir); // the terminal takes it over when it is made
        const auto r = KPluginFactory::instantiatePlugin<KParts::ReadOnlyPart>(KPluginMetaData("kf6/parts/konsolepart"), this);
        if (!r) {
            setCentralWidget(label("The terminal can't be started: " + r.errorString.toHtmlEscaped()));
            return;
        }
        m_part = r.plugin;
        m_terminal = qobject_cast<TerminalInterface *>(m_part);
        setCentralWidget(m_part->widget());
        connect(m_part, &QObject::destroyed, this, [this] {
            m_terminal = nullptr;
            close();
        });
        m_terminal->setCurrentProfile(m_style.profile());
        start(command);
        m_shell = m_terminal->terminalProcessId();
        for (auto *w : m_part->widget()->findChildren<QWidget *>())
            if (w->inherits("Konsole::TerminalDisplay"))
                m_display = w;
        if (m_display) {
            m_display->installEventFilter(this), m_display->setFocus();
            for (auto *bar : m_display->findChildren<QScrollBar *>())
                bar->installEventFilter(this), lighten(bar);
        }
        // "Command Prompt - ping"
        auto *t = new QTimer(this);
        connect(t, &QTimer::timeout, this, [this] {
            const auto p = inFront(m_shell);
            const bool shell = p.isEmpty() || p == "bash" || p == "zsh" || p == "fish" || p == "pkexec";
            const auto title = shell ? m_name : m_name + " - " + p;
            if (title != windowTitle())
                setWindowTitle(title);
        });
        t->start(700);
        const auto key = [this](const QString &keys, const std::function<void()> &f) {
            auto *a = new QAction(this);
            a->setShortcut(QKeySequence(keys));
            connect(a, &QAction::triggered, this, f);
            addAction(a);
        };
        key("Alt+Return", [this] { toggleFullScreen(); });
        key("Ctrl+Shift+N", [] { run("lin09-commandprompt"); });
        setFrame(true, true);
        setStartSize(sizeFor(m_style));
    }

protected:
    void closeEvent(QCloseEvent *e) override
    {
        if (m_terminal && windowTitle() != m_name && ask(this, "Command Prompt", "Do you want to close the Command Prompt?", windowTitle().section(" - ", 1).toHtmlEscaped() + " is still running in it and will be ended.", {"Close", "Cancel"}, 1, icon("dialog-warning")) != 0)
            return e->ignore();
        Window::closeEvent(e);
    }
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (e->type() == QEvent::ContextMenu) {
            const auto *c = static_cast<QContextMenuEvent *>(e);
            if (m_style.quick && c->reason() == QContextMenuEvent::Mouse && !(c->modifiers() & Qt::ShiftModifier)) { // copies what is marked, else pastes
                if (auto *copy = action("edit_copy"); copy && copy->isEnabled())
                    copy->trigger();
                else if (auto *paste = action("edit_paste"))
                    paste->trigger();
            } else
                menu(c->globalPos());
            return true;
        }
        if (e->type() == QEvent::ShortcutOverride) // the terminal would take Alt+Enter for itself
            if (const auto *k = static_cast<QKeyEvent *>(e); k->modifiers() == Qt::AltModifier && k->key() == Qt::Key_Return) {
                e->ignore();
                return true;
            }
        if (e->type() == QEvent::PaletteChange && qobject_cast<QScrollBar *>(o))
            lighten(static_cast<QWidget *>(o));
        return Window::eventFilter(o, e);
    }

private:
    /// The terminal gives its own black to the scroll bar. This gives back the colours of the window.
    void lighten(QWidget *bar) const
    {
        auto p = palette();
        if (bar->palette().window() == p.window())
            return;
        p.setResolveMask(~0ull);
        bar->setPalette(p);
    }
    void start(const QStringList &command)
    {
        const auto bash = findProgram("bash");
        const QString rc = QStandardPaths::locate(QStandardPaths::GenericDataLocation, "lin09/commandprompt.bashrc");
        if (!command.isEmpty()) // the window waits after the program, so that its last words can be read
            m_terminal->startProgram(bash, QStringList{"bash", "-c", "\"$@\"; echo; read -rsn1 -p 'Press any key to continue . . . '", "bash"} + command);
        else if (m_admin)
            m_terminal->startProgram(findProgram("pkexec"), {"pkexec", "--keep-cwd", bash, "--rcfile", rc});
        else if (const auto shell = qEnvironmentVariable("SHELL", "/bin/bash"); !shell.endsWith("/bash"))
            m_terminal->startProgram(shell, {shell});
        else
            m_terminal->startProgram(bash, {"bash", "--rcfile", rc});
    }
    QAction *action(const char *name) const
    {
        if (!m_part)
            return nullptr;
        QList<KXMLGUIClient *> all{m_part};
        for (int i = 0; i < all.size(); ++i) {
            if (auto *a = all[i]->action(QLatin1String(name)))
                return a;
            all += all[i]->childClients();
        }
        return nullptr;
    }
    QSize sizeFor(const Style &s) const
    {
        const QFontMetricsF f(QFont(s.font, s.size));
        return {int(std::ceil(f.horizontalAdvance(QString(s.columns, 'M')))) + 6 + style()->pixelMetric(QStyle::PM_ScrollBarExtent) + 2, int(std::ceil(f.height())) * s.rows + 8};
    }

    void menu(const QPoint &at)
    {
        QMenu m;
        const auto add = [&](const QString &text, const char *name, const QString &pic = {}) {
            auto *a = action(name);
            auto *i = m.addAction(pic.isEmpty() ? QIcon() : icon(pic), text, this, [a] { a->trigger(); });
            i->setEnabled(a && a->isEnabled());
        };
        add("Copy", "edit_copy", "edit-copy");
        add("Paste", "edit_paste", "edit-paste");
        add("Select All", "select-all");
        m.addSeparator();
        add("Find...", "edit_find", "edit-find");
        add("Clear", "clear-history-and-reset");
        m.addSeparator();
        m.addAction("Open this folder", this, [this] { run("lin09-explorer", {m_terminal->currentWorkingDirectory()}); });
        m.addAction("New window", this, [this] { run("lin09-commandprompt", {"--workdir", m_terminal->currentWorkingDirectory()}); });
        if (!m_admin)
            m.addAction(icon("lin09-shield", "security-high"), "New window as administrator", this, [this] { run("lin09-commandprompt", {"--admin", "--workdir", m_terminal->currentWorkingDirectory()}); });
        m.addSeparator();
        m.addAction("Properties", this, [this] { properties(); });
        m.exec(at);
    }

    void properties()
    {
        Style s = m_style;
        s.size = qRound(QFontInfo(QFont(s.font, s.size)).pointSizeF());
        Dialog d(this, "\"Command Prompt\" Properties");
        auto *tabs = new QTabWidget;
        d.body()->addWidget(tabs);
        QList<Sample *> samples;
        const auto sample = [&] {
            auto *w = new Sample(&s, false);
            samples << w;
            return w;
        };
        const auto redraw = [&] {
            for (auto *w : samples)
                w->update();
        };

        // Options
        auto *options = new QWidget;
        auto *v = new QVBoxLayout(options);
        auto *cursor = new QGroupBox("Cursor Size");
        auto *h = new QHBoxLayout(cursor);
        auto *shapes = new QButtonGroup(&d);
        for (const auto &[text, id] : {std::pair("Small", 2), {"Line", 1}, {"Large", 0}}) {
            auto *b = new QRadioButton(text);
            b->setChecked(s.cursor == id);
            shapes->addButton(b, id);
            h->addWidget(b);
        }
        h->addStretch(1);
        v->addWidget(cursor);
        auto *history = new QGroupBox("Screen Buffer");
        auto *hf = new QFormLayout(history);
        auto *lines = new QSpinBox;
        lines->setRange(100, 200000), lines->setSingleStep(500), lines->setValue(s.lines);
        hf->addRow("Lines to keep:", lines);
        v->addWidget(history);
        auto *edit = new QGroupBox("Edit Options");
        auto *ev = new QVBoxLayout(edit);
        auto *quick = new QCheckBox("QuickEdit Mode");
        quick->setChecked(s.quick);
        ev->addWidget(quick);
        ev->addWidget(label("A right click copies the marked text, or pastes when nothing is marked. Hold Shift for the menu."));
        v->addWidget(edit);
        v->addStretch(1);
        tabs->addTab(options, "Options");

        // Font
        auto *fonts = new QWidget;
        auto *g = new QGridLayout(fonts);
        auto *sizes = new QListWidget, *names = new QListWidget;
        for (const int n : {7, 8, 9, 10, 11, 12, 14, 16, 18, 20, 24, 28, 36})
            sizes->addItem(QString::number(n));
        for (const auto &f : QFontDatabase::families())
            if (QFontDatabase::isFixedPitch(f) && !QFontDatabase::isPrivateFamily(f))
                names->addItem(f);
        sizes->setFixedWidth(64);
        const auto pick = [](QListWidget *l, const QString &t) {
            if (const auto i = l->findItems(t, Qt::MatchExactly); !i.isEmpty())
                l->setCurrentItem(i[0]), l->scrollToItem(i[0]);
        };
        pick(sizes, QString::number(s.size)), pick(names, s.font);
        g->addWidget(new QLabel("Size"), 0, 0), g->addWidget(new QLabel("Font"), 0, 1);
        g->addWidget(sizes, 1, 0), g->addWidget(names, 1, 1);
        g->addWidget(new QLabel("Selected Font"), 2, 0, 1, 2), g->addWidget(sample(), 3, 0, 1, 2);
        tabs->addTab(fonts, "Font");
        connect(sizes, &QListWidget::currentTextChanged, &d, [&](const QString &t) { s.size = t.toInt(), redraw(); });
        connect(names, &QListWidget::currentTextChanged, &d, [&](const QString &t) { s.font = t, redraw(); });

        // Layout
        auto *layout = new QWidget;
        auto *lv = new QVBoxLayout(layout);
        auto *window = new QGroupBox("Window Size");
        auto *lf = new QFormLayout(window);
        auto *width = new QSpinBox, *height = new QSpinBox;
        width->setRange(20, 400), height->setRange(5, 200);
        width->setValue(s.columns), height->setValue(s.rows);
        lf->addRow("Width:", width), lf->addRow("Height:", height);
        lv->addWidget(window);
        lv->addWidget(label("The size is counted in letters and lines."));
        lv->addStretch(1);
        tabs->addTab(layout, "Layout");

        // Colors
        auto *colors = new QWidget;
        auto *cg = new QGridLayout(colors);
        auto *text = new QRadioButton("Screen Text"), *back = new QRadioButton("Screen Background");
        back->setChecked(true);
        cg->addWidget(text, 0, 0), cg->addWidget(back, 1, 0);
        QSpinBox *rgb[3];
        auto *cf = new QFormLayout;
        Palette *palette = nullptr;
        const auto apply = [&](const QColor &c) { (text->isChecked() ? s.text : s.back) = c, redraw(); };
        const auto fill = [&] {
            const auto c = text->isChecked() ? s.text : s.back;
            const int part[] = {c.red(), c.green(), c.blue()};
            for (int i = 0; i < 3; ++i) {
                QSignalBlocker b(rgb[i]);
                rgb[i]->setValue(part[i]);
            }
            palette->now = c;
            palette->update();
        };
        palette = new Palette([&](const QColor &c) { apply(c), fill(); });
        for (int i = 0; i < 3; ++i) {
            rgb[i] = new QSpinBox;
            rgb[i]->setRange(0, 255);
            cf->addRow(QStringList{"Red:", "Green:", "Blue:"}[i], rgb[i]);
            connect(rgb[i], &QSpinBox::valueChanged, &d, [&] { apply(QColor(rgb[0]->value(), rgb[1]->value(), rgb[2]->value())), fill(); });
        }
        cg->addLayout(cf, 0, 1, 3, 1);
        cg->addWidget(palette, 3, 0, 1, 2);
        cg->addWidget(new QLabel("Selected Screen Colors"), 4, 0, 1, 2), cg->addWidget(sample(), 5, 0, 1, 2);
        connect(text, &QRadioButton::toggled, &d, fill);
        fill();
        tabs->addTab(colors, "Colors");

        d.addButton("OK", true), d.addButton("Cancel");
        if (d.choose() != 0)
            return;
        s.cursor = shapes->checkedId(), s.lines = lines->value(), s.quick = quick->isChecked(), s.columns = width->value(), s.rows = height->value();
        const bool other = s.columns != m_style.columns || s.rows != m_style.rows || s.font != m_style.font || s.size != m_style.size;
        m_style = s;
        s.save();
        if (m_terminal)
            m_terminal->setCurrentProfile(s.profile());
        if (other && !isMaximized() && !isFullScreen())
            resize(sizeFor(s));
        if (m_display)
            m_display->setFocus();
    }

    Style m_style;
    QString m_name;
    bool m_admin;
    QPointer<KParts::ReadOnlyPart> m_part;
    TerminalInterface *m_terminal = nullptr;
    int m_shell = 0;
    QPointer<QWidget> m_display;
};

int main(int argc, char **argv)
{
    App app(argc, argv, {"commandprompt", "Command Prompt", "Runs commands that you type.", false});
    auto args = app.arguments().mid(1);
    QStringList command;
    QString dir = QDir::currentPath();
    bool admin = false;
    for (int i = 0; i < args.size(); ++i) {
        if (args[i] == "-e" || args[i] == "--") {
            command = args.mid(i + 1);
            break;
        }
        if (args[i] == "--workdir" && i + 1 < args.size())
            dir = args[++i];
        else if (args[i] == "--admin")
            admin = true;
        else if (args[i] == "--quiet")
            qputenv("LIN09_PROMPT_QUIET", "1");
        else if (QDir(args[i]).exists())
            dir = args[i];
    }
    auto *w = new Prompt(command, dir, admin);
    w->show();
    return app.exec();
}
