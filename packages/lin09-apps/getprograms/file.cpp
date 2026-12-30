// SPDX-License-Identifier: GPL-2.0-or-later
#include "file.h"
#include "dialogs.h"
#include "store.h"
#include "system.h"
#include <PackageKit/Daemon>
#include <PackageKit/Transaction>
#include <QEventLoop>
#include <QFileInfo>
#include <QFormLayout>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>

using namespace Lin09;
using PackageKit::Daemon;
using PackageKit::Transaction;

static const QString heading = "Program Installer";

struct About {
    QString name, maker, version, summary, package, app; ///< the name of the package, or the id of a Flatpak app
    qint64 size = 0;
    bool there = false, signed_ = true;
};

static QStringList ask(const QString &program, const QStringList &args, int *code = nullptr)
{
    QProcess p;
    p.start(program, args);
    p.waitForFinished(15000);
    if (code)
        *code = p.exitCode();
    return QString::fromUtf8(p.readAllStandardOutput()).split('\n', Qt::SkipEmptyParts);
}

/// The window while it works. Closing it does not stop the work.
class Progress : public Dialog
{
public:
    explicit Progress(const QString &text)
        : Dialog(nullptr, heading), bar(new QProgressBar), state(new QLabel("Getting ready..."))
    {
        setAttribute(Qt::WA_DeleteOnClose);
        setInstruction(text);
        bar->setRange(0, 0);
        bar->setTextVisible(false);
        bar->setMinimumWidth(360);
        body()->addWidget(state);
        body()->addWidget(bar);
        addButton("Hide");
    }
    void set(int percent, const QString &text)
    {
        bar->setRange(0, percent < 0 || percent > 100 ? 0 : 100);
        bar->setValue(qMax(0, percent));
        if (!text.isEmpty())
            state->setText(text);
    }

private:
    QProgressBar *bar;
    QLabel *state;
};

/// Says that it is there, and opens it if the user wants to
static void installed(const About &a, const QString &what)
{
    QString start; // the programs of a package have their own desktop files
    if (!a.package.isEmpty()) {
        for (const auto &f : ask("rpm", {"-ql", a.package}))
            if (start.isEmpty() && f.startsWith("/usr/share/applications/") && f.endsWith(".desktop"))
                start = f;
    } else if (const QString f = "/var/lib/flatpak/exports/share/applications/" + a.app + ".desktop"; QFileInfo::exists(f)) {
        start = f;
    }
    if (start.isEmpty())
        return message(nullptr, heading, a.name + what);
    if (Lin09::ask(nullptr, heading, a.name + what, "You also find it in the Start menu.", {"Open", "Close"}, 1) == 0) {
        QEventLoop wait;
        launch(start, [&wait] { wait.quit(); });
        wait.exec();
    }
}

static void end(Progress *p, const About &a, bool good, const QString &why)
{
    if (p)
        p->close();
    if (good) {
        installed(a, " is installed");
    } else if (!noPassword(why)) {
        error(nullptr, heading, a.name + " could not be installed", plainError(why));
    }
}

static void installNow(const QString &file, const About &a, const QPointer<Progress> &still, int tries = 0)
{
    const auto waits = [still] {
        if (still)
            still->set(101, "Waiting for another program to finish...");
    };
    const auto work = [=] {
        packagesMayAsk();
        auto *t = Daemon::installFiles({file}, Transaction::TransactionFlagNone);
        auto why = std::make_shared<QString>();
        QObject::connect(t, &Transaction::percentageChanged, qApp, [t, still] {
            if (still)
                still->set(t->percentage(), t->status() == Transaction::StatusDownload ? "Downloading what it needs..." : "Installing...");
        });
        QObject::connect(t, &Transaction::errorCode, qApp, [why](Transaction::Error, const QString &d) { *why = d; });
        QObject::connect(t, &Transaction::finished, qApp, [=](Transaction::Exit e) {
            const auto over = [=] {
                if (e == Transaction::ExitSuccess || noPassword(*why) || tries > 100)
                    return end(still, a, e == Transaction::ExitSuccess, *why);
                wakePackageKit(qApp, *why, [=](bool again) { again ? installNow(file, a, still, tries + 1) : end(still, a, false, *why); }, waits);
            };
            QMetaObject::invokeMethod(qApp, over, Qt::QueuedConnection);
        });
    };
    startPackageKit(qApp, [=](const QString &wrong) {
        if (!wrong.isEmpty())
            return end(still, a, false, wrong);
        // when PackageKit sees no packages, it only says that the installation failed, and sees them again after that
        wakePackageKit(qApp, {}, [work](bool) { work(); }, waits);
    });
}

