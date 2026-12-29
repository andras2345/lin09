// SPDX-License-Identifier: GPL-2.0-or-later
// Sound schemes, and a sound of one's own for every event
#include "sheets.h"
#include "system.h"
#include <KConfigGroup>
#include <KSharedConfig>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHeaderView>
#include <QPainter>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QTreeWidget>
#include <QVBoxLayout>

using namespace Lin09;

namespace
{
struct Event {
    const char *group, *id, *name;
};
// what something in Lin09 really plays
const Event events[] = {
    {"Lin09", "dialog-information", "Asterisk"},
    {"Lin09", "battery-full", "Battery Charged"},
    {"Lin09", "battery-low", "Critical Battery Alarm"},
    {"Lin09", "dialog-error-critical", "Critical Stop"},
    {"Lin09", "bell-window-system", "Default Beep"},
    {"Lin09", "device-added", "Device Connect"},
    {"Lin09", "device-removed", "Device Disconnect"},
    {"Lin09", "dialog-warning", "Exclamation"},
    {"Lin09", "desktop-logout", "Exit Lin09"},
    {"Lin09", "battery-caution", "Low Battery Alarm"},
    {"Lin09", "message-new-instant", "New Message"},
    {"Lin09", "power-plug", "Power Connect"},
    {"Lin09", "power-unplug", "Power Disconnect"},
    {"Lin09", "dialog-error", "Program Error"},
    {"Lin09", "dialog-question", "Question"},
    {"Lin09", "desktop-login", "Start Lin09"},
    {"Lin09", "dialog-error-serious", "System Error"},
    {"Lin09", "alarm-clock-elapsed", "Timer Finished"},
    {"Lin09", "dialog-warning-auth", "User Account Control"},
    {"Lin09", "audio-volume-change", "Volume Change"},
    {"File Explorer", "trash-empty", "Empty Recycle Bin"},
    {"File Explorer", "navigation-start", "Start Navigation"},
    {"Games", "game-card-deal", "Cards Dealt"},
    {"Games", "game-card-place", "Card Put Down"},
    {"Games", "game-card", "Card Taken"},
    {"Games", "game-mine", "Explosion"},
    {"Games", "game-over-loser", "Game Lost"},
    {"Games", "game-over-winner", "Game Won"},
    {"Games", "game-flag", "Mine Marked"},
    {"Games", "game-tile", "Tile Opened"},
    {"Typing", "completion-fail", "No Suggestion"},
    {"Typing", "completion-rotation", "Next Suggestion"},
    {"Typing", "completion-success", "Suggestion Found"},
};

struct Scheme {
    QString id, name, dir;
    bool own() const { return dir.startsWith(QDir::homePath()); }
};
struct Choice {
    QString file; ///< empty: no sound
    QString name; ///< what the list shows
    bool operator==(const Choice &) const = default;
};

const QString Changed = QStringLiteral("lin09-changed"); ///< where changes go that have no name of their own

QString userDir() { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/sounds/"; }

QList<Scheme> schemes()
{
    QList<Scheme> l;
    for (const auto &d : QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, "sounds", QStandardPaths::LocateDirectory))
        for (const auto &f : QDir(d).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
            const auto id = f.fileName();
            if (id == "freedesktop" || !QFile::exists(f.filePath() + "/index.theme") || std::any_of(l.cbegin(), l.cend(), [&](const Scheme &s) { return s.id == id; }))
                continue;
            const KConfig c(f.filePath() + "/index.theme", KConfig::SimpleConfig);
            const auto g = c.group("Sound Theme");
            if (!g.readEntry("Hidden", false))
                l << Scheme{id, g.readEntry("Name", id), f.filePath()};
        }
    std::stable_sort(l.begin(), l.end(), [](const Scheme &a, const Scheme &b) { return (a.id == "lin09") > (b.id == "lin09"); });
    return l;
}

/// "Lin09 Battery Low" for .../battery-low.oga
QString soundName(const QString &file)
{
    const auto id = QFileInfo(file).completeBaseName();
    for (const auto &e : events)
        if (id == e.id)
            return "Lin09 " + QString(e.name).remove("Lin09").simplified();
    auto words = id.split('-');
    for (auto &w : words)
        w[0] = w[0].toUpper();
    return "Lin09 " + words.join(' ');
}

/// What a scheme plays for an event. Follows "Inherits", as the sound library does.
Choice lookUp(const QString &scheme, const QString &event, int depth = 0)
{
    const auto dir = QStandardPaths::locate(QStandardPaths::GenericDataLocation, "sounds/" + scheme, QStandardPaths::LocateDirectory);
    if (dir.isEmpty() || depth > 5)
        return {};
    for (const auto *end : {".disabled", ".oga", ".ogg", ".wav"}) {
        const auto f = dir + "/stereo/" + event + end;
        if (!QFile::exists(f))
            continue;
        if (f.endsWith(".disabled"))
            return {};
        const KConfig c(dir + "/index.theme", KConfig::SimpleConfig);
        return {f, c.group("Lin09").readEntry(event, soundName(f))};
    }
    const KConfig c(dir + "/index.theme", KConfig::SimpleConfig);
    for (const auto &next : c.group("Sound Theme").readXdgListEntry("Inherits") + c.group("Sound Theme").readEntry("Inherits", QStringList()))
        if (const auto x = lookUp(next.trimmed(), event, depth + 1); !x.file.isEmpty())
            return x;
    return {};
}

/// The page "Sounds": the program events with their sounds; a speaker marks those that have one
class Sounds : public QWidget
{
public:
    explicit Sounds(PropertySheet *sheet) : m_sheet(sheet)
    {
        auto *v = sheet->page("Sounds");
        v->addWidget(label("A sound theme is a set of sounds applied to events in Lin09 and programs. You can select an existing scheme or save one you have modified."));
        v->addSpacing(8);
        m_scheme = new QComboBox;
        auto *saveAs = new QPushButton("Sa&ve As..."), *remove = new QPushButton("&Delete");
        m_delete = remove;
        v->addWidget(PropertySheet::caption("Sound Sc&heme:", m_scheme));
        PropertySheet::row(v, {m_scheme, saveAs, remove})->setStretch(0, 1);
        v->addSpacing(8);
        v->addWidget(label("To change sounds, click a program event in the following list and then select a sound to apply. You can save the changes as a new sound scheme."));
        v->addSpacing(6);
        m_tree = new QTreeWidget;
        m_tree->setHeaderHidden(true);
        m_tree->setFixedHeight(142);
        m_tree->setIconSize({16, 16});
        m_tree->setUniformRowHeights(true);
        v->addWidget(PropertySheet::caption("Program &Events:", m_tree));
        v->addWidget(m_tree);
        m_start = PropertySheet::check(v, "Play Lin09 Startu&p sound", startSound());
        v->addSpacing(4);
        m_sound = new QComboBox;
        m_sound->setMaxVisibleItems(20);
        m_test = new QPushButton("&Test");
        m_test->setIcon(playSign());
        m_browse = new QPushButton("&Browse...");
        v->addWidget(PropertySheet::caption("&Sounds:", m_sound));
        PropertySheet::row(v, {m_sound, m_test, m_browse})->setStretch(0, 1);
        v->addStretch(1);
        // these two show what is selected; only a choice by hand is a change
        for (auto *w : {m_scheme, m_sound})
            w->setProperty("quiet", true);
        hide(); // the parts belong to the page

        fillSchemes();
        const auto k = settings();
        m_scheme->setCurrentIndex(k.readEntry("Enable", true) ? qMax(0, m_scheme->findData(k.readEntry("Theme", "lin09"))) : 0);
        m_savedScheme = m_scheme->currentData().toString();
        m_savedStart = m_start->isChecked();
        fillTree();
        connect(m_scheme, &QComboBox::activated, this, [this] {
            m_changes.clear();
            fillTree();
            m_sheet->setChanged(m_tree);
        });
        connect(m_tree, &QTreeWidget::currentItemChanged, this, &Sounds::showSound);
        connect(m_tree, &QTreeWidget::itemActivated, this, &Sounds::play);
        connect(m_sound, &QComboBox::activated, this, [this](int i) { choose({m_sound->itemData(i).toString(), i ? m_sound->itemText(i) : QString()}); });
        connect(m_test, &QPushButton::clicked, this, &Sounds::play);
        connect(m_browse, &QPushButton::clicked, this, &Sounds::browse);
        connect(saveAs, &QPushButton::clicked, this, &Sounds::saveAs);
        connect(remove, &QPushButton::clicked, this, &Sounds::remove);
        sheet->whenSaved([this] { return apply(); });
    }

private:
    static KConfigGroup settings()
    {
        auto k = KSharedConfig::openConfig("kdeglobals");
        k->reparseConfiguration();
        return k->group("Sounds");
    }
    static KConfigGroup startGroup() { return KSharedConfig::openConfig("plasma_workspace.notifyrc", KConfig::NoGlobals)->group("Event/startkde"); }
    static bool startSound()
    {
        auto g = startGroup();
        g.config()->reparseConfiguration();
        return g.readEntry("Action", "Sound").contains("Sound");
    }
    static QIcon playSign()
    {
        QIcon i;
        for (int k : {1, 2, 3}) {
            QPixmap p(16 * k, 16 * k);
            p.fill(Qt::transparent);
            QPainter q(&p);
            q.scale(k, k);
            paintSign(&q, {1, 1, 14, 14}, Sign::Play, QColor(0x2f9a2c));
            q.end();
            p.setDevicePixelRatio(k);
            i.addPixmap(p);
        }
        return i;
    }
    QString scheme() const { return m_scheme->currentData().toString(); }
    const Scheme *info(const QString &id) const
    {
        for (const auto &s : m_schemes)
            if (s.id == id)
                return &s;
        return nullptr;
    }
    void buttons()
    {
        const auto *s = info(scheme());
        m_delete->setEnabled(s && s->own());
        if (const int i = m_scheme->currentIndex(); s)
            m_scheme->setItemText(i, s->name + (m_changes.isEmpty() || s->name.endsWith(" (changed)") ? "" : " (changed)"));
    }
    void fillSchemes()
    {
        m_schemes = schemes();
        m_scheme->clear();
        m_scheme->addItem("No Sounds", QString());
        for (const auto &s : std::as_const(m_schemes))
            m_scheme->addItem(s.name, s.id);
    }
    Choice now(const QString &event) const { return m_changes.contains(event) ? m_changes[event] : scheme().isEmpty() ? Choice{} : lookUp(scheme(), event); }
    void fillTree()
    {
        const auto was = m_tree->currentItem() ? m_tree->currentItem()->data(0, Qt::UserRole).toString() : QString();
        m_tree->clear();
        QTreeWidgetItem *group = nullptr;
        for (const auto &e : events) {
            if (!group || group->text(0) != e.group) {
                group = new QTreeWidgetItem(m_tree, {e.group});
                group->setIcon(0, icon(group->text(0) == "File Explorer" ? "org.lin09.explorer" : group->text(0) == "Games" ? "applications-games" : group->text(0) == "Typing" ? "input-keyboard" : "lin09-logo"));
                group->setExpanded(true);
            }
            auto *i = new QTreeWidgetItem(group, {e.name});
            i->setData(0, Qt::UserRole, e.id);
            mark(i);
            if (was == e.id)
                m_tree->setCurrentItem(i);
        }
        showSound();
        buttons();
    }
    void mark(QTreeWidgetItem *i)
    {
        static const QIcon none = [] {
            QPixmap p(16, 16);
            p.fill(Qt::transparent);
            return QIcon(p);
        }();
        i->setIcon(0, now(i->data(0, Qt::UserRole).toString()).file.isEmpty() ? none : icon("audio-volume-high"));
    }
    QString event() const { return m_tree->currentItem() ? m_tree->currentItem()->data(0, Qt::UserRole).toString() : QString(); }
    void showSound()
    {
        const auto e = event();
        const auto x = e.isEmpty() ? Choice{} : now(e);
        m_sound->clear();
        for (auto *w : std::initializer_list<QWidget *>{m_sound, m_browse})
            w->setEnabled(!e.isEmpty());
        m_test->setEnabled(!x.file.isEmpty());
        if (e.isEmpty())
            return;
        m_sound->addItem("(None)", QString());
        const auto dir = QStandardPaths::locate(QStandardPaths::GenericDataLocation, "sounds/lin09/stereo", QStandardPaths::LocateDirectory);
        QMap<QString, QString> all;
        for (const auto &f : QDir(dir).entryInfoList({"*.oga"}, QDir::Files))
            if (!f.isSymLink() || std::any_of(std::begin(events), std::end(events), [&](const Event &v) { return f.completeBaseName() == v.id; }))
                all[soundName(f.filePath())] = f.filePath();
        for (auto i = all.cbegin(); i != all.cend(); ++i)
            m_sound->addItem(i.key(), i.value());
        int at = x.file.isEmpty() ? 0 : m_sound->findData(x.file);
        if (at < 0)
            at = m_sound->findText(x.name);
        if (at < 0)
            m_sound->insertItem(1, x.name, x.file), at = 1;
        m_sound->setCurrentIndex(at);
    }
    void choose(const Choice &c)
    {
        const auto e = event();
        if (e.isEmpty())
            return;
        m_changes.remove(e);
        if (!(now(e) == c))
            m_changes[e] = c;
        m_sheet->setChanged(m_tree);
        mark(m_tree->currentItem());
        m_test->setEnabled(!c.file.isEmpty());
        buttons();
    }
    void play()
    {
        const auto f = now(event()).file;
        if (!f.isEmpty())
            runLater(this, "pw-play", {"--media-role=Notification", f}, [this](int code, const QString &out) {
                if (code)
                    error(m_sheet, "Sound", "Lin09 can't play this sound", out.trimmed());
            });
    }
    void browse()
    {
        auto music = App::config("Sounds").readEntry("Folder", QStandardPaths::writableLocation(QStandardPaths::MusicLocation));
        const auto f = QFileDialog::getOpenFileName(m_sheet, "Browse for the \"" + m_tree->currentItem()->text(0) + "\" sound", music, "Sounds (*.wav *.mp3 *.ogg *.oga *.opus *.flac *.m4a *.aac *.wma *.aiff *.aif);;All files (*)");
        if (f.isEmpty())
            return;
        App::config("Sounds").writeEntry("Folder", QFileInfo(f).path());
        // the sound library reads few formats, so every file is brought into the same one
        const auto to = m_new.filePath(QString::number(++m_count) + ".oga");
        QApplication::setOverrideCursor(Qt::BusyCursor);
        runLater(this, "ffmpeg", {"-nostdin", "-hide_banner", "-loglevel", "error", "-y", "-i", f, "-map", "0:a:0", "-map_metadata", "-1", "-vn", "-ac", "2", "-ar", "48000", "-c:a", "libvorbis", "-q:a", "6", to}, [this, f, to](int code, const QString &) {
            QApplication::restoreOverrideCursor();
            if (code || QFileInfo(to).size() == 0)
                return error(m_sheet, "Sound", "\"" + QFileInfo(f).fileName() + "\" can't be used", "Lin09 could not find a sound in this file. Choose a sound file such as .wav, .mp3 or .ogg.");
            choose({to, QFileInfo(f).fileName()});
            showSound();
            play();
        });
    }

