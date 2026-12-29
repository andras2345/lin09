// SPDX-License-Identifier: GPL-2.0-or-later
#include "portal.h"
#include "../openwith/window.h"
#include "chooser.h"
#include "system.h"
#include <KConfig>
#include <KWindowSystem>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMetaType>
#include <QDBusServiceWatcher>
#include <QFile>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QRegularExpression>
#include <QTimer>
#include <QWindow>

using namespace Lin09;

// ---------------------------------------------------------------- the words of the portal

struct Condition { ///< (0, "*.txt") or (1, "text/plain")
    uint type = 0;
    QString pattern;
};
struct Filter {
    QString name;
    QList<Condition> conditions;
};
struct Pair {
    QString id, text;
};
struct Question {
    QString id, text;
    QList<Pair> options;
    QString usual;
};
Q_DECLARE_METATYPE(Condition)
Q_DECLARE_METATYPE(Filter)
Q_DECLARE_METATYPE(Pair)
Q_DECLARE_METATYPE(Question)

static QDBusArgument &operator<<(QDBusArgument &a, const Condition &c) { return a.beginStructure(), a << c.type << c.pattern, a.endStructure(), a; }
static const QDBusArgument &operator>>(const QDBusArgument &a, Condition &c) { return a.beginStructure(), a >> c.type >> c.pattern, a.endStructure(), a; }
static QDBusArgument &operator<<(QDBusArgument &a, const Filter &f) { return a.beginStructure(), a << f.name << f.conditions, a.endStructure(), a; }
static const QDBusArgument &operator>>(const QDBusArgument &a, Filter &f) { return a.beginStructure(), a >> f.name >> f.conditions, a.endStructure(), a; }
static QDBusArgument &operator<<(QDBusArgument &a, const Pair &p) { return a.beginStructure(), a << p.id << p.text, a.endStructure(), a; }
static const QDBusArgument &operator>>(const QDBusArgument &a, Pair &p) { return a.beginStructure(), a >> p.id >> p.text, a.endStructure(), a; }
static QDBusArgument &operator<<(QDBusArgument &a, const Question &q) { return a.beginStructure(), a << q.id << q.text << q.options << q.usual, a.endStructure(), a; }
static const QDBusArgument &operator>>(const QDBusArgument &a, Question &q) { return a.beginStructure(), a >> q.id >> q.text >> q.options >> q.usual, a.endStructure(), a; }

static Wish::Kind kindOf(const Filter &f)
{
    Wish::Kind k{f.name, {}, {}};
    for (const auto &c : f.conditions)
        (c.type ? k.mimes : k.globs) << c.pattern;
    return k;
}
static Filter filterOf(const Wish::Kind &k)
{
    Filter f{k.name, {}};
    for (const auto &g : k.globs)
        f.conditions << Condition{0, g};
    for (const auto &m : k.mimes)
        f.conditions << Condition{1, m};
    return f;
}
/// A path as bytes with a zero at the end
static QString pathOf(const QVariant &v)
{
    auto b = v.toByteArray();
    while (b.endsWith('\0'))
        b.chop(1);
    return QFile::decodeName(b);
}
/// The path of a file on another computer, given out earlier, leads back there
static QUrl address(const QString &path)
{
    if (!path.contains("/kio-fuse-"))
        return path.startsWith('/') ? QUrl::fromLocalFile(path) : QUrl();
    const QDBusMessage r = Bus{"org.kde.KIOFuse", "/org/kde/KIOFuse", true}.call("org.kde.KIOFuse.VFS", "remoteUrl", {path});
    const QUrl u(r.type() == QDBusMessage::ReplyMessage ? r.arguments().value(0).toString() : QString());
    return u.isValid() && !u.isEmpty() ? u : QUrl::fromLocalFile(path);
}

// ---------------------------------------------------------------- one window

Asking::Asking(const Wish &wish, const QString &parentWindow, bool modal, const QString &caller, const QString &path, std::function<void(const QList<QUrl> &, const Wish &)> done)
{
    App::config().config()->reparseConfiguration(); // the Explorer may have changed libraries and favorites
    m_window = new Chooser(wish);
    connect(m_window, &Chooser::done, this, [this, done = std::move(done)](const QList<QUrl> &files) {
        done(files, m_window->wish());
        deleteLater();
    });
    if (!parentWindow.isEmpty()) {
        m_window->winId();
        auto *w = m_window->windowHandle();
        if (modal)
            w->setModality(Qt::WindowModal);
        if (parentWindow.startsWith("wayland:"))
            KWindowSystem::setMainWindow(w, parentWindow.mid(8));
        else if (parentWindow.startsWith("x11:"))
            KWindowSystem::setMainWindow(w, WId(parentWindow.mid(4).toULongLong(nullptr, 16)));
    }
    auto *watcher = new QDBusServiceWatcher(caller, QDBusConnection::sessionBus(), QDBusServiceWatcher::WatchForUnregistration, this);
    connect(watcher, &QDBusServiceWatcher::serviceUnregistered, this, &Asking::Close);
    QDBusConnection::sessionBus().registerObject(path, this, QDBusConnection::ExportAllSlots);
    m_window->QWidget::show();
    m_window->activateWindow();
}

