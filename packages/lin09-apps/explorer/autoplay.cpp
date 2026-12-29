// SPDX-License-Identifier: GPL-2.0-or-later
#include "autoplay.h"
#include "browser.h"
#include "look.h"
#include "system.h"
#include <KDesktopFile>
#include <KIO/ApplicationLauncherJob>
#include <KIO/CommandLauncherJob>
#include <KIO/JobUiDelegateFactory>
#include <KMacroExpander>
#include <KService>
#include <QCheckBox>
#include <QDBusConnection>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QMimeDatabase>
#include <QPainter>
#include <QStandardPaths>
#include <QThreadPool>
#include <QVBoxLayout>
#include <Solid/Block>
#include <Solid/Camera>
#include <Solid/DeviceNotifier>
#include <Solid/OpticalDisc>
#include <Solid/PortableMediaPlayer>
#include <Solid/Predicate>
#include <Solid/StorageAccess>

using namespace Lin09;

// ---------------------------------------------------------------- what is on a drive

/// Counts the files of a drive by their names, but not for long
static AutoPlayWindow::Contents lookInto(const QString &root)
{
    static const QStringList skip{"System Volume Information", "$RECYCLE.BIN", "lost+found", "LOST.DIR", "Android"};
    QMap<QString, int> count;
    QMap<QString, QMap<QString, int>> where;
    int all = 0;
    const QMimeDatabase types;
    QElapsedTimer time;
    time.start();
    QDirIterator i(root, QDir::Files, QDirIterator::Subdirectories);
    while (i.hasNext() && time.elapsed() < 1500) {
        const auto f = i.nextFileInfo();
        if (skip.contains(f.filePath().mid(root.size()).section('/', 0, 0, QString::SectionSkipEmpty)))
            continue;
        const auto type = types.mimeTypeForFile(f.fileName(), QMimeDatabase::MatchExtension).name();
        const auto kind = type.startsWith("image/") ? "pictures" : type.startsWith("video/") ? "videos" : type.startsWith("audio/") ? "music" : "";
        ++all;
        if (*kind)
            ++count[kind], ++where[kind][f.path()];
    }
    AutoPlayWindow::Contents c;
    for (auto k = count.cbegin(); k != count.cend(); ++k) {
        if (*k * 5 >= all * 4)
            c.kind = k.key();
        if (*k * 10 < all)
            continue;
        QString most = root;
        if (k.key() == "pictures") // the viewer shows one folder, the player takes all of them
            for (const auto &in = where[k.key()]; const auto &[folder, n] : in.asKeyValueRange())
                if (most == root || n > in[most])
                    most = folder;
        c.folders[k.key()] = most;
    }
    if (c.folders.contains("pictures") && QFileInfo(root + "/DCIM").isDir()) // from a camera, with its videos
        c.kind = "pictures";
    return c;
}

/// Discs and devices tell themselves what they are; empty for a drive with files.
static QString kindOf(const Drive &d)
{
    const Solid::Device device(d.id);
    if (d.kind == Drive::Device)
        return d.type == "Digital Camera" ? "camera" : "phone";
    if (const auto *disc = device.as<Solid::OpticalDisc>()) {
        const auto has = disc->availableContent();
        if (has & Solid::OpticalDisc::Audio)
            return "audiocd";
        if (has & Solid::OpticalDisc::VideoDvd)
            return "dvd";
        if (has & Solid::OpticalDisc::VideoBluRay)
            return "bluray";
        if (has & (Solid::OpticalDisc::VideoCd | Solid::OpticalDisc::SuperVideoCd))
            return "videocd";
    }
    return {};
}

/// What programs, and the user on the page "Actions for devices", have written down for such a device
static QList<AutoPlay::Action> written(const Solid::Device &device)
{
    QStringList names;
    QList<AutoPlay::Action> l;
    for (const auto &dir : QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, "solid/actions", QStandardPaths::LocateDirectory))
        for (const auto &name : QDir(dir).entryList({"*.desktop"})) {
            if (names.contains(name))
                continue; // the user has changed this one
            names << name;
            const KDesktopFile file(dir + '/' + name);
            const auto fits = Solid::Predicate::fromString(file.desktopGroup().readEntry("X-KDE-Solid-Predicate"));
            if (file.desktopGroup().readEntry("Hidden", false) || !fits.isValid() || !fits.matches(device))
                continue;
            for (const auto &a : file.readActions())
                if (const auto found = AutoPlay::action("solid:" + name + '/' + a, {}); !found.id.isEmpty())
                    l << found;
        }
    return l;
}

// ---------------------------------------------------------------- the window

