// SPDX-License-Identifier: GPL-2.0-or-later
#include "chooser.h"
#include "foldbutton.h"
#include "jobs.h"
#include <KConfig>
#include <KProtocolInfo>
#include <KService>
#include <QCheckBox>
#include <QComboBox>
#include <QCompleter>
#include <QDir>
#include <QFileInfo>
#include <QKeyEvent>
#include <QMimeDatabase>
#include <QPushButton>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStringListModel>
#include <QVBoxLayout>

using namespace Lin09;

// ---------------------------------------------------------------- kinds of files

static bool matches(const QStringList &globs, const QString &name)
{
    return std::any_of(globs.begin(), globs.end(), [&name](const QString &g) { return g == "*" || g == "*.*" || QRegularExpression::fromWildcard(g, Qt::CaseInsensitive).match(name).hasMatch(); });
}

bool Wish::Kind::fits(const QString &name) const
{
    if (all() || matches(globs, name))
        return true;
    if (mimes.isEmpty())
        return false;
    const auto l = QMimeDatabase().mimeTypesForFileName(name);
    return std::any_of(l.begin(), l.end(), [this](const QMimeType &m) { return std::any_of(mimes.begin(), mimes.end(), [&m](const QString &x) { return x.endsWith("/*") ? m.name().startsWith(x.chopped(1)) : m.inherits(x); }); });
}

bool Wish::Kind::fits(const KFileItem &item) const
{
    if (fits(item.name()))
        return true;
    if (mimes.isEmpty() || !QMimeDatabase().mimeTypesForFileName(item.name()).isEmpty())
        return false;
    const auto m = item.determineMimeType(); // a name that says nothing: the contents do
    return std::any_of(mimes.begin(), mimes.end(), [&m](const QString &x) { return x.endsWith("/*") ? m.name().startsWith(x.chopped(1)) : m.inherits(x); });
}

QString Wish::Kind::ending() const
{
    if (all())
        return {};
    static const QRegularExpression plain("^\\*\\.([^*?\\[\\]]+)$");
    for (const auto &g : globs)
        if (const auto m = plain.match(g); m.hasMatch())
            return m.captured(1);
    return mimes.isEmpty() ? QString() : QMimeDatabase().mimeTypeForName(mimes[0]).preferredSuffix();
}

// ---------------------------------------------------------------- the window

KConfigGroup Chooser::memory() const { return App::config("File Window"); }

Chooser::Chooser(const Wish &wish) : Browser(nullptr, true), m_wish(wish)
{
    if (m_wish.kinds.isEmpty() && !m_wish.folders)
        m_wish.kinds = {{"All Files", {"*"}, {}}};
    m_wish.kind = qBound(0, m_wish.kind, qMax(0, int(m_wish.kinds.size()) - 1));
    setWindowTitle(!m_wish.title.isEmpty() ? m_wish.title : m_wish.save ? "Save As" : m_wish.folders ? "Select Folder" : "Open");
    const auto program = KService::serviceByDesktopName(m_wish.program);
    setWindowIcon(icon(program ? program->icon() : QString(), "org.lin09.explorer"));
    setFrame(true, true);
    setCloseOnly();
    m_view->setSelectionMode(m_wish.many ? QAbstractItemView::ExtendedSelection : QAbstractItemView::SingleSelection);
    static_cast<QVBoxLayout *>(centralWidget()->layout())->addWidget(foot());
    refilter();

    auto g = memory();
    resize(g.readEntry("Size", QSize(760, 540)).boundedTo(screen()->availableSize() - QSize(20, 44)));
    if (m_fold)
        fold(!g.readEntry("Folded", false));
    if (!m_wish.name.isEmpty())
        setName(m_wish.name);

    // the folder that the program names, else the one that was used last
    auto at = m_wish.folder;
    if (!at.isValid() || (at.isLocalFile() && !QFileInfo(at.toLocalFile()).isDir()))
        at = QUrl(g.readEntry("Last " + m_wish.program, QString()));
    if (!at.isValid() || (at.isLocalFile() && !QFileInfo(at.toLocalFile()).isDir())) {
        at = QUrl::fromLocalFile(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));
        for (const auto &l : Places::libraries()) {
            if (l.kind == "documents") {
                at = Places::libraryUrl(l.id);
                break;
            }
        }
    }
    go(at);
    connect(m_model, &Model::loaded, this, [this] {
        QStringList l;
        for (int r = 0; r < m_sort->rowCount(); ++r)
            if (const auto &e = m_sort->at(r); e.isFile())
                l << shownName(e);
        m_names->setStringList(l);
    });
}