void Asking::Close() { m_window->close(); }

// ---------------------------------------------------------------- the portal

void Portal::ask(Wish wish, const QDBusObjectPath &handle, const QString &parent, const QVariantMap &o, const QDBusMessage &message)
{
    wish.accept = o.value("accept_label").toString().replace('_', '&');
    wish.many = o.value("multiple").toBool();
    for (const auto &f : qdbus_cast<QList<Filter>>(o.value("filters")))
        wish.kinds << kindOf(f);
    if (o.contains("current_filter")) {
        const auto now = kindOf(qdbus_cast<Filter>(o.value("current_filter")));
        for (int i = 0; i < wish.kinds.size(); ++i)
            if (wish.kinds[i].name == now.name && wish.kinds[i].globs == now.globs && wish.kinds[i].mimes == now.mimes)
                wish.kind = i;
        if (wish.kinds.isEmpty())
            wish.kinds << now;
    }
    for (const auto &q : qdbus_cast<QList<Question>>(o.value("choices"))) {
        Wish::Choice c{q.id, q.text, q.usual, {}};
        for (const auto &p : q.options)
            c.options << qMakePair(p.id, p.text);
        wish.choices << c;
    }
    const auto folder = pathOf(o.value("current_folder")), file = pathOf(o.value("current_file"));
    wish.name = o.value("current_name").toString();
    if (file.startsWith('/')) {
        wish.folder = address(file.section('/', 0, -2));
        if (wish.name.isEmpty())
            wish.name = file.section('/', -1);
    } else
        wish.folder = address(folder);
    QStringList names; // of several files that go into one folder
    for (const auto &b : qdbus_cast<QList<QByteArray>>(o.value("files")))
        names << pathOf(b);

    message.setDelayedReply(true);
    const bool filters = o.contains("filters") || o.contains("current_filter"), several = o.contains("files");
    new Asking(wish, parent, o.value("modal", true).toBool(), message.service(), handle.path(), [m = message, filters, several, names](const QList<QUrl> &files, const Wish &w) {
        QVariantMap r;
        QStringList uris;
        for (const auto &f : files)
            uris << f.toString(QUrl::FullyEncoded);
        if (several && !files.isEmpty()) {
            uris.clear();
            for (const auto &n : names) {
                const QFileInfo i(n);
                QString to = files[0].toLocalFile() + '/' + i.fileName();
                for (int k = 2; QFileInfo::exists(to); ++k)
                    to = files[0].toLocalFile() + '/' + i.completeBaseName() + QStringLiteral(" (%1)").arg(k) + (i.suffix().isEmpty() ? QString() : '.' + i.suffix());
                uris << QUrl::fromLocalFile(to).toString(QUrl::FullyEncoded);
            }
        }
        r["uris"] = uris;
        if (!w.save && !w.folders)
            r["writable"] = true;
        if (filters)
            r["current_filter"] = QVariant::fromValue(filterOf(w.kinds.value(w.kind)));
        if (!w.choices.isEmpty()) {
            QList<Pair> l;
            for (const auto &c : w.choices)
                l << Pair{c.id, c.now};
            r["choices"] = QVariant::fromValue(l);
        }
        QDBusConnection::sessionBus().send(m.createReply(QVariantList{files.isEmpty() ? 1u : 0u, files.isEmpty() ? QVariantMap() : r}));
    });
}

void Portal::OpenFile(const QDBusObjectPath &handle, const QString &app, const QString &parent, const QString &title, const QVariantMap &o, const QDBusMessage &m, uint &, QVariantMap &)
{
    Wish w;
    w.program = app, w.title = title;
    w.folders = o.value("directory").toBool();
    ask(w, handle, parent, o, m);
}
void Portal::SaveFile(const QDBusObjectPath &handle, const QString &app, const QString &parent, const QString &title, const QVariantMap &o, const QDBusMessage &m, uint &, QVariantMap &)
{
    Wish w;
    w.program = app, w.title = title;
    w.save = true;
    ask(w, handle, parent, o, m);
}
void Portal::SaveFiles(const QDBusObjectPath &handle, const QString &app, const QString &parent, const QString &title, const QVariantMap &o, const QDBusMessage &m, uint &, QVariantMap &)
{
    Wish w;
    w.program = app, w.title = title;
    w.folders = true;
    ask(w, handle, parent, o, m);
}