    /// Writes the scheme that is shown, with all changes, under a name of its own
    bool write(const QString &id, const QString &name)
    {
        const auto dir = userDir() + id;
        QTemporaryDir made(userDir() + ".new-XXXXXX"); // first complete, then in its place
        if (!QDir().mkpath(userDir()) || (!made.isValid() && !(made = QTemporaryDir(userDir() + ".new-XXXXXX")).isValid()) || !QDir(made.path()).mkdir("stereo"))
            return error(m_sheet, "Sound", "The sound scheme could not be saved", "Lin09 can't write to " + userDir()), false;
        const auto *from = info(scheme());
        QString base = from ? from->id : QStringLiteral("lin09");
        KConfig c(made.path() + "/index.theme", KConfig::SimpleConfig);
        auto names = c.group("Lin09");
        QHash<QString, Choice> all;
        if (from && from->own()) {
            // sounds that this scheme has of its own
            const KConfig old(from->dir + "/index.theme", KConfig::SimpleConfig);
            base = old.group("Sound Theme").readEntry("Inherits", "lin09");
            for (const auto &f : QDir(from->dir + "/stereo").entryInfoList(QDir::Files))
                all[f.completeBaseName()] = f.suffix() == "disabled" ? Choice{} : Choice{f.filePath(), old.group("Lin09").readEntry(f.completeBaseName(), soundName(f.filePath()))};
        }
        if (!from) // "No Sounds" with a few sounds added
            for (const auto &e : events)
                all[e.id] = {};
        for (auto i = m_changes.cbegin(); i != m_changes.cend(); ++i)
            all[i.key()] = i.value();
        bool good = true;
        for (auto i = all.cbegin(); i != all.cend(); ++i) {
            const auto to = made.path() + "/stereo/" + i.key();
            if (i->file.isEmpty()) {
                QFile f(to + ".disabled");
                good &= f.open(QIODevice::WriteOnly);
            } else {
                good &= QFile::copy(i->file, to + "." + QFileInfo(i->file).suffix());
                names.writeEntry(i.key(), i->name);
            }
        }
        auto g = c.group("Sound Theme");
        g.writeEntry("Name", name), g.writeEntry("Comment", "Made on this computer"), g.writeEntry("Inherits", base), g.writeEntry("Directories", "stereo");
        c.group("stereo").writeEntry("OutputProfile", "stereo");
        good &= c.syncNow();
        if (good && QFile::exists(dir))
            good = QDir(dir).removeRecursively();
        if (!good || !QDir().rename(made.path(), dir))
            return error(m_sheet, "Sound", "The sound scheme could not be saved", "Check that there is enough free space."), false;
        made.setAutoRemove(false);
        return true;
    }
    void use(const QString &id)
    {
        auto g = settings();
        g.writeEntry("Enable", !id.isEmpty(), KConfig::Notify);
        if (!id.isEmpty())
            g.writeEntry("Theme", id, KConfig::Notify);
        g.syncNow();
        // the sound server remembers some short sounds by their names
        for (const auto &e : events)
            QProcess::startDetached("pactl", {"remove-sample", e.id});
    }
    bool apply()
    {
        if (m_start->isChecked() != m_savedStart) {
            auto g = startGroup();
            g.writeEntry("Action", m_start->isChecked() ? "Sound" : "None");
            g.syncNow();
            m_savedStart = m_start->isChecked();
        }
        auto id = scheme();
        if (!m_changes.isEmpty()) {
            const auto *s = info(id);
            const auto name = s ? s->name : QStringLiteral("My sounds");
            id = s && s->own() ? s->id : Changed;
            if (!write(id, s && s->own() ? s->name : name + " (changed)"))
                return false;
        }
        use(id);
        reload(id);
        return true;
    }
    void reload(const QString &id)
    {
        m_changes.clear();
        fillSchemes();
        m_scheme->setCurrentIndex(qMax(0, m_scheme->findData(id)));
        m_savedScheme = scheme();
        fillTree();
    }
    void saveAs()
    {
        Dialog d(m_sheet, "Save Scheme As");
        auto *name = new QLineEdit;
        const auto *s = info(scheme());
        name->setText(s ? QString(s->name).remove(" (changed)") : QString());
        name->selectAll();
        d.body()->addWidget(label("Save this sound scheme as:"));
        d.body()->addWidget(name);
        d.setMinimumWidth(360);
        auto *ok = d.addButton("OK", true);
        d.addButton("Cancel");
        const auto check = [&] { ok->setEnabled(!name->text().trimmed().isEmpty()); };
        connect(name, &QLineEdit::textChanged, &d, check);
        check();
        if (d.choose() != 0)
            return;
        const auto title = name->text().trimmed();
        auto id = "my-" + title.toLower().replace(QRegularExpression("[^a-z0-9]+"), "-");
        if (id.endsWith('-'))
            id += QString::number(qHash(title), 16);
        for (const auto &x : std::as_const(m_schemes))
            if (x.name == title || x.id == id) {
                if (!x.own())
                    return error(m_sheet, "Sound", "\"" + x.name + "\" is a scheme of Lin09", "Choose another name.");
                if (ask(m_sheet, "Sound", "Do you want to replace \"" + x.name + "\"?", "There is a sound scheme with this name already.", {"Replace", "Cancel"}, 0, icon("audio-speakers")) != 0)
                    return;
                id = x.id;
            }
        if (!write(id, title))
            return;
        use(id);
        reload(id);
    }
    void remove()
    {
        const auto *s = info(scheme());
        if (!s || !s->own() || ask(m_sheet, "Sound", "Do you want to delete the sound scheme \"" + s->name + "\"?", "The sound files that you chose for it stay where they are.", {"Delete", "Cancel"}, 0, icon("audio-speakers")) != 0)
            return;
        QDir(s->dir).removeRecursively();
        use("lin09");
        reload("lin09");
    }

    QList<Scheme> m_schemes;
    QHash<QString, Choice> m_changes;
    QString m_savedScheme;
    bool m_savedStart = true;
    int m_count = 0;
    QTemporaryDir m_new;
    QComboBox *m_scheme, *m_sound;
    QTreeWidget *m_tree;
    QCheckBox *m_start;
    QPushButton *m_test, *m_browse, *m_delete;
    PropertySheet *m_sheet;
};
}

void soundsPage(PropertySheet *sheet) { (new Sounds(sheet))->setParent(sheet); }