QWidget *Chooser::foot()
{
    auto *w = new QWidget;
    w->setAutoFillBackground(true);
    auto *all = new QVBoxLayout(w);
    all->setContentsMargins(14, 10, 14, 12);
    all->setSpacing(9);
    m_name = new QComboBox;
    m_name->setEditable(true);
    m_name->setInsertPolicy(QComboBox::NoInsert);
    m_name->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_name->setMinimumContentsLength(12);
    for (const auto &f : memory().readEntry("Files " + m_wish.program, QStringList()))
        m_name->addItem(f);
    m_name->setCurrentIndex(-1);
    m_names = new QStringListModel(this);
    auto *completer = new QCompleter(m_names, this);
    completer->setCaseSensitivity(Qt::CaseInsensitive);
    completer->setCompletionMode(QCompleter::PopupCompletion);
    m_name->setCompleter(completer);
    connect(m_name, &QComboBox::textActivated, this, [this] { m_typed = true; });
    connect(m_name->lineEdit(), &QLineEdit::textEdited, this, [this] { m_typed = true; });
    connect(m_name->lineEdit(), &QLineEdit::returnPressed, this, &Chooser::accept, Qt::QueuedConnection); // also while names are offered below
    m_kinds = new QComboBox;
    m_kinds->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    for (const auto &k : std::as_const(m_wish.kinds))
        m_kinds->addItem(k.name);
    m_kinds->setCurrentIndex(m_wish.kind);
    m_kinds->setVisible(!m_wish.folders);
    connect(m_kinds, &QComboBox::activated, this, &Chooser::setKind);
    m_ok = new QPushButton(!m_wish.accept.isEmpty() ? m_wish.accept : m_wish.save ? "&Save" : m_wish.folders ? "Select Folder" : "&Open");
    m_ok->setDefault(true);
    m_ok->setMinimumWidth(86);
    connect(m_ok, &QPushButton::clicked, this, &Chooser::accept);
    auto *cancel = new QPushButton("Cancel");
    cancel->setMinimumWidth(86);
    connect(cancel, &QPushButton::clicked, this, &QWidget::close);

    const auto caption = [this](const QString &t, QWidget *buddy) {
        auto *l = new QLabel(t);
        l->setBuddy(buddy);
        l->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        l->setMinimumWidth(m_wish.save ? 104 : 150);
        return l;
    };
    auto *name = new QHBoxLayout;
    name->addWidget(caption(m_wish.folders ? "&Folder:" : "File &name:", m_name));
    name->addWidget(m_name, 5);
    all->addLayout(name);
    if (m_wish.save) {
        auto *kind = new QHBoxLayout;
        kind->addWidget(caption("Save as &type:", m_kinds));
        kind->addWidget(m_kinds, 1);
        all->addLayout(kind);
        all->setSpacing(6);
    } else {
        name->addSpacing(4);
        m_kinds->setMinimumContentsLength(20);
        name->addWidget(m_kinds, 2);
    }

    for (auto &c : m_wish.choices) {
        auto *line = new QHBoxLayout;
        const int at = int(&c - m_wish.choices.data());
        if (c.options.isEmpty()) {
            auto *box = new QCheckBox(c.text);
            box->setChecked(c.now == "true");
            connect(box, &QCheckBox::toggled, this, [this, at](bool on) { m_wish.choices[at].now = on ? "true" : "false"; });
            line->addWidget(caption({}, nullptr)), line->addWidget(box, 1);
        } else {
            auto *box = new QComboBox;
            for (const auto &[id, text] : std::as_const(c.options))
                box->addItem(text, id);
            box->setCurrentIndex(qMax(0, box->findData(c.now)));
            c.now = box->currentData().toString();
            connect(box, &QComboBox::currentIndexChanged, this, [this, at, box] { m_wish.choices[at].now = box->currentData().toString(); });
            line->addWidget(caption(c.text + (c.text.endsWith(':') ? "" : ":"), box)), line->addWidget(box), line->addStretch(1);
        }
        all->addLayout(line);
    }

    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(10);
    if (m_wish.save) {
        m_fold = new FoldButton("Browse Folders", "Hide Folders");
        connect(m_fold, &QAbstractButton::toggled, this, &Chooser::fold);
        buttons->addWidget(m_fold);
        all->addSpacing(8);
    }
    buttons->addStretch(1);
    buttons->addWidget(m_ok), buttons->addWidget(cancel);
    all->addLayout(buttons);
    return w;
}

