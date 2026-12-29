// SPDX-License-Identifier: GPL-2.0-or-later
// lin09-windowsprograms FILE [WORDS]: opens a program, an installation file, a batch file or a shortcut that was made for
// Windows. When Windows programs are not turned on yet it offers to do that, and the first time it prepares them for the user.
// lin09-windowsprograms --turn-on: only turns them on
#include "dialogs.h"
#include "system.h"
#include "widgets.h"
#include "windowsfile.h"
#include "wine.h"
#include "wizard.h"
#include <QDir>
#include <QFile>
#include <QMimeDatabase>
#include <QPushButton>
#include <QStandardPaths>
#include <QUrl>
#include <QVBoxLayout>
#include <unistd.h>
#include <vector>

using namespace Lin09;

namespace
{
/// Programs for MS-DOS begin like those for Windows, but have none of their later heads
bool isForDos(const QString &file)
{
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly) || f.read(2) != "MZ" || !f.seek(0x3c))
        return false;
    const auto place = f.read(4);
    if (place.size() < 4)
        return true;
    const auto head = f.seek(quint8(place[0]) | quint8(place[1]) << 8 | quint8(place[2]) << 16 | qint64(quint8(place[3])) << 24) ? f.read(2) : QByteArray();
    return !QByteArrayList{"PE", "NE", "LE", "LX"}.contains(head);
}
/// Libraries look like programs, but only a program can use them
bool opens(const QString &file)
{
    static const QStringList kinds{"exe", "scr", "cpl", "msi", "msp", "bat", "cmd", "lnk", ""};
    return kinds.contains(QFileInfo(file).suffix().toLower());
}
/// Becomes the Windows program. Comes back only when that is not possible.
void become(const QString &file, const QStringList &words)
{
    // One that was started in the Command Prompt works in that window and in its folder. The others look for their files
    // where they are themselves.
    const bool typed = isatty(STDIN_FILENO) && !file.endsWith(".msi", Qt::CaseInsensitive);
    if (!typed)
        QDir::setCurrent(QFileInfo(file).absolutePath());
    QList<QByteArray> l;
    for (const auto &x : typed ? QStringList{"wine", file} + words : Wine::command(file, words))
        l << QFile::encodeName(x);
    std::vector<char *> args;
    for (auto &x : l)
        args.push_back(x.data());
    args.push_back(nullptr);
    execvp(args[0], args.data());
}