static void installPackage(const QString &file)
{
    int code = 0;
    const auto f = ask("rpm", {"-qp", "--nosignature", "--qf", "%{NAME}\\t%{VERSION}-%{RELEASE}\\t%{ARCH}\\t%{SIZE}\\t%{VENDOR}\\t%{URL}\\t%{SUMMARY}\\n", file}, &code).value(0).split('\t');
    if (code || f.size() < 7)
        return error(nullptr, heading, QFileInfo(file).fileName() + " can't be read", "The file is damaged, or it is not a package. Download it again.");
    About a;
    a.package = a.name = f[0];
    a.version = f[1];
    a.size = f[3].toLongLong();
    a.maker = f[4] != "(none)" ? f[4] : QUrl(f[5]).host().remove("www.");
    a.summary = f[6];
    a.there = ask("rpm", {"-q", "--qf", "%{VERSION}-%{RELEASE}\\n", a.package}, &code).value(0) == a.version && !code;
    ask("rpmkeys", {"-K", file}, &code);
    a.signed_ = !code;
    const auto machine = QSysInfo::currentCpuArchitecture();
    if (f[2] != "noarch" && f[2] != machine && !(machine == "x86_64" && f[2] == "i686"))
        return error(nullptr, heading, a.name + " is made for another kind of computer", "The package is for \"" + f[2] + "\", and this computer is \"" + machine + "\". Look for the download for Fedora or RPM, " + machine + '.');

    Dialog d(nullptr, heading);
    d.setInstruction("Do you want to install this program?", icon("org.lin09.getprograms"));
    auto *form = new QFormLayout;
    form->setHorizontalSpacing(18);
    form->addRow("Name:", label("<b>" + a.name.toHtmlEscaped() + "</b>"));
    form->addRow("About:", label(a.summary.toHtmlEscaped()));
    form->addRow("Publisher:", label(a.maker.isEmpty() ? QString("Unknown") : a.maker.toHtmlEscaped()));
    form->addRow("Version:", label(a.version.toHtmlEscaped() + (a.there ? "  (already installed)" : "")));
    form->addRow("Size:", label(sizeText(a.size) + " on the drive"));
    form->addRow("From:", label(file.toHtmlEscaped()));
    d.body()->addLayout(form);
    d.body()->addSpacing(6);
    d.body()->addWidget(label(a.signed_ ? "The package has the signature of a publisher that this computer knows." : "<b>This computer can't check who made the package.</b> A program from the internet can harm your computer. Only install it if you trust the place that you downloaded it from."));
    d.setMinimumWidth(470);
    d.addButton(a.there ? "Install again" : "Install", a.signed_);
    d.addButton("Cancel", !a.signed_);
    if (d.choose() != 0)
        return;
    if (a.there) { // PackageKit can't put the same version in again
        auto *p = new Progress("Installing " + a.name);
        p->show();
        const QPointer<Progress> still(p);
        return runLater(qApp, "pkexec", {"/usr/bin/dnf5", "reinstall", "-y", file}, [still, a](int code, const QString &out) { end(still, a, code == 0, code == 126 || code == 127 ? "Not authorized" : out.trimmed().section('\n', -3)); });
    }
    auto *p = new Progress("Installing " + a.name);
    p->show();
    installNow(file, a, p);
}

static void installRef(const QString &file)
{
    QSettings s(file, QSettings::IniFormat);
    s.beginGroup("Flatpak Ref");
    About a;
    a.name = s.value("Title", s.value("Name")).toString();
    if (a.name.isEmpty())
        return error(nullptr, heading, QFileInfo(file).fileName() + " can't be read", "The file is damaged. Download it again.");
    a.name = a.name.section(" from ", 0, 0);
    a.app = s.value("Name").toString();
    a.summary = s.value("Comment").toString();
    const auto from = QUrl(s.value("Url").toString()).host();
    if (from.endsWith("flathub.org")) { // its list says more than the file: the real name, and who makes it
        QEventLoop wait;
        QObject::connect(Store::self(), &Store::loaded, &wait, &QEventLoop::quit);
        QTimer::singleShot(5000, &wait, &QEventLoop::quit);
        Store::self()->load();
        wait.exec();
        if (const auto *p = Store::self()->find(a.app)) {
            a.name = p->name;
            a.summary = p->summary;
            a.maker = p->maker;
            a.there = std::any_of(p->sources.begin(), p->sources.end(), [](const Source &x) { return x.kind == Source::Flatpak && x.installed; });
        }
    }
    if (a.there)
        return installed(a, " is already installed");
    Dialog d(nullptr, heading);
    d.setInstruction("Do you want to install this program?", icon("org.lin09.getprograms"));
    auto *form = new QFormLayout;
    form->setHorizontalSpacing(18);
    form->addRow("Name:", label("<b>" + a.name.toHtmlEscaped() + "</b>"));
    if (!a.summary.isEmpty())
        form->addRow("About:", label(a.summary.toHtmlEscaped()));
    if (!a.maker.isEmpty())
        form->addRow("Publisher:", label(a.maker.toHtmlEscaped()));
    form->addRow("Comes from:", label(from.endsWith("flathub.org") ? QString("Flathub") : from.toHtmlEscaped()));
    d.body()->addLayout(form);
    if (!from.endsWith("flathub.org"))
        d.body()->addWidget(label("<b>This program does not come from Flathub.</b> Only install it if you trust the place that you downloaded it from."));
    d.setMinimumWidth(430);
    d.addButton("Install", true);
    d.addButton("Cancel");
    if (d.choose() != 0)
        return;
    auto *p = new Progress("Installing " + a.name);
    p->show();
    const QPointer<Progress> still(p);
    auto why = std::make_shared<QString>();
    auto *t = QThread::create([why, file, still] {
        *why = Flathub::install(file, [still](int percent, const QString &text) {
            QMetaObject::invokeMethod(qApp, [still, percent, text] {
                if (still)
                    still->set(percent, text);
            });
        });
    });
    QObject::connect(t, &QThread::finished, t, &QObject::deleteLater);
    QObject::connect(t, &QThread::finished, qApp, [still, a, why] { end(still, a, why->isEmpty(), *why); });
    t->start();
}

void installFile(const QString &file)
{
    if (!QFileInfo::exists(file))
        return error(nullptr, heading, "The file is not there", file);
    file.endsWith(".flatpakref", Qt::CaseInsensitive) ? installRef(file) : installPackage(file);
}