/// "Save As" can do without the list of files
void Chooser::fold(bool open)
{
    const QSignalBlocker b(m_fold);
    m_fold->setChecked(open);
    auto g = memory();
    if (isVisible()) {
        g.writeEntry("Folded", !open);
        if (!open)
            g.writeEntry("Size", size());
    }
    m_split->setVisible(open), m_commands->setVisible(open);
    m_details->setVisible(open && a_detailsPane->isChecked());
    setMinimumHeight(0), setMaximumHeight(QWIDGETSIZE_MAX);
    if (open)
        resize(width(), g.readEntry("Size", QSize(760, 540)).height());
    else {
        centralWidget()->layout()->activate();
        setFixedHeight(centralWidget()->layout()->minimumSize().height() + height() - centralWidget()->height());
    }
}

void Chooser::showEvent(QShowEvent *e)
{
    Browser::showEvent(e);
    if (e->spontaneous())
        return;
    if (m_fold && !m_fold->isChecked())
        fold(false); // only now are the heights right
    m_name->setFocus();
    auto *edit = m_name->lineEdit();
    const auto t = edit->text();
    const int dot = t.lastIndexOf('.');
    edit->setSelection(0, dot > 0 ? dot : t.size());
}

// ---------------------------------------------------------------- what the list shows

void Chooser::refilter()
{
    const auto kind = m_wish.kinds.value(m_wish.kind);
    m_sort->setOnly([kind, folders = m_wish.folders, glob = m_glob](const Entry &e) {
        if (e.isDir() || !e.isFile())
            return true;
        return !folders && (glob.isEmpty() ? kind.fits(e.item) : matches({glob}, e.item.name()));
    });
}

void Chooser::setKind(int n)
{
    m_glob.clear();
    m_wish.kind = n;
    refilter();
    if (!m_wish.save)
        return;
    // the name follows the kind of file
    const auto name = m_name->currentText(), ending = m_wish.kinds[n].ending();
    if (name.isEmpty() || ending.isEmpty() || m_wish.kinds[n].fits(name))
        return;
    const auto old = name.section('.', -1);
    const bool known = name.contains('.') && (std::any_of(m_wish.kinds.begin(), m_wish.kinds.end(), [&name](const Wish::Kind &k) { return !k.all() && k.fits(name); }) || !QMimeDatabase().mimeTypesForFileName(name).isEmpty());
    setName((known ? name.chopped(old.size() + 1) : name) + '.' + ending);
}

QString Chooser::shownName(const Entry &e) const { return e.isFile() ? e.item.name() : e.name; }

void Chooser::setName(const QString &name)
{
    m_name->setEditText(name);
    m_typed = false;
}

void Chooser::placeChanged()
{
    if (!m_name)
        return;
    m_picked.clear(), m_chosen.clear();
    if (m_wish.folders)
        setName(m_place.url.isLocalFile() ? m_place.url.fileName().isEmpty() ? m_place.url.toLocalFile() : m_place.url.fileName() : Places::name(m_place.url));
    else if (!m_wish.save)
        setName({});
}

void Chooser::selectionChanged()
{
    const auto all = selection();
    QStringList names;
    QList<QUrl> urls;
    for (const auto *e : all) {
        if (e->isDir() != m_wish.folders || !e->isFile())
            continue;
        names << shownName(*e);
        urls << e->url;
    }
    if (urls == m_chosen || (urls.isEmpty() && m_wish.save))
        return;
    m_chosen = urls;
    if (names.isEmpty()) {
        if (!m_typed)
            m_wish.folders ? placeChanged() : setName({});
        return;
    }
    m_picked = names.size() == 1 ? names[0] : "\"" + names.join("\" \"") + "\"";
    setName(m_picked);
}

// ---------------------------------------------------------------- the answer

void Chooser::openRow(int row, bool window)
{
    const auto &e = m_sort->at(row);
    if (window || e.isDir())
        return Browser::openRow(row, window);
    selectionChanged();
    accept();
}

void Chooser::openSelected()
{
    const auto l = selection();
    if (l.size() == 1 && l[0]->isDir())
        return Browser::openRow(m_view->selectedRows().value(0));
    if (std::any_of(l.begin(), l.end(), [](const Entry *e) { return !e->isDir(); }))
        accept();
}