class Starter : public Wizard
{
public:
    Starter(const QString &file, const QStringList &words) : Wizard("Windows Programs", icon("lin09-windowsprograms", "application-x-ms-dos-executable")), m_file(file), m_words(words)
    {
        if (!Wine::there())
            offer();
        else
            prepare();
    }

private:
    void offer()
    {
        auto *v = page(m_file.isEmpty() ? "Turn on Windows programs" : "This program was made for Windows");
        if (!m_file.isEmpty()) {
            const auto about = WindowsFile::read(m_file);
            const QFileInfo f(m_file);
            auto *row = new QHBoxLayout;
            row->setSpacing(12);
            auto *picture = new QLabel;
            picture->setPixmap((about.icon.isNull() ? icon(QMimeDatabase().mimeTypeForFile(f).iconName(), "application-x-ms-dos-executable") : about.icon).pixmap(QSize(48, 48), devicePixelRatio()));
            row->addWidget(picture, 0, Qt::AlignTop);
            QStringList l{"<b>" + (about.name.isEmpty() ? f.fileName() : about.name).toHtmlEscaped() + "</b>"};
            if (!about.company.isEmpty())
                l << "Publisher: " + about.company.toHtmlEscaped();
            l << "File: " + (about.name.isEmpty() ? f.path() : f.fileName()).toHtmlEscaped();
            row->addWidget(label(l.join("<br>")), 1);
            v->addSpacing(4);
            v->addLayout(row);
            v->addSpacing(8);
        }
        v->addWidget(label("Lin09 can run many Windows programs with Wine. This part of Lin09 is downloaded when it is turned on for the first time."));
        v->addSpacing(8);
        auto *on = new CommandLink("Turn on Windows programs", m_file.isEmpty() ? "Then you can open .exe and .msi files with a double-click." : "The program starts when that is done. From then on, .exe and .msi files open with a double-click.", nullptr, icon("lin09-shield"));
        connect(on, &QAbstractButton::clicked, this, [this] { turnOn(); });
        v->addWidget(on);
        auto *other = new CommandLink("Look for a program that was made for Lin09", "Get Programs has thousands of them. They fit in better and get their updates with Lin09.");
        connect(other, &QAbstractButton::clicked, this, [this] {
            const auto name = m_file.isEmpty() ? QString() : WindowsFile::read(m_file).name.section(' ', 0, 1);
            run("lin09-getprograms", name.isEmpty() ? QStringList() : QStringList{"--search", name});
            close();
        });
        v->addWidget(other);
        v->addStretch(1);
        addFoot(new Lin09::Link("Which Windows programs work?", nullptr, [] { help("windowsprograms"); }));
        addButton("Cancel", [this] { close(); });
        on->setFocus();
    }
    void turnOn()
    {
        workPage("Turning on Windows programs", "Please wait. This might take several minutes.");
        addButton("Cancel", [this] { close(); });
        Wine::install(this, [this](qreal v, const QString &t) { setProgress(v > 0 ? v : -1, t + "..."); }, [this](const QString &e) {
            if (e == cancelled)
                return offer();
            if (!e.isEmpty())
                return failed("Windows programs could not be turned on", e);
            ready();
        });
    }
    void prepare()
    {
        workPage("Getting ready for your first Windows program", "Please wait. This is needed only once.");
        addButton("Cancel", [this] { close(); });
        Wine::prepare(this, [this](qreal v, const QString &t) { setProgress(v, t.isEmpty() ? t : t + "..."); }, [this](const QString &e) {
            if (!e.isEmpty())
                return failed("Windows programs could not be set up", e);
            ready();
        });
    }
    void ready()
    {
        if (!m_file.isEmpty()) {
            become(m_file, m_words);
            return failed(QFileInfo(m_file).fileName() + " could not be started", "Wine is not on this computer, or it is damaged.");
        }
        auto *v = page("Windows programs are turned on", "To open a program or an installation file that was made for Windows, double-click it.");
        v->addSpacing(8);
        auto *open = new CommandLink("Open the folder Downloads", "Files that you have downloaded with Firefox are there.");
        connect(open, &QAbstractButton::clicked, this, [this] {
            run("lin09-explorer", {QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)});
            close();
        });
        v->addWidget(open);
        v->addStretch(1);
        addFoot(new Lin09::Link("Which Windows programs work?", nullptr, [] { help("windowsprograms"); }));
        addButton("Close", [this] { close(); }, true);
    }
    void failed(const QString &what, const QString &why)
    {
        auto *v = page(what, why.toHtmlEscaped().replace('\n', "<br>"));
        v->addSpacing(8);
        auto *shooter = new CommandLink("Troubleshoot Windows programs", "Finds the cause and repairs it if possible.");
        connect(shooter, &QAbstractButton::clicked, this, [this] {
            run("lin09-troubleshoot", {"windowsprograms"});
            close();
        });
        v->addWidget(shooter);
        v->addStretch(1);
        addButton("Try Again", [this] { Wine::there() ? prepare() : turnOn(); }, true);
        addButton("Close", [this] { close(); });
    }

    QString m_file;
    QStringList m_words;
};
}

int main(int argc, char **argv)
{
    QStringList words;
    for (int i = 1; i < argc; ++i)
        words << QFile::decodeName(argv[i]);
    QString file = words.value(0);
    if (file.startsWith("file://"))
        file = QUrl(file).toLocalFile();
    const bool only = file == "--turn-on";
    file = only || file.isEmpty() ? QString() : QFileInfo(file).absoluteFilePath();
    words = words.mid(1);
    // without a window when nothing has to be asked
    if (!file.isEmpty() && Wine::there() && Wine::ready() && QFileInfo::exists(file) && opens(file) && !isForDos(file))
        become(file, words);

    App app(argc, argv, {"windowsprograms", "Windows Programs", "Runs programs that were made for Windows"});
    if (!file.isEmpty() && !QFileInfo::exists(file)) {
        error(nullptr, "Windows Programs", "Lin09 can't find '" + QFileInfo(file).fileName() + "'", "It may have been moved or deleted.");
        return 1;
    }
    if (!file.isEmpty() && !opens(file)) {
        message(nullptr, "Windows Programs", "Lin09 can't open this kind of file by itself", "'" + QFileInfo(file).fileName() + "' is a part of a Windows program, for example a library or a driver. The program that it belongs to uses it.");
        return 1;
    }
    if (!file.isEmpty() && isForDos(file)) {
        if (ask(nullptr, "Windows Programs", "'" + QFileInfo(file).fileName() + "' was made for MS-DOS", "Wine can't run such programs. DOSBox can; Get Programs has it.", {"Get DOSBox", "Cancel"}, 0, icon("lin09-windowsprograms", "application-x-ms-dos-executable")) == 0)
            run("lin09-getprograms", {"--search", "DOSBox"});
        return 1;
    }
    (new Starter(file, words))->show(); // it is deleted when it is closed
    return app.exec();
}