/// A picture, "View pictures", and below "using Photo Viewer"
class Offer : public QAbstractButton
{
public:
    explicit Offer(const AutoPlay::Action &a) : m_with(a.program.isEmpty() ? QString() : "using " + a.program), m_hover(new Hover(this))
    {
        setText(a.title);
        setAccessibleDescription(m_with);
        setIcon(Lin09::icon(a.icon, "application-x-executable"));
        setFocusPolicy(Qt::StrongFocus);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }
    QSize sizeHint() const override
    {
        const auto m = fontMetrics();
        return {qMax(m.horizontalAdvance(text()), m.horizontalAdvance(m_with)) + 60, qMax(42, 2 * m.height() + 10)};
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        Look::dark = isDark(this);
        const bool keys = hasFocus() && window()->testAttribute(Qt::WA_KeyboardFocusChange);
        if (const qreal h = keys || isDown() ? 1 : m_hover->value(); h > 0) {
            p.setOpacity(h);
            Look::row(&p, rect(), isDown() || keys, true, true);
            p.setOpacity(1);
        }
        icon().paint(&p, QRect(7, (height() - 32) / 2, 32, 32));
        const int line = fontMetrics().height(), top = (height() - 2 * line) / 2;
        const auto write = [&](int y, const QString &t, const QColor &color) {
            p.setPen(color);
            p.drawText(QRect(48, y, width() - 52, line), Qt::AlignVCenter | Qt::AlignLeft, fontMetrics().elidedText(t, Qt::ElideRight, width() - 52));
        };
        write(m_with.isEmpty() ? (height() - line) / 2 : top, text(), palette().color(QPalette::Text));
        write(top + line, m_with, Look::c(0x6d6d6d));
    }
    void keyPressEvent(QKeyEvent *e) override
    {
        if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter)
            click();
        else if (e->key() == Qt::Key_Down)
            focusNextChild();
        else if (e->key() == Qt::Key_Up)
            focusPreviousChild();
        else
            QAbstractButton::keyPressEvent(e);
    }

private:
    QString m_with;
    Hover *m_hover;
};

AutoPlayWindow::AutoPlayWindow(const Drive &d, bool ask) : Dialog(nullptr, "AutoPlay"), m_drive(d), m_ask(ask)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowIcon(icon("lin09-autoplay"));
    setMinimumWidth(320);
    auto *top = new QHBoxLayout;
    top->setSpacing(10);
    auto *picture = new QLabel;
    picture->setPixmap(icon(d.icon).pixmap(QSize(32, 32), devicePixelRatio()));
    top->addWidget(picture);
    auto *name = label(d.name, 1.1);
    name->setTextFormat(Qt::PlainText);
    top->addWidget(name, 1);
    body()->addLayout(top);
    m_always = new QCheckBox;
    body()->addWidget(m_always);
    connect(Solid::DeviceNotifier::instance(), &Solid::DeviceNotifier::deviceRemoved, this, [this](const QString &id) {
        if (id == m_drive.id)
            deleteLater();
    });
    begin();
}

void AutoPlayWindow::begin()
{
    if (const auto kind = kindOf(m_drive); !kind.isEmpty())
        return ready({kind, {{kind, {}}}});
    if (m_drive.locked) // nobody knows what is on it before the password is typed
        return ready({});
    Drives::self()->open(m_drive, this, [this](const QUrl &url) {
        QThreadPool::globalInstance()->start([window = QPointer(this), root = url.toLocalFile()] {
            const auto found = lookInto(root);
            QMetaObject::invokeMethod(qApp, [window, found] {
                if (window)
                    window->ready(found);
            }, Qt::QueuedConnection);
        });
    });
}

void AutoPlayWindow::ready(const Contents &c)
{
    m_contents = c;
    const auto kind = AutoPlay::kind(c.kind);
    const auto wanted = AutoPlay::action(AutoPlay::chosen(c.kind), c.kind);
    const bool possible = wanted.id == "photoviewer" ? c.folders.contains("pictures") : wanted.id == "mediaplayer" ? c.folders.contains("music") || c.folders.contains("videos") : !wanted.id.isEmpty();
    if (possible && !m_ask)
        return act(wanted);
    m_always->setText("Always do this for " + kind.these + ':');
    const auto special = written(Solid::Device(m_drive.id));
    const auto twice = [&special](const AutoPlay::Action &a) { // a program that has written down a command of its own
        return std::any_of(special.begin(), special.end(), [&a](const AutoPlay::Action &s) { return s.program == a.program; });
    };
    for (const auto &k : AutoPlay::kinds()) {
        auto l = c.folders.contains(k.id) ? AutoPlay::actions(k.id) : QList<AutoPlay::Action>();
        l.removeIf(twice);
        if (l.isEmpty())
            continue;
        body()->addWidget(new Heading(k.name + " options"));
        for (const auto &a : std::as_const(l))
            add(a);
    }
    body()->addWidget(new Heading("General options"));
    for (const auto &a : special)
        add(a);
    auto open = AutoPlay::action("explorer", c.kind);
    if (m_drive.locked)
        open.title = "Unlock drive to view files";
    add(open);
    body()->addStretch(1);
    auto *more = new Link("View more AutoPlay options in Control Panel", this, [this] {
        run("lin09-controlpanel", {"autoplay"});
        close();
    });
    more->wrap = false;
    addFooter(more);
    show();
    raise();
    activateWindow();
}