QUrl Chooser::find(const QString &name) const
{
    for (int r = 0; r < m_model->rowCount(); ++r)
        if (const auto &e = m_model->at(r); (e.isFile() && e.item.name() == name) || e.name == name)
            return e.url;
    return {};
}

void Chooser::accept()
{
    const auto text = m_name->currentText().trimmed();
    // with nothing typed, "Open" opens the selected folder
    if (const auto l = selection(); !m_typed && !m_wish.folders && l.size() == 1 && l[0]->isDir())
        return Browser::openRow(m_view->selectedRows().value(0));
    if (m_wish.folders)
        return acceptFolder();
    if (text.isEmpty())
        return;
    if (!m_typed && text == m_picked && !m_wish.save)
        return finish(m_chosen);
    if (text.contains('*') || text.contains('?')) {
        if (const bool there = find(text).isValid(); !there) {
            m_glob = text;
            return refilter();
        }
    }
    if (m_wish.save)
        return save(text);
    QStringList names;
    if (text.count('"') >= 2) {
        static const QRegularExpression quoted("\"([^\"]+)\"");
        for (auto i = quoted.globalMatch(text); i.hasNext();)
            names << i.next().captured(1);
    } else
        names << text;
    openFiles(m_wish.many ? names : names.mid(0, 1));
}

void Chooser::openFiles(const QStringList &names)
{
    QList<QUrl> files;
    const auto kind = m_wish.kinds.value(m_wish.kind);
    for (const auto &name : names) {
        auto u = find(name);
        if (!u.isValid() && !kind.ending().isEmpty())
            u = find(name + '.' + kind.ending());
        if (!u.isValid())
            u = Places::fromText(name, folder());
        if (u.isValid() && u.scheme().startsWith("http") && !m_wish.schemes.contains(u.scheme()) && !name.contains("://"))
            u = QUrl(); // "letter.txt" looks like the address of a web site
        if (u.isLocalFile() && !QFileInfo::exists(u.toLocalFile()))
            u = QUrl();
        if (!u.isValid())
            return error(this, windowTitle(), name + "\nFile not found.", "Check the file name and try again.");
        const bool dir = u.isLocalFile() ? QFileInfo(u.toLocalFile()).isDir() : u.scheme() == "libraries" || u.scheme() == "computer" || KFileItem(u).isDir();
        if (dir) {
            go(u);
            return setName({});
        }
        files << u;
    }
    finish(files);
}

void Chooser::acceptFolder()
{
    QUrl u = m_place.url;
    const auto text = m_name->currentText().trimmed();
    if (m_typed && !text.isEmpty()) {
        u = find(text);
        if (!u.isValid())
            u = Places::fromText(text, folder());
        if (!u.isValid() || (u.isLocalFile() && !QFileInfo(u.toLocalFile()).isDir()))
            return error(this, windowTitle(), text + "\nFolder not found.", "Check the name and try again.");
    } else if (m_chosen.size() == 1)
        u = m_chosen[0];
    if (u.scheme() == "libraries") // a library stands for the folder that new files go to
        u = u.path().size() > 1 ? Places::library(u.path().mid(1)).folders.value(0) : QUrl();
    if (!u.isValid() || (!u.isLocalFile() && !KProtocolInfo::isKnownProtocol(u.scheme())) || u.scheme() == "trash")
        return error(this, windowTitle(), "You can't select this place.", "Choose a folder and try again.");
    finish(m_wish.many && !m_typed && !m_chosen.isEmpty() ? m_chosen : QList<QUrl>{u});
}