void ProgramPortal::ChooseApplication(const QDBusObjectPath &, const QString &, const QString &, const QStringList &, const QVariantMap &o, const QDBusMessage &m, uint &, QVariantMap &)
{
    m.setDelayedReply(true);
    const auto file = pathOf(o.value("filename"));
    const QUrl u = !o.value("uri").toString().isEmpty() ? QUrl(o.value("uri").toString()) : file.startsWith('/') ? QUrl::fromLocalFile(file) : QUrl("file:///" + file);
    QTimer::singleShot(0, this, [m, u, type = o.value("content_type").toString()] {
        const auto program = OpenWith::choose({u}, type, nullptr);
        QDBusConnection::sessionBus().send(m.createReply(QVariantList{program ? 0u : 1u, program ? QVariantMap{{"choice", program->desktopEntryName()}} : QVariantMap()}));
    });
}

// ---------------------------------------------------------------- Qt and KDE

/// "Pictures (*.png *.jpg)" as Windows 7 writes it: long lists of endings stay away
static Wish::Kind kindOf(const QString &text)
{
    static const QRegularExpression form("^(.*)\\(([^()]*)\\)\\s*$");
    const auto m = form.match(text);
    if (!m.hasMatch())
        return {text, text.split(' ', Qt::SkipEmptyParts), {}};
    Wish::Kind k{m.captured(1).trimmed(), m.captured(2).split(QRegularExpression("[ ;]+"), Qt::SkipEmptyParts), {}};
    if (k.name.isEmpty())
        k.name = k.globs.join("; ");
    else if (!k.all() && k.globs.size() < 5)
        k.name += " (" + k.globs.join("; ") + ")";
    return k;
}

QStringList FileWindows::Ask(const QDBusObjectPath &path, const QString &program, const QString &parent, const QVariantMap &v, int &)
{
    Wish w;
    w.program = program;
    w.save = v.value("save").toBool(), w.folders = v.value("folders").toBool(), w.many = v.value("many").toBool();
    w.title = v.value("title").toString(), w.accept = v.value("accept").toString(), w.name = v.value("name").toString(), w.suffix = v.value("suffix").toString();
    w.folder = QUrl(v.value("folder").toString());
    if (w.folder.isLocalFile())
        w.folder = address(w.folder.toLocalFile());
    for (const auto &k : v.value("kinds").toStringList())
        w.kinds << kindOf(k);
    for (const auto &name : v.value("types").toStringList()) {
        const auto t = QMimeDatabase().mimeTypeForName(name);
        const auto globs = t.globPatterns();
        w.kinds << Wish::Kind{t.name() == "application/octet-stream" ? QStringLiteral("All Files") : t.comment() + (globs.size() < 5 && !globs.isEmpty() ? " (" + globs.join("; ") + ")" : QString()), globs, {name}};
    }
    w.kind = v.value("kind").toInt();
    if (const auto s = v.value("schemes").toStringList(); !s.isEmpty())
        w.schemes = s + QStringList{"file"};
    setDelayedReply(true);
    new Asking(w, parent, v.value("modal", true).toBool(), message().service(), path.path(), [m = message()](const QList<QUrl> &files, const Wish &w) {
        QStringList l;
        for (const auto &f : files)
            l << f.toString(QUrl::FullyEncoded);
        QDBusConnection::sessionBus().send(m.createReply(QVariantList{l, w.kind}));
    });
    return {};
}

bool startPortal(QObject *parent)
{
    qDBusRegisterMetaType<Condition>();
    qDBusRegisterMetaType<QList<Condition>>();
    qDBusRegisterMetaType<Filter>();
    qDBusRegisterMetaType<QList<Filter>>();
    qDBusRegisterMetaType<Pair>();
    qDBusRegisterMetaType<QList<Pair>>();
    qDBusRegisterMetaType<Question>();
    qDBusRegisterMetaType<QList<Question>>();
    qDBusRegisterMetaType<QList<QByteArray>>();
    auto bus = QDBusConnection::sessionBus();
    auto *desktop = new QObject(parent);
    new Portal(desktop);
    new ProgramPortal(desktop);
    bus.registerObject("/org/freedesktop/portal/desktop", desktop, QDBusConnection::ExportAdaptors);
    bus.registerObject("/FileWindows", new FileWindows(parent), QDBusConnection::ExportAllSlots);
    return bus.registerService("org.freedesktop.impl.portal.desktop.lin09");
}