void AutoPlayWindow::add(const AutoPlay::Action &a)
{
    auto *o = new Offer(a);
    body()->addWidget(o);
    connect(o, &QAbstractButton::clicked, this, [this, a] {
        if (m_always->isChecked())
            AutoPlay::choose(m_contents.kind, a.id);
        act(a);
    });
}

void AutoPlayWindow::act(const AutoPlay::Action &a)
{
    hide();
    if (a.id == "none")
        return deleteLater();
    const auto start = [this, a](const QUrl &url) {
        const auto *block = Solid::Device(m_drive.id).as<Solid::Block>();
        const auto node = block ? block->device() : QString(), folder = url.toLocalFile();
        KJob *job = nullptr;
        if (a.id == "explorer") {
            Browser::open(url);
        } else if (a.id == "photoviewer") {
            run("lin09-photoviewer", {m_contents.folders.value("pictures", folder)});
        } else if (a.id == "mediaplayer") {
            run("lin09-mediaplayer", {folder});
        } else if (!a.command.isEmpty()) {
            QHash<QChar, QString> words{{'f', folder}, {'d', node}, {'i', m_drive.id}, {'j', m_drive.id.section('/', -1)}};
            for (const char c : {'f', 'd', 'i', 'j'})
                words[QChar(c).toUpper()] = words[c];
            job = new KIO::CommandLauncherJob(KMacroExpander::expandMacrosShellQuote(a.command, words));
        } else if (const auto s = KService::serviceByStorageId(a.id)) {
            auto *launch = new KIO::ApplicationLauncherJob(s);
            launch->setUrls({m_contents.kind == "audiocd" ? QUrl("cdda://" + node) : url});
            job = launch;
        }
        if (job) {
            job->setUiDelegate(KIO::createDefaultJobUiDelegate(KJobUiDelegate::AutoHandlingEnabled, nullptr));
            job->start();
        }
        deleteLater();
    };
    if (a.command.isEmpty() || a.command.contains("%f", Qt::CaseInsensitive))
        Drives::self()->open(m_drive, this, start);
    else
        start({}); // it reads the disc itself
}

// ---------------------------------------------------------------- waiting for something to be plugged in

AutoPlayer::AutoPlayer(QObject *parent) : QObject(parent)
{
    auto *n = Solid::DeviceNotifier::instance();
    connect(n, &Solid::DeviceNotifier::deviceAdded, this, [this](const QString &id) {
        if (const Solid::Device d(id); d.is<Solid::StorageAccess>() || d.is<Solid::OpticalDisc>() || d.is<Solid::PortableMediaPlayer>() || d.is<Solid::Camera>())
            m_new << id;
    });
    connect(n, &Solid::DeviceNotifier::deviceRemoved, this, [this](const QString &id) { m_new.remove(id); });
    connect(Drives::self(), &Drives::changed, this, &AutoPlayer::look);
    QDBusConnection::sessionBus().connect("org.freedesktop.ScreenSaver", "/ScreenSaver", "org.freedesktop.ScreenSaver", "ActiveChanged", this, SLOT(look()));
}

void AutoPlayer::look()
{
    if (m_new.isEmpty())
        return;
    const auto active = Bus{"org.freedesktop.login1", "/org/freedesktop/login1/session/auto"}.get("org.freedesktop.login1.Session", "Active");
    if (!AutoPlay::on() || (active.isValid() && !active.toBool()) // somebody else is using the computer
        || Bus{"org.lin09.setup", "/", true}.there()) // the setup needs the drives for itself
        return m_new.clear();
    if (Bus{"org.freedesktop.ScreenSaver", "/ScreenSaver", true}.ask("org.freedesktop.ScreenSaver", "GetActive", {}, 2000).toBool())
        return; // not behind the lock screen; ActiveChanged calls again
    for (const auto &d : Drives::self()->list())
        if (m_new.remove(d.id) && AutoPlayWindow::fits(d) && !Drives::self()->expects(d))
            new AutoPlayWindow(d);
}
