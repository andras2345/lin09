// SPDX-License-Identifier: GPL-2.0-or-later
#include "rundialog.h"
#include "admin.h"
#include "dialogs.h"
#include "system.h"
#include <KConfig>
#include <KService>
#include <KShell>
#include <QCheckBox>
#include <QComboBox>
#include <QCompleter>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListView>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

namespace Lin09
{
/// Names of Windows programs, and what does the same here
static QString known(const QString &name)
{
    static const QHash<QString, QString> all{
        {"cmd", "lin09-commandprompt"}, {"command", "lin09-commandprompt"}, {"powershell", "lin09-commandprompt"}, {"wt", "lin09-commandprompt"}, {"terminal", "lin09-commandprompt"},
        {"notepad", "lin09-notepad"}, // Wine has a program with this name too
        {"write", "lin09-wordpad"}, {"mspaint", "lin09-paint"}, {"pbrush", "lin09-paint"}, {"calc", "lin09-calculator"}, {"control", "lin09-controlpanel"},
        {"taskmgr", "lin09-taskmanager"}, {"wmplayer", "lin09-mediaplayer"}, {"mstsc", "lin09-remotedesktop"}, {"charmap", "lin09-charmap"}, {"magnify", "lin09-magnifier"},
        {"stikynot", "lin09-stickynotes"}, {"mblctr", "lin09-mobilitycenter"}, {"sol", "lin09-solitaire"}, {"winmine", "lin09-minesweeper"}, {"winver", "lin09-help --about"},
        {"msinfo32", "lin09-systeminfo"}, {"dxdiag", "lin09-systeminfo"}, {"resmon", "lin09-resourcemonitor"}, {"perfmon", "lin09-resourcemonitor"}, {"services.msc", "lin09-taskmanager --services"},
        {"devmgmt.msc", "lin09-controlpanel devicemanager"}, {"diskmgmt.msc", "lin09-disks"}, {"compmgmt.msc", "lin09-controlpanel tools"}, {"cleanmgr", "lin09-cleanup"}, {"wiaacmgr", "lin09-scan"}, {"eventvwr", "lin09-events"},
        {"eventvwr.msc", "lin09-events"}, {"wf.msc", "lin09-controlpanel firewall"}, {"firewall.cpl", "lin09-controlpanel firewall"}, {"appwiz.cpl", "lin09-controlpanel programs"}, {"desk.cpl", "lin09-controlpanel display"},
        {"main.cpl", "lin09-controlpanel mouse"}, {"mmsys.cpl", "lin09-controlpanel sound"}, {"sndvol", "lin09-mixer"}, {"ncpa.cpl", "lin09-controlpanel connections"}, {"powercfg.cpl", "lin09-controlpanel power"}, {"sysdm.cpl", "lin09-properties system"},
        {"timedate.cpl", "lin09-controlpanel datetime"}, {"inetcpl.cpl", "lin09-controlpanel internet"}, {"intl.cpl", "lin09-controlpanel region"}, {"hdwwiz.cpl", "lin09-controlpanel devicemanager"}, {"joy.cpl", "lin09-controlpanel game"},
        {"wscui.cpl", "lin09-controlpanel actioncenter"}, {"lusrmgr.msc", "lin09-controlpanel users/1"}, {"netplwiz", "lin09-controlpanel users/1"}, {"wuapp", "lin09-controlpanel update"}, {"fonts", "lin09-controlpanel fonts"},
        {"msconfig", "lin09-properties startup"}, {"utilman", "lin09-controlpanel access"}, {"optionalfeatures", "lin09-controlpanel features"}, {"mobsync", "lin09-controlpanel kcm:kcm_kaccounts"}, {"iexplore", "http://"}};
    return all.value(name);
}

/// Does this program open windows? Programs without them get a Command Prompt.
static bool opensWindows(const QString &program)
{
    const auto name = QFileInfo(program).fileName();
    for (const auto &s : KService::allServices())
        if (QFileInfo(KShell::splitArgs(s->exec()).value(0)).fileName() == name)
            return !s->terminal();
    QFile f(program);
    if (!f.open(QIODevice::ReadOnly))
        return true;
    const auto start = f.read(1 << 20);
    for (const char *lib : {"libQt6Gui", "libQt5Gui", "libQt6Widgets", "libgtk-", "libX11", "libwayland-client", "libSDL", "libQt6Quick", "liblin09ui", "libKF6"})
        if (start.contains(lib))
            return true;
    return start.startsWith("#!") && (start.contains("DISPLAY") || start.contains("exec ") || start.contains("import gi"));
}

QString openTyped(const QString &typed, const QString &dir, bool asRoot)
{
    auto text = typed.trimmed();
    if (text.isEmpty())
        return {};
    static const QRegularExpression variable("%([A-Za-z]+)%");
    static const QHash<QString, QString> places{{"USERPROFILE", QDir::homePath()}, {"HOMEPATH", QDir::homePath()}, {"APPDATA", QDir::homePath() + "/.config"}, {"LOCALAPPDATA", QDir::homePath() + "/.local/share"}, {"TEMP", QDir::tempPath()}, {"TMP", QDir::tempPath()}, {"PROGRAMFILES", "/usr/bin"}, {"WINDIR", "/usr"}, {"SYSTEMROOT", "/usr"}};
    for (auto m = variable.match(text); m.hasMatch(); m = variable.match(text)) {
        const auto name = m.captured(1);
        text.replace(m.capturedStart(), m.capturedLength(), places.value(name.toUpper(), qEnvironmentVariable(name.toLatin1())));
    }
    if (text.startsWith("\\\\")) // \\server\share
        text = "smb:" + text.replace('\\', '/');
    const auto missing = "Lin09 can't find '" + typed.trimmed() + "'. Make sure you typed the name correctly, and then try again.";

    // a file or a folder
    auto path = text;
    if (path.size() > 1 && path.startsWith('"') && path.endsWith('"'))
        path = path.mid(1, path.size() - 2);
    const bool slash = path.contains('/') || path == "~" || path == "." || path == "..";
    path = KShell::tildeExpand(path);
    if (slash && !path.contains("://")) {
        const QFileInfo f(QDir(dir.isEmpty() ? QDir::homePath() : dir), path);
        if (f.exists()) {
            if (f.isFile() && f.isExecutable() && !QStringList{"txt", "png", "jpg", "pdf"}.contains(f.suffix().toLower())) {
                const auto me = f.absoluteFilePath();
                if (asRoot)
                    return runAsAdmin(me) ? QString() : missing;
                return (opensWindows(me) ? run(me) : run("lin09-commandprompt", {"-e", me})) ? QString() : missing;
            }
            return QDesktopServices::openUrl(QUrl::fromLocalFile(f.absoluteFilePath())) ? QString() : "There is no program that opens this file.";
        }
    }
    // an address
    static const QRegularExpression site("^(www\\.[^ ]+|[a-z0-9-]+(\\.[a-z0-9-]+)*\\.(com|org|net|hu|eu|de|io|info|gov|edu|uk|fr|nl|ro|at)(/[^ ]*)?)$", QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression scheme("^[a-z][a-z0-9+.-]+:");
    if (site.match(text).hasMatch())
        text = "https://" + text;
    if (scheme.match(text).hasMatch())
        return QDesktopServices::openUrl(QUrl::fromUserInput(text)) ? QString() : "There is no program that opens this address.";

    // a program, with what follows it
    KShell::Errors wrong;
    auto parts = KShell::splitArgs(text, KShell::TildeExpand, &wrong);
    if (wrong || parts.isEmpty())
        parts = text.split(' ', Qt::SkipEmptyParts);
    auto name = parts.takeFirst();
    auto low = name.toLower();
    if (low.endsWith(".exe"))
        low.chop(4), name.chop(4);
    if (const auto k = known(low); !k.isEmpty()) {
        if (k.contains("://"))
            return QDesktopServices::openUrl(QUrl("https://start.fedoraproject.org")) ? QString() : missing;
        const auto p = k.split(' ');
        return !findProgram(p[0]).isEmpty() && run(p[0], p.mid(1) + parts) ? QString() : missing;
    }
    for (const auto &n : {name, low, "lin09-" + low})
        if (const auto program = findProgram(n); !program.isEmpty()) {
            if (asRoot)
                return runAsAdmin(program, parts) ? QString() : missing;
            return (opensWindows(program) ? run(program, parts) : run("lin09-commandprompt", QStringList{"-e", program} + parts)) ? QString() : missing;
        }
    // the name from the Start menu
    for (const auto &s : KService::allServices())
        if (s->isApplication() && !s->noDisplay() && !s->name().compare(text, Qt::CaseInsensitive)) {
            launch(s->entryPath());
            return {};
        }
    if (low.startsWith("kcm"))
        return run("lin09-controlpanel", {low}) ? QString() : missing;
    return missing;
}

namespace
{
class RunDialog : public Dialog
{
public:
    RunDialog(QWidget *parent, const QString &title) : Dialog(parent, title), m_past(m_file.group("Run").readEntry("Past", QStringList()))
    {
        setMinimumWidth(410);
        auto *top = new QHBoxLayout;
        auto *pic = new QLabel;
        pic->setPixmap(icon("system-run").pixmap(QSize(32, 32), devicePixelRatio()));
        top->addWidget(pic, 0, Qt::AlignTop);
        top->addSpacing(6);
        top->addWidget(label("Type the name of a program, folder, document, or Internet resource, and Lin09 will open it for you."), 1);
        body()->addLayout(top);
        body()->addSpacing(4);
        auto *row = new QHBoxLayout;
        typeInto(m_box);
        m_box->addItems(m_past);
        m_box->setMinimumContentsLength(30);
        m_box->lineEdit()->selectAll();
        auto *open = new QLabel("&Open:");
        open->setBuddy(m_box);
        row->addWidget(open);
        row->addWidget(m_box, 1);
        body()->addLayout(row);
        body()->addWidget(m_root, 0, Qt::AlignLeft);
        m_ok = addButton("OK", true);
        m_ok->disconnect(this);
        connect(m_ok, &QPushButton::clicked, this, &RunDialog::go);
        addButton("Cancel");
        auto *browse = addButton("Browse...");
        browse->disconnect(this);
        connect(browse, &QPushButton::clicked, this, [this] {
            const auto f = QFileDialog::getOpenFileName(this, "Browse", QDir::homePath());
            if (!f.isEmpty())
                m_box->setEditText(f.contains(' ') ? '"' + f + '"' : f);
            m_box->setFocus();
        });
        const auto check = [this] { m_ok->setEnabled(!m_box->currentText().trimmed().isEmpty()); };
        connect(m_box, &QComboBox::editTextChanged, this, check);
        check();
        m_box->completer()->popup()->installEventFilter(this);
    }

protected:
    /// The list of suggestions keeps the Enter key for itself and only closes. Here it also opens what was typed or chosen.
    bool eventFilter(QObject *o, QEvent *e) override
    {
        const int key = e->type() == QEvent::KeyPress ? static_cast<QKeyEvent *>(e)->key() : 0;
        if ((key == Qt::Key_Return || key == Qt::Key_Enter) && o == m_box->completer()->popup())
            QTimer::singleShot(0, m_ok, &QPushButton::click);
        return Dialog::eventFilter(o, e);
    }

private:
    /// Closes the window only when something was opened
    void go()
    {
        const auto text = m_box->currentText().trimmed();
        if (const auto why = openTyped(text, {}, m_root->isChecked()); !why.isEmpty())
            return void(error(this, text, why));
        m_past.removeAll(text);
        m_past.prepend(text);
        m_file.group("Run").writeEntry("Past", m_past.mid(0, 20));
        m_file.syncNow();
        accept();
    }
    KConfig m_file{"lin09-runrc", KConfig::SimpleConfig};
    QStringList m_past;
    QComboBox *m_box = new QComboBox;
    QPushButton *m_ok = nullptr;
    QCheckBox *m_root = new QCheckBox("Create this task with administrator rights");
};
}

bool runDialog(QWidget *parent, const QString &title) { return RunDialog(parent, title).exec() == QDialog::Accepted; }

void runWindow()
{
    static QPointer<RunDialog> window;
    if (!window) {
        window = new RunDialog(nullptr, "Run");
        window->setAttribute(Qt::WA_DeleteOnClose);
    }
    window->show();
    window->raise();
    window->activateWindow();
}
}
