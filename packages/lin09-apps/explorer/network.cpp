// SPDX-License-Identifier: GPL-2.0-or-later
// "Map Network Drive": a folder of another computer under "Network Location" in Computer
#include "browser.h"
#include "jobs.h"
#include "places.h"
#include <KIO/JobUiDelegateFactory>
#include <KIO/ListJob>
#include <KProtocolInfo>
#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QGridLayout>
#include <QProgressBar>
#include <QPushButton>
#include <QVBoxLayout>

using namespace Lin09;

/// The address behind what was typed; empty if it is none
static QUrl address(QString text)
{
    text = text.trimmed();
    if (text.startsWith("\\\\") || text.startsWith("//"))
        text = "smb:" + text.replace('\\', '/');
    else if (text.startsWith("https://") || text.startsWith("http://"))
        text = "webdav" + text.mid(4);
    const QUrl u(text);
    static const QStringList known{"smb", "sftp", "fish", "ftp", "ftps", "nfs", "webdav", "webdavs"};
    return known.contains(u.scheme()) && !u.host().isEmpty() && KProtocolInfo::isKnownProtocol(u.scheme()) ? u : QUrl();
}

static QString usualName(const QUrl &u)
{
    const auto folder = u.adjusted(QUrl::StripTrailingSlash).fileName();
    return folder.isEmpty() ? u.host() : folder + " (" + (u.scheme() == "smb" ? "\\\\" : "") + u.host() + ")";
}

static void connectTo(const QUrl &u, const QString &name, QWidget *window)
{
    auto *d = new Dialog(window, "Map Network Drive");
    d->setAttribute(Qt::WA_DeleteOnClose);
    d->setInstruction("Attempting to connect to " + Places::toText(u) + "...");
    auto *bar = new QProgressBar;
    bar->setRange(0, 0);
    bar->setTextVisible(false);
    bar->setFixedHeight(15);
    d->body()->addWidget(bar);
    d->addButton("Cancel");
    d->setMinimumWidth(440);
    d->show();
    auto *job = KIO::listDir(u, KIO::HideProgressInfo);
    job->setUiDelegate(KIO::createDefaultJobUiDelegate(KJobUiDelegate::Flags(), d)); // asks for the password
    QObject::connect(d, &QDialog::finished, job, [job] { job->kill(); });
    const auto keep = [=] {
        Drives::self()->add(name, u);
        Browser::open(u);
    };
    QObject::connect(job, &KJob::result, qApp, [=, w = QPointer<QWidget>(window), d = QPointer<QWidget>(d)] {
        if (d)
            d->close();
        if (!job->error())
            return keep();
        if (job->error() == KJob::KilledJobError || job->error() == KIO::ERR_USER_CANCELED)
            return;
        const int n = ask(w, "Map Network Drive", "Lin09 can't open " + Places::toText(u), "Check the spelling of the name, and whether the other computer is turned on.\n\n" + job->errorString(), {"Try Again", "Add It Anyway", "Cancel"}, 0, icon("dialog-warning"));
        if (n == 0)
            Files::mapDrive(w, Places::toText(u));
        else if (n == 1)
            Drives::self()->add(name, u);
    });
}

void Files::mapDrive(QWidget *window, const QString &folder)
{
    Dialog d(window, "Map Network Drive");
    d.setInstruction("What network folder would you like to map?", icon("folder-remote"));
    d.body()->addWidget(label("Specify the folder that you want to connect to, and a name for it:"));
    auto config = App::config("NetworkDrives");
    auto *form = new QGridLayout;
    form->setContentsMargins(12, 6, 0, 0);
    form->setHorizontalSpacing(10);
    auto *path = new QComboBox;
    typeInto(path);
    path->addItems(config.readEntry("Recent", QStringList()));
    path->setCurrentText(folder);
    path->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    auto *browse = new QPushButton("Browse...");
    auto *name = new QLineEdit;
    auto *user = new QLineEdit;
    auto *other = new QCheckBox("Connect using different credentials");
    form->addWidget(label("Folder:"), 0, 0);
    form->addWidget(path, 0, 1);
    form->addWidget(browse, 0, 2);
    form->addWidget(label("Example: \\\\server\\share"), 1, 1);
    form->addWidget(label("Name:"), 2, 0);
    form->addWidget(name, 2, 1);
    form->addWidget(other, 3, 1);
    auto *who = label("User name:");
    form->addWidget(who, 4, 0);
    form->addWidget(user, 4, 1);
    d.body()->addLayout(form);
    who->hide(), user->hide();
    auto *web = new Link("Connect to a web site that you can use to store your documents and pictures", nullptr, [path] {
        path->setCurrentText("https://");
        path->setFocus();
    });
    d.body()->addSpacing(8);
    d.body()->addWidget(web);
    const auto suggest = [=] {
        const auto u = address(path->currentText());
        name->setPlaceholderText(u.isEmpty() ? QString() : usualName(u));
    };
    QObject::connect(path, &QComboBox::currentTextChanged, &d, suggest);
    QObject::connect(other, &QCheckBox::toggled, &d, [&, who, user](bool on) {
        who->setVisible(on), user->setVisible(on);
        QMetaObject::invokeMethod(&d, [&d] { d.adjustSize(); }, Qt::QueuedConnection);
    });
    QObject::connect(browse, &QPushButton::clicked, &d, [&] {
        const auto u = QFileDialog::getExistingDirectoryUrl(&d, "Browse For Folder", Places::network(), QFileDialog::ShowDirsOnly, {"smb", "sftp", "ftp", "nfs", "webdav", "webdavs", "remote"});
        if (u.isValid())
            path->setCurrentText(Places::toText(u));
    });
    suggest();
    auto *finish = d.addButton("Finish", true);
    d.addButton("Cancel");
    const auto check = [=] { finish->setEnabled(!path->currentText().trimmed().isEmpty()); };
    QObject::connect(path, &QComboBox::currentTextChanged, &d, check);
    check();
    d.setMinimumWidth(560);
    path->setFocus();
    if (d.choose() != 0)
        return;
    const auto typed = path->currentText().trimmed();
    auto u = address(typed);
    if (u.isEmpty()) {
        error(window, "Map Network Drive", "The folder you entered does not appear to be valid", "Enter the name of the computer and of the folder like this:\n\\\\server\\share");
        return mapDrive(window, typed);
    }
    if (other->isChecked() && !user->text().trimmed().isEmpty())
        u.setUserName(user->text().trimmed());
    auto recent = config.readEntry("Recent", QStringList());
    recent.removeAll(typed);
    recent.prepend(typed);
    config.writeEntry("Recent", recent.mid(0, 10));
    connectTo(u, name->text().trimmed().isEmpty() ? usualName(u) : name->text().trimmed(), window);
}