void Chooser::save(QString name)
{
    if (name.size() > 1 && name.startsWith('"') && name.endsWith('"')) // exactly this name
        name = name.mid(1, name.size() - 2);
    else {
        const auto kind = m_wish.kinds.value(m_wish.kind);
        const auto ending = kind.ending().isEmpty() && !name.section('/', -1).contains('.') ? m_wish.suffix : kind.ending();
        const bool dir = name.endsWith('/') || QFileInfo(name.startsWith('/') ? name : folder().toLocalFile() + '/' + name).isDir();
        if (!dir && !ending.isEmpty() && (kind.all() || !kind.fits(name.section('/', -1))))
            name += '.' + ending;
    }
    QUrl to;
    if (name.startsWith('/') || name.startsWith("~/"))
        to = QUrl::fromLocalFile(QDir::cleanPath(name.startsWith('~') ? QDir::homePath() + name.mid(1) : name));
    else {
        to = folder();
        if (!to.isValid() || kind() == Trash)
            return error(this, windowTitle(), "You can't save in this location.", "Choose another location and try again.");
        to.setPath(QDir::cleanPath(to.path() + '/' + name));
    }
    static const QStringList mountable{"file", "smb", "sftp", "ftp", "ftps", "fish", "nfs", "webdav", "webdavs"};
    if (!m_wish.schemes.contains(to.scheme()) && !mountable.contains(to.scheme()))
        return error(this, windowTitle(), "You can't save in this location.", "Save the file on this computer first, then copy it with the Explorer.");
    const auto in = to.adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash);
    const auto shown = Places::toText(to);
    if (to.isLocalFile()) {
        const QFileInfo f(to.toLocalFile()), dir(in.toLocalFile());
        if (f.isDir()) {
            go(to);
            return setName(m_wish.name);
        }
        if (!dir.isDir())
            return error(this, windowTitle(), shown + "\nPath does not exist.", "Check the path and try again.");
        if (f.exists() && !f.isWritable())
            return error(this, windowTitle(), f.fileName() + "\nThis file is set to read-only.", "Try again with a different file name.");
        if (!f.exists() && !dir.isWritable()) {
            const auto documents = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
            if (ask(this, windowTitle(), shown + "\nYou don't have permission to save in this location.", "Contact the administrator to obtain permission.\n\nWould you like to save in the " + QFileInfo(documents).fileName() + " folder instead?", {"Yes", "No"}, 0, icon("dialog-warning")) == 0) {
                go(QUrl::fromLocalFile(documents));
                setName(f.fileName());
            }
            return;
        }
    }
    const bool there = to.isLocalFile() ? QFileInfo::exists(to.toLocalFile()) : find(to.fileName()).isValid();
    if (there && ask(this, "Confirm " + windowTitle(), to.fileName() + " already exists.", "Do you want to replace it?", {"Yes", "No"}, 1, icon("dialog-warning")) != 0)
        return m_name->setFocus();
    finish({to});
}

void Chooser::finish(const QList<QUrl> &files)
{
    if (files.isEmpty() || m_settling)
        return;
    auto g = memory();
    const bool here = m_wish.folders || !files[0].isLocalFile();
    g.writeEntry("Last " + m_wish.program, (m_wish.save || here ? m_place.url : files[0].adjusted(QUrl::RemoveFilename)).toString());
    if (!m_wish.folders) {
        const auto key = "Files " + m_wish.program;
        auto l = g.readEntry(key, QStringList());
        for (const auto &f : files) {
            l.removeAll(Places::toText(f));
            l.prepend(Places::toText(f));
        }
        g.writeEntry(key, l.mid(0, 10));
    }
    const auto answer = [this](const QList<QUrl> &l) {
        m_finished = true;
        Q_EMIT done(l);
        close();
    };
    if (std::all_of(files.begin(), files.end(), [this](const QUrl &u) { return m_wish.schemes.contains(u.scheme()); }))
        return answer(files);
    // the program knows only paths: other computers and phones get one for it
    m_settling = true;
    setEnabled(false);
    const auto asked = m_wish.save ? QList<QUrl>{files[0].adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash)} : files;
    Files::withPaths(asked, this, [this, self = QPointer(this), answer, files](const QStringList &paths) {
        if (!self)
            return;
        m_settling = false;
        setEnabled(true);
        QList<QUrl> l;
        for (const auto &p : paths)
            if (!p.isEmpty())
                l << QUrl::fromLocalFile(m_wish.save ? p + '/' + files[0].fileName() : p);
        if (!l.isEmpty())
            answer(l);
    });
}

void Chooser::closeEvent(QCloseEvent *e)
{
    if (!m_fold || m_fold->isChecked())
        memory().writeEntry("Size", size());
    Browser::closeEvent(e);
    if (!m_finished) {
        m_finished = true;
        Q_EMIT done({});
    }
}

void Chooser::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Escape && !m_view->isFullScreen())
        return void(close());
    if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) && !m_view->hasFocus() && !m_name->hasFocus() && !m_address->isAncestorOf(focusWidget()))
        return accept();
    if (e->key() == Qt::Key_Backspace && m_name->hasFocus())
        return;
    Browser::keyPressEvent(e);
}
